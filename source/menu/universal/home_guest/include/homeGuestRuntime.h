// Guest Home runtime: what guest code may call. Built only into HOME_GUEST
// images (make -C romsel_dsimenutheme guest | guest-hello).
//
// The runtime is Calico in guest mode (universal/home_guest/calico) plus the
// entry, start-up, heap and service glue in universal/home_guest/runtime,
// built against homeGuestAbi.h (ABI 2.1, a verbatim copy of the supervisor
// lane's published file). universal/home_guest/README.md has the rules.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "homeGuestAbi.h"

#ifdef __cplusplus
extern "C" {
#endif

// HVT1. Session totals in guest BSS. The supervisor owns words 0..15
// and the checksum. No storage operation in a menu or interrupt callback.
extern volatile uint32_t hgVisit[128];
enum HgVisitField {
    HV_vblanks = 16,
    HV_horizontal = 17,
    HV_vertical = 18,
    HV_moves = 19,
    HV_move_until = 20,
    HV_motion_ticks = 21,
    HV_motion_shown = 22,
    HV_gap1 = 23,
    HV_gap2 = 24,
    HV_gap3 = 25,
    HV_gap4plus = 26,
    HV_max_gap = 27,
    HV_top = 28,
    HV_bottom = 29,
    HV_failed = 30,
    HV_late = 31,
    HV_rounds = 32,
    HV_expensive = 33,
    HV_peak_lines = 34,
    HV_total_lines = 35,
    HV_sd_requests = 36,
    HV_sd_lines = 37,
    HV_sd_peak = 38,
    HV_sd_bounced = 39,
    HV_sd_moving = 40,
    HV_entry = 41,
    HV_entry_pairs = 42,
    HV_return_pairs = 43,
    HV_pose = 44,
    HV_late_pairs = 45,
    HV_audio_open = 46,
    HV_music_open = 47,
    HV_cues = 48,
    HV_bursts = 49,
    HV_underruns = 50,
    HV_starved = 51,
    HV_cursor_stalls = 52,
    HV_write_errors = 53,
    HV_samples = 54,
    HV_icon_requests = 55,
    HV_placeholders = 56,
    HV_replaced = 57,
    HV_icon_peak_wait = 58,
    HV_uncached = 59,
    HV_cached = 60,
    HV_invalid = 61,
    HV_last_placeholder = 62,
    HV_reads = 63,
    HV_bytes = 64,
    HV_short_reads = 65,
    HV_read_ticks = 66,
    HV_peak_ticks = 67,
    HV_decoded = 68,
    HV_flips = 69,
    HV_skipped = 70,
    HV_retarget = 71,
    HV_held = 72,
    HV_clip_shown = 73,
    HV_clip_gap = 74,
    HV_clip_id = 75,
    HV_clip_interval = 76,
    HV_dsp_state = 77,
    HV_route_state = 78,
    HV_restore_retries = 79,
    HV_moving_lines = 80,
    HV_moving_rounds = 81,
    HV_moving_late = 82,
    HV_moving_sd_lines = 83,
    HV_entry_solo = 84,
    HV_return_solo = 85,
};
static inline void hgPeak(unsigned field, uint32_t value) {
    if (value > hgVisit[field]) hgVisit[field] = value;
}

// The boot block the supervisor passed in (valid for the whole session).
const HomeGuestBoot *hgBoot(void);
const HomeGuestBoot *hgLoaderBoot(void);   // live loan updates and report destination
#ifdef HOME_GUEST_HW
bool hgReopened(void);                    // a new Home within the same visit
bool hgReopenedPhoto(void);               // the held picture is still in hgKeepRows
void hgReopen(void);                      // only returns if leaving or refused
#endif
// Exact captured engine-A picture retained before either screen is taken
// over. Session lifetime, 96KiB charged to the declared heap; NULL if absent.
const uint16_t *hgPausedFrame(void);

// Leave Home now with an HGA_EXIT_* code (or a fault code, see below):
// the report is filled, the guest's IRQs and timers are put back, the data
// cache is cleaned, and entry() returns `code` to the supervisor. exit(),
// abort(), assert() and returning from main() all end here.
__attribute__((noreturn)) void hgExit(uint32_t code, uint32_t detail);

// Exit codes above HGA_EXIT_RESET are faults: the supervisor logs them and
// resumes the game. report.exitDetail says more.
#define HG_FAULT_BAD_BOOT     0x80000001u // boot block missing, wrong version, bad ranges
#define HG_FAULT_ABORT        0x80000002u // abort(): detail = 0
#define HG_FAULT_ASSERT       0x80000003u // assert(): detail = line
#define HG_FAULT_FIXED_ADDR   0x80000004u // a fixed address with no copy: detail = the address
#define HG_FAULT_EXIT_CODE    0x80000006u // exit(n) with n not an HGA_EXIT_*: detail = n
#define HG_FAULT_NO_MEMORY    0x80000007u // operator new could not allocate: detail = the size
#define HG_FAULT_DISPLAY      0x80000008u // the boot block lent no usable top-screen bank
#define HG_FAULT_UNREACHABLE  0x80000009u // a launch/reset/hand-off path was reached: detail = source line
#define HG_FAULT_STACK        0x8000000Au // a stack canary was gone at exit: detail bit 0 = IRQ, bit 1 = SVC
                                          // (the main thread's stack overflows into the read-only arena and aborts)

// The report's exitDetail when the guest leaves by returning from main() or
// calling exit() (0 until set).
void hgSetExitDetail(uint32_t detail);

// Leaving from anywhere, the VBlank interrupt included: hgRequestLeave() only
// records the exit (the first request wins) and the presenter stops showing
// frames; the exit itself (hgExit) is taken in SYS mode by the first thread at a
// safe point - the presenter at its next VBlank, or the SD layer the moment an
// outstanding request's reply is in (the ARM7 writes it into lent memory, which
// the game gets back). hgLeaveIfSafe() is that point for any thread.
void hgRequestLeave(uint32_t code, uint32_t detail);
bool hgLeaveRequested(void);
void hgLeaveIfSafe(void);

// Of the budget, at its end, what the heap never has: the next start's launch voice (homeGuest/homeAhead.cpp) in four bits, 33,076 bytes at the most.
#ifdef HOME_GUEST_HW
#define HG_VOICE_KEEPS 0x8200u
#else
#define HG_VOICE_KEEPS 0u
#endif

// Heap (lent memory, see hgHeap.c).
typedef struct HgHeapStats {
	uint32_t total;          // bytes in the heap regions
	uint32_t used;           // bytes taken from them now
	uint32_t highWater;      // most bytes ever taken
	uint32_t failures;       // requests refused (fail-soft: malloc returned NULL)
	uint32_t largestFailed;  // largest refused request, bytes
	uint32_t regions;        // heap regions this session
	uint32_t regionsTouched; // regions a request has been served from
} HgHeapStats;
void hgHeapGetStats(HgHeapStats *out);
// Memory kept back for requests that cannot be refused (hgNew.cpp): at the first page, and again at each opening.
void hgSpareMemory(void);
void hgSpareGive(void);
bool hgMemoryWanted(void) __attribute__((weak)); // the program's own: a request that cannot be refused found nothing; true: something was given back
extern bool hgAsideWorn;                        // this Home is not to be kept once more: its memory is worn (hgAside)
// Would these requests, in this order from now, all be served (each whole from one piece)?
// leftAfter: bytes still obtainable afterwards. Changes nothing. See hgHeap.c.
int hgHeapEndsAt(uint32_t to);                  // the last piece ends there for now, 0: where it did; 0 is returned when some of it is in use
int hgHeapPlanFits(const uint32_t *sizes, uint32_t n, uint32_t *leftAfter);
// The same for one request (0: none), with the free blocks inside malloc's lists: where it would come from, and in *left the most that one
// piece still has afterwards.
enum { HG_SPARE_NONE, HG_SPARE_NEW, HG_SPARE_HOLE };
int hgHeapSpare(uint32_t bytes, uint32_t *left);

// The ARM7 service's key sample (boot->keysAddress, seqlock). Returns false
// when no consistent sample could be read; *held keeps its old value then.
bool hgServiceKeys(uint16_t *held, uint32_t *samples);
uint32_t hgServicePowerTaps(void);              // the POWER taps of this visit, answered or not
bool hgServicePowerDown(void);                  // POWER is down right now, its tap not counted yet (HGA_KEY_POWER_DOWN)
bool hgServiceKeySample(HomeGuestKeys *sample);
bool hgServicePenDown(void);                   // a pen Home itself has taken lies on the screen (the game's own, held since before, does not count)
// The page at once (interface 2.9, section 6f; hgService.c): until the page itself stands no reader sees a key, and what is
// pressed is listed.
bool hgServicePageBack(bool power);             // in the vertical blank: what is on the list leads back to the game. power: POWER does, too
void hgServicePageOver(void);                   // the page stands and takes keys: the list comes first
void hgServiceKeysForget(void);                 // a view opens over the row: what still waits on the list was not pressed for it

// Called by the VBlank interrupt first thing (line 192), every frame, with
// interrupts off: a guest defines it (the runtime's default is empty) for what
// must answer a press on the frame after it (the latency rule) however long
// its main loop's frame takes.
void hgVBlankHook(void);

// Diagnostics the IRQ entry and the VBlank handler keep.
extern volatile uint32_t __hg_irq_count;
extern volatile uint32_t __hg_vblank_count;

// Frames the guest has shown (for the report); the display backend counts.
void hgNoteFrameShown(void);

// The Home display backend's top publisher (hgDisplay.c; study sections 4b
// and 8) on ABI 2.1's present(): whole 256x192 BGR555 frames from lent memory
// reach the screen from the current VBlank (called inside one) or the next,
// with no tearing and no dark frame. No BG, OBJ, window, blend, capture or 3D
// register is ever written.
bool hgTopReady(void);                          // the boot block offers present()
uint32_t hgTopPublish(const uint16_t *frame);   // present(frame): 32-byte aligned, 98,304 bytes;
                                                // returns the frames presented so far (0 = refused)
volatile uint16_t *hgTopFramebuffer(void);      // the displayed frame, after the first publish
void hgTopSetBrightness(int level);             // MASTER_BRIGHT A: 0 = normal, -16 = black, 16 = white (on a VBlank line)

// The other screen (ABI 2.3 present2(), homeGuestAbi.h section 6b): the one
// engine B drives, through the supervisor's bitmap sprites. Every pixel needs
// bit 15 set (a clear one shows engine B's backdrop).
bool hgOtherReady(void);                        // the boot block offers present2() this session
uint32_t hgOtherPublish(const uint16_t *frame); // present2(frame): as hgTopPublish; 0 = refused
void hgOtherSetBrightness(int level);           // MASTER_BRIGHT B, after the first publish (on a VBlank line)

// The Home display backend over the menu's own display code (hgVideo.c,
// Stage 2): the menu draws into its display hardware, which in a guest is RAM
// (common/homeGuestVideo.h); these render the virtual engine that drives the
// present() screen and present it.
bool hgVideoPresentsSub(void);      // the menu's sub engine (its top screen) is the one presented
uint16_t *hgVideoRender(void);      // that engine as a 256x192 frame (the backend's own buffer)
uint32_t hgVideoPresent(void);      // render and present() the menu's screen on the present() side and, with
                                    // present2() (ABI 2.3), its other screen in the same VBlank; 0 when the
                                    // present() side is not on (nothing shown there)
uint32_t hgVideoFramesShownOther(void);   // frames present2() has shown
uint32_t hgVideoFramesRendered(void);

// The presenter (hgVideo.c, Stage 3): a thread above the main one, woken by the
// VBlank, that presents both screens of the menu from then on - whatever the
// main loop is doing - composing an engine only when it changed, and at most
// half the time. The main loop no longer calls hgVideoPresent() once it runs.
// Called only after the browser has prepared the complete page. During a
// stroke the browser and its VBlank renderer stay frozen; keys still sample.
void hgVideoBeginEntry(void);
bool hgVideoMotionBusy(void);
bool hgVideoRequestResume(uint32_t detail);
void hgVideoSetCardVisible(bool visible);
void hgVideoStartPresenter(void);
uint32_t hgVideoFirstShownVblank(void);   // the VBlank count of its first present(), 0 until then
typedef struct HgPresenterStats {         // for the rig (read from a savestate by its symbol)
	uint32_t rounds;                      // composition rounds (one or both engines)
	uint32_t composed[2];                 // frames composed: [0] the present() screen, [1] the present2() one
	uint32_t presented[2];                // and presented
	uint32_t late;                        // presents moved to the next VBlank (the beam too far on)
	uint32_t lastCostLines, maxCostLines, sumCostLines;   // a round's time, in scanlines
} HgPresenterStats;
extern volatile HgPresenterStats __hg_presenter;

// The clock and the power chip through the Home service (hgService.c, ABI 2.2 section 3b)
bool hgStatusRead(HomeGuestStatus *out);   // the latest sample; false: none this session
time_t hgClockUnixTime(void);              // the clock as time() counts it; 0 while unknown

// Profiling builds only (HG_PROFILE=1): a named event with the VBlank count, read
// back from a rig savestate by ds/lanes-20260925/home-stage3/tools/profile.py.
void hgProfileNote(const char *text, uint32_t a, uint32_t b);

// A hardware visit (hgHwVisit.c; a guest built with HOME_GUEST_HW, which has no painter): the visit's own fade
// between full black and Home's picture, and the thread that takes the exit.
#ifdef HOME_GUEST_HW
extern volatile uint16_t hgHwMenuBright[2];     // the menu's own brightness words: [0] main engine, [1] second engine
void hgHwVisitBegin(void);                      // at entry: both screens full black, the exit thread started
void hgHwVisitOpen(void);                       // the first page is complete: bring it up
void hgHwVisitClose(uint32_t code, uint32_t detail);   // to full black from wherever the fade stands, then that exit
void hgHwVisitTick(void);                       // every VBlank, in the interrupt, after the menu's own handler
void hgHwVisitPaper(bool stands);                      // before hgHwVisitClose: a Close or Switch goes to the plain colours, not to white
int hgHwVisitPaperGone(void);                   // that way: 0..16 of the picture has gone into them (16: only they are left)
bool hgHwVisitMoving(void);
bool hgHwVisitClosing(void);
// The kept guest (interface 2.6, section 6d; hgStartup.c, hgHwVisit.c).
bool hgAsideAllowed(void);                      // this visit may end with Home put aside
bool hgAside(uint32_t detail, uint16_t plain);  // by the first thread at full black; true = MUCH later, the next visit has begun
void hgHwVisitCloseAside(uint32_t detail);      // to full black as hgHwVisitClose, then waits for hgAside (the old exit after 40 frames)
void hgHwPhotoReleased(void);                   // Home's own picture has taken the photo's place: that screen follows the fade again
bool hgHwPhotoVisit(void);                      // this visit was called with the photo standing
// The stroke of a photo visit (hgHwVisit.c): progress 0 = the game's side .. 4096 = Home at rest, stepped every VBlank.
bool hgHwStroke(void);                          // this visit has one (the photo on the second engine)
int32_t hgHwStrokeLower(void);                  // the screen without the photo: Home's page slides over the plain colour
int32_t hgHwStrokeDown(void);                   // how many lines below its place that page stands
int32_t hgHwStrokeUpper(void);                  // the photo's
bool hgHwPreparing(void);                       // a hidden visit (interface 2.7): get ready, show nothing, take no key
bool hgHwPageStands(void);                      // the loader's picture of the page is on its screen (interface 2.9)
void hgHwPageDown(void);                        // in a vertical blank, a way back under way: that picture goes down with the stroke
void hgHwVisitStand(uint32_t detail);            // (quick swap) out as the screens stand, no fade
bool hgHwVisitCloseEarly(uint32_t detail);      // back to the game while it stands; false: not that way (hgHwVisitClose)
void hgHwEarlyStop(void);                       // the first thread's stop for that way, behind a card request
void hgHwPageOver(void);                        // the page itself has taken its place, in this vertical blank
bool hgHwStrokeUpperOn(void);                   // the photo stands as sprites that follow it
void hgHwVisitRest(void);                       // (quick swap) the visit is as far as when Home's page stands; both screens are the caller's
void hgHwStrokeUpperGo(void);                   // (quick swap) the game's picture goes to the card, no page comes
void hgHwStrokeLowerBack(void);                 // (quick swap) a page that is still coming up goes down again
bool hgHwStrokeUpperAsks(void);                 // (quick swap) the game's picture has come as far as Home's way and the choice's are the same: where to?
void hgHwStrokeUpperTo(s32 pose);               // (quick swap) the game's picture rests there: 4096 the card, 1536 the choice's large print
bool hgHwStrokeUpperRests(void);
bool hgScreenBelow(void);                       // the game's own lower picture stands where Home's page comes
void hgHwStrokeLowerGone(void);                 // (quick swap) after the way back was asked for: the lower page is out of sight already
void hgHwStrokeLowerIs(void);                   // (quick swap) in a blank: the page stands in its place
void hgHwStrokeUpperFrom(int32_t pose);         // (quick swap) after hgHwStrokeUpperBack: from this pose on
void hgHwStrokeLowerAt(int32_t at);             // (Home's camera) the lower page stands here from the next VBlank on
void hgHwStrokeUpperBack(void);                 // the photo comes back from the card at rest: both screens go at the next VBlank
void hgHwStrokeLowerSlid(bool slid);            // the menu's side says: the lower page is out of sight (the plain colour stands)
bool hgHwStrokeLowerSlidNow(void);
void hgHwAsideBack(void);                       // the menu's, from hgAside as the next visit begins, interrupts off, no layer on yet
void hgAsidePhoto(uint32_t rows, uint16_t plain); // before hgAside: the photo's rows for the way back (0: the black way)
extern uint16_t hgAsideLowColour;               // ... and the main engine's: hgHwAsideBack writes it (without a photo) or keeps it for later
extern uint16_t hgAsideTopColour;               // in hgHwAsideBack: the top screen's entry 0 as it was put aside
extern uint16_t hgKeepRows[256 * 192];          // keep->rows
extern uint32_t hgLowerRows;                    // what keep->lower names: 98,304 bytes of the menu's, or 0
void hgKeepRowsFrom(uint32_t pieces);           // makes them again from the photo's twelve pieces in video memory
bool hgHwVisitAtBlack(void);                    // that fade has arrived
void hgHwVisitAgain(void);                      // the next visit of a kept Home: full black, the record's counters from zero
uint32_t hgHwVisitFrame(void);                  // vertical blanks since this visit began
// The paused game's scroll words of main layers 1 and 2 (interface 2.5, section 6c). The menu reads them once,
// before its first write to them, and says so here: the report block then carries them for the supervisor, which
// writes them back at every return (0 and "not exact" when the reading failed its own check).
// why1, why2: 0 = that layer's pair was read; HG_HW_WHY_* otherwise. detail: 24 bits about a failed reading.
void hgHwScrollMeasured(const uint16_t words[4], unsigned why1, unsigned why2, uint32_t detail, uint32_t frames);
enum { HG_HW_WHY_NO_CAPTURE = 1,    // the capture never finished (three frames waited)
       HG_HW_WHY_NOT_PATTERN = 2,   // the capture is not the pattern at any place (detail: its first dot)
       HG_HW_WHY_NOT_TRIED = 15 };  // the visit ended before the reading
// The fourteen counter words a hardware guest hands the supervisor for the visit's record (interface 2.5;
// words 0, 1, 12 and 13 mean the same for every hardware guest, home_marks.h in the loader's tree):
//   0  the last step reached (HG_HW_STEP_*), written through at every step
//   1  'HOME'                             12  the scroll reading: why1 | why2 << 4 | detail << 8 (0 = both read)
//   2  the VBlank the picture first left black at      13  0xFFFFFFFF: Home has no write watch of its own
//   3  the VBlank count at the exit       4  card sectors read so far     5  heap bytes in use at the last mark
//   6  the VBlank the first page was ready at          7  frames the scroll reading took
//   8  screen lines spent waiting for the card so far (63.6 us each)       9  card requests so far
//   10 at the theme mark: its VBlank in the low byte, the lines waited so far above it
//   11 Home's sound: underruns (bits 0-7, stops at 255), frames the play position stood still (8-15), write
//      errors (16-19), fills that found no music read yet (20-23), sound opened (24), music file open (25),
//      cues played (26-31, stops at 63). 0 = the sound was never opened in this visit.
u16 hgHwHeldWord(void);          // the brightness word of both screens while no photo stands: full black, or white (HGA_BOOT_WHITE alone)
void hgHwLeaveHold(bool hold);   // true: the visit's exit thread waits (the scroll reading); false: it may leave
void hgHwStep(uint32_t step);
void hgHwCounter(unsigned index, uint32_t value);       // index 4..11: the menu's own
// Counter 13, when the lid is Home's (boot flag HGA_BOOT_LID_SLEEP): bits 0-7 sleeps, 8-23 frames shut
// (their sum, stops at 65,535), 24-27 sleeps in which nothing was switched (the BUSY answer), 28-31 = 0xA.
// Without that flag it stays 0xFFFFFFFF.
void hgHwLidCount(uint32_t sleeps, uint32_t framesShut, uint32_t notSwitched);
enum { HG_HW_STEP_ENTERED = 1,
       // the menu's start-up, in the order it happens (menuHome.cpp's marks)
       HG_HW_STEP_MAIN = 2, HG_HW_STEP_FS, HG_HW_STEP_SETTINGS, HG_HW_STEP_FILES, HG_HW_STEP_VIDEO, HG_HW_STEP_FONTS,
       HG_HW_STEP_THEME, HG_HW_STEP_TOP, HG_HW_STEP_BROWSE, HG_HW_STEP_ROW, HG_HW_STEP_READY, HG_HW_STEP_SHOWN,
       HG_HW_STEP_OPENING = 20,     // the fade up from black has begun
       HG_HW_STEP_CLOSING = 30,     // a return was asked: fading to black
       HG_HW_STEP_RETURNED = 31 };  // the exit path ran to its end: the last number
extern volatile uint32_t hgHwScrollInfo[6];     // [0] 0 not read, 1 exact, 2 failed; [1..4] the words; [5] frames the reading took
extern volatile uint32_t hgHwScrollTest[11];    // test images: [0] planted sets, [1] read back; [2] first miss (1-based), [3..6] planted, [7..10] read
uint32_t hgHwVisitFirstShown(void);             // the VBlank count at which the picture first left full black (0: not yet)
#endif

// SD sectors through the Home service (hgSd.c, ABI 2.2 section 3a)
bool hgSdAvailable(void);
bool hgSdReadSectors(uint32_t sector, uint32_t count, void *buffer);
bool hgSdMayWrite(void);                   // this loader writes for the guest: once the game is closed (HGA_SDW_AFTER_CLOSE), or while it is held too (HGA_SDW_ON)
bool hgSdUnfinished(void);                 // something was written just now: nobody leaves in the middle of it
void hgSdWhole(void);                      // ... and it is whole: for whoever writes all of it in one go, and found nothing unfinished before
void hgSdGameClosed(void);
bool hgSdWriteLost(void);                  // a piece was refused in this visit: the file system still holds it, so this Home is not kept for the next one
void hgSdWriteNoMore(void);                // for the rest of this visit: a change on the card is half done and could not be put right
bool hgSdWriteSectors(uint32_t sector, uint32_t count, const void *buffer);
bool hgSdGone(bool still);                 // the card no longer answers; still: ask it also when nothing was read for a second. Main thread, may read
uint32_t hgSdLidSleep(uint32_t *framesShut, void (*idle)(void));   // the lid's one request (interface 2.5, section 3a)
uint32_t hgSdBrightness(uint32_t level);   // the screens' brightness, 0 to 4 (HGA_SD_BRIGHTNESS): the answer's status
// Borrow the existing SD bounce buffer until the next SD call. NULL on any
// failed/partial batch; main-thread lookup consumes each pair before more IO.
const uint8_t *hgSettingsRead(unsigned index, unsigned count);
uint32_t hgSettingsRecord(unsigned op, unsigned index, void *record);
void hgSdWord(uint32_t word);              // before the game: what the scene's sound goes by, for the ARM7, once a picture (hand.h, handWord)
#if QUICK_SWAP
bool hgSdHop(uint32_t op, uint32_t word, void *to, uint32_t bytes, uint32_t *no);   // games that wait (home_hop.h)
void hgSdHopLive(uint32_t live[3]);
#endif
bool hgSdBusy(void);                       // a request is out and its reply not in yet
// A read that goes on by itself while the next picture is drawn. First thread; the buffer 32-byte aligned, in lent memory, and not
// touched, nor given back, before it is in. Its number; 0: not asked (use hgSdReadSectors). Any other request lets it end first; leaving waits for it.
uint32_t hgSdPost(uint32_t sector, uint32_t count, void *buffer);
int hgSdPosted(uint32_t number, bool wait);  // that one: 0 still on its way, 1 read, -1 not read (or more than eight ago)
bool hgSdPostOpen(void);                   // one is on its way, whoever asked for it
void hgSdFinish(void);                     // until none is on its way

#ifdef __cplusplus
}
#endif
