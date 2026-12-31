#include <stddef.h>
#include <nds.h>
#include <malloc.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "tonccpy.h"
#include "myDSiMode.h"
#include "waitScene.h"
#include "../../waitscene/waitscene.h"
#include "../../waitscene/paper.h"
#include "../../waitscene/sign.h"
#ifdef HOME_GUEST
#define HOME_NEXT_TAKES
#include "home_next.h"
_Static_assert(sizeof(WaitBlock) == HOME_NEXT_SCENE, "home_next.h");
#endif

static bool on = false, busy = false, stopped = false;
static int second = 0, after = 0; // the second program's part, and what comes there after its search
static int asks = 0; // the same as second where Home comes: up to the moment it asks for a picture that stands

// Once a picture, behind the scene's own; the second program has it as well (waitscene/sign.h), so it calls nothing.
#define SIGN_PART __attribute__((section("sign_code"), used))
SIGN_PART __attribute__((noinline)) static void signStep(u32 wanted) {
	vu16* const s = SIGN_STATE;
	int step = s[SIGN_STEP];
	if (s[SIGN_ON] != SIGN_MARK || (!step && !wanted)) return;
	if (!wanted) step--;
	else if (step < SIGN_WHOLE) step++;
	s[SIGN_STEP] = step;
	const int time = step == SIGN_WHOLE ? s[SIGN_TIME] + 1 : 0;
	s[SIGN_TIME] = time;
	const int breath = time >> 3 & (2*SIGN_GLOW-1);
	const vu16* const row = &s[SIGN_ROWS + (step + (breath < SIGN_GLOW ? breath : 2*SIGN_GLOW-1 - breath))*SIGN_COLOURS];
	for (int i = 0; i < SIGN_COLOURS; i++) *(vu16*)(0x05000000 + (16-SIGN_COLOURS+i)*2) = row[i];
	*(vu16*)0x04000016 = -((SIGN_WHOLE-step)*(SIGN_WHOLE-step) >> 5); // it rises
	*(vu16*)0x04000050 |= 0x0200; // a bead's shadow falls on it too
	if (step) *(vu16*)0x04000000 |= 0x0200;
	else *(vu16*)0x04000000 &= ~0x0200;
}

// The second program's interrupt: as the player's own (waitscene/source/head.h, irq), without the BIOS.
SIGN_PART __attribute__((target("arm"), naked)) static void signIrq(void) {
	__asm__("sub lr, lr, #4\n stmfd sp!, {r0-r3, r12, lr}\n mov r0, #0x04000000\n mov r1, #1\n str r1, [r0, #0x214]\n"
	        "mov r2, #0x01000000\n orr r2, r2, #0x2000\n ldr r2, [r2, #12]\n blx r2\n" // waitPlayer->frame
	        "ldr r0, signWanted\n ldrb r0, [r0]\n bl signStep\n ldmfd sp!, {r0-r3, r12, pc}^\n signWanted: .word 0");
}
extern const u32 __start_sign_code[], __stop_sign_code[], signWanted[];

static bool wanted = false, held = false; // Home, by a press of POWER; or it was held to turn the console off

static volatile bool chipKeeps = false; // the ARM7 reads the power chip no more

static void hearPower(void) {
	while (fifoCheckValue32(FIFO_USER_04)) { // what the power chip says (arm7/source/main.c)
		const u32 cause = fifoGetValue32(FIFO_USER_04);
		if (cause & 4) chipKeeps = true;
		else if (cause & 2) held = true;
		else if (cause & 1) wanted = !on || !wanted; // taken back only where one sees it
	}
}

// For the second program. What is pressed from here on the chip keeps, and that one reads it: read here it would be lost, for this
// program is still busy for about a picture.
u32 waitSceneWanted(void) {
	fifoSendValue32(FIFO_USER_04, 0);
	for (int i = 0; !chipKeeps && i < 100000; i++) {
		const int ime = enterCriticalSection(); // the scene's interrupt listens as well
		hearPower();
		leaveCriticalSection(ime);
	}
	return (wanted ? BIT(4) : 0) | (held ? BIT(5) : 0);
}

static void onVBlank(void) {
	if (busy) return; // it goes by the clock: what it misses it makes up for
	busy = true;
	REG_IME = 1; // the card's messages must not wait for a picture
	waitPlayer->frame();
	hearPower();
	signStep(wanted);
	REG_IME = 0;
	busy = false;
}

#if WAIT_VOICE && WAIT_SCENE != 1
/* The scene's sound (beadsound/voice.h) came with it from the menu and is on; its place is VOICE_AT all the time. Here it is only kept
 * from harm, and taken away where Home does not come. Only a scene that begins in this program needs it read. */
#include <reent.h>
#include "../../beadsound/voice.h"
extern void* __real__sbrk_r(struct _reent* r, ptrdiff_t more);
static bool voice = false;

// It falls silent softly; whoever draws says nothing to it any more.
static void voiceHush(void) {
	if (!voice) return;
	waitPlayer->say = NULL;
	((Voice*)VOICE_AT)->word = VOICE_HUSH;
	DC_FlushRange((void*)&((Voice*)VOICE_AT)->word, 4);
}

// At once, and its place is free: the ARM7 runs the player there, so it has to let go of it first (arm7/source/main.c).
static void voiceDrop(void) {
	Voice* const v = (Voice*)VOICE_AT;
	if (!voice) return;
	voice = false;
	waitPlayer->say = NULL;
	v->magic = v->gone = 0;
	DC_FlushRange(v, 32);
	for (int lines = 0, line = REG_VCOUNT; lines < 3*263 && !v->gone; DC_InvalidateRange(v, 32)) if (REG_VCOUNT != line) {
		line = REG_VCOUNT;
		lines++;
	}
}

// This program's own memory grows from below towards that place: before it gets there the sound goes.
void* __wrap__sbrk_r(struct _reent* r, ptrdiff_t more) {
	if (voice && more > 0 && (u32)__real__sbrk_r(r, 0) + more > VOICE_AT) voiceDrop();
	return __real__sbrk_r(r, more);
}

static u32 pillLook[3];
void waitSceneLook(const u32 look[3]) { for (int i = 0; i < 3; i++) pillLook[i] = look[i]; }

static void voiceRead(void) { // a file of the loader's own
	FILE* const f = fopen("nitro:/0voice.bin", "rb");
	if (!f) return;
	Voice* const v = memalign(32, VOICE_ROOM), * const there = (Voice*)VOICE_AT;
	const u32 bytes = v ? fread(v, 1, VOICE_ROOM, f) : 0;
	fclose(f);
	if (bytes > sizeof(Voice) && v->magic == VOICE_MAGIC && v->bytes == bytes && (u32)__real__sbrk_r(_REENT, 0) <= VOICE_AT) {
		v->sum = voiceSum(v);
		for (int i = 0; i < 3; i++) v->look[i] = pillLook[i];
		tonccpy(there, v, bytes);
		toncset((void*)PILL_PRESS, 0, 32);
		DC_FlushRange(there, VOICE_ROOM);
		there->live = VOICE_LIVE;
		DC_FlushRange(there, 32);
		voice = true;
		waitPlayer->say = there;
	}
	free(v);
}
#else
#define voice false
#define voiceHush()
#define voiceDrop()
#define voiceRead()
void waitSceneLook(const u32 look[3]) { (void)look; }
#endif

static WaitBlock block;

// The house (waitscene/sign.h), seven beads by six on the board's own pegs, in the icon's colour that stands off most from
// the paper. Everything a step needs is reckoned here.
static u16 between(u16 a, u16 b, int part, int whole) {
	u16 c = 0;
	for (int k = 0; k < 15; k += 5) {
		const int from = a >> k & 31, to = b >> k & 31;
		c |= (from + ((to-from)*part + (to > from ? whole/2 : -whole/2)) / whole) << k;
	}
	return c;
}

static void signReady(const u8* icon) {
	static const u8 rows[6] = {0x08, 0x1C, 0x3E, 0x7F, 0x36, 0x36};
	static const u8 bead[25] = {1,5,6,4,1, 5,7,6,4,3, 6,6,0,3,2, 4,4,3,3,2, 1,3,2,2,1}; // the board's: which of the shades
	static const u8 shades[SIGN_COLOURS-1] = {1, 2, 3, 4, 6, 8, 9, 15};
	enum { LEFT = 26, TOP = 18, WIDE = 6, HIGH = 5, FIRST = 160, X = 48+33*5, Y = 16+26*5 };
	vu16* const s = SIGN_STATE;
	vu16* const map = (vu16*)0x0600F800;
	vu16* const tiles = (vu16*)(0x0600C000 + FIRST*32);
	const u16 paper = BG_PALETTE[1];
	const u8 of[3] = {(paper & 31) * 255 / 31, (paper >> 5 & 31) * 255 / 31, (paper >> 10 & 31) * 255 / 31};
	int beads[16] = {0}, best = 0, colour = 1;

	for (int i = 0; i < 512; i++) { beads[icon[i] & 15]++; beads[icon[i] >> 4]++; }
	for (int c = 1; c < 16; c++) {
		const int off = apart(rgbOf(BG_PALETTE[c*16 + 6]), of) * least(beads[c], 48);
		if (off > best) { best = off; colour = c; }
	}
	for (int i = 0; i < WIDE*HIGH*16; i++) tiles[i] = 0;
	for (int i = 0; i < 16; i++) tiles[i - 16] = 0; // the empty one
	for (int i = 0; i < 32*32; i++) {
		const int x = i % 32 - LEFT, y = i / 32 - TOP;
		map[i] = x >= 0 && y >= 0 && y < HIGH ? FIRST + y*WIDE + x : FIRST - 1;
	}
	for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 7*6; i++) { // first all their shadows, one dot right and down
		if (!(rows[i / 7] >> (i % 7) & 1)) continue;
		for (int k = 0; k < 25; k++) {
			const int x = X + i % 7 * 5 + k % 5 + !pass - LEFT*8, y = Y + i / 7 * 5 + k / 5 + !pass - TOP*8;
			vu16* const at = &tiles[(y / 8 * WIDE + x / 8)*16 + y % 8 * 2 + x % 8 / 4];
			const int bit = x % 4 * 4;
			*at = (*at & ~(15 << bit)) | (pass ? 16-SIGN_COLOURS + bead[k] : 15) << bit;
		}
	}
	for (int row = 0; row <= SIGN_WHOLE+SIGN_GLOW; row++) for (int i = 0; i < SIGN_COLOURS; i++) {
		const u16 whole = i < SIGN_COLOURS-1 ? BG_PALETTE[colour*16 + shades[i]] : between(paper, 0, 1, 6);
		s[SIGN_ROWS + row*SIGN_COLOURS + i] = row <= SIGN_WHOLE ? between(whole, paper, (SIGN_WHOLE-row)*(SIGN_WHOLE-row), SIGN_WHOLE*SIGN_WHOLE)
			: i < SIGN_COLOURS-1 ? between(whole, 0x7FFF, row-SIGN_WHOLE, 48) : whole;
	}
	SIGN_CARRY->bytes = ((u32)__stop_sign_code - (u32)__start_sign_code + 3) & ~3;
	SIGN_CARRY->irq = SIGN_CODE + (u32)signIrq - (u32)__start_sign_code;
	SIGN_CARRY->wanted = SIGN_CODE + (u32)signWanted - (u32)__start_sign_code;
	for (u32 i = 0; i < SIGN_CARRY->bytes/4; i++) SIGN_CARRY->code[i] = __start_sign_code[i];
	*(vu16*)0x0400000A = 31 << 8 | 3 << 2 | 2; // on the paper, behind the picture when it leaps
	*(vu16*)0x04000014 = *(vu16*)0x04000016 = 0;
	s[SIGN_STEP] = s[SIGN_TIME] = 0;
	s[SIGN_ON] = SIGN_MARK;
}

static void goOn(const u8* icon) {
	on = true;
	signReady(icon);
	waitPlayer->part = WAIT_IN_FIRST;
	waitPlayer->expect(WAIT_FIRST_PROGRAM + 100, 60); // as far as one knows yet
	irqSet(IRQ_VBLANK, onVBlank);
	irqEnable(IRQ_VBLANK);
}

static void begin(void) {
	static u32 scratch[WAIT_WORK/4];

	FILE* const f = fopen("nitro:/0scene.bin", "rb"); // the menu has brought it along, but for a scene that begins only here
	if (!f) return;
	void* const code = memalign(32, WAIT_ROOM);
	const size_t bytes = code ? fread(code, 1, WAIT_ROOM, f) : 0;
	fclose(f);
	if (bytes > sizeof(WaitPlayer)) {
		tonccpy(waitPlayer, code, bytes);
		if (waitPlayer->start(&block, scratch)) goOn(block.tiles);
	}
	free(code);
}

// The menu has started the scene already and it is on (waitscene.h, host).
static inline bool sceneGoesOn(void) {
	return *(vu32*)WAIT_BLOCK == WAIT_GOES_ON && waitAliveAt(WAIT_CODE);
}

// libnds's initSystem() clears the video memory, the display registers and the timers, a running scene's too: then only
// what is not the scene's. C and D were the ARM7's and nobody's; C is seen beside H and I once it is mapped again.
extern void __real_initSystem(void);
extern void systemValueHandler(u32 value, void* data);
extern void systemMsgHandler(int bytes, void* user_data);
extern char* fake_heap_end;

static void clearVram(vu32* start, u32 bytes) {
	DMA_FILL(3) = 0;
	DMA_SRC(3) = (u32)&DMA_FILL(3);
	DMA_DEST(3) = (u32)start;
	DMA_CR(3) = DMA_SRC_FIX | DMA_COPY_WORDS | (bytes >> 2);
	while (DMA_CR(3) & DMA_BUSY);
}

#ifdef HOME_GUEST
// The console's restart has opened this program itself (home_next.h), and both screens have the two plain colours of the scene that comes: they stay on,
// without a layer, while all the rest is cleared as the real one does.
_Static_assert(offsetof(HomeSwitchRequest, pathBytes) == 36 && HOME_NEXT_AT - 2 == 200 && offsetof(HomeSwitchRequest, path) + HOME_NEXT_AT == 0xF2
 && offsetof(HomeSwitchRequest, path) + HOME_SWITCH_PAPER_AT == 0xF8, "homeEntry.s reads them there");
static bool paperStands(void) {
	const HomeSwitchRequest* const r = homeNextAsked();
	u16 two[2];
	if (!r || !homeSwitchPaper(r, two)) return false;
	BG_PALETTE[0] = two[0];
	BG_PALETTE_SUB[0] = two[1];
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	for (vu16* p = &REG_BG0CNT; p < &REG_BG0CNT + 28; p++) p[0] = p[0x1000/2] = 0;
	for (int i = 0; i < 4; i++) {
		DMA_CR(i) = DMA_SRC(i) = DMA_DEST(i) = 0;
		TIMER_CR(i) = TIMER_DATA(i) = 0;
	}
	for (int i = 1; i < 0x400; i++) if (i != 0x200) BG_PALETTE[i] = 0;	// both screens'
	for (int i = 0; i < 0x200; i++) ((vu32*)OAM)[i] = 0;
	VRAM_A_CR = VRAM_B_CR = VRAM_C_CR = VRAM_D_CR = VRAM_E_CR = VRAM_F_CR = VRAM_G_CR = VRAM_H_CR = VRAM_I_CR = VRAM_ENABLE;
	clearVram((vu32*)0x06800000, 0xA4000);
	VRAM_A_CR = VRAM_ENABLE | 1;
	VRAM_B_CR = VRAM_ENABLE | 2;
	VRAM_C_CR = VRAM_D_CR = VRAM_ENABLE | 4;
	VRAM_E_CR = VRAM_F_CR = VRAM_G_CR = VRAM_H_CR = VRAM_I_CR = 0;
	return true;
}
#else
#define paperStands() false
#endif
static void systemGoesOn(void);

void __wrap_initSystem(void) {
	if (!sceneGoesOn()) {
		if (paperStands()) systemGoesOn();
		else __real_initSystem();
		return;
	}
	for (int i = 0; i < 4; i++) {
		DMA_CR(i) = 0;
		DMA_SRC(i) = 0;
		DMA_DEST(i) = 0;
		if (i == 3) break; // the scene's clock
		TIMER_CR(i) = 0;
		TIMER_DATA(i) = 0;
	}
	VRAM_C_CR = VRAM_D_CR = VRAM_E_CR = VRAM_G_CR = VRAM_ENABLE;
	clearVram((vu32*)0x06840000, 0x50000); // C, D, E
	clearVram((vu32*)0x06894000, 0x4000); // G
	VRAM_C_CR = VRAM_D_CR = VRAM_ENABLE | 4;
	VRAM_E_CR = VRAM_G_CR = 0;
	systemGoesOn();
}

// The rest of it, which touches no picture.
static void systemGoesOn(void) {
	if (isDSiMode()) setCpuClock(true);
	irqInit();
	fifoInit();
	fifoSetValue32Handler(FIFO_SYSTEM, systemValueHandler, 0);
	fifoSetDatamsgHandler(FIFO_SYSTEM, systemMsgHandler, 0);
	// what libnds keeps for both processors: the buttons, the time, the way back
	*(vu16*)0x02FFF00C = 0xFFFF;
	extern time_t* punixTime;
	punixTime = (time_t*)memUncached((void*)0x02FFF010);
	*(char* volatile*)0x02FFF018 = fake_heap_end;
	irqEnable(IRQ_VBLANK);
}

// The very first thing libnds does is to switch the screens on, with the first engine above, whatever stood. Two finished pictures
// (waitscene.h WAIT_STILL) stand as the game that comes has them, and that may be the first engine below: then in a blank, and put
// right before it ends. In registers the real one leaves alone; its own (r8, r9) go on to its caller.
__attribute__((target("arm"), naked)) void __wrap___libnds_mpu_setup(void) {
	__asm__("mov r6, lr\n"
		"ldr r4, =0x04000300\n"
		"ldrh r5, [r4, #4]\n"
		"ldr r0, =%c0\n"
		"ldr r0, [r0]\n"
		"ldr r1, =%c1\n"
		"cmp r0, r1\n"
		"orrne r5, r5, #0x8000\n"
		"tst r5, #0x8000\n"
		"bne 2f\n"
		"mov r1, #0x04000000\n"
		"1: ldrh r0, [r1, #6]\n"
		"cmp r0, #192\n"
		"bne 1b\n"
		"2: bl __real___libnds_mpu_setup\n"
		"tst r5, #0x8000\n"
		"bne 3f\n"
		"ldrh r0, [r4, #4]\n"
		"bic r0, r0, #0x8000\n"
		"strh r0, [r4, #4]\n"
		"3: bx r6\n"
		".pool" : : "i"(WAIT_BLOCK), "i"(WAIT_GOES_ON));
}

static bool asked = false;
static bool blockGood(void) {
	return dsiFeatures() && block.magic == WAIT_MAGIC && ((block.version & ~WAIT_ADDED) == WAIT_VERSION || (block.version & ~WAIT_ADDED) == WAIT_PAPER)
	 && block.sum == waitSum(&block, sizeof(block)-4);
}

void waitSceneStart(void) {
	if (sceneGoesOn()) {
		*(vu32*)WAIT_BLOCK = 0;
		DC_FlushRange((void*)WAIT_BLOCK, 4);
#if WAIT_VOICE && WAIT_SCENE != 1
		voice = waitPlayer->say != NULL;
#endif
		goOn(((const WaitBlock*)WAIT_BLOCK)->tiles);
		return;
	}
	waitPlayer->alive = waitPlayer->dead = 0; // the second program looks here
	tonccpy(&block, (void*)WAIT_BLOCK, sizeof(block));
	*(vu32*)WAIT_BLOCK = 0; // for this start only
	DC_FlushRange((void*)WAIT_BLOCK, 4);
	asked = blockGood();
}

// The same block out of the file that Home wrote for a start through the console's restart (home_next.h).
static bool next = false;
void waitSceneNext(const void* its) {
	if (on || asked || stopped) return;
	tonccpy(&block, its, sizeof(block));
	asked = next = blockGood();
}

void waitSceneFiles(void) {
	if (asked && !on && !stopped) begin();
}

// The block's game, its header's sum and its icon are in: the rest. False: there is no scene for it.
static bool blockWhole(WaitBlock* block, u16 crc) {
	if (!dsiFeatures()) return false;
	if (access("sd:/_nds/nds-bootstrap/esrb.bin", F_OK) == 0) return false; // the rating is shown instead
	int first = 0;
	bool colours = false; // an icon of one colour only is none
	for (u32 i = 0; i < sizeof(block->tiles)*2; i++) {
		const int c = (block->tiles[i >> 1] >> ((i & 1)*4)) & 15;
		if (!c) continue;
		if (!first) first = c;
		else if (block->palette[c] != block->palette[first]) colours = true;
	}
	block->magic = WAIT_MAGIC;
	block->version = WAIT_VERSION;
	block->seed = crc;
	block->sum = waitSum(block, sizeof(*block)-4);
	return colours;
}

// The menu left nothing: the game restarted itself. Then its icon comes from its own banner.
static bool blockFromGame(FILE* ndsFile, WaitBlock* block) {
	u32 banner = 0;
	u16 crc = 0;
	toncset(block, 0, sizeof(*block));
	fseek(ndsFile, 0x0C, SEEK_SET);
	fread(block->code, 1, sizeof(block->code), ndsFile);
	fseek(ndsFile, 0x15E, SEEK_SET);
	fread(&crc, sizeof(crc), 1, ndsFile);
	fseek(ndsFile, 0x68, SEEK_SET);
	fread(&banner, sizeof(banner), 1, ndsFile);
	if (!banner || fseek(ndsFile, banner+0x20, SEEK_SET) != 0) return false;
	if (fread(block->tiles, 1, sizeof(block->tiles), ndsFile) != sizeof(block->tiles)
	 || fread(block->palette, 1, sizeof(block->palette), ndsFile) != sizeof(block->palette)) return false;
	return blockWhole(block, crc);
}

void waitSceneIcon(const void* header, const void* banner) {
	if (on || stopped) return;
	toncset(&block, 0, sizeof(block));
	tonccpy(block.code, (const u8*)header+0x0C, sizeof(block.code));
	tonccpy(block.tiles, (const u8*)banner+0x20, sizeof(block.tiles));
	tonccpy(block.palette, (const u8*)banner+0x220, sizeof(block.palette));
	if (blockWhole(&block, ((const vu16*)header)[0x15E/2])) begin();
}

bool waitScenePaper(const char* game, u16 two[2]) {
	static WaitBlock its;
	FILE* file = fopen(game, "rb");
	if (!file) return false;
	const bool there = blockFromGame(file, &its);
	fclose(file);
	return there && waitPaper(&its, two);
}

// How big a main program gets that lies packed in the file: then it ends with its packed size, and with how much longer it gets.
static u32 unpackedSize(FILE* ndsFile, u32 offset, u32 size) {
	u32 end[2] = {0};
	fseek(ndsFile, offset+size-8, SEEK_SET);
	fread(end, sizeof(u32), 2, ndsFile);
	const bool packed = (end[0] >> 24) >= 8 && (end[0] >> 24) <= 11 && (end[0] & 0xFFFFFF) <= size && end[1]-1 < 0x400000;
	return size + (packed ? end[1] : 0);
}

void waitSceneGame(FILE* ndsFile, const char* patchOffsetCachePath, bool dsiMode, bool home) {
	home = home && WAIT_SCENE != 1;
	if (!on && !stopped && blockFromGame(ndsFile, &block)) {
		begin();
		if (on && home && isDSiMode()) voiceRead();   // (in DS mode loadFromSD clears the place it is kept in)
	}
	if (!on) return;
	if (next && home && isDSiMode()) voiceRead();
	if (!home) voiceHush();
	u32 arm9[4] = {0}, half[4] = {0}; // offset, entry, address, size; half: the DSi half's
	fseek(ndsFile, 0x20, SEEK_SET);
	fread(arm9, sizeof(u32), 4, ndsFile);
	const u32 size = arm9[3];
	const u32 unpacked = unpackedSize(ndsFile, arm9[0], size);

	u16 version = 0; // no list of places to patch yet: a first start looks for them
	FILE* file = fopen(patchOffsetCachePath, "rb");
	if (file) {
		fread(&version, sizeof(version), 1, file);
		fclose(file);
	}
	after = waitPage(unpacked);
	second = waitBinaries(size) + (unpacked > size ? waitUnpack(unpacked) : 0) + (version == 0 ? waitSearch(unpacked, 0) : 0);
	if (dsiMode) {
		fseek(ndsFile, 0x1C0, SEEK_SET);
		fread(half, sizeof(u32), 4, ndsFile);
		const u32 unpackedHalf = half[3] >= 8 ? unpackedSize(ndsFile, half[0], half[3]) : 0;
		if (unpackedHalf > half[3]) second += waitUnpackHalf(unpackedHalf);
		after = waitPageHalf(unpacked+unpackedHalf);
	}
	asks = second + waitPage(0) + WAIT_ASK;
	second += after;
	// The scene keeps its last beads for Home: it has to know from the start that Home comes, or it is done long before
	waitPlayer->expect(home ? (WAIT_FIRST_PROGRAM + asks) | WAIT_STANDS : WAIT_FIRST_PROGRAM + second, home ? asks : second);
}

// A homebrew program; bytes: of its programs.
void waitSceneHomebrew(u32 bytes) {
	if (!on) return;
	after = waitBrew(bytes);
	second = WAIT_BREW_HOME + after;
	waitPlayer->expect(WAIT_BREW_FIRST + second, second);
}

// The player is asked something, and may take his time: the beads all go up now, and what is still to come is always too much for the
// leap. Then the rest is as long as it was; the picture that stands is ironed until it leaps.
void waitSceneAsks(bool now) {
	if (!on) return;
	if (now) waitPlayer->expect(60, 60);
	else waitPlayer->expect(second + 8, second);
}

// Where the file for this start's numbers lies, if there is one.
u32 waitSceneFile(void) {
	struct stat info;
	return dsiFeatures() && stat(WAIT_FILE, &info) >= 0 && info.st_size == WAIT_LINES*sizeof(WaitTold) ? info.st_ino : 0;
}

void waitSceneHandOver(bool home) {
	if (on && home && WAIT_SCENE != 1) waitPlayer->expect(asks | WAIT_STANDS, waitPage(0) + WAIT_ASK);
	else if (on) waitPlayer->expect(second, after);
	if (!home) voiceDrop();
}

// The scene keeps in these two bits whether it fades to white or to black, and asks them at each step.
bool waitSceneBlack(void) {
	if (on) REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 2 << 14 | (REG_MASTER_BRIGHT & 0x1F);
	return on;
}
bool waitSceneOn(void) { return on; }

void waitSceneStop(void) {
	stopped = true;
	if (!on) return;
	on = false;
	irqClear(IRQ_VBLANK);
	irqEnable(IRQ_VBLANK); // for swiWaitForVBlank
	waitPlayer->alive = waitPlayer->dead = 0;
	voiceHush();

	const u32 black = REG_MASTER_BRIGHT >> 14 == 2;
	REG_DISPCNT = REG_DISPCNT_SUB = black << 16; // off is white; on without a layer is colour 0, black
	toncset(BG_PALETTE, 0, 0x800);
	TIMER_CR(3) = 0;
	VRAM_A_CR = VRAM_B_CR = VRAM_F_CR = VRAM_H_CR = VRAM_I_CR = VRAM_ENABLE;
	toncset(VRAM_A, 0, 0x40000); // A, B
	toncset(VRAM_F, 0, 0x4000);
	toncset(VRAM_H, 0, 0xC000); // H, I
	toncset(OAM, 0, 0x800);
	for (vu16* p = &REG_BG0CNT; p <= &REG_BLDY; p++) {
		p[0] = 0;
		p[0x1000/2] = 0;
	}
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}
