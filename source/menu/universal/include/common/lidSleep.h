#pragma once
// The lid's real sleep in the programs that run by themselves (the menu, the settings): both processors stop, screens,
// lights and sound off, until the lid opens. Home over a held game has the loader's (cardenginei, homeGuestService.c lidSleep).
//
// Not the library's own (calico, pmEnterSleep): that one asks the radio's manager and waits for it without end, and puts
// the lights on before the screens, which can flash white. The register words are the same as there.
//
//   ARM9                                   ARM7 (its main loop)
//   the page is black, the sound held
//   MAY  ------------------------------->  could it stop? (radio, console). Every two seconds, until it may
//        <-------------------------------  Could, or Not and why. "asleep" is not written to the card before a Could
//   ASK  ------------------------------->  the same; the Wi-Fi chip switched away; from here on it waits
//        <-------------------------------  Ready, or Not and why
//   screens off (POWCNT bit 0)
//   OFF  ------------------------------->  lights and amplifier off, read back; the lid's old mark cleared, THEN the lid
//                                          looked at, then the stop: a lid opened in between wakes at once
//        <-------------------------------  Still: opened and shut again within a tenth of a second
//                                          open for a tenth of a second: clock, card, battery
//        <-------------------------------  Awake
//   screens on, the page as it was
//   LIT  ------------------------------->  lights, then the amplifier (after a second without the word too)
//        <-------------------------------  Lit
//
// A light that still reads as on: nothing stops, Not in Awake's place, and everything is put back in the same order. What the power chip says about its lights
// is no proof that the panel is dark (Pink, 23 Sep 2026: both bits off with the screens ON was a white, lit panel).
#include <nds/ndstypes.h>

#ifdef __cplusplus
extern "C" {
#endif

// ARM9 -> ARM7, whole words on FIFO_USER_02
#define LID_SLEEP_MAY 0x59414D4Cu   // 'LMAY'
#define LID_SLEEP_ASK 0x4B53414Cu   // 'LASK'
#define LID_SLEEP_OFF 0x46464F4Cu   // 'LOFF'
#define LID_SLEEP_LIT 0x54494C4Cu   // 'LLIT'
// ARM7 -> ARM9: 26 bits on a channel of their own (28 is the POWER tap's)
#define LID_SLEEP_PXI_CHANNEL 29    // PxiChannel_User6
enum { LidSleepReady = 1, LidSleepNot, LidSleepStill, LidSleepAwake, LidSleepLit, LidSleepCould };
enum { LidSleepWhyNone = 0, LidSleepWhyConsole, LidSleepWhyRadio, LidSleepWhyPower, LidSleepWhyLate, LidSleepWhyLight, LidSleepWhyReturns, LidSleepWhySilent };
enum { LidSleepByLid = 1, LidSleepByButton = 2, LidSleepWifiAway = 4 };   // for the note: what ended the last stop; the Wi-Fi chip's switch as read back before it
static inline u32 lidSleepWord(unsigned kind, unsigned power, unsigned stops, unsigned why, unsigned cardGone, unsigned more) {
	return (kind & 7) << 23 | (cardGone & 1) << 22 | (more & 7) << 19 | (why & 7) << 16 | (stops > 255 ? 255 : stops) << 8 | (power & 255);
}
static inline unsigned lidSleepKind(u32 w) { return w >> 23 & 7; }
static inline unsigned lidSleepCardGone(u32 w) { return w >> 22 & 1; }
static inline unsigned lidSleepMore(u32 w) { return w >> 19 & 7; }
static inline unsigned lidSleepWhy(u32 w) { return w >> 16 & 7; }
static inline unsigned lidSleepStops(u32 w) { return w >> 8 & 255; }
static inline unsigned lidSleepPower(u32 w) { return w & 255; }     // in Could and Lit: the battery, as its chip has it (0 to F, 80 = plugged in)

#define LID_AGAIN_MS 2000        // not now (the radio on its way off, a busy ARM7): asked again while the lid stays shut
#define LID_OPEN_MS 100          // open this long before anything comes on (the loader's and the library's tenth of a second)
#define LID_STOPS_IN_VAIN 8      // stops that ended with the lid shut, at once, one after the other: this console does not stop
#define LID_PROVEN 5             // wakings the card has seen before a sleep that never ended is only noted, and no longer the last one (lidSleepMay)

#ifdef ARM7
// From the receive handler of FIFO_USER_02: true when the word was one of these.
bool lidSleep7Word(u32 word);
// From the main loop, once a pass, in no lock. why: a LidSleepWhy that forbids it now, or 0; the byte above it goes into the note.
// woken(): the lid is open, everything runs, lights and sound are still off; returns whether the card is gone.
void lidSleep7Service(unsigned why, bool (*woken)(void));
bool lidSleep7Asked(void);
// For woken(): what the power chip kept while nobody listened is taken from it. A long press of POWER or an empty battery
// switches off, as at any other time; a tap is nobody's. The card is asked for its address: false = it is not the one we know.
bool lidSleep7Card(bool (*answers)(void));
#endif

#ifdef ARM9
typedef struct LidSleep {
	bool slept;         // the console stopped, or the lid was open again before it could: the page may come back
	u8 why;             // LidSleepWhy, if not
	u8 power;           // the power chip's register 0 as read back just before the last stop (radio on: what it is doing)
	u8 stops;
	u8 more;            // LidSleepBy..., LidSleepWifiAway
	bool cardGone;
	u64 again;          // not to be asked before
} LidSleep;
// With the page black and the sound held, once a refresh while the lid is shut, `sleep` all zero at first: true when the console
// has slept and the lid is open again (lidSleepStop); false: not (yet), wait awake as ever. `setting`: see lidSleepMay.
bool lidSleepTry(int setting, LidSleep *sleep);
// Its two halves. Returns when the lid is open: true with the screens on and the LIGHTS STILL OFF
// (lidSleepLights() when the page stands), false with everything as before the call and the lid perhaps still shut.
bool lidSleepStop(LidSleep *sleep);
void lidSleepLights(void);
// `setting`: LID_SLEEP of settings.ini. 0 = never. 1 = yes, with a note on the card: before every sleep a line that the console went to
// sleep, after the waking what became of it in its place, the last sixteen of them. A line without a waking, found at a later start, means that it
// never woke; before the card has seen LID_PROVEN wakings the old way stays then. 2 = without the note.
bool lidSleepMay(int setting, LidSleep *sleep);
void lidSleepNote(const LidSleep *sleep);   // after the waking, once the card may be written
const char *lidSleepWhyText(unsigned why);
#endif

#ifdef __cplusplus
}
#endif
