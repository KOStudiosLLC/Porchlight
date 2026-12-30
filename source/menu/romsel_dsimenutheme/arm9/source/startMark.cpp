#ifndef HOME_GUEST
#include <nds.h>
#include <stdio.h>
#include <unistd.h>
#include <vector>
#include "common/systemdetails.h"
#include "start_direct.h"
#ifdef START_PICTURE
#include "startPicture.h"
#include "graphics/ThemeTextures.h"
#include "common/flashcard.h"
#include "common/nds_loader_arm9.h"
#include "common/twlmenusettings.h"
#include "porchlight/porchUpdates.h"
#endif

static bool startMarkFrom(FILE *f, u8 *sector, StartMark *mark) {
	return fseek(f, 0, SEEK_END) == 0 && ftell(f) == 2 * START_MARK_AT && fseek(f, START_MARK_AT, SEEK_SET) == 0
		&& fread(sector, 1, START_MARK_BYTES, f) == START_MARK_BYTES && startMarkRead(sector, mark);
}

#if defined(START_PAD) && !defined(HOME_GUEST)
// Only moves the menu's end (tools/start-room.py)
__attribute__((section(".twl.rodata.startPad"))) static const unsigned char startPad[START_PAD] = {1};
#endif

// The menu takes keys: the mark on the card says so from now on (start_direct.h). Once, at the first page; written only
// if it says anything else, in place. No mark file, or a card that is read-only: nothing, and boot.nds starts the title program.
void startMarkMenuIsThere(void) {
#if defined(START_PAD) && !defined(HOME_GUEST)
	asm volatile("" :: "r"(startPad));
#endif
	static bool done = false;
	if (done) return;
	done = true;
	if (!sys().isRunFromSD()) return;
	FILE *f = fopen(START_MARK_FILE, "r+b");
	if (!f) return;
	u8 sector[START_MARK_BYTES] ALIGN(4);
	StartMark mark;
	if (startMarkFrom(f, sector, &mark)) {
		bool write = startMarkArrive(&mark);
#ifdef START_PICTURE
		const u16 theme = mark.theme;
		startPictureLearnt(&mark.theme, &mark.length);	// on its own only for another theme than last time
		u16 ground[2] = {0, 0};		// for a start without the scene
		if (ms().macroMode || !tex().ground(ground)) ground[0] = ground[1] = 0;
		write = write || mark.theme != theme || mark.ground[0] != ground[0] || mark.ground[1] != ground[1];
		mark.ground[0] = ground[0];
		mark.ground[1] = ground[1];
#endif
		if (write && fseek(f, START_MARK_AT, SEEK_SET) == 0) {
			startMarkPut(sector, &mark);
			fwrite(sector, 1, sizeof sector, f);
		}
	}
	fclose(f);
}

#ifdef START_PICTURE
// The first bytes of a file. Its length, or -1: not there, or not readable.
static int32_t startHead(const char *path, void *to, size_t bytes, size_t least) {
	FILE *f = fopen(path, "rb");
	if (!f) return -1;
	const size_t got = fread(to, 1, bytes, f);
	const bool bad = ferror(f) || got < least || fseek(f, 0, SEEK_END) != 0;
	const long length = ftell(f);
	fclose(f);
	return bad ? -1 : length;
}

// What boot.nds will say to the files on the card, by its own rules (start_direct.h). It looks at the same ones
// (booter/arm9/source/startDirect.cpp, byFiles; start_direct_test.py compares the two).
static int startWhyByFiles(void) {
	const auto there = [](const char *path) { return access(path, F_OK) == 0; };
	StartSeesFiles s = {};
	std::vector<char> settings(0x8000);
	s.settings = settings.data();
	s.settingsBytes = startHead("sd:/_nds/TWiLightMenu/settings.ini", settings.data(), settings.size(), 1);
	if (s.settingsBytes > (int32_t)settings.size()) s.settingsBytes = -1;
	s.hiya = there("sd:/hiya.dsi");
	s.loaderIni = there("sd:/_nds/nds-bootstrap.ini");
	s.biosCopies = (there("sd:/_nds/bios9i_part1.bin") || there("sd:/_nds/bios9i.bin")) && (there("sd:/_nds/bios7i_part1.bin") || there("sd:/_nds/bios7i.bin"));
	if (there("sd:/_nds/nds-bootstrap/softResetParams.bin")) {
		u32 first = 0;
		s.gameAgain = startHead("sd:/_nds/nds-bootstrap/softResetParams.bin", &first, 4, 4) < 0 || first != 0xFFFFFFFF;
	}
	s.saveAway = startSaveAway(settings.data(), s.settingsBytes, [](const char *path) -> int { return access(path, F_OK) == 0; });
	s.cardIn = !(REG_SCFG_MC & BIT(0));
	s.lidClosed = (keysHeld() & KEY_LID) != 0;
	u8 header[HOME_CLOSE_HEADER_BYTES] ALIGN(4);
	const int32_t length = startHead("sd:" HOME_CLOSE_MENU_FILE, header, sizeof header, sizeof header);
	s.menu = header;
	s.menuBytes = length < 0 ? 0 : length;
	return startByFiles(&s);
}

static void bootAgain(void) {
	const u32 word = *(vu32 *)0x02000000, reset = *(vu32 *)0x02000004;
	*(vu32 *)0x02000000 = *(vu32 *)0x02000004 = 0;	// no program asks for this start: it is the one from power-on
	const char *argv[1] = {"sd:/boot.nds"};
	runNdsFile(argv[0], 1, argv, true, true, false, false, true, true, false, -1);
	(void)porchUpdatesGoesIn(0);			// it could not be opened
	*(vu32 *)0x02000000 = word;
	*(vu32 *)0x02000004 = reset;
}

// The first start with a kit goes through the title program, for what that does once on a console (its region, the copies of
// its system files). It is done now, and this program would keep both screens white for some seconds more. So it hands back to
// boot.nds instead, which finds nothing against opening the menu itself: from there on this start has its scene as every later
// one. Once: the mark no longer says "fresh" before anything is started, and it must say that boot.nds went to the title program
// for it, which boot.nds wrote in this very start: a card that keeps nothing of what is written would go round for ever.
// Whatever speaks against it, or would make boot.nds open anything but this menu: the menu goes on here.
void startMarkFirstStart(void) {
	if (!isDSiMode() || !sys().isRunFromSD() || sys().arm7SCFGLocked() || flashcardFound()) return;
	scanKeys();
	if (keysHeld() & START_KEYS) return;		// they mean the title program to boot.nds
	// an update that was kept back while a game waited (porchlight/porchUpdates.h): boot.nds puts it in
	if (access("sd:/boot.nds", F_OK) == 0 && porchUpdatesGoesIn(1)) return bootAgain();
	if (!ms().porchlightSplash) return;		// no scene to go back for
	FILE *f = fopen(START_MARK_FILE, "r+b");
	if (!f) return;
	u8 sector[START_MARK_BYTES] ALIGN(4);
	StartMark mark;
	bool again = startMarkFrom(f, sector, &mark) && startMarkHandsBack(&mark) && access("sd:/boot.nds", F_OK) == 0
		&& !porchUpdatesOnTrial();	// a new Porchlight's first start: another one before it is found good would put the old one back
	if (again) {
		ms().saveSettings();			// boot.nds wants every line of them
		again = startWhyByFiles() == START_WHY_DIRECT;
	}
	if (again) {
		mark.state = START_ARRIVED;
		startMarkPut(sector, &mark);
		again = fseek(f, START_MARK_AT, SEEK_SET) == 0 && fwrite(sector, 1, sizeof sector, f) == sizeof sector;
	}
	if (fclose(f) != 0 || !again) return;
	bootAgain();
}
#endif
#endif
