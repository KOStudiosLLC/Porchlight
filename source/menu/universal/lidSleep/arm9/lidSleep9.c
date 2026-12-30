// The lid's real sleep, this processor's half (common/lidSleep.h has the order and the reasons).
#ifndef HOME_GUEST   // Home over a held game asks the loader (menuHomeLidSleep)
#include <nds.h>
#include <calico/nds/pm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "common/legacyFifoCompat.h"
#include "common/lidSleep.h"

#define ANSWER_MS 1000    // the ARM7 looks at the question once a refresh
#define AWAKE_MS 5000     // counted while awake only: this clock stands still with the console

static volatile u32 got;          // a bit for every kind of word that came
static volatile u32 words[8];     // the last one of each kind
static struct {                   // of the last sleep, for the note only
	time_t at;                    // when the card heard of it
	u64 off;                      // the screens' end
	u32 lit;                      // from there to the lights, in ms; the stop itself not counted (this clock stands with it). 0: the lights were not heard of
	u8 before, after;             // the battery
	bool dark;                    // it came as far as switching the screens off
} seen;
static bool never = false;        // this console cannot, or it went wrong with the screens off: not again in this session

static void onWord(void *user, u32 word) {
	(void)user;
	words[lidSleepKind(word)] = word;
	got |= 1u << lidSleepKind(word);
}
static u32 until(u32 kinds, u32 ms) {
	const u64 end = tickGetCount() + (u64)ticksFromUsec(1000) * ms;
	while (!(got & kinds)) {
		if (tickGetCount() >= end) return 0;
		threadSleep(500);
	}
	return got & kinds;
}
static void screens(bool on) {
	const int st = enterCriticalSection();   // the refresh's interrupt writes this register too
	if (on) REG_POWCNT |= POWCNT_LCD; else REG_POWCNT &= ~POWCNT_LCD;
	leaveCriticalSection(st);
}

enum { Ready = 1 << LidSleepReady, Not = 1 << LidSleepNot, Still = 1 << LidSleepStill, Awake = 1 << LidSleepAwake, Could = 1 << LidSleepCould };
// `yes`, or false with the reason in `sleep`.
static bool question(u32 word, u32 yes, LidSleep *sleep) {
	static bool listening = false;
	if (!listening) { pxiSetHandler((PxiChannel)LID_SLEEP_PXI_CHANNEL, onWord, NULL); listening = true; }
	got = 0;
	fifoSendValue32(FIFO_USER_02, word);
	const u32 came = until(yes | Not, ANSWER_MS);
	if (came & yes) return true;
	sleep->why = came ? lidSleepWhy(words[LidSleepNot]) : LidSleepWhySilent;
	sleep->power = came ? lidSleepPower(words[LidSleepNot]) : 0;
	if (sleep->why == LidSleepWhyConsole) never = true;
	return false;
}

bool lidSleepStop(LidSleep *sleep) {
	memset(sleep, 0, sizeof(*sleep));
	if (never || !question(LID_SLEEP_ASK, Ready, sleep)) return false;
	screens(false);
	seen.dark = true;
	seen.off = tickGetCount();
	fifoSendValue32(FIFO_USER_02, LID_SLEEP_OFF);
	u32 came;
	do {
		const int st = enterCriticalSection();   // the receive interrupt writes it too
		got &= ~Still;
		leaveCriticalSection(st);
		came = until(Awake | Not | Still, AWAKE_MS);
	} while (came == Still);
	if (!(came & Awake)) {
		sleep->why = came ? lidSleepWhy(words[LidSleepNot]) : LidSleepWhySilent;
		never = sleep->why != LidSleepWhyLate;
		sleep->power = came ? lidSleepPower(words[LidSleepNot]) : 0;
		sleep->stops = came ? lidSleepStops(words[LidSleepNot]) : 0;
		sleep->more = came ? lidSleepMore(words[LidSleepNot]) : 0;
		threadSleep(LID_OPEN_MS * 1000);   // the panels: off for a tenth of a second at least before they are on again
		screens(true);
		lidSleepLights();
		return false;
	}
	const u32 word = words[LidSleepAwake];
	sleep->slept = true;
	sleep->power = lidSleepPower(word);
	sleep->stops = lidSleepStops(word);
	sleep->more = lidSleepMore(word);
	sleep->cardGone = lidSleepCardGone(word);
	screens(true);
	return true;
}

void lidSleepLights(void) {
	got = 0;
	fifoSendValue32(FIFO_USER_02, LID_SLEEP_LIT);
	const bool lit = until(1u << LidSleepLit, ANSWER_MS);
	seen.lit = lit ? (u32)((tickGetCount() - seen.off) / ticksFromUsec(1000)) : 0;
	seen.after = lit ? lidSleepPower(words[LidSleepLit]) : 0;
}

const char *lidSleepWhyText(unsigned why) {
	static const char *const text[] = {"-", "this console", "radio on", "POWER held", "too late", "a light still on", "did not stop", "no answer"};
	return text[why & 7];
}

// ---- The note on the card ---------------------------------------------------------------------------------------------
// The last sixteen sleeps and refusals, a line each, written in place, so that one look at the card says what the lid did in everyday use. No line lies
// across two sectors. The newest has the highest number:
//   woke   5 00037 12-25 23:10:04 slept 8:12:04, lid; power 10 (0C = lights), wifi away, 1 stop, lit 182 ms, battery 0F>0B
//   ^what  ^wakings seen, up to LID_PROVEN     ^what ended it                ^its chip's switch   ^screens off to lights on, awake time only
#define NOTE "sd:/_nds/TWiLightMenu/extras/lid-sleep.txt"
enum { LINE = 128, LINES = 16 };
static struct {
	bool read;
	bool stuck;       // an earlier start went to sleep and never came back, before this console was proven
	bool open;        // the newest line may be written over: its sleep is not over yet, or never was one
	unsigned proven;
	u32 count;        // the newest line's number
} note;

static void noteRead(void) {
	note.read = true;
	FILE *f = fopen(NOTE, "rb");
	if (!f) return;
	char line[LINE];
	while (fread(line, 1, LINE, f) == LINE) {
		if (line[LINE - 1] != '\n' || line[7] < '0' || line[7] > '0' + LID_PROVEN) continue;
		line[LINE - 1] = 0;
		const u32 count = strtoul(line + 9, NULL, 10);
		if (count <= note.count || count > 99999999) continue;   // (a spoiled number: one more would start again at 0)
		note.count = count;
		note.proven = line[7] - '0';
		note.stuck = !strncmp(line, "asleep", 6) && note.proven < LID_PROVEN;
	}
	fclose(f);
}
static bool noteLine(const char *what, time_t at, const char *text) {
	char all[LINE + 48], line[LINE + 1];
	const struct tm *t = gmtime(&at);
	snprintf(all, sizeof(all), "%-6s %u %05lu %02d-%02d %02d:%02d:%02d %s", what, note.proven, (unsigned long)note.count, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, text);
	snprintf(line, sizeof(line), "%-*.*s\r\n", LINE - 2, LINE - 2, all);
	FILE *f = fopen(NOTE, "r+b");
	if (!f) f = fopen(NOTE, "wb");
	if (!f) return false;
	const bool ok = !fseek(f, (note.count - 1) % LINES * LINE, SEEK_SET) && fwrite(line, 1, LINE, f) == LINE;
	return (fclose(f) == 0) && ok;
}
bool lidSleepMay(int setting, LidSleep *sleep) {
	seen.dark = false;
	if (setting <= 0 || never) return false;
	if (setting == 1 && !note.read) noteRead();
	if (setting == 1 && note.stuck) return false;
	if (!question(LID_SLEEP_MAY, Could, sleep)) return false;
	seen.before = lidSleepPower(words[LidSleepCould]);
	seen.at = time(NULL);
	if (setting == 1) {
		char text[48];
		snprintf(text, sizeof(text), "went to sleep, not back yet; battery %02X", seen.before);
		if (!note.open) ++note.count;
		note.open = true;
		if (!noteLine("asleep", seen.at, text) && note.proven < LID_PROVEN) return false;
	}
	return true;
}
void lidSleepNote(const LidSleep *sleep) {
	static u8 noted = LidSleepWhyNone;   // the same refusal is written once, until the next sleep
	if (sleep->cardGone || !note.read || note.stuck) return;
	if (!sleep->slept && !note.open && sleep->why == noted) return;
	char text[LINE];
	const char *what;
	time_t at = seen.at;
	const bool woke = sleep->slept && sleep->stops;
	if (woke) {
		const unsigned long s = time(NULL) > at ? (unsigned long)(time(NULL) - at) : 0;
		what = "woke";
		if (note.proven < LID_PROVEN) ++note.proven;
		snprintf(text, sizeof(text), "slept %lu:%02lu:%02lu, %s; power %02X (0C = lights), wifi %s, %u stop%s, lit %lu ms, battery %02X>%02X", s / 3600, s / 60 % 60, s % 60,
			sleep->more & LidSleepByLid ? "lid" : sleep->more & LidSleepByButton ? "button" : "?", sleep->power, sleep->more & LidSleepWifiAway ? "away" : "NOT away",
			sleep->stops, sleep->stops == 1 ? "" : "s", (unsigned long)seen.lit, seen.before, seen.after);
	} else if (sleep->slept) {
		what = "open";
		snprintf(text, sizeof(text), "the lid was open again before the console stopped");
	} else {
		what = "no";
		at = time(NULL);
		if (!note.open) ++note.count;
		snprintf(text, sizeof(text), "stayed awake: %s (%02X)%s", lidSleepWhyText(sleep->why), sleep->power, seen.dark ? ", after the screens went off" : "");
	}
	noted = sleep->why;
	noteLine(what, at, text);
	note.open = sleep->slept && !woke;   // no sleep, no line of its own
}

bool lidSleepTry(int setting, LidSleep *sleep) {
	if (tickGetCount() < sleep->again) return false;
	if (lidSleepMay(setting, sleep) && lidSleepStop(sleep)) return true;
	if (sleep->why) lidSleepNote(sleep);
	sleep->again = tickGetCount() + (u64)ticksFromUsec(1000) * LID_AGAIN_MS;
	return false;
}
#endif
