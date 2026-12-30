// The porch while the card is at work. See startWait.h; what it can show meanwhile: porch.h (porchWaits, porchLight, porchLine).
#ifdef START_PICTURE
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include "start_picture.h"
#include "startPicture.h"
#include "startLetters.h"
#include "startWait.h"

enum { Second = 60, Settled = 467, LineX = 24, LineY = 11, Colour = 7 };
static volatile bool runs, steps;		// the scene is there; it is moved from here
static bool lit;				// all of the word but its last letter
static bool working;			// nobody knows yet when it is through
static int number, since;
static u32 field[2][64 * 8 * 4];	// four sprites of 64 x 64
static int turn;
static char said[48];

static void lay(u32 *f, int x, int top, const char *words, u32 colour) {
	for (; *words; words++) {
		const u8 c = *words;
		const auto &l = letters[c >= ' ' && c <= '~' ? c - ' ' : c == START_A[0] ? 95 : c == START_B[0] ? 96 : 0];
		if (x + l.wide > 256) break;
		for (int r = 0; r < LetterRows && top + r < 64; r++) for (int k = 0; k < l.wide; k++) if (l.row[r] >> k & 1) {
			const int px = x + k, y = top + r;
			f[(px >> 6) * 512 + (y >> 3) * 64 + (px >> 3 & 7) * 8 + (y & 7)] |= colour << 4 * (px & 7);
		}
		x += l.wide;
	}
}
static int wide(const char *words) {
	int x = 0;
	for (; *words; words++) x += letters[(u8)*words >= ' ' ? *words - ' ' : *words == START_A[0] ? 95 : 96].wide;
	return x;
}
static void say(const char *words) {
	u32 *const f = field[turn ^= 1];
	memset(f, 0, sizeof field[0]);
	lay(f, LineX, LineY, words, Colour);
	PORCH_HEAD->line(f, PORCH_STAYS);
}

#ifdef START_WAIT_LOG
// For an emulator: how many lines a step takes, once a second.
static void measured(u32 from) {
	static u32 most, all, count;
	const u32 now = REG_VCOUNT, took = (now + 263 - from) % 263;
	if (took > most) most = took;
	all += took;
	if (++count < 60) return;
	char line[64];
	snprintf(line, sizeof line, "T9 WAIT step %lu of 263 lines, at most %lu\n", (unsigned long)(all / count), (unsigned long)most);
	nocashMessage(line);
	most = all = count = 0;
}
#endif

static void tick(void) {
#ifdef START_WAIT_LOG
	const u32 from = REG_VCOUNT;
#endif
	if (REG_VCOUNT < 192 || REG_VCOUNT > 210) return;	// kept waiting: rather the same picture again than one that is written while it is shown
	PORCH_HEAD->step();
	since++;
	if (working && since == 20 * Second) say("Taking longer than usual");
	if (working && since == 60 * Second) say("Turn your DSi off and on to continue");
#ifdef START_WAIT_LOG
	measured(from);
#endif
}

bool startWaitRuns(void) { return runs; }
int startWaitNumber(void) { return number; }

static bool begun(int at) {
	if (runs || !startPictureWhole()) return false;
	number = startPictureNumber(0);
	startPictureSet(number, at);
	since = 0;
	working = true;
	return true;
}
static void goes(void) {
	irqSet(IRQ_VBLANK, tick);
	runs = steps = true;
	irqEnable(IRQ_VBLANK);
}

void startWaitBegin(void) {			// from the vertical blank's own interrupt too
	if (!begun(0)) return;
	PORCH_HEAD->waits(1 | 2, 0);
	goes();
}

static void soon(void) { if (++since == 91) startWaitBegin(); }
void startWaitSoon(void) {
	if (runs) return;
	since = 0;
	irqSet(IRQ_VBLANK, soon);
	irqEnable(IRQ_VBLANK);
}

void startWaitUpdate(const char *words, bool fetched) {
	if (steps && working && !strncmp(said, words, sizeof said - 1)) return;	// the card is looked at once more: nothing has changed for who waits
	if (!begun(Settled) && !runs) return;	// the porch was on before the restart too: the camera stands
	strncpy(said, words, sizeof said - 1);
	const int ime = enterCriticalSection();
	since = 0;
	working = true;
	if ((lit = fetched)) PORCH_HEAD->light(PORCH_FETCHED, 0);
	PORCH_HEAD->waits(1 | 2, 0);
	say(words);
	goes();
	leaveCriticalSection(ime);
}

void startWaitThrough(bool in) {
	if (!runs) return;
	const int ime = enterCriticalSection();
	const int now = PORCH_HEAD->waits(1, 0);
	working = false;
	PORCH_HEAD->line(field[turn], now + (in ? 62 : 30));
	if (in) PORCH_HEAD->light(PORCH_ALL, now + (lit ? 22 : 4));
	leaveCriticalSection(ime);
}

static void nothing(void) {}
void startWaitPage(const char *head, const char *first, const char *second, const char *key) {
	if (!begun(Settled) && !runs) {		// this program's own scene is not whole: the same words, plain
		irqSet(IRQ_VBLANK, nothing);
		irqEnable(IRQ_VBLANK);
		consoleDemoInit();
		setBrightness(3, 0);
		iprintf("\n %s\n\n %s\n %s\n\n %s%s", head, first, second, *key == START_A[0] ? "A" : *key ? "B" : "", *key ? key + 1 : "");
		return;
	}
	const int ime = enterCriticalSection();
	working = false;
	u32 *const f = field[turn ^= 1];
	memset(f, 0, sizeof field[0]);
	lay(f, LineX, LineY, head, Colour);
	lay(f, LineX, LineY + 14, first, Colour + 1);
	lay(f, LineX, LineY + 28, second, Colour + 1);
	lay(f, 240 - wide(key), 54, key, Colour);
	PORCH_HEAD->waits(1, 0);
	PORCH_HEAD->line(f, PORCH_PAGE);
	goes();
	leaveCriticalSection(ime);
}
void startWaitGoOn(void) {
	if (!runs) return;
	const int ime = enterCriticalSection();
	since = 0;
	working = true;
	PORCH_HEAD->line(0, 0);
	PORCH_HEAD->waits(1 | 2, 0);
	leaveCriticalSection(ime);
}

void startWaitStop(void) {
	if (!steps) return;
	irqDisable(IRQ_VBLANK);
	steps = false;
	const int now = PORCH_HEAD->waits(0, 0);
	if (working) PORCH_HEAD->line(0, 0);
	else PORCH_HEAD->waits(0, now + 38);	// as at every start by the time the menu has it
	working = false;
	PORCH_HEAD->keep();			// so it stands without a word a line, however long until the next step
}

void startWaitEnd(void) {
	if (!runs) return;
	startWaitStop();
	for (int i = 1; i <= 16; i++) {
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT != 192);
		REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x8000 | i;
	}
	DMA0_CR = 0;				// the scene's word a line
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	runs = false;
}
#endif
