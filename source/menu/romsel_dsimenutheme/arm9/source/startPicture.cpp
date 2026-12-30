#if defined(START_PICTURE) && !defined(HOME_GUEST)
#ifdef NAV_TEST_SLOW                            // test images
#define START_PICTURE_TRACE
#endif
#include "startPicture.h"
#include "start_picture.h"
#include "navHudLayer.h"
#include "homePaper.h"
#include "graphics/ThemeTextures.h"
#include "graphics/themePackIo.h"
#include "graphics/draw2d.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include <algorithm>
#include <malloc.h>
#include <stdio.h>
#include "porchClick.h"
#include "mothSounds.h"
#include "startAir.h"

#define PALETTES ((u16 *)0x05000000)            // the real ones
#define SPRITES  ((u16 *)0x07000000)
#define UPPER    ((u16 *)0x06200000)
extern int screenBrightness, fadeDelay;         // graphics.cpp

bool startPictureUp = false;
bool startPictureCame = false;
u16 *startPalettes = PALETTES, *startOam = SPRITES, *startTop = UPPER;
vu8 *startIo[2] = {(vu8 *)0x04000000, (vu8 *)0x04001000};

struct Own { u16 palettes[1024], oam[1024]; u32 io[2][28]; };       // the menu's
struct Kept : Own {                             // lent for the time of the start
	Own left;                               // as they were when the screens went over to the menu
	s16 click[ClickCount];
};
static Kept *kept;
static void *scene;
static PorchHand hand;
static PorchTouch touched;
static u32 lastTheme, lastPull, lastFly;        // what the last start left (startPictureLearnt): its theme, how long the pull has to wait and then the camera
static bool done[2];
static bool laid;                               // the scene is over, its last colours are on
bool startPictureBase = true;                   // the scene has the lower screen's memory
static void lay(void), leave(void);

#ifdef START_PICTURE_TRACE
// A line for an emulator (homeGuestVideo.h names the port). The buffer has to lie in main memory.
static void tell(char *line) {
	DC_FlushRange((void *)((u32)line & ~31), 288);
	*(vu32 *)0x04FFFA10 = (u32)line;
}
#define TELL(...) do { static char line[96] ALIGN(32); sniprintf(line, sizeof(line), "T9 PORCH " __VA_ARGS__); tell(line); } while (0)
#else
#define TELL(...)
#endif
#ifdef START_PICTURE_TRACE
static u16 turns[480][3];                       // measuring: the line each turn of the handler began at, the line the scene was done, the line all of it was done
#define TURN(k, line) if (turn < 480) turns[turn][k] = line
#else
#define TURN(k, line) (void)(line)
#endif
static volatile int turn;
u64 navMonotonicMs(void);                       // navTrace.cpp: a clock that runs from the program's first moment
static int refreshes(void) { return (int)(navMonotonicMs() * 598261 / 10000000); }
static int began = -1, nearly, asked = -1;      // in refreshes(): when the theme began, when the menu was nearly there, when the page was ready
static int waits;                               // turns since then
enum { LastLine = 235 };                        // a turn that begins later does not end within the blank
static int skipped;                             // turns in a row that came too late for the blank
static int clicked = -100;                      // when the click began
static volatile int clickTurn;                  // the turn the click is asked for, when the pull waits
static volatile int pullTurn, flyTurn;          // the turn the chain is pulled, the turn the camera sets out
static volatile bool cut;                       // it was not seen to its end
bool startPictureCut(void) { return cut; }

#ifdef START_PICTURE_TRACE
static void turnsWrite(void) {
	static char line[192] ALIGN(32);
	for (int i = 0; i < turn && i < 480; i += 8) {
		int n = sniprintf(line, sizeof(line), "T9 PORCH turns %d:", i);
		for (int j = i; j < i + 8 && j < turn && j < 480; j++) n += sniprintf(line + n, sizeof(line) - n, " %d-%d-%d", turns[j][0], turns[j][1], turns[j][2]);
		sniprintf(line + n, sizeof(line) - n, "\n");
		tell(line);
	}
}
#endif

void startPictureStop(void) {
	if (!startPictureMarked()) return;
	while (REG_VCOUNT != 192);
	for (int i = 0; i < 3; i++) ((vu32 *)0x040000B0)[3 * i + 2] = 0;       // a transfer for the lines
}

bool startPictureBack(void) {
	if (!startPictureMarked()) return false;
	START_PICTURE_MARK[0] = START_PICTURE_MARK[1] = 0;
	startPictureBanks();
	hand = PORCH_HAND->h;
	touched = PORCH_HAND->touch;
	if (PORCH_HAND->touchWord == TOUCH_WORD) porchCame(&touched);           // the string and the moth go on as the pen left them
	lastTheme = PORCH_HAND->theme;
	lastPull = PORCH_HAND->length & 127;
	lastFly = PORCH_HAND->length >> 7 & 511;
	porchStand(&hand);
	return startPictureCame = startPictureUp = true;
}

static void both(void) { if (startPictureUp) { startPictureShow(); startPictureNext(); } }       // until the menu's own handler is there

static void clickerBegins(void);

bool startPictureVram(void) {
	if (!startPictureUp) return false;
	kept = (Kept *)memalign(32, sizeof(Kept));
	scene = memalign(32, porchBytes);
#ifdef START_PICTURE_NO_ROOM
	free(scene);                    // a test
	scene = nullptr;
#endif
	if (!kept || !scene) {          // then without it, from here on as in any other start
		free(kept);
		free(scene);
		kept = nullptr;
		startPictureUp = startPictureBase = false;
		*(vu16 *)0x0400006C = *(vu16 *)0x0400106C = 0x401F;       // white, as any other start (homePaper.c)
		((vu32 *)0x040000B0)[2] = 0;
		for (int e = 0; e < 2; e++) {
			vu32 *const io = (vu32 *)(0x04000000 + 0x1000 * e);
			io[0] = 0x10000;
			for (int i = 2; i < 22; i++) io[i] = 0;
		}
		toncset((void *)PORCH_PLACE, 0, PORCH_ALL_BYTES);
		return false;
	}
	toncset(kept, 0, sizeof(Kept));
	toncset(scene, 0, porchBytes);
	for (int i = 0; i < 1024; i += 4) kept->oam[i] = ATTR0_DISABLED;
	porchMemory(scene);
	porchGoOn(&hand.start, hand.at, 0x7FFF, 0x7FFF);
	startPalettes = kept->palettes;
	startOam = kept->oam;
	startTop = (u16 *)0x06840000;           // block C, not on a screen yet
	for (int e = 0; e < 2; e++) startIo[e] = (vu8 *)kept->io[e];
	irqSet(IRQ_VBLANK, both);
	irqEnable(IRQ_VBLANK);
	tonccpy(kept->click, PORCH_HEAD->click, sizeof(kept->click));
	startAirTake((const void *)PORCH_AIR);
	toncset((void *)PORCH_PLACE, 0, PORCH_ALL_BYTES);               // main memory is as empty as ever
	VRAM_A_CR = VRAM_C_CR = VRAM_E_CR = VRAM_F_CR = VRAM_G_CR = VRAM_ENABLE;
	toncset((void *)0x06800000, 0, 0x20000);                          // A
	toncset((void *)0x06840000, 0, 0x20000);                          // C
	toncset((void *)0x06880000, 0, 0x18000);                          // E, F, G
	while (!turn);                                                    // until then the lines come from here
	toncset((void *)0x06020000, 0, 0x10000);                          // D but for the scene's layers
	toncset((void *)0x0603C000, 0, 0x4000);
	clickerBegins();
	return true;
}

// THE PLAYER GOES ON: a key, or a tap on the lower screen that neither the moth nor the string took for itself. Each one is the next step: the light, the camera to the
// moon, and there quickly. Two at once are two steps. Nobody presses: it all goes its own way. The camera can not set out before the colours it flies into are known.
static int steps;                               // so many are asked for
static volatile bool tapped, lamp;              // lamp: the player has it on, before its time
static void goesOn(bool press) {
	if (press) steps = std::max(steps, porchFlown() >= 0 ? 2 : porchLit() >= 0 ? 1 : 0) + 1;
	if (steps > 0 && !lamp && porchLit() < 0) {
		lamp = true;
		if (!pullTurn || pullTurn > turn) { porchNow(); pullTurn = turn; clickTurn = turn + 1; }
	}
	if (steps > 1 && done[StartFly] && porchLit() >= 0) porchQuick();
	if (steps > 2 && porchFlown() >= 0) porchRush();
}

// First in the blank: the picture that is ready goes on. The menu's own work comes next: some of it only counts early in
// the blank (navTransitionVBlank), and the start waits for it.
void startPictureShow(void) {
	const u16 at = REG_VCOUNT;
	// Interrupts can be held for longer than the blank (d2PanelPrepare does), and then this turn comes in the middle of a picture.
	// Its registers written there would begin the turned layers again from their top. The picture that stands goes on instead: its
	// lines are there three times (porch.c), so for two turns in a row at the most.
	if ((at < 192 || at > LastLine) && skipped < 2) { skipped++; return; }
	skipped = 0;
	if (laid) { leave(); return; }
	porchShow();
	const bool over = porchOver(), key = ~REG_KEYINPUT & 0x3FF;
	static bool held = true;
	goesOn((key && !held) || tapped);
	held = key; tapped = false;
	if (asked >= 0 && (over || ++waits >= 200)) { cut = !over; lay(); }     // 132 are the most it needs from the pull on
	TURN(0, at);
	TURN(1, REG_VCOUNT);
}

static volatile u8 chirp;                       // the moth has answered (porchChirp)
static volatile bool penIn;                     // the pen is down since the scene: read here at every refresh of it, for the row's loop may come only after it
static volatile u8 snap, back;                  // the player's hand on the string: how loud it clicks, how loud it runs back

// Last: the next picture. The pen is read here, once a refresh; the chain has it one refresh later.
void startPictureNext(void) {
	TouchData pen;
	const bool down = penIn = touchRead(&pen);
	if (laid || skipped) return;
	if (flyTurn && turn == flyTurn) porchFly();
	porchPen(down, pen.px, pen.py);
	porchNext();
	int runs;
	const int loud = porchSounds(&runs);
	if (loud) snap = loud;
	if (runs) back = runs;
	const int says = porchChirp();
	if (says) chirp = says;
	static int penAt; static bool penWas, theirs;                  // theirs: the moth answered, or the string clicked
	if (down && !penWas) { penAt = turn; theirs = false; }
	theirs |= says || loud;
	if (!down && penWas && !theirs && turn - penAt < 16) tapped = true;
	penWas = down;
	TURN(2, REG_VCOUNT);
	turn++;
}

// The menu's own sounds are read later than this. The recording begins at the second blank after the next one, with the pull.
static void click(void) {
	if (!startPictureUp || laid || ms().dsiMusic == 0) return;        // skipped; or the menu has no music either
	const int lines = (192 - REG_VCOUNT + 263) % 263 + 2 * 263, passed = ClickLead - lines * ClickRate / 15734;
	const int from = passed < 0 ? 0 : passed & ~1;
	DC_FlushRange(kept->click, sizeof(kept->click));
	clicked = refreshes();
	soundInit();
	soundPowerOn();
	soundSetMixerVolume(127);
	soundPreparePcm(15 | SOUND_START, 2047, 64, soundTimerFromHz(ClickRate), SoundMode_OneShot, SoundFmt_Pcm16, kept->click + from, 0, (ClickCount - from) / 2);
}

// The same recording in its two halves, for a string that somebody pulls: the snap, and the chain running back when it is let go.
// Heard with the picture that shows it.
enum { SnapAt = 3610, BackAt = 5248 };          // samples of the recording (porchClick.h)
static void part(int channel, int from, int to, int loud) {
	soundPreparePcm(channel | SOUND_START, loud * 2047 / 127, 64, soundTimerFromHz(ClickRate * (663 + loud) / 790), SoundMode_OneShot, SoundFmt_Pcm16, kept->click + from, 0, (to - from) / 2);
	clicked = refreshes();
}

static int clicker(void *) {                    // in a thread of its own: the main one reads the theme meanwhile
	bool ready = false;
	while (startPictureUp && !laid) {
		threadWaitForVBlank();
		if (!startPictureUp || laid) break;
		if (clickTurn && turn >= clickTurn) { clickTurn = 0; if (!porchTaken()) click(); }
		const int s = snap, b = back, c = chirp;
		snap = back = chirp = 0;
		if ((!s && !b && !c) || ms().dsiMusic == 0) continue;
		if (!ready) {
			ready = true;
			DC_FlushRange(kept->click, sizeof(kept->click));
			DC_FlushRange(MothTap, sizeof(MothTap));
			DC_FlushRange(MothSleep, sizeof(MothSleep));
			soundInit();
			soundPowerOn();
			soundSetMixerVolume(127);
		}
		if (s) part(15, SnapAt, BackAt, s);
		if (b && !s) part(15, BackAt, ClickCount, b);              // the snap is over by then
		if (c) {                                                    // two channels in turn: a quick second one does not cut the first
			static u8 turnabout;
			const int channel = (turnabout ^= 1) ? 10 : 9;
			if (c == 5) soundPreparePcm(channel | SOUND_START, MothSleepVolume[0], 64, MothSleepTimer[0], SoundMode_OneShot, SoundFmt_ImaAdpcm, MothSleep, 0, MothSleepWords);
			else soundPreparePcm(channel | SOUND_START, MothTapVolume[c - 1], 64, MothTapTimer[c - 1], SoundMode_OneShot, SoundFmt_ImaAdpcm, MothTap, 0, MothTapWords);
		}
	}
	return 0;
}
static void clickerBegins(void) {
	static Thread one;
	static u8 stack[2048] ALIGN(8);
	threadPrepare(&one, clicker, nullptr, &stack[sizeof stack], MAIN_THREAD_PRIO - 1);
	threadStart(&one);
}

// The film: 136 refreshes from the pull to the first page, 39 of them for the camera's way to the moon. The last start with this
// theme says when that page will come: the pull waits for it, and then the camera, for a theme that takes long to its page.
// Not known, or it comes sooner: nothing waits for anything here.
enum { PullLeads = 136, FlyLeads = 39, WaitMost = 120 };
static u16 theme;                               // a sum of its name

// Brightness also advances the picture from VBlank. Only a main-thread
// caller may play the immediate click, since soundInit can wait for ARM7.
static bool advancePicture(int step) {
	if (done[step]) return false;
	done[step] = true;
	if (step == StartPull) {                        // every start of the menu measures this, for the next one with the scene
		theme = 8 + ms().theme;                 // 7: marks from before lastPull and lastFly, whose number means something else
		for (const char c : ms().dsi_theme) theme = theme * 31 + c;
		began = refreshes();
	} else nearly = refreshes();
	if (!startPictureUp) return false;
	if (step == StartPull) {
		const int wait = theme == lastTheme ? std::min((int)lastPull, (int)WaitMost) : 0;
		const int irq = enterCriticalSection();
		const bool on = lamp;                   // the player was first
		if (!on) { pullTurn = turn + wait; porchPull(1 + wait); if (wait) clickTurn = pullTurn; }
		leaveCriticalSection(irq);
		TELL("pull at %d wait %d theme %04x last %04x %lu %lu\n", porchAt(), wait, theme, (unsigned)lastTheme, lastPull, lastFly);
		return !on && !wait && asked < 0 && !porchTaken();
	} else {
		u16 two[2];
		if (!tex().ground(two)) two[0] = two[1] = 0x7FFF;
		const int irq = enterCriticalSection();
		porchGround(two[0], two[1]);
		hand.at = two[0] | two[1] << 16;
		flyTurn = turn + (theme == lastTheme ? lastFly : 0);
		if (flyTurn == turn) porchFly();
		leaveCriticalSection(irq);
		TELL("fly at %d wait %d ground %04x %04x\n", porchAt(), flyTurn - turn, two[0], two[1]);
	}
	return false;
}

void startPictureOnWay(int step) {
	if (advancePicture(step)) click();
}

void startPictureLearnt(u16 *sum, u16 *waits) {
	if (began < 0 || asked <= began) return;
	*sum = theme;
	// A start that decoded the theme and found it as the last one had took longer than the next will, which takes it prepared.
	const int pull = themePackLastLoad.mode == 1 && themePackLastLoad.why == ThemePackSame ? 0 : std::max(0, std::min(asked - began - PullLeads, (int)WaitMost)), fly = nearly ? std::max(0, std::min(asked - nearly - FlyLeads, 511)) : 0;
	*waits = pull | fly << 7;
}

static u16 two[2];                              // the ground's colours, upper and lower

// It is over, or a key was pressed: both screens in the ground's colours, as the last picture is. Under them what takes longer
// than a blank: the menu's picture of the page, from main memory, and its second text page.
static void lay(void) {
	((vu32 *)0x040000B0)[2] = 0;            // channel 0, the lines'
	for (int e = 0; e < 2; e++) {           // the real registers: their names mean the menu's copies here
		*(vu32 *)(0x04000000 + 0x1000 * e) = 0x10000;
		*(vu16 *)(0x04000050 + 0x1000 * e) = 0;
		*(vu16 *)(0x0400006C + 0x1000 * e) = 0;
	}
	two[0] = (u16)hand.at;
	two[1] = (u16)((u32)hand.at >> 16);
	PALETTES[0] = two[1];
	PALETTES[512] = two[0];
	laid = true;
	startPictureBase = false;
	d2BaseStand();
	toncset((void *)0x06030000, 0, 0xC040);
	TELL("leave 1 line %d\n", REG_VCOUNT);
}

// From here on the names mean the real registers and tables.
static void real(void) {
	startPictureUp = laid = startPictureBase = false;
	startPalettes = PALETTES;
	startOam = SPRITES;
	startTop = UPPER;
	for (int e = 0; e < 2; e++) startIo[e] = (vu8 *)(0x04000000 + 0x1000 * e);
}

// A blank later the menu's own is on, and comes out of those colours.
static void leave(void) {
	real();
	homePaperGround(two, kept->palettes);
	tonccpy(PALETTES, kept->palettes, sizeof(kept->palettes));
	tonccpy(SPRITES, kept->oam, sizeof(kept->oam));
	for (int e = 0; e < 2; e++) {
		for (int i = 2; i < 22; i++) ((vu32 *)startIo[e])[i] = kept->io[e][i];
		*(vu32 *)startIo[e] = kept->io[e][0];
	}
	homePaperCover();
	VRAM_C_CR = VRAM_ENABLE | VRAM_C_SUB_BG_0x06200000;
#if QUICK_SWAP
	VRAM_H_CR = VRAM_ENABLE;                // (draw2d.cpp StoreAt)
#else
	VRAM_H_CR = VRAM_ENABLE | VRAM_H_SUB_BG_EXT_PALETTE;
#endif
	tex().topLayer();
	hudLayerInit();
	screenBrightness = 16;                  // the fade begins with this very blank
	fadeDelay = 0;
	tonccpy(&kept->left, static_cast<Own *>(kept), sizeof(Own));
	TELL("leave 2 line %d\n", REG_VCOUNT);
}

// leave() may come in the middle of a write of the main thread, which then ends in the copies. That thread, a moment later: what the
// copies got since then goes to the real place, unless something newer is there already.
static void late(void) {
	int n = 0;
	for (int i = 0; i < 1024; i++) {
		if (kept->palettes[i] != kept->left.palettes[i] && PALETTES[i] == kept->left.palettes[i]) PALETTES[i] = kept->palettes[i], n++;
		if (kept->oam[i] != kept->left.oam[i] && SPRITES[i] == kept->left.oam[i]) SPRITES[i] = kept->oam[i], n++;
	}
	for (int e = 0; e < 2; e++) for (int i = 0; i < 22; i++) {
		vu32 *const io = (vu32 *)startIo[e] + i;
		const bool read = i == 0 || i == 2 || i == 3;           // the others cannot be read back
		if (i != 1 && kept->io[e][i] != kept->left.io[e][i] && (!read || *io == kept->left.io[e][i])) *io = kept->io[e][i], n++;
	}
	if (n) TELL("late %d\n", n);
}

// Error pages. The crash screen and the one for no memory come here too: no heap, no other thread, interrupts held or not.
void startPictureOff(void) {
	if (!startPictureUp) return;
	const int irq = enterCriticalSection();
	cut = true;
	real();
	((vu32 *)0x040000B0)[2] = 0;            // the lines'
	for (int e = 0; e < 2; e++) {
		vu32 *const io = (vu32 *)startIo[e];
		io[0] = 0x10000;
		for (int i = 2; i < 22; i++) io[i] = 0;
		*(vu16 *)(startIo[e] + 0x6C) = 0;
		PALETTES[512 * e] = 0;
	}
	leaveCriticalSection(irq);
}
void startPictureOver(void) {
	if (!startPictureUp) return;
	startPictureOnWay(StartPull);
	startPictureOnWay(StartFly);
	const int irq = enterCriticalSection();
	while (REG_VCOUNT != 192);
	if (!laid) { cut = true; lay(); }
	leave();
	screenBrightness = 0;
	for (int e = 0; e < 2; e++) *(vu16 *)(startIo[e] + 0x6C) = 0;
	leaveCriticalSection(irq);
}

// SetBrightness(). 17 and less: the menu's page is ready and would begin to show.
bool startPictureStays(int, int bright) {
	const bool ready = bright <= 17 && bright >= -17;
	if (!startPictureUp) {
		if (ready && asked < 0 && began >= 0) asked = refreshes();
		return false;
	}
	if (!ready) return true;
	if (asked < 0) {
		asked = refreshes();
		advancePicture(StartPull);                             // both long done, as a rule
		advancePicture(StartFly);
		porchNow();
		if (pullTurn > turn) pullTurn = clickTurn = turn;          // the click comes with it
		porchFly();
		TELL("ready at %d, %d after the theme began\n", porchAt(), asked - began);
	}
	screenBrightness = 17;                                            // it waits
	return true;
}

// A pen that plays in the scene does nothing in the menu, until it has been up.
bool startPictureHasPen(void) {
	if (startPictureUp) return true;
	TouchData pen;
	if (!touchRead(&pen)) penIn = false;
	return penIn;
}

// THE HURRY GOES NO FURTHER: who taps through the scene taps once or twice more than it takes, and the first game would start. The button it was done with (or the
// pen) is not the menu's until it has been up for half a second; a second and a half after the scene it is in any case. Every other button is the menu's at once.
static unsigned hurried;
unsigned startPictureMash(unsigned keys) {      // once a refresh: the pad for the menu
	static u8 up, since;
	if (startPictureUp) { if (steps) hurried |= keys; }
	else if (hurried) {
		up = keys & hurried ? 0 : up + 1;
		if (since < 90) since++;
		if (up >= 30 || (up && since >= 90)) hurried = 0;
	}
	return keys & ~hurried;
}
unsigned startPictureHurried(void) { return hurried; }

// Main thread: memory back, and what was measured.
void startPictureAfter(void) {
	if (startPictureUp || !kept) return;
	late();
#if QUICK_SWAP
	d2StoreAside();
#endif
	if (refreshes() - clicked < 20) soundKill(15);                    // it reads from there; skipped, it is silent at once
	free(kept);
	free(scene);
	kept = nullptr;
#ifdef START_PICTURE_TRACE
	turnsWrite();
#endif
}
#endif
