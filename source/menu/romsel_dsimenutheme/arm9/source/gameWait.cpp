#include "gameWait.h"
#include "gameCaseDrawn.h"
#include "navGameKey.h"
#include "ndsheaderbanner.h"
#include "common/nds_loader_arm9.h"
#include "common/nitrofs.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#ifndef HOME_GUEST
#include "dsiMenuIcon.h"
#include "common/cardStart.h"
#include "common/legacyFifoCompat.h"
#include "read_card.h"
#endif
#include "homePaper.h"
#include "graphics/launchCard.h"
#include "graphics/launchStill.h"
#include "graphics/ThemeTextures.h"
#include "iconTitle.h"
#include "myDSiMode.h"
#include "waitscene.h"
#include "voice.h"
#include <nds.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <string>
#include <unistd.h>

namespace {
#include "waitpaper.h"

extern "C" bool menuFadesDark();   // graphics.cpp
// 32 x 32 colours of at most 15 kinds, as a banner has them.
void toTiles(const uint16_t *icon, WaitBlock &b) {
	int kinds = 0;
	for (int i = 0; i < 1024; ++i) {
		int c = 0;
		if (icon[i] & 0x8000) {
			const uint16_t v = icon[i] & 0x7FFF;
			for (c = 1; c <= kinds && b.palette[c] != v; ++c) { }
			if (c > kinds) { if (kinds == 15) c = 15; else b.palette[++kinds] = v; }
		}
		const int x = i & 31, y = i >> 5;
		b.tiles[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] |= c << (x & 1) * 4;
	}
}
template <class Banner> bool oneColour(const Banner &of) {   // of a tile's slot or of a card's own record
	int first = 0;
	for (const u8 two : of.icon) for (const int c : {two & 15, two >> 4}) if (c) {
		if (!first) first = c;
		else if (of.palette[c] != of.palette[first]) return false;
	}
	return true;
}
#ifndef HOME_GUEST
WaitBlock card;   // of the real card; magic 0: nothing is known of it
#endif
bool blockOf(int slot, WaitBlock &b) {
#ifndef HOME_GUEST
	if (slot == WAIT_CARD) { b = card; b.version |= menuFadesDark() ? WAIT_DEEP : 0; return b.magic == WAIT_MAGIC; }
#endif
	b = {};
	b.magic = WAIT_MAGIC; b.version = WAIT_VERSION | (menuFadesDark() ? WAIT_DEEP : 0);
#ifndef HOME_GUEST
	if (slot == WAIT_SYSTEM) { memcpy(b.palette, dsiMenuPalette, sizeof(b.palette)); memcpy(b.tiles, dsiMenuTiles, sizeof(b.tiles)); return true; }
#endif
	memcpy(b.code, gameTid[slot], sizeof(b.code)); b.seed = headerCRC[slot];
	const sNDSBannerSlot &of = bnriconTile[slot];
	if (bnrRomType[slot]) {   // a game of another console: the icon of its row, and it has no header of a DS game
		b.seed = 0;
		if (customIcon[slot] <= 0) return systemIcon(bnrRomType[slot], b.palette, b.tiles);
	}
	if (!oneColour(of)) { memcpy(b.palette, of.palette, sizeof(b.palette)); memcpy(b.tiles, of.icon, sizeof(b.tiles)); return true; }
	// The letters its box shows. Drawn once and kept: on the way out they are asked for again, and then the page's list, and with it the name, is gone.
	static WaitBlock kept;
	static std::string keptOf;             // homebrew has no code of its own: by its file
	const std::string file = navSlotFile(slot);
	if (!kept.magic || (file.empty() ? memcmp(kept.code, b.code, sizeof(b.code)) || kept.seed != b.seed : keptOf != file)) {
		uint16_t icon[1024];
		if (!GameCaseDrawn::letters(slot, icon)) return false;
		toTiles(icon, b); kept = b; keptOf = file;
	}
	b = kept;
	return true;
}
}

bool gameWaitPaper(int slot, u16 two[2]) {
	WaitBlock b;
	return blockOf(slot, b) && waitPaper(&b, two);
}

#ifndef HOME_GUEST
static const u32 ICON_BYTES = offsetof(sNDSBannerExt, palette) + sizeof(sNDSBannerExt::palette);
alignas(4) static u8 cardIcon[ICON_BYTES];   // the whole icon file is 9 KB: more than the main stack has left
static bool blockOfCard() {
	const sNDSBannerExt &its = *reinterpret_cast<const sNDSBannerExt *>(cardIcon);   // only its icon and colours are there
	if (oneColour(its)) return false;
	card.magic = WAIT_MAGIC; card.version = WAIT_VERSION;
	memcpy(card.code, ndsCardHeader.gameCode, sizeof(card.code)); card.seed = ndsCardHeader.headerCRC16;
	memcpy(card.palette, its.palette, sizeof(card.palette)); memcpy(card.tiles, its.icon, sizeof(card.tiles));
	return true;
}

bool gameWaitCard() {
	card = {};
	if (cardInit() != 0 || !ndsCardHeader.bannerOffset) return false;
	alignas(4) static u8 part[0x600];   // the card gives out whole blocks of 0x200
	cardRead(ndsCardHeader.bannerOffset & ~0x1FF, part, sizeof(part));
	memcpy(cardIcon, part + (ndsCardHeader.bannerOffset & 0x1FF), ICON_BYTES);
	return blockOfCard();
}

bool gameWaitCardAgain() {
	card = {};
	FILE *f = fopen(CARD_START_FILE, "rb");
	if (!f) return false;
	const bool read = fread(&ndsCardHeader, 1, 0x200, f) == 0x200 && ndsCardHeader.bannerOffset
		&& fseek(f, ndsCardHeader.bannerOffset, SEEK_SET) == 0 && fread(cardIcon, 1, ICON_BYTES, f) == ICON_BYTES;
	fclose(f);
	return read && blockOfCard();
}

#endif
static bool ratingShown() {   // the rating screen is on: the loader shows that
	return access(sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap/esrb.bin" : "fat:/_nds/nds-bootstrap/esrb.bin", F_OK) == 0;
}

// The player as the loader has it, for the way there; and its sound (voice.h), which begins with it. Both are read a piece a
// picture while the cartridge settles in its slot (gameWaitAhead): after that every read makes the start longer.
static WaitPlayer *room = nullptr;
static Voice *voice = nullptr;
static bool voiced = false, speaks = false;     // the sound comes along; the player knows one
static size_t roomHas = 0, voiceHas = 0;        // 0: not there
static std::string roomOf;                      // the loader they are from
static FILE *coming = nullptr;                  // the one that is being read
static bool comingVoice = false, ahead = false;
static bool fetched = false;                    // all that is for this start: another one before it may have failed

static FILE *readFrom(const char *name, void *to) {
	FILE *f = to ? fopen(name, "rb") : nullptr;
	if (f) setvbuf(f, nullptr, _IONBF, 0);      // whole pieces, straight to their place
	return f;
}

static void readBegin(const char *loader) {
	if (coming) fclose(coming);
	coming = nullptr; comingVoice = speaks = false; roomHas = voiceHas = 0; roomOf = loader;
	if (!bootFSInit(loader)) return;
	if (!room) room = (WaitPlayer *)memalign(32, WAIT_ROOM);
	coming = readFrom(launchStillOn() ? "boot:/0still.bin" : "boot:/0scene.bin", room);   // a game that waits: two finished pictures, nothing is drawn and nothing sounds
}

// The next piece; false: there is nothing more to read.
static bool readOn(size_t piece, bool sound) {
	if (!coming) return false;
	size_t &has = comingVoice ? voiceHas : roomHas;
	const size_t want = std::min(piece, (comingVoice ? VOICE_ROOM : WAIT_ROOM) - has);
	const size_t got = fread((comingVoice ? (u8 *)voice : (u8 *)room) + has, 1, want, coming);
	has += got;
	if (got == piece) return true;
	fclose(coming); coming = nullptr;
	if (comingVoice) return false;
	if (roomHas < sizeof(*room) || room->hosts != WAIT_HOSTS) { roomHas = 0; return false; }
	speaks = !room->say;                        // a player that knows no sound has code there
#ifndef HOME_GUEST
	if (!isDSiMode()) return false;
#endif
	if (!sound || !speaks) return false;
	if (!voice) voice = (Voice *)memalign(32, VOICE_ROOM);
	comingVoice = true;
	coming = readFrom("boot:/0voice.bin", voice);
	return coming;
}

void gameWaitAhead() {
	if (!ahead) return;
	if (!coming) {
		char loader[48];
		snprintf(loader, sizeof(loader), "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "sd" : "fat", ms().bootstrapFile ? "nightly" : "release");
		readBegin(loader);
	}
	ahead = readOn(0x2000, !launchStillOn());
}

void gameWaitFetch(const char *loader, bool home) {
	ahead = voiced = false; fetched = true;
	if (launchStillOn()) home = false;
	if (ratingShown()) return;
	if (roomOf != loader || !(roomHas || coming)) readBegin(loader);
	while ((home || !comingVoice) && readOn(0x8000, home));
	if (!roomHas || !speaks) return;
	if (home && voiceHas > sizeof(*voice) && voice->magic == VOICE_MAGIC && voice->bytes == voiceHas && !(voiceHas & 31)) {
		voice->sum = voiceSum(voice);
		tex().levelLook(voice->look);           // the level display over the beads has the theme's colours, too
		voice->live = VOICE_LIVE;
		DC_FlushRange(voice, voiceHas);
		voiced = true;
	}
	room->say = voiced ? (void *)VOICE_AT : nullptr;
}

#ifdef HOME_GUEST
bool gameWaitPiece(const char *loader) {
	if (roomOf != loader || !(roomHas || coming)) { if (ratingShown()) return false; readBegin(loader); }
	return readOn(0x4000, true);
}

// As the menu leaves it for the loader, whole: for a start through the console's restart (homeNextReady).
bool gameWaitBlock(int slot, WaitBlock &b) {
	u16 two[2];
	if (!blockOf(slot, b)) return false;
	if (waitPaper(&b, two)) b.version = WAIT_PAPER | (b.version & WAIT_DEEP);
	b.sum = waitSum(&b, sizeof(b) - sizeof(b.sum));
	return true;
}
// What Home takes along when it starts a program itself (homeGuest/homeStart.cpp).
bool gameWaitTake(int slot, WaitBlock &b, const void *&player, u32 &bytes, const void *&sound) {
	if (!roomHas || !gameWaitBlock(slot, b)) return false;
	b.sum = (u32)time(NULL);   // no sum is asked for: this start's own number (gameWaitLeave)
	player = room; bytes = (roomHas + 31) & ~31; sound = voiced ? voice : nullptr;
	return true;
}
#endif
#ifndef HOME_GUEST

static bool beginHere(const char *loader) {
	if (!fetched || roomOf != loader) gameWaitFetch(loader, false);
	if (!roomHas) return false;
	DC_FlushRange(room, WAIT_ROOM);
	launchWithScene(room, (roomHas + 31) & ~31, voiced ? voice : nullptr);
	roomHas = 0; fetched = false;
	return true;
}

static bool powerGames = false;   // whose it is ...
static int questions = 0;         // ... but for these, opened since
static void powerSay() { fifoSendValue32(FIFO_USER_02, powerGames && !questions ? 0x47525750 : 0x4D525750); }   // 'PWRG', 'PWRM' (arm7 main.c)
void gameWaitPower(bool game) { powerGames = game; powerSay(); }
// The sheet that a start is chosen in (SELECT: "DSi Menu", the game card) stands until the end: it asks nothing any more.
bool gameWaitQuestion(bool stands) { if (stands && !powerGames) return false; questions += stands ? 1 : -1; if (powerGames) powerSay(); return stands; }

extern bool dsiWareLoader(void);   // main.cpp

void gameWaitChosen(int slot, bool held) {
	const bool game = !ms().secondaryDevice && dsiFeatures() && bnrRomType[slot] == 0 && (!isDSiWare[slot] || dsiWareLoader()) && !isHomebrew[slot];
	gameWaitPower(game || held);   // (it may have been thought the game's since A, gameLaunch.cpp: its own settings were not read then)
	if (game) ahead = !isDSiWare[slot] && !ms().homebrewBootstrap;
}

void gameWaitMelt(int slot) {
	fetched = false;
	u16 two[2];
	if (!launchStillOn() && !launchCardPaper() && (slot < 0 || !ms().esrbRatingScreen) && gameWaitPaper(slot, two)) homePaperMelt(two);
}

void gameWaitLeave(int slot, const char *loader) {
	WaitBlock b;
	if (launchStillOn()) {
		launchStillWhole();
		blockOf(slot, b);                       // its icon is not looked at
		b.version = WAIT_PAPER | (b.version & WAIT_DEEP);
		b.sum = waitSum(&b, sizeof(b) - sizeof(b.sum));
		memcpy((void *)WAIT_BLOCK, &b, sizeof(b));
		DC_FlushRange((void *)WAIT_BLOCK, sizeof(b));
		beginHere(loader);
		return;
	}
	if (ratingShown() || !blockOf(slot, b)) { homePaperEnd(); return; }
	u16 two[2];
	bool there = waitPaper(&b, two) && homePaperTo(two);
	if (!there) {
		// After Home's Switch this menu has read no picture of its theme, and may not know that it is a dark one. Home did, and has
		// put the paper on the screens: the same hue, deep. What is there decides.
		b.version ^= WAIT_DEEP;
		there = waitPaper(&b, two) && homePaperTo(two);
		if (!there) b.version ^= WAIT_DEEP;
	}
	if (there) b.version = WAIT_PAPER | (b.version & WAIT_DEEP);
	else homePaperEnd();
	b.sum = waitSum(&b, sizeof(b) - sizeof(b.sum));
	memcpy((void *)WAIT_BLOCK, &b, sizeof(b));
	DC_FlushRange((void *)WAIT_BLOCK, sizeof(b));
	if (!beginHere(loader)) { homePaperEnd(); return; }
	// The scene starts from here and asks for no sum any more: in its place goes this start's own number, by which the beads
	// come differently every time (the loader's WAIT_CHANCE).
	((volatile WaitBlock *)WAIT_BLOCK)->sum = (u32)time(NULL);
	DC_FlushRange((void *)WAIT_BLOCK, sizeof(b));
}
#endif
