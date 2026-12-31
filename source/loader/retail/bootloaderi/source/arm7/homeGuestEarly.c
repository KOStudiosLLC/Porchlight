/*
 * Guest Home (HOME_PREPARE=1): Home gets ready before the game's first instruction, under the wait's picture
 * (waitscene/source/stands.h), instead of at the game's first vertical blank, where both screens are white.
 * This side does what the game's ARM7 does then: it leaves the request in the link page and, when the ARM9 has
 * taken it, goes into ce7's own service, which works in ce7's memory and on ce7's stack. This program lies in video
 * memory that the visit uses: the supervisor puts it aside, and back before ce7 returns.
 * Whatever does not come off here leaves the request pending, and the game's first blank takes it as before.
 */
#if defined(HOME_GUEST) && defined(HOME_PREPARE)
#include <nds/ndstypes.h>
#include <nds/arm7/audio.h>
#include "common.h"
#include "my_sdmmc.h"
#include "locations.h"
#include "tonccpy.h"
#include "cardengine_header_arm7.h"
#include "cardengine_header_arm9.h"
#include "home_supervisor.h"
#include "home_protection.h"
#ifdef HOME_HOP
#include "home_hop.h"
#endif
#include "home_trace.h"
#include "card.h"
#include "value_bits.h"
#include "../../../waitscene/waitscene.h"
#include "../../../beadsound/voice.h"

#pragma GCC optimize ("Os")

extern tNDSHeader* ndsHeader;
extern u32 ce7Location, ce9Location;
extern bool homeGuestInstalled(void);
#if WAIT_VOICE && WAIT_SCENE != 1
extern u32 homeVoice;	/* the scene's sound is on (main.arm7.c) */
#else
#define homeVoice 0
#endif

static void frames(int n) {
	while (n--) {
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT == 191);
	}
}

/* ce7's IPC interrupt handler, called as a function. This program's stacks lie in the memory the visit takes: ce7 works
 * on one of its own, but a BIOS call works on the supervisor mode's, so that one is where a game has it meanwhile. No
 * interrupt comes through, as inside a game's own. */
#define GAME_SP_SVC 0x0380FFDC
static __attribute__((target("arm"), noinline)) void ce7Service(u32 handler) {
	__asm__ volatile(
		"mrs r4, cpsr\n bic r5, r4, #0x1F\n orr r5, r5, #0xD3\n msr cpsr_c, r5\n mov r6, sp\n mov sp, %1\n orr r3, r4, #0x80\n msr cpsr_c, r3\n"
		"mov lr, pc\n bx %0\n"
		"msr cpsr_c, r5\n mov sp, r6\n msr cpsr_c, r4\n"
		: : "r"(handler), "r"(GAME_SP_SVC) : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r12", "lr", "cc", "memory");
	toncset((void*)(GAME_SP_SVC - 32), 0, 32);
}

/* The visit's line on the card, written before it, in place of the supervisor's own "visit begun". The visit's record takes
 * its place at the end. A start that stops here leaves it, and the game's next ones go without this (arm9, tracePrepare). */
static void visitLine(u32 state) {
	const HgtStore* t = (const HgtStore*)HGT_STORE;
	u32* p = (u32*)HGT_REPORT;
	if (t->map.magic != HGS_MAP_MAGIC || !t->next) return;
	const u32 slot = (t->next - 1) & 511;
	CARD_ReadSector(t->map.sectors[slot], p, 0, 0, false);
	if (hgtValid(p, slot)) {
		toncset(p, 0, 512);
		p[0] = HGT_MAGIC;
		p[1] = slot;
		p[2] = t->next;
		tonccpy(&p[3], ndsHeader->gameCode, 4);
		p[4] = 1;
		p[5] = state;
		p[127] = hgtCheck(p);
		CARD_WriteSector(t->map.sectors[slot], p, false);
	}
	toncset(p, 0, 512);
}

/* The guest in memory can get ready under a picture. */
bool homeGuestStands(void) {
	return arm9_scene && homeGuestInstalled() && (((const volatile HomeGuestHeader*)HGA_GUEST_BASE)->flags & HGA_GUEST_F_STANDS);
}

/* leap: how long the picture's leap may take, in frames. Returns whether it stood. */
bool homeGuestEarly(int leap) {
	volatile cardengineArm7Patches* ce7 = ((cardengineArm7*)ce7Location)->patches;
	cardengineArm9* ce9 = (cardengineArm9*)ce9Location;
	volatile HsvLink* L = (volatile HsvLink*)HSV_LINK_BASE;
	volatile HsvCe9Link* c = (volatile HsvCe9Link*)(HSV_LINK_BASE + HSV_CE9_LINK_OFFSET);

	/* what ce9 says at a request in the game (ce9 homeGuestHook.c; its tables: misc.c, initialize) */
	const bool sdk5 = ce9->valueBits & BIT(5);
	const bool tables2 = !sdk5 && (ce9->valueBits & BIT(2));
	c->version = HSV_CE9_LINK_VERSION;
	c->cardReadBusy = (volatile int32_t*)&L->a9x.pad[5];	/* no card is read: words that are 0 */
	c->isDma = (volatile uint8_t*)&L->a9x.pad[5];
	c->cacheAddressTable = (u32*)(tables2 ? CACHE_ADDRESS_TABLE_LOCATION2 : CACHE_ADDRESS_TABLE_LOCATION);
	c->cacheDescriptor = (u32*)(tables2 ? CACHE_DESCRIPTOR_TABLE_LOCATION2 : CACHE_DESCRIPTOR_TABLE_LOCATION);
	c->cacheCounter = (int32_t*)(tables2 ? CACHE_COUNTER_TABLE_LOCATION2 : CACHE_COUNTER_TABLE_LOCATION);
	c->cacheSlots = ce9->cacheSlots;
	c->cacheSlotsLive = &ce9->cacheSlots;
	c->cacheBlockSize = ce9->cacheBlockSize;
	c->sharedAddr = (vu32*)(sdk5 ? CARDENGINE_SHARED_ADDRESS_SDK5 : CARDENGINE_SHARED_ADDRESS_SDK1);
	c->ndsHeader = (const volatile uint8_t*)(sdk5 ? NDS_HEADER_SDK5 : NDS_HEADER);

	const u32 next = ((const HgtStore*)HGT_STORE)->next;
	visitLine(HGT_EARLY);

	/* ce7's card driver, with this program's card: its own start would give the card another address */
	tonccpy(ce7->sdDevice, getMMCDevice(1), sizeof(struct mmcdevice));
	sdmmc_write16(REG_SDSTATUS0, 0);
	((void (*)(void))ce7->driveInitialize)();

#ifdef HOME_HOP
	/* The house stands beside the picture (waitscene/sign.h): nothing of this program is there when the game has come, so the visit takes the wish along. */
	if (homeGoesOn && arm9_wanted) ((volatile HopFiles*)(HSV_LINK_BASE + HOP_FILES_AT))->go |= 2;
	/* The game goes on out of its place in this visit (home_hop.h): the code for it comes to where the player lies, so the sound ends first, softly. */
	if (homeGoesOn && homeVoice) {
		((HomeGuestSd*)HSV_RES_SD)->req.reserved[0] = VOICE_HUSH;
		((Voice*)homeVoice)->home = (vu32*)&((HomeGuestSd*)HSV_RES_SD)->req.reserved[0];
		frames(5);	/* an eighth of it at each (bsHush): three to nothing */
		extern void voiceNoHome(void);
		voiceNoHome();
	}
#endif
	/* The beads go on under this visit, and their sound: ce7 calls its player once a pass (homeGuestService.c), the supervisor leaves that word
	 * alone before a game. So it is written here in any case: nothing, or the player. ce7 leaves the sound's power alone when it
	 * is said to be held already, and its way back writes this word. */
	if (homeVoice) {
		L->a7p.soundcnt = REG_POWERCNT;
		L->a7p.soundFrozen = 1;
		((HomeGuestSd*)HSV_RES_SD)->req.reserved[0] = 0;
		((Voice*)homeVoice)->home = (vu32*)&((HomeGuestSd*)HSV_RES_SD)->req.reserved[0];
		L->romReq.pad[1] = homeVoice;
	}
	L->romReq.pad[0] = homeVoice ? homeVoice + ((Voice*)homeVoice)->step : 0;
	/* the request, as ce7 sends one (homeGuestService.c, homeGuestSend) */
	const u32 seq = L->a7.seq + 1;
	L->a7.sendLine = REG_VCOUNT;
	L->a7.seq = seq;
	L->a7.phase = HSV_A7_REQUEST;
	waitLeft(WAIT_NOW, leap);
	u16 line = REG_VCOUNT;
	for (u32 lines = 0; L->a9x.pauseSeq != seq && arm9_scene && c->stands != HSV_STANDS_NO && lines < 60*263;) {
		const u16 now = REG_VCOUNT;
		lines += now != line;
		line = now;
	}
	const bool stood = L->a9x.pauseSeq == seq;
	if (stood) {
		ce7Service((u32)ce7->fifoHandler);	/* the whole visit */
	} else {
		L->a7.phase = HSV_A7_IDLE;	/* as if never asked */
		L->a7.seq = seq - 1;
	}
	if (homeVoice) {
		L->a7p.soundFrozen = 0;
		((Voice*)homeVoice)->home = 0;
	}
	L->romReq.pad[0] = 0;	/* only this processor calls the player, and it is not in it now */
	ce7->driveInited = false;	/* the game's start sets it up as ever */
	if (((const HgtStore*)HGT_STORE)->next == next) visitLine(0);	/* it left no record, but nothing stopped */
	return stood;
}

/* The ARM9 does not answer any more: the next starts leave this out (arm9, tracePrepare). */
void homeGuestLost(void) { visitLine(HGT_LOST); }

/* The leap to its end: the game would cut it off. */
void homeGuestLeapt(void) {
	for (int n = 0; arm9_scene && n < 40; n++) frames(1);
}
#endif
