// Guest Home: input and status through nds-bootstrap's ARM7 Home service.
//
// The menu's own ARM7 program is not running during Home (study W7), so
// Calico's keypad/touch members, which read the ARM7 transfer region at
// 0x02FFFF60 (nds-bootstrap's memory in a session), are replaced here:
//  - keypadGetState() reads the service's key sample (boot->keysAddress,
//    uncached alias, seqlock; homeGuestAbi.h section 3). libnds' scanKeys()
//    and everything above it (the menu's input layer) is unchanged.
//  - touchRead() takes the pen from hgPen7.c, which the loader's loop calls;
//    a loader that does not: no touch.
#include <calico/types.h>
#include <calico/arm/cache.h>
#include <calico/nds/keypad.h>
#include <calico/nds/touch.h>
#include <calico/system/irq.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#include "hgInternal.h"
#include "hgClock.h"

static const volatile HomeGuestKeys *s_keys;
static const volatile HomeGuestStatus *s_status;   // ABI 2.2: the clock and the power chip (section 3b); NULL: none
static time_t s_clock;                       // the last time that was read (hgClockUnixTime)
static bool s_keys24;
static bool s_keysCached;   // ABI 2.2: the sample comes through the cached alias; invalidate before reading
static u16 s_lastHeld;
static u32 s_reads, s_torn, s_keysSeen;

// What was down when this visit opened was pressed for the game: no reader sees such a key (or the pen) until it has
// been let go once. The sample standing at the opening can be the last visit's: only a newer one says what is up.
#define KEYS_OF_THE_GAME 0x1FFFu   // the pad and the pen; never the lid or POWER
static u16 s_waitUp;
static bool s_waitOld;
static u32 s_waitSamples;

#if HG_SAYS_ABI_MINOR >= 9
// THE PAGE AT ONCE (interface 2.9, section 6f). The user sees the page and acts on it while Home is still being read. The
// loader's list of what was pressed goes on here at every vertical blank, and no reader of the pad sees a key. What leads
// back to the game does so at once (hgServicePageBack); everything else waits for the page that can answer it, and then
// comes in its order, LIST_BLANKS blanks each, which every reader of the pad sees (hgServicePageOver). What is pressed in
// that time goes to the list's end. After its last word the pad is the pad again.
#define LIST_BLANKS 3u
enum { LIST_NOT, LIST_KEPT, LIST_LET_OUT };
static volatile u8 s_list;
static u16 s_listed[1u + HGA_PAGE_KEYS];
static u32 s_listAt, s_listLeft, s_listCombo;
// The list knows no places, so the pen has its own: where it first came down, if no key came before it. It is given for
// LIST_BLANKS blanks before the list's next word (penTick), as a tap there. Several taps on a picture that does not answer
// are one.
#define TAP_GAP 2u
static volatile u32 s_tap;
static volatile u8 s_tapLeft;

static void listInit(const HomeGuestBoot *boot)
{
	s_list = boot->abiMinor >= 9u && (boot->flags & HGA_BOOT_PAGE) ? LIST_KEPT : LIST_NOT;
	if (!s_list)
		return;
	for (u32 i = 0; i <= HGA_PAGE_KEYS; i++)
		s_listed[i] = boot->pageKeys[i];
	if (s_listed[0] > HGA_PAGE_KEYS)
		s_listed[0] = 0;
	s_listAt = 1;
	s_listLeft = s_listCombo = 0;
	s_tap = s_tapLeft = 0;
	s_waitUp = s_listed[0] ? s_listed[1] & KEYS_OF_THE_GAME : 0;
	s_waitOld = false;
}
#else
#define listInit(boot) ((void)0)
#endif

static void penInit(const HomeGuestBoot *boot);

void hgServiceInit(const HomeGuestBoot *boot)
{
	s_keys = (const volatile HomeGuestKeys *)(uintptr_t)boot->keysAddress;
	s_keys24 = boot->abiMinor >= 4u;
	s_keysCached = boot->abiMinor >= 2u;   // 2.2: the cached alias in the arena (homeGuestAbi.h section 3)
	s_lastHeld = 0;
	if (s_keysCached) armDCacheInvalidate((const void *)s_keys, sizeof(*s_keys));
	s_waitSamples = s_keys->samples;
	s_waitOld = true;
	s_waitUp = KEYS_OF_THE_GAME;
	listInit(boot);
	penInit(boot);
	s_reads = s_torn = s_keysSeen = 0;
	s_clock = 0;
	s_status = (boot->abiMinor >= 2u && boot->statusAddress) ?
		(const volatile HomeGuestStatus *)(uintptr_t)boot->statusAddress : NULL;
}

// The status line: seqlock over one cache line the ARM7 writes. Each read
// invalidates the line first, so the two reads of seq come from two line
// fills and a sample the ARM7 was writing in between is never taken whole.
bool hgStatusRead(HomeGuestStatus *out)
{
	const volatile HomeGuestStatus *st = s_status;
	if (!st)
		return false;
	for (int tries = 0; tries < 8; tries++) {
		armDCacheInvalidate((const void *)st, sizeof(*st));
		const u32 s1 = st->seq;
		if (s1 & 1)
			continue;
		HomeGuestStatus copy;
		for (unsigned i = 0; i < sizeof(copy) / 4; i++)
			((u32 *)&copy)[i] = ((const volatile u32 *)st)[i];
		armDCacheInvalidate((const void *)st, sizeof(*st));
		if (st->seq == s1 && copy.samples) {
			*out = copy;
			return true;
		}
	}
	return false;
}

// time() in Home (Calico's gettimeofday, newlib_syscalls.c): the console
// clock's latest sample, as the menu's own ARM7 would publish it; 0 (the
// menu's "unknown", 1970-01-01) while no sample has come. The ARM7 writes one
// for as long as hgStatusRead's tries take: a read that comes right then gets
// none, and the time is still the last one (the bar said 01/01 for two pictures).
time_t hgClockUnixTime(void)
{
	HomeGuestStatus st;
	if (hgStatusRead(&st) && (st.valid & HGA_STATUS_RTC)) {
		const int64_t t = hgClockFromRtc(st.rtc, st.rtcStatus1);
		s_clock = t > 0 ? (time_t)t : 0;
	}
	return s_clock;
}

static bool s_powerDown;
static bool keysNow(HomeGuestKeys *sample)      // the pad as it is
{
	const volatile HomeGuestKeys *k = s_keys;
	for (int tries = 0; tries < 8; tries++) {
		if (s_keysCached) armDCacheInvalidate((const void *)k, sizeof(*k));
		const u32 s1 = k->seq;
		if (s1 & 1) { s_torn++; continue; }
		HomeGuestKeys copy;
		for (unsigned i = 0; i < sizeof(copy) / 4; i++)
			((u32 *)&copy)[i] = ((const volatile u32 *)k)[i];
		if (s_keysCached) armDCacheInvalidate((const void *)k, sizeof(*k));
		if (k->seq == s1 && copy.samples) {
			if (!s_keys24) { copy.homeKeys = 0; copy.powerTaps = 0; copy.held &= ~HGA_KEY_POWER; }
			s_powerDown = (copy.held & HGA_KEY_POWER_DOWN) != 0; copy.held &= (u16)~HGA_KEY_POWER_DOWN;      // no key of anybody's
			*sample = copy;
			return true;
		}
		s_torn++;
	}
	return false;
}

bool hgServiceKeySample(HomeGuestKeys *sample)
{
	HomeGuestKeys copy;
	if (!keysNow(&copy))
		return false;
	const unsigned ime = REG_IME;                  // the vertical blank reads the pad too
	REG_IME = 0;
#if HG_SAYS_ABI_MINOR >= 9
	if (s_list)
		copy.held = (copy.held & HGA_KEY_LID) | (s_list == LIST_LET_OUT ? s_listed[s_listAt] & ~s_waitUp & KEYS_OF_THE_GAME : 0);
	else
#endif
	if (s_waitUp) {
		if (copy.samples != s_waitSamples) s_waitOld = false;
		if (!s_waitOld) s_waitUp &= copy.held;
		copy.held &= ~s_waitUp;
	}
	REG_IME = ime;
	s_reads++; s_lastHeld = copy.held; s_keysSeen |= copy.held;
	*sample = copy;
	return true;
}

#if HG_SAYS_ABI_MINOR >= 9
static void penForget(void);
static bool listHasKey(void)
{
	u32 wait = s_listed[1], was = 0;
	for (u32 n = 2; n <= s_listed[0]; n++) {
		wait &= s_listed[n];
		const u32 held = s_listed[n] & ~wait & 0x0FFFu;
		if (held & ~was)
			return true;
		was = held;
	}
	return false;
}

static void tapGive(void) { if (s_tap && !s_tapLeft) s_tapLeft = LIST_BLANKS + TAP_GAP + 1; }

static void listTick(void)
{
	HomeGuestKeys now;
	if (keysNow(&now)) {
		hgaPageKeys(s_listed, now.held);
		s_listCombo = now.homeKeys & 0x0FFFu;      // (homeGuestInput.h: real pad keys only)
	}
	if (s_list != LIST_LET_OUT || s_tapLeft || (s_listLeft && --s_listLeft))
		return;
	if (s_listAt >= s_listed[0]) {
		s_list = LIST_NOT;                         // its last word is what is held now
		tapGive();                                 // (one that came while it was let out)
		return;
	}
	s_waitUp &= s_listed[++s_listAt];
	s_listLeft = LIST_BLANKS;
}

// The keys as they have a meaning on the page the picture shows, the held game's tile chosen: POWER, or the keys that open
// Home, pressed again; A or START, which resume it, as the first of all; and B where the page is one it leads back from, if
// nothing but left and right came before it.
bool hgServicePageBack(bool power)
{
	if (s_list != LIST_KEPT || !s_listed[0])
		return false;
	const u32 row = HGA_KEY_RIGHT | HGA_KEY_LEFT;
	u32 wait = s_listed[1] & KEYS_OF_THE_GAME, was = s_listed[1] & ~KEYS_OF_THE_GAME, pressed = 0;
	bool up = false;
	for (u32 n = 2; n <= s_listed[0]; n++) {
		const u32 raw = s_listed[n];
		wait &= raw;
		const u32 held = raw & ~wait, down = held & ~was;
		was = held;
		if (power && (down & HGA_KEY_POWER))
			return true;
		if (s_listCombo && !(raw & s_listCombo))
			up = true;
		else if (s_listCombo && up && (raw & s_listCombo) == s_listCombo)
			return true;
		const u32 first = pressed || s_tap ? 0 : down & KEYS_OF_THE_GAME;
		if (first == HGA_KEY_A || first == HGA_KEY_START)
			return true;
		pressed |= down & KEYS_OF_THE_GAME;
		if ((down & HGA_KEY_B) && !s_tap && !(pressed & ~(row | HGA_KEY_B)) && (hgBoot()->pageSum & HGA_PAGE_BACK))
			return true;
	}
	return false;
}

void hgServicePageOver(void)
{
	const unsigned ime = REG_IME;
	REG_IME = 0;
	if (s_list == LIST_KEPT) {
		s_list = s_listed[0] ? LIST_LET_OUT : LIST_NOT;
		tapGive();
	}
	REG_IME = ime;
}

// A view opens over the row: a question, a sheet, Details (navKeyCatcherResync, the one way into all of them). Nobody has seen
// it yet, so what still waits was not pressed for it: the list ends here, and what is down has to be let go of first.
void hgServiceKeysForget(void)
{
	const unsigned ime = REG_IME;
	REG_IME = 0;
	penForget();
	if (s_list) {
		s_list = LIST_NOT;
		s_waitUp = KEYS_OF_THE_GAME;
		s_waitOld = false;
	}
	REG_IME = ime;
}
#else
bool hgServicePageBack(bool power) { (void)power; return false; }
void hgServicePageOver(void) {}
void hgServiceKeysForget(void) {}
#endif

uint32_t hgServicePowerTaps(void) { HomeGuestKeys now; return keysNow(&now) ? now.powerTaps : 0; }
bool hgServicePowerDown(void) { HomeGuestKeys now; return keysNow(&now) && s_powerDown; }
bool hgServiceKeys(uint16_t *held, uint32_t *samples)
{
	HomeGuestKeys sample;
	if (!hgServiceKeySample(&sample)) { *held = s_lastHeld; return false; }
	*held = sample.held;
	if (samples) *samples = sample.samples;
	return true;
}

uint32_t hgServiceKeysSeen(void) { return s_keysSeen; }
uint32_t hgServiceReads(void) { return s_reads; }

// Calico's keypad layout (calico/gba/keypad.h): bits 0-9 KEYINPUT, 10 X, 11 Y,
// 12 hinge, 13 debug. The service's: bits 0-9, 10 X, 11 Y, 12 pen down,
// 13 hinge. libnds adds KEY_TOUCH (bit 14) from touchRead() itself.
unsigned keypadGetState(void)
{
	u16 held;
	hgServiceKeys(&held, NULL);
	unsigned state = held & (KEY_MASK | KEY_X | KEY_Y);
	if (held & HGA_KEY_LID)
		state |= KEY_HINGE;
	return state;
}

// The pen: what hgPen7.c left in the keys' line. A pen that was down when this visit opened is the game's until it is
// lifted, as a key is; while the first page's list runs nobody sees one (the list knows no places).
// Looked at once a vertical blank (penTick), so that it is right too while nobody reads the pad.
static volatile u32 s_pen;
static u32 s_penAt;
static volatile bool s_penGame, s_penDown;
static bool s_penSeen, s_penNone;

static void penInit(const HomeGuestBoot *boot)
{
	s_penSeen = s_penDown = false;
	s_penGame = true;
	s_pen = s_keys->pen;
	s_penNone = (boot->keysAddress & 0x00FFFFFFu) != (HGA_KEYS7 & 0x00FFFFFFu);
}

static void penTick(void)
{
	HomeGuestKeys now;
	if (s_penNone) return;
#if HG_SAYS_ABI_MINOR >= 9
	if (s_tapLeft && !--s_tapLeft) s_tap = 0;
#endif
	if (keysNow(&now) && ((now.pen ^ s_pen) & HGA_PEN_COUNT)) {
		s_penSeen = true;
		s_penAt = __hg_vblank_count;
		s_pen = now.pen;
	}
	s_penDown = s_penSeen && __hg_vblank_count - s_penAt < 8 && (s_pen & HGA_PEN_DOWN);
	if (s_penSeen && !s_penDown) s_penGame = false;
#if HG_SAYS_ABI_MINOR >= 9
	if (s_penDown && s_list) {
		if (!s_penGame && !s_tap && (s_list == LIST_LET_OUT || !listHasKey())) s_tap = s_pen;
		s_penGame = true;
	}
#endif
}

#if HG_SAYS_ABI_MINOR >= 9
static bool tapNow(void) { return s_tapLeft > TAP_GAP; }
// The list is forgotten: so is a tap that waits, and a pen that lies there has to be lifted first.
static void penForget(void)
{
	if (!s_list && !s_tapLeft) return;
	s_tap = s_tapLeft = 0;
	if (s_penDown) s_penGame = true;
}
#else
static bool tapNow(void) { return false; }
#endif

bool hgServicePenDown(void) { return tapNow() || (s_penDown && !s_penGame); }

static int penDot(u32 raw, u32 at1, u32 at2, u32 dot1, u32 dot2, int last)
{
	if (at1 == at2) return -1;                     // no calibration was handed over
	const int n = (int)(raw - at1) * (int)(dot2 - dot1), d = (int)(at2 - at1);
	const int dot = n / d + (int)dot1 - 1;         // the console counts its crosses from 1
	return dot < 0 ? 0 : dot > last ? last : dot;
}

bool touchRead(TouchData *out)
{
	*out = (TouchData){ 0 };
	if (!hgServicePenDown()) return false;
	const u8 *cal = &__hg_fixed.personalData[0x58];
	#define CAL16(at) (cal[at] | cal[(at) + 1] << 8)
#if HG_SAYS_ABI_MINOR >= 9
	const u32 early = s_tap, pen = tapNow() && early ? early : s_pen;
#else
	const u32 pen = s_pen;
#endif
	const u32 x = pen & 0xFFFu, y = pen >> 12 & 0xFFFu;
	const int px = penDot(x, CAL16(0), CAL16(6), cal[4], cal[10], 255), py = penDot(y, CAL16(2), CAL16(8), cal[5], cal[11], 191);
	if (px < 0 || py < 0) return false;
	out->rawx = x; out->rawy = y; out->px = px; out->py = py;
	return true;
}

// The guest's own work at the start of every VBlank (hgVBlankHook): what
// must answer a press on the frame after it whatever the main loop is doing.
// A direct call to a weak default, so the image check's interrupt-stack bound
// sees the guest's own definition (no call through a pointer).
__attribute__((weak)) void hgVBlankHook(void) {}

void hgVBlankIsr(void)
{
	__hg_vblank_count++;
	penTick();
#if HG_SAYS_ABI_MINOR >= 9
	if (s_list)
		listTick();
#endif
	hgVBlankHook();
}
