#include <nds.h>
#include <errno.h>
#include <fat.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "startDirect.h"
#include "start_direct.h"
#include "common/nds_loader_arm9.h"
#include "menuhelper_bin.h"
#ifdef START_HAND
#include "startHand.h"
#endif
#ifdef START_PICTURE
#include "startIntro.h"
#include "startPicture.h"
#include "startWait.h"
#include "graphics/graphics.h"
#include "start_picture.h"
#endif

#define MENU "sd:" HOME_CLOSE_MENU_FILE
#define SETTINGS_MAX 0x8000			// ten times what it is

static u8 sector[2 * START_MARK_BYTES] ALIGN(4);	// the mark, and what the last starts saw
static u8 header[HOME_CLOSE_HEADER_BYTES] ALIGN(4);
static char settings[SETTINGS_MAX];

// The first bytes of a file. Its length, or -1: not there, or not readable.
static int head(const char *path, void *to, int bytes, int least) {
	FILE *f = fopen(path, "rb");
	if (!f) return -1;
	const int got = fread(to, 1, bytes, f);
	const bool bad = ferror(f) || fseek(f, 0, SEEK_END) != 0;
	const long length = ftell(f);
	fclose(f);
	return bad || got < least ? -1 : (int)length;
}

static bool there(const char *path) {
	return access(path, F_OK) == 0;
}

static int isThere(const char *path) { return there(path); }

static bool markRead(StartMark *mark) {
	FILE *f = fopen(START_MARK_FILE, "rb");
	if (!f) return false;
	const bool whole = fseek(f, 0, SEEK_END) == 0 && ftell(f) == 2 * START_MARK_AT && fseek(f, START_MARK_AT, SEEK_SET) == 0
		&& fread(sector, 1, sizeof sector, f) == sizeof sector;
	fclose(f);
	return whole && startMarkRead(sector, mark);
}

static bool markWrite(const StartMark &mark) {
	startMarkPut(sector, &mark);
	FILE *f = fopen(START_MARK_FILE, "r+b");	// never makes the file; its length was looked at before
	if (!f) return false;
	const bool written = fseek(f, START_MARK_AT, SEEK_SET) == 0 && fwrite(sector, 1, sizeof sector, f) == sizeof sector && fflush(f) == 0 && !ferror(f);
	return fclose(f) == 0 && written;
}

static StartSeen seen;
#ifdef START_PICTURE
extern "C" StartScreens startFound;		// startBlack.s
#endif

static int byConsole(void) {
	scanKeys();
	const StartSeesConsole c = {
		isDSiMode(), *(vu32 *)0x0CFFFDF0,	// the ARM7 has left its SCFG_EXT there (arm7/source/main.c)
		keysHeld(), (const u8 *)0x02000400
	};
	seen.scfg9 = REG_SCFG_EXT;
	seen.scfg7 = c.arm7Scfg;
	seen.keys = c.buttons;
	seen.slotLater = REG_SCFG_MC;
	const u8 *const b = c.console;
	seen.console = !!b[0] | !!b[1] << 1 | !!b[2] << 2 | !!b[4] << 3 | !!b[0x48] << 4 | !!c.dsiMode << 5;
	return startByConsole(&c);
}

static StartIntros intros;
static bool porchMay;			// go on through the title program, where something is missing

static int byFiles(void) {
	StartSeesFiles f = {};
	f.settings = settings;
	f.settingsBytes = head("sd:/_nds/TWiLightMenu/settings.ini", settings, sizeof settings, 1);
	if (f.settingsBytes > SETTINGS_MAX) f.settingsBytes = -1;
	f.hiya = there("sd:/hiya.dsi");
	f.loaderIni = there("sd:/_nds/nds-bootstrap.ini");
	f.biosCopies = (there("sd:/_nds/bios9i_part1.bin") || there("sd:/_nds/bios9i.bin")) && (there("sd:/_nds/bios7i_part1.bin") || there("sd:/_nds/bios7i.bin"));
	if (there("sd:/_nds/nds-bootstrap/softResetParams.bin")) {
		u32 first = 0;
		f.gameAgain = head("sd:/_nds/nds-bootstrap/softResetParams.bin", &first, 4, 4) < 0 || first != 0xFFFFFFFF;
	}
	f.saveAway = startSaveAway(settings, f.settingsBytes, isThere);
	f.cardIn = !(REG_SCFG_MC & BIT(0));
	f.lidClosed = (keysHeld() & KEY_LID) != 0;
	const int length = head(MENU, header, sizeof header, sizeof header);
	f.menu = header;
	f.menuBytes = length < 0 ? 0 : length;
	const int why = startByFiles(&f);
	if (!why) intros = startIntros(settings, f.settingsBytes);
	porchMay = startPorchThrough(&f);
	return why;
}

// The power chip's register 0x71 is 1 once the DSi logo has been shown since power-on (title program). It counts as shown now:
// the logo and its sound would come at the first way back through the title program otherwise.
#ifdef START_TITLE
// Here the title program itself asks: it has its own way to the power chip, and it has shown the logo already if somebody wants it.
static bool logoWasShown(void) { return true; }
static void logoIsShown(void) {
	fifoSendValue32(FIFO_USER_04, 10);
	swiWaitForVBlank();
	swiWaitForVBlank();
}
#else
static bool logoWasShown(void) {
	*(vu32 *)0x0CFFFD0C = 0x3F474F4C;	// 'LOG?'
	for (int i = 0; i < 30 && *(vu32 *)0x0CFFFD0C == 0x3F474F4C; i++) swiWaitForVBlank();
	const u32 answer = *(vu32 *)0x0CFFFD0C;
	*(vu32 *)0x0CFFFD0C = 0;
	return answer == 0x101;
}
static void logoIsShown(void) {
	*(vu32 *)0x0CFFFD0C = 0x4F474F4C;	// 'LOGO'
	for (int i = 0; i < 30 && *(vu32 *)0x0CFFFD0C; i++) swiWaitForVBlank();	// no answer: then it comes later
}
#endif

#if defined(START_PICTURE) && !defined(START_TITLE)
#define TITLE "sd:/_nds/TWiLightMenu/main.srldr"
static bool openProgram(const char *path, u32 cluster);
// A new card: the title program makes what is missing, and the porch goes on through it (title/arm9/source/startPorch.cpp). It opens the
// menu then with this same file, which finds nothing missing any more. The menu's header is not needed for it: its place serves twice.
static struct stat titleSt;
static bool throughReady(void) {
	return porchMay && stat(TITLE, &titleSt) == 0 && startPictureWhole() && head(TITLE, header, sizeof header, sizeof header) > 0
		&& startHandRoom(header) && startHandInto((u32 *)menuhelper_bin, menuhelper_bin_size, header, START_HAND_SCENE);
}
static void throughGo(const StartMark &mark) {
	startPictureShow(mark.scene, mark.theme, mark.length);
	START_PICTURE_MARK[0] = START_THROUGH_WORD;
	START_PICTURE_MARK[1] = ~START_THROUGH_WORD;
	openProgram(TITLE, titleSt.st_ino);
	START_PICTURE_MARK[0] = START_PICTURE_MARK[1] = 0;	// it could not be opened: as ever, out of black
	DMA0_CR = 0;
}
#endif

// The menu tree's own helper: it leaves the palettes and the display as they are, so that a picture can stay on
static bool openProgram(const char *path, u32 cluster) {
	const char *argv[1] = { path };
	installBootStub(true, true, false);	// flushes the cache too
	return runNds(menuhelper_bin, menuhelper_bin_size, cluster, true, false, false, path, 1, argv, false, false, true, true, true, false, -1) == 0;
}

// Requests in the first 16 KB of main memory. Nobody leaves one for boot.nds: who asks for a game or a page names main.srldr or
// the menu itself. What stands here is of the session before, whole after a reset (a tap on POWER in most programs), whole or
// in parts after the power was off for seconds. main.srldr would obey it too: start the last game (bits 3 and 4 of the reboot
// word), pass on a Switch (bit 5), leave out its logo and the last-run game (1 and 2). Bit 0, the console's logo was shown,
// is harmless and stays: only a console whose power chip cannot be asked goes by it.
static void leftovers(void) {
	*(vu32 *)0x02000000 &= BIT(0);
	homeCloseMarkClear((void *)0x02000000);
#ifdef START_PICTURE
	START_PICTURE_MARK[0] = START_PICTURE_MARK[1] = 0;	// a scene that was cut off
#endif
	DC_FlushRange((void *)0x02000000, 0x400);		// the next program's loader reads memory, not our cache
}

void startDirect(void) {
	seen.word = *(vu32 *)0x02000000;
	seen.reset = *(vu32 *)0x02000004;
	seen.slot = REG_SCFG_MC;
	leftovers();
	StartSeesMark m = {};
	m.markThere = markRead(&m.mark);
#ifndef START_TITLE
	// The start that did not arrive was the other version's, and that one has just been taken away: this one has arrived before. It counts,
	// and if this start does not arrive either, the next one goes by the title program.
	if (m.markThere && m.mark.state == START_TRYING && porchWentBack()) {
		m.mark.state = START_ARRIVED;
		if (m.mark.failed < 255) ++m.mark.failed;
	}
#endif

	// First the answer. Nothing else has been changed until it is known.
	const int mark = startByMark(&m);
	const int console = byConsole();
	int why = startWhyBoth(mark, console);
	if (!why) why = byFiles();
#ifndef START_TITLE				// it has just tried to set it
	if (!why && mark == START_WHY_FRESH) {	// once a kit
		const int bytes = head("sd:/_nds/nds-bootstrap.ini", settings, sizeof settings, 1);
		if (bytes > SETTINGS_MAX || startDonorMissing(settings, bytes)) why = START_WHY_NO_LOADER;
	}
#endif
	if (!why) why = byConsole();		// a key pressed meanwhile
	struct stat st;
	if (!why && stat(MENU, &st) < 0) why = START_WHY_NOT_MENU;
#ifdef START_PICTURE
	const bool dsi = !why && intros.dsi && !logoWasShown();		// once from power-on, as TWiLight has it
	if (dsi && !startIntroThere(&intros, !(REG_SCFG_MC & BIT(0)))) why = START_WHY_INTRO;
	bool scene = !why && intros.porch && startPictureWhole() && startHandRoom(header);	// if not: the same start, without it
	if (scene) scene = startHandInto((u32 *)menuhelper_bin, menuhelper_bin_size, header, START_HAND_SCENE, intros.music != 0);
	const bool calm = !why && !scene && startHandInto((u32 *)menuhelper_bin, menuhelper_bin_size, header, START_HAND_CALM);
#else
	const bool scene = false, calm = false;
#endif
#ifdef START_HAND
	if (!why && !scene && !calm && !startHandInto((u32 *)menuhelper_bin, menuhelper_bin_size, header)) why = START_WHY_NOT_MENU;
#endif

	why = startWhyBoth(mark, why);
#if defined(START_PICTURE) && !defined(START_TITLE)
	bool through = why == START_WHY_FRESH && !console && startThroughOnce(&m.mark) && throughReady();
#else
	bool through = false;
#endif
	// Then the mark: a direct start that hangs from here on is known to the next start.
	if (m.markThere) {
		StartMark after = startMarkAfter(m.mark, why);
#ifdef START_PICTURE
		if (scene || through) after.scene = m.mark.scene = startWaitRuns() ? startWaitNumber() : startPictureNumber(after.scene);
#endif
		seen.why = why;
		seen.scene = scene;
		startSeenPut(sector + START_MARK_BYTES, seen);
#ifdef START_PICTURE
		startScreensPut(sector + START_MARK_BYTES, startFound);
#endif
		if (!markWrite(after)) {
			if (!why) why = START_WHY_NOT_WRITTEN;
			through = false;		// the next start would not know that this one went that way
		}
	}
	char line[80];				// for an emulator
	snprintf(line, sizeof line, "start: %s\n", startWhyText(why));
	nocashMessage(line);
#if defined(START_PICTURE) && !defined(START_TITLE)
	if (through) throughGo(m.mark);
#endif
#ifdef START_PICTURE
	if (why) {					// so does the title program begin
		startWaitEnd();
		screensToBlack();
	}
#endif
	if (why) return;

#ifdef START_PICTURE
	// Without the scene both screens go over into the menu's own ground, and the menu comes out of that, as after Home's Close.
	// Not known yet: they stay as they are, black, or the logo's white.
	const bool known = (m.mark.ground[0] & m.mark.ground[1]) >> 15;
	const u16 other = dsi && !scene ? 0x7FFF : 0;
	const u16 ground[2] = {(u16)(known ? m.mark.ground[0] & 0x7FFF : other), (u16)(known ? m.mark.ground[1] & 0x7FFF : other)};
	const u16 after = scene ? 0 : 0x7FFF;		// the lamp comes up out of black, a menu without colours out of white
	const bool stands = dsi && startIntroShow(calm ? ground[0] : after, calm ? ground[1] : after, calm);
#endif
	logoIsShown();

	// What the title program leaves in memory for the menu (title/arm9/source/main.cpp, titleMode)
	*(vu32 *)0x02FFFDFC = 0;		// no place of the console's settings for games
	*(vu32 *)0x02000000 = BIT(0);		// the reboot word
	*(vu32 *)0x02000004 = 0x54455352;	// 'RSET'

#ifdef START_PICTURE
	if (scene) startPictureShow(m.mark.scene, m.mark.theme, m.mark.length);
	if (calm) startHandCalm(ground[0], ground[1], stands ? START_CALM_PICTURE : dsi ? START_CALM_THERE : START_CALM_BLACK);
	if (scene || calm) {				// with the scene too: a menu that does not know this one (PORCH_WORD) comes out of its own ground, not out of white
		homeCloseMarkSet((void *)0x02000000);
		homeClosePaperSet((u8 *)0x02000000 + HOME_CLOSE_OFFSET, ground);
		homeCloseIsPowerOn((u8 *)0x02000000 + HOME_CLOSE_OFFSET);
	}
	if (!scene && !calm && !dsi) screensToWhite();	// as the menu begins without them
#endif

	openProgram(MENU, st.st_ino);
}

// Not there, or there but cut short: its own header and the card's table are asked, nothing else of it is read. Everything the card only
// would not say is as ever (MENU_THERE).
static int menuFile(void) {
	struct stat st;
	errno = 0;
	if (stat(MENU, &st) != 0) return errno == ENOENT ? MENU_MISSING : MENU_THERE;
	FILE *f = fopen(MENU, "rb");
	if (!f) return MENU_THERE;
	const uint32_t got = fread(header, 1, sizeof header, f);
	const bool deaf = ferror(f);
	const bool early = fseek(f, 0, SEEK_END) != 0;	// the card's table has fewer clusters than the length needs
	fclose(f);
	return !deaf && (early || startMenuCut(header, got, st.st_size)) ? MENU_CUT : MENU_THERE;
}

int startMenuMissing(void) {
	const int is = menuFile();
	if (is == MENU_THERE || menuFile() != is) return MENU_THERE;		// asked twice, one answer
	int bytes = head("sd:/_nds/TWiLightMenu/settings.ini", settings, sizeof settings, 1), value, look;
	if (bytes < 0 || bytes > SETTINGS_MAX) bytes = 0;	// none: this menu is TWiLight's own first choice
	if (!startSetting(settings, bytes, "THEME", &look)) look = 0;
	if (look == 2 || look == 3 || look == 6) return MENU_THERE;	// another look, another file (title: loadROMselect)
	if (look && startSetting(settings, bytes, "SHOW_MAIN_MENU", &value) && value) return MENU_THERE;	// with Porchlight it does not count
	if (startSetting(settings, bytes, "AUTORUNGAME", &value) && value) return MENU_THERE;	// the last game first
	if (startSetting(settings, bytes, "AUTORUNSLOT1", &value) && value && REG_SCFG_MC != 0x11) return MENU_THERE;	// the game card first, if one is in
	scanKeys();
	return keysHeld() & START_KEYS ? MENU_THERE : is;
}
