/*
 * Guest Home (supervisor v2, HOME_GUEST=1): the bootloader's part.
 *  - homeGuestCaptureLauncher(), first thing in arm7_main: keeps the values
 *    the menu normally reads from fixed addresses that the game will own
 *    (the DSi user settings at 0x02000400, the backlight word at 0x02003000,
 *    the MBK word at 0x02FFE1A0). The launcher's copies are still there now;
 *    resetMemory_ARM7 clears 0x02003000 and the game's binaries overwrite
 *    the rest. (ABI decision: the loader captures, on every launch path.)
 *  - homeGuestInstall(), after the game's binaries are placed and only when
 *    Home is reserved: copies the supervisor image to HSV_BASE, zeroes its
 *    BSS and the link page, installs the guest image at HGA_GUEST_BASE
 *    (sd:/_nds/nds-bootstrap/home/guest.hgi if the front end found a valid
 *    one, else the loader's built-in stand-in), checks its header and CRC-32,
 *    and publishes the install record and the link magic last.
 * Contract: retail/common/include/home_supervisor.h, homeGuestAbi.h.
 */
#if defined(HOME_GUEST) && defined(HOME_RESIDENT_PROOF)
#include <nds/ndstypes.h>
#include "value_bits.h"
#include "my_fat.h"
#include "common.h"
#include "home_next.h"
#include "home_supervisor.h"
#include "home_close.h"
#include "home_protection.h"
#include "home_protect_builder.h"
#include "home_trace.h"
#include "card.h"
#include "home_game_info.h"
#include "tonccpy.h"
#include "dmaTwl.h"
#ifdef HOME_HUD
#include <nds/arm7/i2c.h>
#include <nds/interrupts.h>
#include "home_hud.h"
#endif
#if defined(HOME_HUD) || defined(HOME_KEEPER)
#define SUPERVISOR_IN_FILE       /* out of the loader's own file, straight into its place: homehud.bin's in a DS-mode game, homekeeper.bin's in the hold */
#elif defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
#include "home_lz10_bounded.h"
#endif
#include "../../../waitscene/waitscene.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("Os")
#endif

#ifndef SUPERVISOR_IN_FILE
extern const u8 homeSupervisorImageStart[], homeSupervisorImageEnd[];
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
extern const u32 homeSupervisorRawBytes;
#endif
#endif
extern const u8 homeStandinGuestStart[], homeStandinGuestEnd[];
extern bool homeResidentReserved;
extern u32 homeGuestCluster, homeGuestBytes, homeWarmCluster, homeWarmBytes, homePiecesCluster, homePiecesBytes;
extern u8 bootstrapOnFlashcard;
extern u32 homeSettingsCluster, homeTraceCluster, homeTraceNext;
extern char homeNdsPath[256], homeSavPath[256];
extern u8 gameOnFlashcard, saveOnFlashcard, dsiSD;
extern u32 storedFileCluster, saveFileCluster, romSize, saveSize;
extern u32 apFixOverlaysCluster, pageFileCluster, patchOffsetCacheFileCluster;
extern u32 srParamsFileCluster, screenshotCluster, ramDumpCluster, manualCluster, apPatchFileCluster;
extern u32 ndsBootstrapCluster, donorFileCluster, quitFileCluster;
extern u32 apPatchPostCardReadFileCluster, dsi2dsSavePatchFileCluster;
extern u32 apPatchOffset, apPatchPostCardReadOffset, dsi2dsSavePatchOffset;
extern u32 musicCluster, sharedFontCluster;
extern int discData[2], discFAT[2], discSecPerFAT[2], discSecPerClus[2], discNumSec[2];

/* guestFileStatus: why the SD guest file was not used */
#define GUEST_FILE_NONE      0u
#define GUEST_FILE_USED      1u
#define GUEST_FILE_BAD_SIZE  2u
#define GUEST_FILE_BAD_READ  3u
#define GUEST_FILE_BAD_IMAGE 4u

#define GUEST_PIECE 0x10000u /* so much of it is read at a time */

static u32 capturedValid;
static u32 capturedBacklight, capturedMbk;
static u8 capturedSettings[0x100];

void homeGuestCaptureLauncher(void) {
	const vu8* twlCfg = (const vu8*)0x02000400;
	for (int i = 0; i < 0x100; i++) capturedSettings[i] = twlCfg[i];
	capturedBacklight = *(const vu32*)0x02003000;
	capturedMbk = *(const vu32*)0x02FFE1A0;
	capturedValid = 0;
	/* the same validity test the loader applies to TWLCFG (useTwlCfg) */
	if (capturedSettings[0] != 0 && capturedSettings[1] == 0 && capturedSettings[2] == 0 &&
	    capturedSettings[4] == 0 && capturedSettings[0x48] != 0) {
		capturedValid |= HGA_FIXED_DSI_SETTINGS;
	}
	if (capturedBacklight <= 5) capturedValid |= HGA_FIXED_BACKLIGHT;
	capturedValid |= HGA_FIXED_MBK;
}

/* The CRC-32 of the image at HGA_GUEST_BASE (its own word counts as 0), and in the same pass its guard (home_guard.h).
 * The guard stands whatever the CRC says; only a visit of a hardware guest looks at it, and there is none when the CRC
 * is wrong. The supervisor does it on the ARM9, which waits for the game's start here: this processor took 1.7 s. */
static void imageCrc32Begin(u32 bytes, u32 read) {
	arm9_homeBytes = bytes;
	arm9_homeRead = read;
	arm9_homeSeal = ((const volatile HsvImageHeader*)HSV_BASE)->seal;
	arm9_stateFlag = ARM9_HOMESEAL;
}
static u32 imageCrc32(void) {
	while (arm9_stateFlag != ARM9_READY);
	return arm9_homeSeal;
}

/* The card's big reads by DMA, as the game's binaries were read a moment ago: more than twice as fast as word by word.
 * loadBinary_ARM7 tried it on this card there and locked it off if the card cannot; with the game elsewhere nobody has. */
static void sdByDma(bool on) {
	extern void sdmmc_set_ndma_slot(int slot);
	sdmmc_set_ndma_slot(on && !gameOnFlashcard ? 0 : 4);
}

/* the warm set (ABI 2.3 section 2a): the guest file's own prepared data,
 * copied whole to the first 4 KiB boundary after the image when it fits
 * below HGA_WARM_LIMIT (fileRead fills whole sectors: the rounded length
 * must fit too). Only with the guest file: the stand-in has none. */
static u32 warmLoad(void) {
	const volatile HomeGuestHeader* g = (const volatile HomeGuestHeader*)HGA_GUEST_BASE;
	const u32 at = (HGA_GUEST_BASE + homeGuestBytes + HGA_WARM_ALIGN - 1) & ~(HGA_WARM_ALIGN - 1);
	const u32 rounded = (homeWarmBytes + 511) & ~511u;
	/* 2.5: the image's guard and what a hardware session puts aside begin lower than the bank saves */
	const bool hardware = g->flags & HGA_GUEST_F_HARDWARE;
	const u32 limit = hardware ? HSG_ADDRESS : HGA_WARM_LIMIT;
	if (at >= limit || rounded > limit - at) return 0;
	if (!hardware) imageCrc32(); /* the guard, which such a guest does not use, may lie where its warm set goes */
	aFile file;
	getFileFromCluster(&file, homeWarmCluster, bootstrapOnFlashcard);
	fileRead((char*)at, &file, 0, homeWarmBytes);
	return at;
}

/* Home's pieces (homeGuestAbi.h 2a2): their place is the card store's only without them (hook_arm9.c). */
bool homePiecesKept(void) { return homePiecesCluster >= 2 && homePiecesCluster < 0x0FFFFFF8 && homePiecesBytes && homePiecesBytes <= HGA_PIECES_BYTES; }

static void zero32(u32 start, u32 end) {
	if (end > start) dma_twlFill32(0, 0, (void*)start, end - start);
}

#ifdef HOME_HUD
/* The supervisor and in front of it the level pill (home_hud.h), out of the loader's own file in one go: they lie there as they
 * lie in the memory. The supervisor's bytes; 0: not all of it is there. */
extern u32 homeHudOffset, homeHudBytes, homeHudLook[3];
HGA_STATIC_ASSERT(HSV_HUD_BASE + HSV_HUD_BYTES == HSV_BASE, "the pill ends where the supervisor begins");
static u32 supervisorLoad(void) {
	const vu32* w = (const vu32*)HSV_HUD_BASE;
	const volatile HsvHudImage* h = (const volatile HsvHudImage*)HSV_HUD_BASE;
	if (!homeHudOffset || homeHudBytes < HSV_HUD_BYTES + sizeof(HsvImageHeader) || homeHudBytes > HSV_HUD_BYTES + HSV_IMAGE_MAX || (homeHudBytes & 3)) return 0;
	aFile file;
	getFileFromCluster(&file, ndsBootstrapCluster, bootstrapOnFlashcard);
	sdByDma(true);
	fileRead((char*)HSV_HUD_BASE, &file, homeHudOffset, homeHudBytes);
	sdByDma(false);
	u32 sum = 0;
	for (u32 i = 0; i < homeHudBytes / 4; i++) sum += w[i];
	if (sum || h->magic != HSV_HUD_MAGIC || h->version != HSV_HUD_VERSION || h->fileBytes != homeHudBytes ||
	    h->bssStart < HSV_HUD_BSS || h->bssEnd > HSV_HUD_BSS + HSV_HUD_BSS_BYTES) return 0;
	return homeHudBytes - HSV_HUD_BYTES;
}
/* the pill's entries, into the supervisor's header */
static void hudEntries(void) {
	const volatile HsvHudImage* h = (const volatile HsvHudImage*)HSV_HUD_BASE;
	zero32(h->bssStart, h->bssEnd);
	for (u32 i = 0; i < 3; i++) ((vu32*)HSV_HUD_LOOK)[i] = homeHudLook[i];
	((volatile HsvImageHeader*)HSV_BASE)->hud = h->hud;
	((volatile HsvImageHeader*)HSV_BASE)->hud7 = h->hud7;
	if (homeNoWatch) return;                                  /* HOME_TOP_PICTURE=0 */
	((volatile HsvImageHeader*)HSV_BASE)->watch = h->watch;
	((volatile HsvImageHeader*)HSV_BASE)->watchAbort = h->watchAbort;
	((volatile HsvImageHeader*)HSV_BASE)->top = h->top;
}
#endif

#ifdef HOME_KEEPER
extern bool homeKeeperReserved;
#define TABLE_AHEAD 32u                                      /* sectors */
#endif
static int readSdSector(void *ignored, uint32_t lba, uint8_t *sector) {
	(void)ignored;
#ifdef HOME_KEEPER
	/* The program that is to be held waits for this alone: where one sector of the file table follows the other, a large file,
	 * they are read many at a time, at the place of the guest's image, where nothing is yet. (In a DS-mode game the image's sum,
	 * which goes on meanwhile, takes longer.) */
	if (homeKeeperReserved) {
		static u32 first, have, last;
		if (lba - first >= have && lba == last + 1) {
			first = lba;
			have = CARD_ReadSectors(lba, TABLE_AHEAD, (void*)HGA_GUEST_BASE, false) ? TABLE_AHEAD : 0;
		}
		last = lba;
		if (lba - first < have) {
			tonccpy(sector, (const u8*)HGA_GUEST_BASE + (lba - first) * 512, 512);
			return 1;
		}
	}
#endif
	return CARD_ReadSector(lba, sector, 0, 0, false);
}

static u32 presentCluster(u32 cluster) {
	return cluster == 0xFFFFFFFFu || cluster == CLUSTER_EOF ? 0u : cluster;
}

/* Packed patches reference a byte range in the bootstrap itself. Its entire
 * chain is already protected below. Keep separate files (offset zero) in
 * the walk, even if damaged directory entries point at the same chain. */
static u32 patchCluster(u32 cluster, u32 offset) {
	return offset && cluster == ndsBootstrapCluster ? 0u : presentCluster(cluster);
}

static void installProtection(volatile HsvInstall *in, int pathsValid) {
    HgtStore *trace = (HgtStore *)HGT_STORE;
    trace->map.magic = 0;
    trace->next = 0;
    in->protectAddress = 0;
    ((volatile HsvSettingsMap *)HSV_SETTINGS_MAP_ADDR)->magic = 0;
    ((volatile HsvProtect *)HSV_PROTECT_ADDR)->magic = 0;
    if (!pathsValid || !dsiSD || bootstrapOnFlashcard || gameOnFlashcard || saveOnFlashcard) return;
	/* A program without a save file names itself as it (homebrew.cpp). One file twice in the list is no list at all, and then nothing
	 * can be kept on the card beside that program: no setting, no record of a visit. */
	const bool ownSave = saveFileCluster != storedFileCluster;
	/* Not the two cheat files: they are read before the game starts and never again, and the next game's start removes them. With their links in
	 * the list, every later write to the same part of the table would be refused while this game waits. */
	const HpbFile files[] = {
		{storedFileCluster, romSize}, {ownSave ? presentCluster(saveFileCluster) : 0u, ownSave ? saveSize : 0u},
		{presentCluster(apFixOverlaysCluster), 0}, {presentCluster(pageFileCluster), 0},
		{presentCluster(patchOffsetCacheFileCluster), 0}, {presentCluster(srParamsFileCluster), 0},
		{presentCluster(screenshotCluster), 0}, {presentCluster(ramDumpCluster), 0},
		{presentCluster(manualCluster), 0}, {patchCluster(apPatchFileCluster, apPatchOffset), 0},
		{presentCluster(homeGuestCluster), homeGuestBytes},
		{presentCluster(homeWarmCluster), homeWarmBytes},
		{presentCluster(homePiecesCluster), homePiecesBytes},
        {presentCluster(ndsBootstrapCluster), 0}, {presentCluster(donorFileCluster), 0},
        {presentCluster(quitFileCluster), 0},
        {patchCluster(apPatchPostCardReadFileCluster, apPatchPostCardReadOffset), 0},
        {patchCluster(dsi2dsSavePatchFileCluster, dsi2dsSavePatchOffset), 0},
        {presentCluster(musicCluster), 0},
        {presentCluster(sharedFontCluster), 0}
	};
	HsvProtect *protect = (HsvProtect *)HSV_PROTECT_ADDR;
	if (hpbBuild(protect, HSV_PROTECT_BYTES, readSdSector, 0, files,
	             sizeof(files) / sizeof(files[0]),
	             (HpbWorkspace *)HSV_BUILDER_WORK_ADDR) == HPB_OK &&
	    discData[0] == (int)protect->dataStart && discFAT[0] == (int)protect->fatStart &&
	    discSecPerFAT[0] == (int)protect->fatSectors &&
	    discSecPerClus[0] == (int)protect->secPerClus &&
	    discNumSec[0] == (int)protect->partSectors)
    {
        in->protectAddress = HSV_PROTECT_ADDR;
        if (homeSettingsCluster >= 2u)
            hpbMapSettings(protect, (HsvSettingsMap *)HSV_SETTINGS_MAP_ADDR,
                           homeSettingsCluster, readSdSector, 0,
                           (HpbWorkspace *)HSV_BUILDER_WORK_ADDR);
        const HsvSettingsMap *settings = (const HsvSettingsMap *)HSV_SETTINGS_MAP_ADDR;
        if (settings->magic == HGS_MAP_MAGIC && homeTraceCluster >= 2u && homeTraceNext &&
            hpbMapSettings(protect,&trace->map,homeTraceCluster,readSdSector,0,
                           (HpbWorkspace *)HSV_BUILDER_WORK_ADDR) == HPB_OK) {
            // Both walks start at cluster boundaries. Compare first sectors
            // of every cluster, including a partial final cluster.
            if (hgtSeparate(&trace->map,settings,protect->secPerClus))
                trace->next = homeTraceNext;
            else trace->map.magic=0;
        }
    }
	else
		protect->magic = 0;
}

#ifdef HOME_HOP
#include "home_hop.h"
#include "home_guard.h"
extern u32 FAT_NextCluster(u32 cluster, const bool boolCard2);
/* The first sector of a file that lies in one piece, else 0: ce7 and the second processor's own code read by sectors. */
static u32 inOnePiece(u32 first, u32 bytes) {
	if (first < 2 || first >= 0x0FFFFFF8) return 0;
	for (u32 c = first, done = discSecPerClus[0]; done < (bytes + 511) / 512; done += discSecPerClus[0], ++c)
		if (FAT_NextCluster(c, false) != c + 1) return 0;
	return FAT_ClustToSect(first, false);
}
/* Where each HOP_LATE_RUN of a file begins. false: one of them is itself in pieces (a card with small clusters). */
static bool runsOf(u32 cluster, u32 bytes, vu32* first) {
	const u32 per = discSecPerClus[0], run = HOP_LATE_RUN / 512, step = per < run ? per : run;
	for (u32 s = 0; s < (bytes + 511) / 512; s += step) {
		if (s && s % per == 0) cluster = FAT_NextCluster(cluster, false);
		if (cluster < 2 || cluster >= 0x0FFFFFF8) return false;
		const u32 here = FAT_ClustToSect(cluster, false) + s % per;
		if (s % run == 0) first[s / run] = here;
		else if (here != first[s / run] + s % run) return false;
	}
	return true;
}
/* HOME AFTER THE GAME (home_hop.h HopLate): of the image only what the supervisor goes by. false: Home is read whole, as ever. */
static bool lateInstall(void) {
	extern bool homeStraight(void);
	volatile HopLate* l = (volatile HopLate*)HOP_LATE_AT;
	const u32 bytes = homeGuestBytes;
	if (!homeStraight() || bytes < sizeof(((HsvGuard*)0)->parity) || bytes > HGA_GUEST_MAX_BYTES || (bytes & 15)) return false;
#ifdef HOME_KEEPER
	if (homeKeeperReserved) return false;
#endif
	if (!runsOf(homeGuestCluster, bytes, l->first)) return false;
	const volatile HomeGuestHeader* g = (const volatile HomeGuestHeader*)HGA_GUEST_BASE;
	aFile file;
	getFileFromCluster(&file, homeGuestCluster, bootstrapOnFlashcard);
	fileRead((char*)HGA_GUEST_BASE, &file, 0, 512);
	const u32 keep = g->keep, entry = g->entry & ~1;
	if (g->magic != HGA_GUEST_MAGIC || g->headerBytes != sizeof(HomeGuestHeader) || g->imageBytes != bytes || g->abiMajor != HGA_ABI_MAJOR
	 || !(g->flags & HGA_GUEST_F_HARDWARE) || !keep || (keep & 3) || keep > bytes - sizeof(HomeGuestKeep)
	 || entry < HGA_GUEST_BASE + sizeof(HomeGuestHeader) || entry > HGA_GUEST_BASE + bytes - 8) return false;
	fileRead((char*)HGA_GUEST_BASE + (keep & ~511), &file, keep & ~511, ((keep & 511) + sizeof(HomeGuestKeep) + 511) & ~511);
	if (((const volatile HomeGuestKeep*)(HGA_GUEST_BASE + keep))->magic != HGA_KEEP_MAGIC || entry - HGA_GUEST_BASE + 8 - keep < sizeof(HomeGuestKeep) + 8) return false;
	*(vu16*)entry = 0; ((vu16*)entry)[1] = 0xE3A0;	/* mov r0, #HGA_EXIT_RESUME; bx lr */
	((vu16*)entry)[2] = 0xFF1E; ((vu16*)entry)[3] = 0xE12F;
	if (g->entry & 1) { *(vu16*)entry = 0x2000; ((vu16*)entry)[1] = 0x4770; }
	HsvGuard* guard = (HsvGuard*)HSG_ADDRESS;
	zero32(HSG_ADDRESS, HSG_ADDRESS + sizeof(HsvGuard));
	for (u32 i = 0; i < 3; i++) {
		const u32 b = (i ? keep + (i - 1) * (sizeof(HomeGuestKeep) - 1) : 0) / (HSG_BLOCK_WORDS * 4);
		guard->sum[b] = hsgSum(hsgBefore(guard, b), (const u32*)HGA_GUEST_BASE + b * HSG_BLOCK_WORDS, hsgWordsOf(bytes, b));
	}
	l->sum = 0;
	l->end = bytes;
	return true;
}
#endif

/* ARM9 placed the paths in the loader's VRAM header before ARM7 start.
 * Install after game/decompression writes, before releasing the game.
 * Identity alone grants neither SD writes nor destructive Home exits. */
static void installGameInfo(volatile HsvInstall *in, bool ok) {
	volatile HomeGuestGameInfo *game = (volatile HomeGuestGameInfo *)HSV_GAME_INFO_ADDR;
	const int pathsValid = homeGameInfoCapture(game, homeNdsPath, homeSavPath);
	in->gameInfo = ok && pathsValid ? HSV_GAME_INFO_ADDR : 0u;
#ifdef HOME_KEEPER
	sdByDma(homeKeeperReserved);
#endif
	installProtection(in, in->gameInfo != 0);
#ifdef HOME_KEEPER
	sdByDma(false);
#endif
}

#ifdef HOME_KEEPER
static u32 supervisorRead(void);   /* below: in a program that owns all of main memory all this is made once and put on the card */
static void keeperNeeds(aFile* file, const volatile HomeGuestHeader* g);
static void guestInstall(void);
void homeGuestInstall(void) { if (homeResidentReserved) guestInstall(); }
static void guestInstall(void) {
#else
void homeGuestInstall(void) {
	if (!homeResidentReserved) return;
#endif

	volatile HsvLink* link = (volatile HsvLink*)HSV_LINK_BASE;
	volatile HsvInstall* in = (volatile HsvInstall*)(HSV_LINK_BASE + HSV_INSTALL_OFFSET);
	zero32(HSV_LINK_BASE, HSV_LINK_BASE + 0x1000); /* link page: magic stays 0 until the end */
#ifdef HOME_HOP
#ifdef HOME_KEEPER
	if (!homeKeeperReserved)
#endif
	zero32(HOP_LATE_AT, HOP_LATE_AT + sizeof(HopLate));	/* nothing is missing (home_hop.h) */
#endif

	/* the supervisor image */
#if defined(HOME_HUD) && defined(HOME_KEEPER)
	const u32 svBytes = homeKeeperReserved ? supervisorRead() : supervisorLoad();
#elif defined(HOME_HUD)
	const u32 svBytes = supervisorLoad();
#elif defined(HOME_KEEPER)
	const u32 svBytes = supervisorRead();
#elif defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
	const u32 packedBytes = homeSupervisorImageEnd - homeSupervisorImageStart;
	const u32 svBytes = homeSupervisorRawBytes;
#else
	const u32 svBytes = homeSupervisorImageEnd - homeSupervisorImageStart;
#endif
	u32 status = HSV_INST_OK;
	if (svBytes < sizeof(HsvImageHeader) || svBytes > HSV_IMAGE_MAX || (svBytes & 3)) {
		status = HSV_INST_BAD_SUPERVISOR;
	} else {
#ifdef SUPERVISOR_IN_FILE
		/* it lies in its place already */
#elif defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
		if (packedBytes < 4u || packedBytes > HSV_IMAGE_MAX ||
		    !homeLz10Bounded(homeSupervisorImageStart, packedBytes,
		                     (volatile uint8_t *)HSV_BASE, svBytes, HSV_IMAGE_MAX)) {
			status = HSV_INST_BAD_SUPERVISOR;
		} else {
#else
		const u32* src = (const u32*)homeSupervisorImageStart;
		vu32* dst = (vu32*)HSV_BASE;
		for (u32 i = 0; i < svBytes / 4; i++) dst[i] = src[i];
#endif
		const volatile HsvImageHeader* h = (const volatile HsvImageHeader*)HSV_BASE;
		if (h->magic != HSV_IMAGE_MAGIC || h->version != HSV_IMAGE_VERSION ||
		    h->bssStart < HSV_BSS_BASE || h->bssEnd > HSV_BSS_END || h->bssStart > h->bssEnd
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
		    || h->imageBytes != svBytes || h->bssStart != HSV_BSS_BASE ||
		    ((h->bssStart | h->bssEnd | h->enter | h->oracleEntry | h->oracleExit) & 3u) ||
		    h->enter < HSV_BASE + sizeof(HsvImageHeader) || h->enter >= HSV_BASE + svBytes ||
		    h->oracleEntry < HSV_BASE + sizeof(HsvImageHeader) || h->oracleEntry >= HSV_BASE + svBytes ||
		    h->oracleExit < HSV_BASE + sizeof(HsvImageHeader) || h->oracleExit >= HSV_BASE + svBytes
#endif
		    ) {
			status = HSV_INST_BAD_SUPERVISOR;
		} else {
#ifdef HOME_KEEPER
			if (!homeKeeperReserved)          /* (there each visit does it) */
#endif
			zero32(h->bssStart, h->bssEnd);
		}
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE && !defined(SUPERVISOR_IN_FILE)
		}
#endif
	}

#ifdef HOME_HUD
#ifdef HOME_KEEPER
	if (!homeKeeperReserved)
#endif
	if (status == HSV_INST_OK) hudEntries();
#endif

	/* the guest image: sd:/_nds/nds-bootstrap/home/guest.hgi when the front end
	 * found one, else the loader's built-in stand-in */
	u32 guestBytes = 0, guestCrc = 0, guestSource = HSV_GUEST_NONE, fileStatus = GUEST_FILE_NONE;
	bool infoInstalled = false;
	const bool warmFile = status == HSV_INST_OK && homeWarmCluster != 0 && homeWarmCluster != 0xFFFFFFFF && homeWarmBytes
#ifdef HOME_KEEPER
		&& !homeKeeperReserved
#endif
		;
	u32 warmAddress = 0;
#ifdef HOME_HOP
	if (status == HSV_INST_OK && lateInstall()) {
		if (warmFile) warmAddress = warmLoad();
		fileStatus = GUEST_FILE_USED;
		guestSource = HSV_GUEST_SD_FILE;
		guestBytes = homeGuestBytes;
		guestCrc = ((const volatile HomeGuestHeader*)HGA_GUEST_BASE)->imageCrc32;
	} else
#endif
	if (status == HSV_INST_OK && homeGuestCluster != 0 && homeGuestCluster != 0xFFFFFFFF) {
		if (homeGuestBytes < sizeof(HomeGuestHeader) || homeGuestBytes > HGA_GUEST_MAX_BYTES || (homeGuestBytes & 3)) {
			fileStatus = GUEST_FILE_BAD_SIZE;
		} else {
			aFile file;
			getFileFromCluster(&file, homeGuestCluster, bootstrapOnFlashcard);
#ifdef HOME_KEEPER
			if (homeKeeperReserved) {
				/* Only what it says of itself: the resident part reads all of it, and sums it, when Home opens (k9_main.c). */
				const volatile HomeGuestHeader* g = (const volatile HomeGuestHeader*)HGA_GUEST_BASE;
				fileRead((char*)HGA_GUEST_BASE, &file, 0, 512);
				if (g->magic != HGA_GUEST_MAGIC || g->headerBytes != sizeof(HomeGuestHeader) || g->imageBytes != homeGuestBytes || g->abiMajor != HGA_ABI_MAJOR) {
					fileStatus = GUEST_FILE_BAD_IMAGE;
				} else {
					fileStatus = GUEST_FILE_USED;
					guestSource = HSV_GUEST_SD_FILE;
					guestBytes = homeGuestBytes;
					guestCrc = g->imageCrc32;
					keeperNeeds(&file, g);
				}
				zero32(HGA_GUEST_BASE, HGA_GUEST_BASE + 512);
			} else {
#endif
			sdByDma(true);
			/* fileRead's count is not exact for a partial last sector: the CRC decides. It follows the reading. */
			const volatile HomeGuestHeader* g = (const volatile HomeGuestHeader*)HGA_GUEST_BASE;
			imageCrc32Begin(homeGuestBytes, 0);
			for (u32 at = 0; at < homeGuestBytes; at += GUEST_PIECE) {
				const u32 piece = homeGuestBytes - at < GUEST_PIECE ? homeGuestBytes - at : GUEST_PIECE;
				fileRead((char*)HGA_GUEST_BASE + at, &file, at, piece);
				if (at == 0 && (g->magic != HGA_GUEST_MAGIC || g->headerBytes != sizeof(HomeGuestHeader) || g->imageBytes != homeGuestBytes)) {
					fileStatus = GUEST_FILE_BAD_READ;
					break;
				}
				arm9_homeRead = at + piece;
			}
			if (fileStatus == GUEST_FILE_BAD_READ) {
				arm9_homeRead = WAIT_NO_IMAGE;
				imageCrc32();
			} else {
				if (warmFile) warmAddress = warmLoad(); /* meanwhile */
				sdByDma(false);
				installGameInfo(in, true); /* and this: it reads the card for half as long as the sum takes */
				infoInstalled = true;
				guestCrc = imageCrc32();
				if (g->abiMajor != HGA_ABI_MAJOR || g->imageCrc32 != guestCrc) {
					fileStatus = GUEST_FILE_BAD_IMAGE;
					warmAddress = 0;
				} else {
					fileStatus = GUEST_FILE_USED;
					guestSource = HSV_GUEST_SD_FILE;
					guestBytes = homeGuestBytes;
				}
			}
			sdByDma(false);
#ifdef HOME_KEEPER
			}
#endif
		}
	}
#ifdef HOME_KEEPER
	if (homeKeeperReserved && guestSource == HSV_GUEST_NONE) status = HSV_INST_NO_GUEST;
#endif
	if (status == HSV_INST_OK && guestSource == HSV_GUEST_NONE) {
		guestBytes = homeStandinGuestEnd - homeStandinGuestStart;
		if (guestBytes < sizeof(HomeGuestHeader) || guestBytes > HGA_GUEST_MAX_BYTES || (guestBytes & 3)) {
			status = HSV_INST_NO_GUEST;
		} else {
			const u32* src = (const u32*)homeStandinGuestStart;
			vu32* dst = (vu32*)HGA_GUEST_BASE;
			for (u32 i = 0; i < guestBytes / 4; i++) dst[i] = src[i];
			const volatile HomeGuestHeader* g = (const volatile HomeGuestHeader*)HGA_GUEST_BASE;
			imageCrc32Begin(guestBytes, guestBytes);
			guestCrc = imageCrc32();
			if (g->magic != HGA_GUEST_MAGIC || g->abiMajor != HGA_ABI_MAJOR || g->headerBytes != sizeof(HomeGuestHeader) ||
			    g->imageBytes != guestBytes || g->imageCrc32 != guestCrc) {
				status = HSV_INST_BAD_GUEST;
			} else {
				guestSource = HSV_GUEST_STANDIN;
			}
		}
	}

#ifdef HOME_HOP
	/* Home's pieces come once the game plays (home_hop.h HopLate): read here they would hold up its start by three pictures. */
	if (guestSource == HSV_GUEST_SD_FILE
#ifdef HOME_KEEPER
	 && !homeKeeperReserved
#endif
	 ) {
		volatile HopLate* l = (volatile HopLate*)HOP_LATE_AT;
		((volatile HomeGuestPieces*)HGA_PIECES_BASE)->magic = 0;	/* (another start's) */
		if (homePiecesKept() && runsOf(homePiecesCluster, homePiecesBytes, l->piece)) l->pieceEnd = homePiecesBytes;
	}
#endif
	in->warmAddress = warmAddress;
	in->warmBytes = warmAddress ? homeWarmBytes : 0;
	in->warmStatus = !warmFile ? HSV_WARM_NONE : guestSource != HSV_GUEST_SD_FILE ? HSV_WARM_NO_GUEST :
	                 warmAddress ? HSV_WARM_LOADED : HSV_WARM_TOO_BIG;

	if (!infoInstalled || status != HSV_INST_OK) installGameInfo(in, status == HSV_INST_OK);

	in->status = status;
	in->guestSource = guestSource;
	in->guestBytes = guestBytes;
	in->guestCrc32 = guestCrc;
	in->guestFileStatus = fileStatus;
	in->supervisorBytes = svBytes;
	in->fixedValid = capturedValid;
	in->backlightLevel = capturedBacklight;
	in->mbkWord = capturedMbk;
#ifdef HOME_KEEPER
	extern u32 homePlain;
	in->homePages = homePlain & HOME_PLAIN_PAGES ? HGA_BOOT_PAGES | HGA_BOOT_NAMES : 0;
	in->plain = homePlain;
#endif
	for (int i = 0; i < 0x100; i++) in->dsiSettings[i] = capturedSettings[i];
	in->magic = HSV_INSTALL_MAGIC;
#ifdef HOME_HUD
	{	/* the levels before the first press in the game (hud7.c) */
		volatile HsvHud* hud = (volatile HsvHud*)(HSV_LINK_BASE + HSV_HUD_OFFSET);
		const u32 ime = REG_IME;
		REG_IME = 0;	/* the scene's interrupt reads the same chip after a press (main.arm7.c launchCalls) */
		hud->volume = i2cReadRegister(0x4A, 0x40);
		hud->light = i2cReadRegister(0x4A, 0x41);
		REG_IME = ime;
	}
#endif
	/* Publish last: ce7 looks only at this word. ARM7 writes are uncached and
	 * precede the game's ARM9 start-up, which initialises its caches. */
	if (status == HSV_INST_OK) link->a7.magic = HSV_LINK_MAGIC;
#ifdef HOME_PREPARE
	link->a7p.pending = 1;   /* the hidden visit: ce7 asks for it at the game's first vertical blank (sv_main.c hsvWanted) */
#endif
}

/* What ce7 will see: the link page's magic. */
bool homeGuestInstalled(void) {
	return homeResidentReserved && ((volatile HsvLink*)HSV_LINK_BASE)->a7.magic == HSV_LINK_MAGIC;
}

#ifdef HOME_KEEPER
/* ---- the keeper (home_keeper.h) ----
 * A program that owns all of main memory: is this one it can serve, is its place free; then both parts out of the
 * loader's own file into that place, the card's file for what finds no room in memory, and the link page's magic last:
 * the card engines look at nothing else. */
#include "home_keeper.h"
#include "home_title.h"
#include "home_brewsave.h"
#include "debug_file.h"
#include "locations.h"
#include <nds/system.h>
extern u32 FAT_NextCluster(u32 cluster, const bool boolCard2);
#ifdef HOME_HOP
#include "home_hop.h"
/* Where on the card the hop begins (home_hop.h HOP_CODE_FILE): the second processor reads it by its sectors, so in one piece or not at all */
u32 homeHopCode(void) {
	extern u32 hopCodeCluster;
	return inOnePiece(hopCodeCluster, HOP_CODE_BYTES);
}
#endif
extern u32 homeKeeperOffset, homeKeeperBytes;
extern u8 consoleModel;
extern bool dsiModeConfirmed;

bool homeKeeperReserved = false;
static u32 pageFor[2];                  /* HomeGuestPageHead.program */
_Static_assert(KPR_PAGE_AT == HGA_PAGE_FILE_ROWS && KPR_PAGE_HEAD_AT == HGA_PAGE_FILE_HEAD, "where the menu leaves Home's page");

/* Before the card store is laid out (hook_arm9.c): it ends below the keeper then. In a DSi-only title the place is the end of the title's
 * own memory, which the resident part takes at the title's start (home_keeper.h, KPR_ARENA_HI). */
void homeKeeperReserve(const tNDSHeader* ndsHeader) {
	extern bool scfgBios9i(void);
	/* copies of the DSi's own BIOS, put there for a console whose own are switched off: that place is taken */
	const bool taken = (!scfgBios9i() && *(u32*)0x02F70000 == 0xEA00002E) || ((scfgRom7() & BIT(9)) && *(u32*)0x02F78020 == 0xEA001FF6);
#ifdef HOME_BREW                        /* the boot code of homebrew opens all of the memory for a program of either kind */
	const bool all = true;
#else
	const bool all = ndsHeader->unitCode > 0 && dsiModeConfirmed;
#endif
	homeKeeperReserved = homeKeeperOffset && homeKeeperBytes > KPR_IMAGE_MAX && !(homeKeeperBytes & 3)
		&& all && consoleModel == 0 && dsiSD
		&& !bootstrapOnFlashcard && !gameOnFlashcard && !saveOnFlashcard && !taken;
	pageFor[0] = *(const u32*)ndsHeader->gameCode;
	pageFor[1] = ndsHeader->bannerOffset;
	dbg_printf(homeKeeperReserved ? "Keeper: reserved\n" : "Keeper: none\n");
}

static bool partOk(u32 base, u32 room, u32 magic) {
	const volatile KprHeader* h = (const volatile KprHeader*)base;
	if (h->magic != magic || h->bytes > room || h->bssStart < base + h->bytes || h->bssEnd < h->bssStart || h->bssEnd > base + room) return false;
	for (vu32* p = (vu32*)h->bssStart; (u32)p < h->bssEnd; p++) *p = 0;
	return true;
}

/* The loader's own file, read at place at of what homeKeeperLocate found. */
static void keeperRead(u32 to, u32 at, u32 bytes) {
	aFile file;
	getFileFromCluster(&file, ndsBootstrapCluster, bootstrapOnFlashcard);
	fileRead((char*)to, &file, homeKeeperOffset + at, bytes);
}
/* The supervisor of a visit inside the hold, which follows the resident part there, into its place. 0: none. */
static u32 supervisorRead(void) {
	const volatile HsvImageHeader* h = (const volatile HsvImageHeader*)HSV_BASE;
	u32 bytes = 0;
	if (!homeKeeperOffset) return 0;
	sdByDma(true);
	keeperRead(HSV_BASE, KPR_IMAGE_MAX, 512);
	if (h->magic == HSV_IMAGE_MAGIC && h->imageBytes > 512 && h->imageBytes <= HSV_IMAGE_MAX && KPR_IMAGE_MAX + h->imageBytes <= homeKeeperBytes) {
		bytes = h->imageBytes;
		keeperRead(HSV_BASE + 512, KPR_IMAGE_MAX + 512, bytes - 512);
	}
	sdByDma(false);
	return bytes;
}

/* What Home can write to in a visit, in whole pages: all that the resident part has to empty for it (KprBox.early, .late). */
static void range(volatile KprRange* r, u32 start, u32 end) {
	r->start = start & ~(KPR_PAGE - 1);
	r->end = (end + KPR_PAGE - 1) & ~(KPR_PAGE - 1);
}
static void keeperNeeds(aFile* file, const volatile HomeGuestHeader* g) {
	const volatile HsvImageHeader* sv = (const volatile HsvImageHeader*)HSV_BASE;
	volatile KprBox* box = (volatile KprBox*)KPR_BOX;
	/* The first step, before the supervisor is called: of the guest's image its header and what it says about the photo, which
	 * come from the guest's file; the supervisor's own memory; the photo's rows. */
	volatile KprRange* early = box->early;
	range(&early[0], HGA_GUEST_BASE, HGA_GUEST_BASE + sizeof(HomeGuestHeader));
	range(&early[2], HSV_HW_VIDEO, HSV_HW_END);
	range(&early[3], KPR_STAND_START, KPR_STAND_END);
	range(&early[4], HSV_BASE, KPR_VISIT_LINK);                    /* (behind the image: what the painter puts aside, homekept.ld .keep) */
	range(&early[5], KPR_VISIT_LINK, sv->bssEnd);
	range(&early[6], HGA_SV_RESERVE_BASE, HSV_RES_END);
	/* The second: the image and a page behind it; the memory lent to the guest, its own span first; its heap takes the lower part of
	 * that first, and no more in all than its budget (hgHeap.c). */
	volatile KprRange* late = box->late;
	const u32 low = HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES, lowBytes = KPR_LO_END - low;
	const u32 budget = g->abiMinor >= 2 ? g->heapBudgetBytes : 0;
	u32 high = KPR_HI_END;
	if (budget > lowBytes && HGA_LENT_HI_BASE + g->lentHiBytes + 32 + budget - lowBytes < high) high = HGA_LENT_HI_BASE + g->lentHiBytes + 32 + budget - lowBytes;
	range(&late[0], HGA_GUEST_BASE, HGA_GUEST_BASE + g->imageBytes + KPR_PAGE);
	range(&late[1], HGA_LENT_HI_BASE, high);
	range(&late[2], low, KPR_LO_END);
	const bool lends = (g->flags & HGA_GUEST_F_LENDS) && g->heapFirstBytes;
	box->first[0] = lends ? (g->lentHiBytes + 32 + KPR_PAGE - 1) / KPR_PAGE : 0xFFFF;
	box->first[1] = lends ? g->heapFirstBytes / KPR_PAGE : 0xFFFF;

	if (!g->keep || g->keep > g->imageBytes - sizeof(HomeGuestKeep)) return;
	range(&early[1], HGA_GUEST_BASE + g->keep, HGA_GUEST_BASE + g->keep + sizeof(HomeGuestKeep));
	volatile HomeGuestKeep* keep = (volatile HomeGuestKeep*)(HGA_GUEST_BASE + KPR_PAGE);
	fileRead((char*)keep, file, g->keep, sizeof(HomeGuestKeep));
	if (keep->rows >= KPR_LO_START && keep->rows < KPR_HI_END - HGA_FRAME_BYTES) range(&early[7], keep->rows, keep->rows + HGA_FRAME_BYTES);
	/* the blocks of video memory its photo's pieces go to: the first visit must know as well (sv_turn9.h; sv_main.c session) */
	box->turnTaken = ((keep->photo[0].blockWord >> 8) & 15) | ((keep->photo[1].blockWord >> 4) & 0xF0);
	zero32((u32)keep, (u32)keep + sizeof(HomeGuestKeep));
}

/* Where a file lies on the card: pieces of sectors in a row, in the list behind those of the files before it. */
static bool extents(volatile KprBox* box, u32 f, u32 cluster, u32 sectors) {
	const u32 per = discSecPerClus[0], first = f ? box->file[f-1].first + box->file[f-1].pieces : 0;
	u32 n = first, total = 0;
	while (cluster >= 2 && cluster < 0x0FFFFFF8 && total < sectors) {
		const u32 sector = FAT_ClustToSect(cluster, false);
		if (n > first && box->extent[n-1].sector + box->extent[n-1].count == sector) {
			box->extent[n-1].count += per;
		} else {
			if (n == KPR_MAX_EXTENTS) break;
			box->extent[n].sector = sector;
			box->extent[n].count = per;
			n++;
		}
		total += per;
		cluster = FAT_NextCluster(cluster, false);
	}
	box->file[f].first = first;
	box->file[f].pieces = n - first;
	box->file[f].sectors = total;
	return total >= sectors;
}
/* For the look before a visit writes (home_keeper.h KprEntry): how the card's list is read, and a file's entry. folder: the first cluster of the one it is in;
 * 0: the first folder of a FAT16 card, which has none and lies before the data. */
extern u32 FAT_ListBytes(const bool boolCard2);
static bool listNoted(volatile KprBox* box) {
	const u32 wide = FAT_ListBytes(false);
	box->list = discFAT[0];
	box->data = discData[0];
	box->perShift = __builtin_ctz(discSecPerClus[0]);
	box->wideShift = wide >> 1;
	return wide != 0;
}
static bool entryNoted(volatile KprBox* box, u32 f, u32 folder, u32 cluster) {
	extern int discRootDir[2];
	const bool first = !folder && FAT_ListBytes(false) == 2;
	const u32 per = first ? discData[0] - discRootDir[0] : discSecPerClus[0], step = per < 8 ? per : 8;
	const vu32* const in = (const vu32*)KPR_PAGES;          /* (nobody's before the first visit) */
	for (u32 sectors = 0; first ? !sectors : folder >= 2 && folder < 0x0FFFFFF8 && sectors < 0x1000; folder = first ? 0 : FAT_NextCluster(folder, false))
		for (u32 s = 0; s < per; s += step, sectors += step) {
			const u32 sector = (first ? (u32)discRootDir[0] : FAT_ClustToSect(folder, false)) + s;
			if (!CARD_ReadSectors(sector, step, (void*)in, false)) return false;
			for (u32 n = 0; n < step * 16; n++) {
				const vu32* const e = in + n * 8;
				if (!(e[0] & 0xFF)) return false;       /* the end */
				if ((e[0] & 0xFF) == 0xE5 || (e[2] >> 24 & 0x18) || ((e[5] << 16) | (e[6] >> 16)) != cluster) continue;
				box->entry[f].sector = sector + n / 16;
				box->entry[f].is = kprEntry(in + n / 16 * 128, n % 16);
				return true;
			}
		}
	return false;
}
#ifdef HOME_BREW
/* The save of an emulator's game, and the file where a new one goes first. Only if each is a chain of just as many clusters as it needs, and none of
 * them another file's of the hold: it writes nowhere else. */
static bool chainOf(u32 cluster, u32 bytes) {
	const u32 per = discSecPerClus[0] * 512, need = (bytes + per - 1) / per;
	u32 n = 0;
	while (cluster >= 2 && cluster < 0x0FFFFFF8 && n <= need) { n++; cluster = FAT_NextCluster(cluster, false); }
	return cluster >= 0x0FFFFFF8 && n == need;
}
static void saveExtents(volatile KprBox* box) {
	extern u32 brewSaveFile[4], brewSaveFolder, ramDumpFolder;
	const u32 bytes = brewSaveFile[1], beside = BSV_SECTORS * 512 + BSV_SEENS * sizeof(BsvSeen);
	if (!bytes) return;
	bool fits = bytes <= BSV_MAX && chainOf(brewSaveFile[0], bytes) && chainOf(brewSaveFile[3], beside)
		&& extents(box, KPR_F_SAVE, brewSaveFile[0], (bytes + 511) / 512) && extents(box, KPR_F_BESIDE, brewSaveFile[3], BSV_SECTORS)
		&& entryNoted(box, KPR_F_SAVE, brewSaveFolder, brewSaveFile[0]) && entryNoted(box, KPR_F_BESIDE, ramDumpFolder, brewSaveFile[3]);
	const u32 first = box->file[KPR_F_SAVE].first, end = box->file[KPR_F_BESIDE].first + box->file[KPR_F_BESIDE].pieces;
	for (u32 s = first; fits && s < end; s++) for (u32 x = 0; x < s; x++)
		if (box->extent[s].sector < box->extent[x].sector + box->extent[x].count && box->extent[x].sector < box->extent[s].sector + box->extent[s].count) fits = false;
	if (fits) return;
	brewSaveFile[1] = 0;
	box->file[KPR_F_SAVE].pieces = box->file[KPR_F_BESIDE].pieces = 0;
}
#endif

/* In a DSi-only title the resident part's place is the end of the title's own memory. The system library in it asks one function
 * of its own for that end, before anything else is given out. The one instruction there that says 0x02F80000 goes through three
 * words in the resident part's header, which take 80 KB off. (Where it is not found the resident part lowers the library's
 * record at the title's first interrupt calls, k9_hook.c.) */
static void arenaLower(void) {
	extern u32 iUncompressedSize;
	const tNDSHeader* ndsHeader = (const tNDSHeader*)NDS_HEADER_SDK5;
	vu32* to = (vu32*)&((KprHeader*)KPR_A9_BASE)->arena;
	vu32* p = (vu32*)ndsHeader->arm9destination;
	#define BRANCH(from, at) (0xEA000000 | ((((u32)(at) - (u32)(from) - 8) >> 2) & 0xFFFFFF))
	for (vu32* const end = p + iUncompressedSize / 4; p < end; p++) {
		const u32 is = *p;
		if (is == 0x048020BE) {                                 /* Thumb: movs r0, #0xBE; lsls r0, #18 */
			*p = 0x048020BD;                                /* no room for more: the end is 0x02F40000 */
			return;
		}
		if (!(is == 0xE3A007BE && (p[1] == 0xE8BD8008 || p[1] >> 24 == 0xEA)) && !(is == 0x13A007BE && p[-1] == 0xE3500000)) continue;
		to[0] = is;                                             /* mov(ne) r0, #0x2F80000 */
		to[1] = (is & 0xF0000000) | 0x02400905;                 /* sub(ne) r0, r0, #0x14000 */
		_Static_assert(KPR_ARENA_END - KPR_BASE == 0x14000, "that instruction");
		to[2] = BRANCH(to + 2, p + 1);
		*p = BRANCH(p, to);
		return;
	}
	#undef BRANCH
	dbg_printf("Keeper: end of memory not found\n");
}

#ifndef HOME_BREW                       /* (a homebrew program is read after this; main.brew.c looks where its parts go) */
/* Has the program, whose parts lie in their places already, something of its own there? */
static bool programThere(u32 start, u32 end) {
	extern u32 iUncompressedSize, iUncompressedSizei;
	const tDSiHeader* h = (const tDSiHeader*)DSI_HEADER_SDK5;
	const u32 part[4][3] = {
		{(u32)h->ndshdr.arm9destination, h->ndshdr.arm9binarySize, iUncompressedSize},
		{(u32)h->ndshdr.arm7destination, h->ndshdr.arm7binarySize, 0},
		{(u32)h->arm9idestination, h->arm9ibinarySize, iUncompressedSizei},
		{(u32)h->arm7idestination, h->arm7ibinarySize, 0},
	};
	for (u32 i = 0; i < 4; i++) {
		const u32 bytes = part[i][1] > part[i][2] ? part[i][1] : part[i][2];
		if (bytes && part[i][0] < end && part[i][0] + bytes > start) return true;
	}
	return false;
}
#endif

#ifndef HOME_BREW
/* The console's own menu (home_title.h) has one routine for every start, from the card, from the console's memory and from the slot. It reads the
 * program's header, checks it and copies it to a page of the menu's: ldr r1, =page; movs r0, header; lsls r2, r2, #12; blx copy. Then the page
 * goes out of the cache: ldr r1, =page; bl. That page is ours from here on, so that a header there is a start and nothing else (the menu's own
 * gets that of a card, too, when one is put in), and the routine stands still behind it: it would load the program over the hold (menuTold). Gives
 * the place of the second ldr. */
#define WORD(q) ((vu32*)((((u32)(q) + 4) & ~3) + (*(q) & 0xFF) * 4))
static vu16* menuStarts(void) {
	extern u32 iUncompressedSize, ce7Location;
	if (!*(vu32*)(ce7Location + 0x8000 + HOME_RESTART_OFFSET)) return 0;	/* without the way to the loader */
	vu16* p = (vu16*)((const tNDSHeader*)NDS_HEADER_SDK5)->arm9destination;
	for (vu16* const end = p + iUncompressedSize / 2 - 64; p < end; p++) {
		if (p[0] >> 8 != 0x49 || (p[1] & 0xFFC7) != 0x1C00 || p[2] != 0x0312 || p[3] >> 11 != 0x1E) continue;
		vu32* const page = WORD(p);
		if (*page >> 20 != 0x02F || (*page & 0xFFF)) continue;
		for (vu16* q = p + 5; q < p + 40; q++) {
			if (q[0] >> 8 == 0x49 && WORD(q) == page && q[1] >> 11 == 0x1E) return q;
		}
	}
	return 0;
}

/* The console's start leaves the two tables behind the keys of game cards in memory, and this menu takes them from there: the DS cards' from the end of
 * the first processor's own, the DSi cards' from the second's. Both places were this loader's meanwhile. */
static void menuTold(vu16* starts) {
	zero32(KPR_START, KPR_START + 0x1000);
	*WORD(starts) = KPR_START;
	starts[3] = 0xE7FE;
	const tDSiHeader* h = (const tDSiHeader*)DSI_HEADER_SDK5;
	keeperRead(KPR_KEYS, homeKeeperBytes - KPR_KEYS_BYTES, KPR_KEYS_BYTES);
	for (vu32* p = (vu32*)h->arm7idestination, * const end = p + h->arm7ibinarySize / 4; p < end; p++) {
		if (*p == 0x03FFC654) *p = KPR_KEYS;	/* there the card engine is */
	}
	keeperRead(KPR_LINES_ROWS, homeKeeperBytes - 2 * KPR_KEYS_BYTES, KPR_KEYS_BYTES);
	arm9_cardKeys = KPR_LINES_ROWS;		/* into its place at the very end (main.arm9.c) */
}
#endif

/* ownCard: a DSi-only title with the system library's own card driver, which has all of main memory */
void homeKeeperInstall(bool ownCard) {
	if (!homeKeeperReserved) return;
#ifndef HOME_BREW
	/* all that this writes to before the program starts */
	if (programThere(KPR_BASE, KPR_LINES_END) || programThere(HGA_GUEST_BASE, HGA_GUEST_BASE + TABLE_AHEAD * 512) || programThere(KPR_STAND_START, HSV_LINK_BASE + 0x1000)) {
		dbg_printf("Keeper: the program lies there\n");
		return;
	}
	const bool menu = ownCard && *(vu32*)(DSI_HEADER_SDK5 + 0x234) == HOME_TITLE_MENU;
	vu16* const starts = menu ? menuStarts() : 0;
	if (menu && !starts) {
		dbg_printf("Keeper: the menu's starts not found\n");	/* then without Home: a start would end in nothing */
		return;
	}
#endif
	zero32(KPR_BASE, KPR_END);
	keeperRead(KPR_BASE, 0, KPR_IMAGE_MAX);
	if (!partOk(KPR_A7_BASE, KPR_A7_BYTES, KPR_MAGIC7) || !partOk(KPR_A9_BASE, KPR_A9_BYTES, KPR_MAGIC9)) return;

	/* Home as in a DS-mode game, in the same place, which is still nobody's; what a visit needs of it goes to the card,
	 * its record stays with the resident part, and the place is the program's again. */
	guestInstall();
	const volatile HsvInstall* in = (const volatile HsvInstall*)(HSV_LINK_BASE + HSV_INSTALL_OFFSET);
	volatile KprBox* box = (volatile KprBox*)KPR_BOX;
	extern u32 ramDumpFolder;
	const bool there = in->magic == HSV_INSTALL_MAGIC && in->status == HSV_INST_OK && in->guestSource == HSV_GUEST_SD_FILE
		&& extents(box, KPR_F_SWAP, ramDumpCluster, KPR_FILE_SECTORS)
		&& extents(box, KPR_F_GUEST, homeGuestCluster, (in->guestBytes + 511) / 512)
		&& listNoted(box) && entryNoted(box, KPR_F_SWAP, ramDumpFolder, ramDumpCluster);
#ifdef HOME_BREW
	extern u32 brewSaveFile[4];
	if (there) saveExtents(box);
	else brewSaveFile[1] = 0;
#endif
	if (there) {
		const vu32* from = (const vu32*)in;
		vu32* to = (vu32*)(KPR_LINK + HSV_INSTALL_OFFSET);
		for (u32 i = 0; i < sizeof(HsvInstall) / 4; i++) to[i] = from[i];
		aFile file;
		getFileFromCluster(&file, ramDumpCluster, bootstrapOnFlashcard);
		fileWrite((char*)KPR_STAND_START, &file, KPR_STAND_AT * 512, KPR_STAND_END - KPR_STAND_START);
		fileWrite((char*)HSV_BASE, &file, KPR_SV_AT * 512, (in->supervisorBytes + 511) & ~511);
		/* The page for the first visit, if the menu has left one for this program (homeGuestAbi.h section 6f): for this start only. */
		volatile HomeGuestPageHead* head = (volatile HomeGuestPageHead*)KPR_PAGES;	/* (nobody's before the first visit) */
		fileRead((char*)head, &file, KPR_PAGE_HEAD_AT * 512, sizeof(HomeGuestPageHead));
		if (head->magic == HGA_PAGE_MAGIC) {
			if (head->sum && head->program[0] == pageFor[0] && head->program[1] == pageFor[1]) {
				box->page = KPR_PAGE_SECTORS;
				box->pageSum = head->sum;
				box->plain = head->plain;
				box->pageLook = 1;
			}
			zero32((u32)head, (u32)head + sizeof(HomeGuestPageHead));
			fileWrite((char*)head, &file, KPR_PAGE_HEAD_AT * 512, sizeof(HomeGuestPageHead));
		}
		extern u32 homePlain;
		if (!box->plain) box->plain = homePlain & ~HOME_PLAIN_PAGES;	/* no page, still the theme's colour */
	}
	dbg_printf(there ? "Keeper: Home on the card\n" : "Keeper: no Home\n");
	zero32(HGA_GUEST_BASE, HGA_GUEST_BASE + TABLE_AHEAD * 512); /* all of the place that was written to */
	zero32(KPR_STAND_START, KPR_STAND_END);
	zero32(HSV_BASE, HSV_BASE + ((in->supervisorBytes + 511) & ~511));
	zero32(HSV_LINK_BASE, HSV_LINK_BASE + 0x1000);
	if (there && ownCard) arenaLower();
#ifndef HOME_BREW
	if (there && starts) {
		menuTold(starts);
		box->starts = KPR_START;
	}
#endif
	if (there) ((volatile HsvLink*)KPR_LINK)->a7.magic = HSV_LINK_MAGIC;
}
#endif
#endif
