#include "graphics/topBox.h"
#include "graphics/clipFade.h"
#include "graphics/launchCard.h"
#include "gamePreview.h"
#include "pngSize.h"
#include "previewSlotCache.h"
#include "previewMotion.h"

#include <nds.h>
#include "common/homeGuestFixed.h"
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#endif
#ifdef HOME_GUEST_HW
#include "graphics/topSprites.h"
bool homeSoundLidHeard();        // homeGuest/menuHome.cpp: Home's own mixer
u32 homeSoundClipStartVb();
static u32 videoSoundVb;         // when the picture was last set against the sound
#endif
#include <cerrno>
#include <dirent.h>
#include <new>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "common/lodepng.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "wholeCopy.h"
#include "common/twlmenusettings.h"
#include "common/logging.h"
#include "cardRun.h"
#include "gameSfx.h"
#include "sound.h"
#include "gameCase.h"
#include "homeRoom.h"
#include "navBeside.h"
#include "previewPlaces.h"
#include "navGameIdentity.h"
#include "navGameKey.h"
#ifdef HOME_GUEST
#include "homeGuest/menuHome.h"
#endif
#include "fileBrowse.h"
#include "ndsheaderbanner.h"
#include "navCatalogue.h"
#include "navInput.h"
#include "navTransition.h"
#include "navObjectScene.h"
#include "navTrace.h"
#include "streamingaudio.h"
#include "myDSiMode.h"
#include "graphics/ThemeTextures.h"
#include "graphics/graphics.h"
#include "gameCover.h"
#include "quickSwapPage.h"
#include "common/navHooks.h"

/* ---------------------------------------------------------------------------
 * "TWPV" video format, version 1
 *
 *   offset  size  field
 *   0       4     magic, "TWPV"
 *   4       1     version, 1
 *   5       1     fps (10-15 in practice; 1-60 accepted)
 *   6       2     frame count
 *   8       2     width, must be 256
 *   10      2     height, must be 192
 *   12      1     bits per pixel, must be 8
 *   13      1     flags, 0
 *   14      2     reserved  -> header is 16 bytes
 *   16      512   palette, 256 x u16 ABGR1555 (opacity bit is set on load)
 *   528     ...   frames, each 49152 bytes of 8-bit palette indices,
 *                 256x192, top-left origin, no compression
 *
 * All multi-byte fields are little-endian. For uncompressed clips the loader
 * also accepts an 18-byte header (a u32 reserved field) by checking the file
 * size against both layouts, so a generator that writes either will work.
 *
 * flags bit 1: a frame index. A table of `count` u32 little-endian ABSOLUTE
 * file offsets, one per frame in order, sits immediately after the palette (at
 * 528, length count*4); the frames follow it. Jumping to frame k is then a seek
 * to table[k], which is what lets the player skip forward to catch up after a
 * stall instead of playing missed frames late.
 *
 * flags bit 2: frames are LZ4 BLOCK format (a raw block - no frame header, no
 * size prefix inside the block); decompressed size is always 49152. Framed the
 * same way as bit 0: u32 little-endian compressed length, then the block.
 *
 * v2: if flags bit 0 is set, the frames are PackBits-compressed. Each frame is
 * then a u32 little-endian compressed length followed by that many bytes, and
 * frames are NOT a fixed stride - they are read strictly in order, seeking back
 * to the first frame to loop. PackBits is the Apple definition: a header byte n
 * where 0..127 means copy the next n+1 bytes literally, 129..255 means repeat
 * the next single byte 257-n times, and 128 is a no-op. Every frame decodes to
 * exactly 49152 bytes.
 * ------------------------------------------------------------------------ */

#define PREVIEW_DIR_SD "sd:/_nds/TWiLightMenu/preview"
#define PREVIEW_DIR_FC "fat:/_nds/TWiLightMenu/preview"

// Owned by graphics.cpp / fileBrowse.cpp; poked on release so the top-screen
// furniture and the box art redraw themselves on the next frame.
extern bool reloadDate;
extern bool reloadTime;
extern bool boxArtLoaded;
extern bool shouldersRendered;
extern int file_count;
extern volatile u32 vblankCount;

#define PREVIEW_W 256
#define PREVIEW_H 192
#define PREVIEW_PIXELS (PREVIEW_W * PREVIEW_H)
#define PREVIEW_BYTES (PREVIEW_PIXELS * 2)      // 98304, one 16-bit frame
#define PREVIEW_IDX_BYTES PREVIEW_PIXELS        // 49152, one 8-bit index frame
static_assert(PreviewFrameSlots::kPixels == PREVIEW_PIXELS, "preview slot matches the frame");
static_assert(static_cast<int>(PreviewFrameSlots::kBytes) == PREVIEW_BYTES, "preview slot matches the RGB frame");
static_assert(PreviewFrameSlots::kCount == GAMEPREVIEW_MAX_FRAMES, "preview slot count");

// Card I/O ceilings, per menu frame. The browse loop polls keys once per
// iteration, so an iteration must stay inside one frame.
#define PREVIEW_READ_CHUNK (8 * 1024)           // stills
// Video read-ahead is sized to the LOOP rate, not the vblank rate: the browse
// loop runs at roughly 30 iterations/s, so at 20fps it must make ~1.5 frames of
// progress per iteration. Up to two of these per iteration = a whole frame.
#define PREVIEW_VIDEO_READ_CHUNK (24 * 1024)

// Worst case for PackBits is the input plus one header byte per 128, so a frame
// can in principle grow slightly. This is the cap the loader will accept.
#define PREVIEW_PACK_MAX (PREVIEW_IDX_BYTES + 1024)

// First read of a compressed frame. LZ4 averages 23.7KB a frame on real
// footage, so one read of this size finishes the average frame in a single
// iteration; anything bigger takes a second, smaller read. Never two in the
// same iteration - that is what held 1206 frames of 2419 and halved the rate.
#define PREVIEW_VIDEO_FIRST_CHUNK (32 * 1024)

// Frames whose index we are willing to cache in RAM (4 bytes each).
#define PREVIEW_MAX_INDEXED 8192

// The DS sound clock, 33513982/2. Only used to turn a sample count into
// milliseconds for the log; every comparison is done in samples.
#define GAMEPREVIEW_SOUND_CLOCK 16756991u

// Sub-engine BG3 bitmap bases, in the 16KB units BGxCNT counts. VRAM bank C is
// 128KB, so two 8-bit 256x256 buffers (64KB each) fit at 0 and 64KB.
#define PREVIEW_VRAM_BASE 0x06200000
#define PREVIEW_PAGE_A 0
#define PREVIEW_PAGE_B 4

// Legacy still-to-still dissolve steps. Preview entry/exit use the display-
// clock curves in previewMotion.h; their pacing must not depend on loop speed.
#define PREVIEW_DISSOLVE_STEPS 3

// The once-per-boot preview.log size cap, shared with the other writer of the
// file. Defined next to that writer, navLogService() in navCatalogue.cpp, and
// declared here rather than in a header because these two files are its only
// callers.
void previewLogCapOnce();

namespace {

enum State {
	StOff,
	StProbeVideo,      // one fopen of clip.pv
	StProbeStill,      // one fopen of 0.bin
	StProbePng,        // one decode attempt of 0.png
	StLoadFirst,       // chunked read of the first image
	StIntro,           // ease in from whatever was on the top screen
	StShowing,         // a still is up
	StDissolve,        // easing between stills
	StVideoPlay        // TWPV playback
};

State state = StOff;
bool exitActive = false, unavailable = false;
u32 exitStartVb = 0, exitLastVb = 0;
u32 introStartVb = 0, introLastVb = 0;
bool introStarted = false;
// THE STAGE IS LEFT FIRST. What stands on the top screen when a preview is asked for (the held game's card, a box, a
// folder) goes by its own motion, some 10 frames of it. The picture used to take the screen at once: whatever of the
// thing was left stood still, and stayed, until the picture had come up over it (the owner, 2026-12-22: "a hesitation
// kind of stutter"). Now the screen is taken when the thing is gone; its clip is opened and its sound primed meanwhile.
bool captureDue = false;
u32 captureAskedVb = 0;
constexpr u32 LeavePatience = 40, StagePatience = 40;
// The clip's second frame is read before the ease-in begins, and is the one the clip's own mode begins with: until it
// is due the ease-in's last picture stands, the same frame 0. So the clip moves on right after the ease-in.
bool introStaged = false;
bool stageMade = false;         // Home: the stage this clip will leave lies in the menu's copy of the screen (cleanStage)
// The clip comes by the screen's mixer (graphics/clipFade.h): its frame 0 lies in `scratch` as it is, one byte a dot.
bool introByLayer = false, introLayerAsked = false;
volatile bool leftEarly = false, earlyBack = false;
// A start from the row over a running clip: the clip leaves the screen with the press, as under a step, and runs on unseen
// until its sound is silent; its picture of that moment is kept (launchVideoStash) and is what B brings back.
bool launchLayer = false, launchBackAsked = false, launchByCard = false;
unsigned displayedCoverage = 0, pendingCoverage = 0;
unsigned introBaseCoverage = 0, exitBaseCoverage = 0;
unsigned introKept = 0;         // of a step of the way in that was mixed while a press came: it stays in the menu's copy, not shown
u32 coverageTicket = 0;
bool coverageQueued = false;

void trackCoverage(unsigned amount) {
    // The one before it has been shown and nobody asked meanwhile: what the screen shows is that one, not the one before that.
    if (coverageQueued && (s32)(tex().bgSubCommitSeqDone() - coverageTicket) >= 0) displayedCoverage = pendingCoverage;
    pendingCoverage = std::min(32u, amount);
    coverageTicket = tex().bgSubCommitSeqPending();
    coverageQueued = true;
}

// One 96KiB RGB slot each. Video ensures slot 0 only; a still ensures the
// frame it is about to store. Not one contiguous block of three frames.
PreviewFrameSlots previewSlots;
u16 *scratch = NULL;            // Blend workspace / captured outgoing screen.
// Exit-fade backdrop. Slot 2 when that still is already allocated, otherwise
// a buffer owned only for the fade so video does not keep slots 1 and 2.
u16 *exitPlate = NULL;
bool exitPlateOwned = false;
// Let go on its way in, or just come: the menu's copy of the screen holds its last mix (`scratch` keeps it), of strength exitHeld
// (of 32). It goes into the stage evenly, a mix a refresh, from exitFrom, the strength on the screen: that last mix may not have
// been shown yet, and nothing gets stronger after a press. It takes only as long as that strength needs.
bool exitPlain = false, exitUnmixed = false;   // unmixed: that copy holds the bare stage by now, the screen does not
unsigned exitFrom = 0, exitHeld = 0;
// Video launch freeze. First half is the front-page indices, second half is
// the in-flight decoder bytes. Borrows slot 0: its introductory RGB picture
// is no longer used after the switch to video. Never freed with the launch.
u16 *launchVideoStash = NULL;
int frameCount = 0;             // Contiguous still frames decoded for this title.
bool scanDone = false;
int shownFrame = 0;
int nextFrame = 0;
int holdCounter = 0;
int dissolveStep = 0;
bool launchHeld=false, launchFrozen=false, launchReturning=false;
bool launchVideo=false, launchPicture=false, launchSwitched=false, launchResumeRequested=false;
bool launchBackgroundOwned=false;
u16 *filmBar=nullptr; int filmRows=0;
bool launchFilm=false;           // Home: a scene shows the clip's last picture (gamePreviewFilm); no blend of its own then
u16 *launchBackground=nullptr;
u32 launchFreezeVb=0, launchFrameVb=0, launchAudioCursor=0;
int launchVideoFrame=0;
int launchFade=0;
unsigned launchCoverage=0;
// The lid (customSleep, main.cpp): see gamePreviewLidClose() below.
bool lidHeld = false;          // from the lid closing until the footage runs again
bool lidFrozen = false;        // the footage has stopped: its sound is silent at the speaker, or it has none
bool lidWoken = false;         // the lid is open again
bool lidLive = false;          // the browse loop was driving the preview when the lid closed
bool lidAudioSynced = false;   // the video's clock is the clip's: resume waits for the sound to be heard
u32 lidFreezeVb = 0, lidWakeVb = 0;
u64 lidHeldBase = 0;           // the mixer's silent-sample count when the lid closed
s32 lidCarry = 0;              // the part of a vblank the last shift could not take (x 1/280095, +-half)
u32 lastTickVb = 0;            // the last vblank gamePreviewTick() ran
bool videoClockIsClip = false; // videoStartVb was taken from the clip's audible zero
bool introToVideo = false;
bool owningTopScreen = false;

char titleStem[192] = {0};
// Set once nothing was found under the file's name: the same places are then looked in under what the game is
// (navGameKey: its ID), so a renamed game keeps its preview. Empty for homebrew, which has only its file's name.
char titleKey[NavGameIdentity::KeySize] = {0};
// The clip lying beside the game itself (navBeside.h) comes before both; cleared once there turned out to be none.
bool titleBeside = false;
// What the last probed title turned out to have, so revisiting it does not walk
// the card again. A title with nothing at all is the common case while
// scrolling, and it used to cost three fopens every single time.
enum ProbeKind { PkUnknown = -1, PkNone = 0, PkVideo, PkBin, PkPng, PkByKey = 8, PkBeside = 16 /* added to a kind found by ID, or beside the game */ };
#define PROBE_CACHE 8
char probedStem[PROBE_CACHE][192] = {{0}};
s8 probedKind[PROBE_CACHE] = {0};
int probedNext = 0;

int probeLookup(const char *stem) {
	for (int i = 0; i < PROBE_CACHE; i++)
		if (probedStem[i][0] && strncmp(probedStem[i], stem, sizeof(probedStem[0]) - 1) == 0)
			return probedKind[i];
	return PkUnknown;
}

void probeRemember(const char *stem, int kind) {
	for (int i = 0; i < PROBE_CACHE; i++) {
		if (probedStem[i][0] && strncmp(probedStem[i], stem, sizeof(probedStem[0]) - 1) == 0) {
			probedKind[i] = (s8)kind;
			return;
		}
	}
	strncpy(probedStem[probedNext], stem, sizeof(probedStem[0]) - 1);
	probedStem[probedNext][sizeof(probedStem[0]) - 1] = 0;
	probedKind[probedNext] = (s8)kind;
	probedNext = (probedNext + 1) % PROBE_CACHE;
}
void probeFound(int kind) { probeRemember(titleStem, kind + (titleBeside ? PkBeside : titleKey[0] ? PkByKey : 0)); }
char loadPath[320] = {0};

// Chunked loading state, shared by stills and video.
FILE *loadFile = NULL;
int loadSlot = -1;
u32 loadOffset = 0;
bool loadBroken = false;

// --- video ---------------------------------------------------------------
// The DS can show an 8-bit paletted bitmap directly, so a TWPV frame needs no
// palette expansion at all: read the 48KB of indices into main RAM, DMA them
// into the off-screen VRAM page, and flip BG3's bitmap base at vblank. No copy
// at flip time, so tearing is impossible and the per-frame CPU cost is nil.
u8 *idxStage = NULL;            // Decoded frame, ready for the DMA.
u8 *packBuf = NULL;             // Compressed frame as read, with its length prefix.
// Two pack buffers, so the read for the next frame is in flight across this frame's LZ4
// decode and its VRAM DMA. Slot 1 is only allocated if the asynchronous engine is actually
// used, so CARD_ASYNC=0 keeps round 18a's footprint exactly.
u8 *packAlloc[2] = {NULL, NULL};   // the allocations
u8 *packBase[2] = {NULL, NULL};    // 32-byte-aligned bases; packBuf is packBase[s] + the
                                   // frame's sector skew when the direct reader is armed.
CardRun videoRun;               // Sector runs for clip.pv, or unarmed = read with fread.
bool cardGeomLogged = false;    // The geometry line is the same all session; log it once.

// --- the asynchronous read in flight, if any ------------------------------------
// At most one, always for a whole frame, always into the slot the decoder is not using.
cardRunHandle videoAsyncH = -1;
int videoAsyncFrame = -1;       // which frame those bytes are
int videoAsyncSlot = 0;
u32 videoAsyncBytes = 0;
enum VideoCodec { VcRaw = 0, VcPackBits, VcLz4 };
int videoCodec = VcRaw;
bool videoPacked = false;       // Either compressed codec: frames are length-prefixed.
u32 *videoIndex = NULL;         // Cached offset table, when the clip carries one.
long videoFileSize = 0;
bool videoIndexed = false;      // TWPV flags bit 1: per-frame offset table present.
u32 videoIndexStart = 0;        // File offset of that table.
u32 videoLoop = 0;              // Which pass through the clip we are on.
u32 videoLastWrapVb = 0;        // Latched vblank of the previous wrap.
// The browse loop runs at about 1.8 vblanks an iteration, so the moment it
// NOTICES a wrap is up to a couple of vblanks after the frame actually went up.
// The ISR that performs the flip stamps the true vblank here instead, which is
// what makes the logged span read a clean 480 rather than 478-481. Nothing is
// controlled from any of this - it is the instrument, not a feedback path.
volatile bool videoWrapPending = false;   // main loop -> ISR: this flip is a wrap
volatile bool videoWrapLatched = false;   // ISR -> main loop: stamped and ready
volatile u32 videoWrapVb = 0;             // the stamp
u32 videoWrapLoop = 0;
int videoWrapFrame = 0;         // Frame index the wrap actually flipped on:
                                // 0 unless frames were skipped across the
                                // loop boundary.
u32 statFramesSkipped = 0;      // Frames dropped to catch up after a stall.
u32 videoFramePos = 0;          // File offset of the frame being read (v2).
u32 videoNextPos = 0;           // Where the frame after it starts (v2).
u32 videoRawNeed = 0;           // 4 + compressed length, 0 until the prefix is in.
u32 statFramesDecoded = 0;
u16 palette[256] = {0};
int videoFrontPage = PREVIEW_PAGE_A;
int videoBackPage = PREVIEW_PAGE_B;
bool video8bpp = false;         // BG3 is currently an 8-bit paletted bitmap.
volatile bool videoRestorePending = false;
volatile bool videoFlipPending = false;
volatile bool videoSwitchPending = false;
u16 videoSavedBg3Cnt = 0;       // The theme's own 16-bit BG3 config.
u16 videoSavedPalette[256] = {0};   // The theme's whole sub palette, restored on release.
int videoStageFrame = 0;        // Frame index currently being read.
bool videoStageDone = false;
// Set when frame 0 came out of the catalogue instead of the card: the clip's
// own file still has to be opened for frame 1 onwards, and that one fopen
// happens on an ease-in tick rather than on the tick the cursor settled -
// round 3's rule, one blocking filesystem call per menu frame, is what keeps
// quick d-pad taps from going missing. Cleared on EVERY reset path: left
// armed, the next title's stock StIntro would open clip.pv a second time and
// leak the handle the stock probe had already taken.
bool navOpenPending = false;
int videoFpsAcc = 0;            // Fixed-point frame pacing, so 24fps works too.
int videoFps = 12;
u32 statFlips = 0;
u32 videoDataStart = 0;
int videoFrameCount = 0;
int videoInterval = 5;          // Menu frames between video frames.
int videoCurFrame = 0;
int videoTick = 0;
u32 videoStartVb = 0;           // vblankCount when frame 0 went up.
u32 videoShownIndex = 0;        // How many frames have been handed to the flip.
u32 statIterations = 0, statBytesRead = 0;
u32 statLogVb = 0;              // vblankCount at the last periodic flush.
u32 statFramesShown = 0;        // Video frames actually put on screen.
u32 statFramesHeld = 0;         // Ticks a frame was due but the card was behind.

// Per-iteration cost instrumentation. The browse loop polls keys once per
// iteration, so "vblanks per iteration" IS the input latency. Sampled here
// because gamePreviewTick() runs exactly once per browse-loop iteration.
u32 statIterVb[4] = {0};        // 1, 2, 3, 4+ vblanks per iteration.
u32 statReadTicks = 0, statReadVb = 0;
u32 statExpandTicks = 0, statExpandVb = 0;
u32 statPlainTicks = 0, statPlainVb = 0;
u32 lastVblank = 0;
bool prevDidRead = false, prevDidExpand = false;

void videoRestoreBg();   // defined below, used by restoreTopScreen()
u32 videoFirstRead(int k);   // defined below, used by videoReadChunk()
void navOpenAbort();     // defined below, used by reset()/release()/select()

// Null until that slot has been ensured. Never an offset into another slot.
u16 *slot(int i) { return previewSlots.slot(i); }

#ifdef HOME_GUEST
// Home: all four working buffers lie in the room shared with the open case (homeRoom.h), all or none. While the case has
// it there is none, and a clip waits (StProbeVideo).
constexpr size_t PackRoom = (2 * CARDRUN_SECTOR + 4 + PREVIEW_PACK_MAX + 31) & ~size_t(31);
static_assert(PREVIEW_BYTES + PREVIEW_IDX_BYTES + 2 * PackRoom <= HomeRoom::Bytes);
bool workspace() {
	if (scratch) return true;
#ifdef HOME_GUEST_HW
	clipFadeRoomBack();
#endif
	u8 *room = static_cast<u8 *>(HomeRoom::take(HomeRoom::Clip));
#if QUICK_SWAP && defined(HOME_GUEST_HW)
	// What the choice between the open games has made ready ahead gives way to a clip: it is made again, a clip that finds no room stays away.
	if (!room) { quickSwapTrim(); room = static_cast<u8 *>(HomeRoom::take(HomeRoom::Clip)); }
#endif
	if (!room) { navTraceState("alloc.fail.preview.room"); return false; }
	scratch = reinterpret_cast<u16 *>(room);
	idxStage = room + PREVIEW_BYTES;
	for (int i = 0; i < 2; i++) packAlloc[i] = packBase[i] = idxStage + PREVIEW_IDX_BYTES + i * PackRoom;
	return true;
}
// Only while no clip runs and none leaves (gamePreviewGiveRoom).
void freeWorkspace() {
	scratch = NULL; idxStage = NULL; packBuf = NULL;
	for (int i = 0; i < 2; i++) packAlloc[i] = packBase[i] = NULL;
	HomeRoom::give(HomeRoom::Clip);
}
u32 roomAsked = 0;                        // since when a clip has been waiting for its room; 0: none is
constexpr u32 RoomWait = 60;
#endif

bool ensureScratch() {
#ifdef HOME_GUEST
	return workspace();
#endif
	if (scratch) return true;
	scratch = new (std::nothrow) u16[PREVIEW_PIXELS];
	if (!scratch) navTraceState("alloc.fail.preview.scratch");
	return scratch != NULL;
}

// Slot 0 plus the blend scratch. Rolls back a slot 0 this call just created
// when scratch cannot be taken, matching the old all-or-nothing pair, but
// never frees a slot that already held a frame. Does not allocate slots 1 or 2.
bool ensureVideoWorkspace() {
	const bool had0 = previewSlots.allocated(0);
	bool slots = previewSlots.ensureVideo();
#if QUICK_SWAP && defined(HOME_GUEST_HW)
	if (!slots) { quickSwapTrim(); slots = previewSlots.ensureVideo(); }
#endif
	if (!slots) {
		navTraceState("alloc.fail.preview.cache");
		return false;
	}
	if (!ensureScratch()) {
		if (!had0) previewSlots.freeSlot(0);
		return false;
	}
	return previewSlots.slot(0) != NULL && scratch != NULL;
}


void releaseExitPlate() {
	if (exitPlateOwned) delete[] exitPlate;
	exitPlate = NULL;
	exitPlateOwned = false;
}

void releaseLaunchHold() {
	if (launchBackgroundOwned) delete[] launchBackground;
	launchBackground = NULL;
	launchBackgroundOwned = false;
	launchVideoStash = NULL;
	launchLayer = launchBackAsked = launchByCard = launchFilm = false;
}

[[maybe_unused]] u16 *videoPage(int page) { return HG_GUEST_VALUE((u16 *)(PREVIEW_VRAM_BASE + (page * 16384)), BG_GFX_SUB + page * 8192); } // Home: the virtual engine's BG VRAM

// BG3CNT for an 8-bit 256x256 bitmap at `page`, keeping the theme's priority.
[[maybe_unused]] u16 video8Cnt(int page) {
	return (u16)((videoSavedBg3Cnt & 3) | BG_BMP8_256x256 | BG_BMP_BASE(page));
}

// A hardware visit shows the clip on the top picture's twelve sprite places (graphics/topSprites.h):
// its page for one of the two page numbers above, and what arming the switch does there.
#ifdef HOME_GUEST_HW
int hwPage(int page) { return page == PREVIEW_PAGE_B ? 1 : 0; }
// Frame 0's places 8..11 go to slots nothing shows; the blank that switches writes the other eight.
void hwArmSwitch() { topClipWrite(hwPage(PREVIEW_PAGE_B), idxStage, 8, TopOams); }
#else
inline void hwArmSwitch() {}
#endif

// 50% blend of two ABGR1555 pixels. Halving each 5-bit channel before adding
// keeps channels from bleeding into each other. The (a & b & 0x0421) term adds
// each channel's lost low bit back when both inputs had it set, so blending a
// pixel with itself is exact instead of coming out one LSB dark.
inline u16 blendHalf(u16 a, u16 b) {
	return (u16)((((a & 0x7BDE) >> 1) + ((b & 0x7BDE) >> 1) + (a & b & 0x0421)) | BIT(15));
}

__attribute__((target("arm"))) void blendInto(u16 *dst, const u16 *a, const u16 *b) {
	for (int i = 0; i < PREVIEW_PIXELS; i++) dst[i] = blendHalf(a[i], b[i]);
}

// ~49152 palette lookups. Around 3-4ms at 133MHz, so it is given a frame of
// its own: a tick that expands does no card reading.
__attribute__((target("arm"))) void expandInto(const u8 *idx, u16 *dst) {
	for (int i = 0; i < PREVIEW_PIXELS; i++) dst[i] = palette[idx[i]];
}

// The stock logPrint() writes to log.txt, which is capped and is already
// flooded by the per-iteration box-art line - Run 4 could not read anything out
// of it. These stats go to their own file, appended, so nothing is lost.
FILE *previewLogOpen() {
	if (!ms().logging || cardRunBusy()) return NULL;
    previewLogCapOnce();
    FILE *f=fopen(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/preview.log"
                                     : "fat:/_nds/TWiLightMenu/preview.log", "ab");
    if(f)navTraceLogBegin(f);
    else navTraceLogResult(false);
    return f;
}

void previewLogTerminate(char *buf, int size, int wanted);   // defined below

void previewLogTo(FILE *f, const char *fmt, ...) {
	if (!f) return;
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	const int wanted = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	previewLogTerminate(buf, (int)sizeof(buf), wanted);
	fwrite(buf, 1, strlen(buf), f);
}

/* A wrap happens on the vblank a frame flips, and writing to the card there is
 * what turned an instrumentation line into a playback defect: the fopen/write/
 * fclose pushed that iteration past the frame period, the video fell a frame
 * behind, and the (now fixed) catch-up branch froze the picture for a whole
 * loop. The line is composed at the wrap and written with the 300-vblank stats
 * block instead, so a wrap costs no card I/O at all.
 *
 * A wrap is 480 vblanks apart and the stats flush is every 300, so two pending
 * lines is already more than can normally accumulate; four is the ceiling and
 * an overflow is counted rather than silently dropped. */
#define PREVIEW_PENDING_LINES 4
#define PREVIEW_PENDING_LEN 256
char pendingLine[PREVIEW_PENDING_LINES][PREVIEW_PENDING_LEN] = {{0}};
int pendingCount = 0;
u32 statPendingDropped = 0;     // Lines composed but never written.
u32 statLogTruncated = 0;       // Lines that did not fit their buffer.

// A line must always end in a newline, whatever happened to it. A truncated
// line loses its own "\r\n" and the next one then runs on from the middle of
// it, which is worse than a short line: it makes the log unparseable exactly
// when something has gone wrong and it most needs reading.
void previewLogTerminate(char *buf, int size, int wanted) {
	if (wanted < 0 || wanted < size) return;
	statLogTruncated++;
	if (size >= 3) { buf[size - 3] = '\r'; buf[size - 2] = '\n'; buf[size - 1] = 0; }
}

void previewLogQueue(const char *fmt, ...) {
    if (!ms().logging) {
        if (!navTrace()) return;
        char note[PREVIEW_PENDING_LEN];
        va_list ap;va_start(ap,fmt);
        const int n=vsnprintf(note,sizeof(note),fmt,ap);va_end(ap);
        previewLogTerminate(note,sizeof(note),n);
        // NAV_TRACE uses the common RAM queue; only its quiet service writes.
        size_t len=strlen(note);while(len && (note[len-1]=='\r'||note[len-1]=='\n'))note[--len]=0;
        navLogNote(note);return;
    }
	if (pendingCount >= PREVIEW_PENDING_LINES) { statPendingDropped++; return; }
	va_list ap;
	va_start(ap, fmt);
	const int wanted = vsnprintf(pendingLine[pendingCount], PREVIEW_PENDING_LEN, fmt, ap);
	va_end(ap);
	previewLogTerminate(pendingLine[pendingCount], PREVIEW_PENDING_LEN, wanted);
	pendingCount++;
}

void previewLogStats(const char *why) {
    if (navTrace() && !ms().logging) {
        char note[158];
        snprintf(note,sizeof(note),"preview %.12s %.36s state=%d frame=%d/%d shown=%lu held=%lu skipped=%lu",
            why,titleStem,int(state),videoStageFrame,videoFrameCount,(unsigned long)statFramesShown,
            (unsigned long)statFramesHeld,(unsigned long)statFramesSkipped);
        navLogNote(note);
        snprintf(note,sizeof(note),"audio audible=%d prime=%d consumed=%lu dry=%lu refill=%lu stalls=%lu gain=%ld rate=%lu",
            gameSfxAudible(),gameSfxPriming(),(unsigned long)gamesfx_stat_consumed,(unsigned long)gamesfx_stat_dry,
            (unsigned long)gameSfxRefills(),(unsigned long)gameSfxStalls(),(long)(gamesfx_gain_fp>>GAMESFX_GAIN_FP),(unsigned long)gameSfxActualRate());
        navLogNote(note);
        snprintf(note,sizeof(note),"card async=%d busy=%d readKB=%lu errors=%lu pending=%lu timeouts=%lu previewDropped=%lu truncated=%lu",
            cardRunAsyncArmed(),cardRunBusy(),(unsigned long)(cardRunStatBytes()>>10),(unsigned long)cardRunStatErrors(),
            (unsigned long)cardRunStatPendingPolls(),(unsigned long)cardRunStatTimeouts(),(unsigned long)statPendingDropped,(unsigned long)statLogTruncated);
        navLogNote(note);return;
    }
	FILE *f = previewLogOpen();
	if (!f) {
		// Logging off, or the card refused the open. Either way these lines are
		// gone - say how many rather than letting the count look clean.
		statPendingDropped += (u32)pendingCount;
		pendingCount = 0;
		return;
	}

	// Everything composed since the last flush, in order, before the snapshot.
	for (int i = 0; i < pendingCount; i++) previewLogTo(f, "%s", pendingLine[i]);
	pendingCount = 0;

	const u32 vb = vblankCount - videoStartVb;
	previewLogTo(f, "%s %s: iters %lu vblanks %lu (%lu.%02lu it/s) shown %lu held %lu read %luKB\r\n",
	           why, titleStem,
	           (unsigned long)statIterations, (unsigned long)vb,
	           (unsigned long)(vb ? statIterations * 60 / vb : 0),
	           (unsigned long)(vb ? (statIterations * 6000 / vb) % 100 : 0),
	           (unsigned long)statFramesShown, (unsigned long)statFramesHeld,
	           (unsigned long)(statBytesRead >> 10));
	previewLogTo(f, "  fps %d flips %lu skipped %lu stage frame %d of %d %s%s decoded %lu restarts %lu\r\n",
	           videoFps, (unsigned long)statFlips, (unsigned long)statFramesSkipped,
	           videoStageFrame, videoFrameCount,
	           videoCodec == VcLz4 ? "lz4" : (videoCodec == VcPackBits ? "packbits" : "raw"),
	           videoIndexed ? (videoIndex ? "+index" : "+index(uncached)") : "",
	           (unsigned long)statFramesDecoded, (unsigned long)gameSfxRestarts());
	// `clip` is the clip's DATA length off its header - it cannot be an artefact
	// of anything happening at runtime, which the measured figure next to it
	// could be. `loop measured` is producer-side and says whether the tail is
	// actually reaching the ring; the two must agree. `consumed` is only ever
	// observable on a mixer-callback boundary, so it is quantised to ~2048
	// samples however the clip behaves - it is a cross-check, never an input.
	previewLogTo(f, "  clip %lu samples (loop measured %lu), delivered %lu, log lines dropped %lu truncated %lu\r\n",
	           (unsigned long)gameSfxClipSamples(), (unsigned long)gameSfxLoopSamples(),
	           (unsigned long)gameSfxDelivered(),
	           (unsigned long)statPendingDropped, (unsigned long)statLogTruncated);
	// What the card reads actually cost, measured with ARM9 TIMER3 around every sized read
	// on both paths. `reads` is iterations that issued one; `calls` is driver commands, so
	// calls/reads is how many CMD18s a frame takes (libfat's answer is one per 4KB page).
	// Both counts include the handful of reads the resolver does at open.
	// `calls`/`sectors` are now EVERY CMD18 the menu made in this window - libfat's page
	// reads and directory lookups, the clip's reads and the video's - so the fread control
	// and the direct path are comparable. `per read` is the share the video reader's own
	// sized reads caused, which is the number the design predicts: ~6.7 through libfat's
	// 4KB pages, ~7.2 through 8-sector chunks.
	previewLogTo(f, "  card: %s chunk %d reads %lu bytes %luKB us avg %lu min %lu max %lu "
	                "calls %lu (%lu.%02lu per read) sectors %lu errs %lu\r\n",
	           videoRun.armed ? "direct" : "fread", cardRunChunkSectors(),
	           (unsigned long)cardRunStatReads(), (unsigned long)(cardRunStatBytes() >> 10),
	           (unsigned long)(cardRunStatReads() ? cardRunStatUsTotal() / cardRunStatReads() : 0),
	           (unsigned long)cardRunStatUsMin(), (unsigned long)cardRunStatUsMax(),
	           (unsigned long)cardRunStatCalls(),
	           (unsigned long)(cardRunStatReads() ? cardRunStatReadCalls() / cardRunStatReads() : 0),
	           (unsigned long)(cardRunStatReads() ? (cardRunStatReadCalls() * 100 / cardRunStatReads()) % 100 : 0),
	           (unsigned long)cardRunStatSectors(),
	           (unsigned long)cardRunStatErrors());
	previewLogTo(f, "  card us: <1ms %lu <2 %lu <4 %lu <8 %lu <16 %lu >=16 %lu\r\n",
	           (unsigned long)cardRunStatHist(0), (unsigned long)cardRunStatHist(1),
	           (unsigned long)cardRunStatHist(2), (unsigned long)cardRunStatHist(3),
	           (unsigned long)cardRunStatHist(4), (unsigned long)cardRunStatHist(5));
	// The asynchronous engine. `pending` is polls that found the read still running: on a
	// prefetch that runs a frame ahead, near zero is the GOOD answer - the bytes were always
	// there when wanted. `lead` is submit to that poll, so it says how far ahead the fetch
	// runs (about a frame period when healthy), not how long the transfer took; `chunks`
	// divided by `reads` is the transfer, and it is the number the design predicts.
	previewLogTo(f, "  card async: %s subs %lu done %lu pending %lu lead us avg %lu max %lu "
	                "maxq %lu chunks %lu cancels %lu timeouts %lu\r\n",
	           cardRunAsyncArmed() ? "on" : "off",
	           (unsigned long)cardRunStatSubmits(), (unsigned long)cardRunStatCompletions(),
	           (unsigned long)cardRunStatPendingPolls(),
	           (unsigned long)cardRunStatLeadUsAvg(), (unsigned long)cardRunStatLeadUsMax(),
	           (unsigned long)cardRunStatMaxDepth(), (unsigned long)cardRunStatChunks(),
	           (unsigned long)cardRunStatCancels(), (unsigned long)cardRunStatTimeouts());
	previewLogTo(f, "  iter vblanks: 1x%lu 2x%lu 3x%lu 4+x%lu\r\n",
	           (unsigned long)statIterVb[0], (unsigned long)statIterVb[1],
	           (unsigned long)statIterVb[2], (unsigned long)statIterVb[3]);
	previewLogTo(f, "  gamesfx: consumed %lu loud %lu dry %lu refills %lu stalls %lu gain min %ld now %ld\r\n",
	           (unsigned long)gamesfx_stat_consumed, (unsigned long)gamesfx_stat_loud,
	           (unsigned long)gamesfx_stat_dry, (unsigned long)gameSfxRefills(),
	           (unsigned long)gameSfxStalls(),
	           (long)(gamesfx_stat_gain_min >> GAMESFX_GAIN_FP),
	           (long)(gamesfx_gain_fp >> GAMESFX_GAIN_FP));
    navTraceLogEnd(f);
    bool ok=!ferror(f) && fflush(f)==0;
    if(fclose(f)!=0)ok=false;
    navTraceLogResult(ok);
}

// Write out whatever is pending and nothing else. Separate from
// previewLogStats() because the paths that need it - the launch, a music
// reload - are leaving, and the stats snapshot has either already been written
// by gamePreviewRelease() or is about to be meaningless.
void previewLogFlushPending() {
	if (pendingCount <= 0) return;
	FILE *f = previewLogOpen();
	if (!f) {
		statPendingDropped += (u32)pendingCount;
		pendingCount = 0;
		return;
	}
	for (int i = 0; i < pendingCount; i++) previewLogTo(f, "%s", pendingLine[i]);
	pendingCount = 0;
    navTraceLogEnd(f);
    bool ok=!ferror(f) && fflush(f)==0;
    if(fclose(f)!=0)ok=false;
    navTraceLogResult(ok);
}

void videoAsyncDrop();   // defined with the async reader below

void closeLoad() {
	if (loadFile) { fclose(loadFile); loadFile = NULL; }
	videoAsyncDrop();          // nothing may still be in flight into a buffer we reuse
	cardRunClose(&videoRun);   // the run list belongs to the file that just closed
	loadSlot = -1;
	loadOffset = 0;
	loadBroken = false;
}

const char *previewDir() { return sys().isRunFromSD() ? PREVIEW_DIR_SD : PREVIEW_DIR_FC; }

// Which of its folders are there: without one for its name and its ID a game has no preview, and that needs no rest to be asked.
// On a card nobody filled the box so comes with the step, not after the row has stood.
// Read a few names a tick: in one go the card took five refreshes, and whatever moved up there stood for as long. A folder with far
// more in it than its letters: every sixteenth tick is the game's own, and the rest comes with the next ones. True: the tick was used.
PreviewPlaces places;
DIR *placesDir = nullptr;
bool placesLook() {
	if (places.asked) return false;
	const auto done = [](bool all) { places.known = all; places.asked = true; if (placesDir) closedir(placesDir); placesDir = nullptr; };
	const unsigned step = places.step++;
	if (step % 16 == 15) return false;
	errno = 0;
	if (!step) {
		if (placesDir) closedir(placesDir);                   // something was written there meanwhile: anew
		placesDir = nullptr; places.none(false);
		if (access(previewDir(), F_OK) != 0) done(errno == ENOENT);
		return true;
	}
	if (step == 1) { placesDir = opendir(previewDir()); if (!placesDir) done(false); return true; }
	for (int n = 0; n < 8; ++n) {
		const dirent *const e = readdir(placesDir);
		if (!e) { done(errno == 0); break; }
		places.note(e->d_name);
	}
	return true;
}
// `unlooked`: in a list that never read the folder ("Recently played") nobody knows what lies beside the game. The box then comes
// with the step all the same, as with the catalogue's answer; the rest still asks, and a preview found there takes over.
bool noPlaceFor(int slot, bool unlooked = false) {
	if (!places.known) return false;
	const std::string name = navSlotFile(slot);
	return !name.empty() && !places.has(gamePreviewBucket(name.c_str())) && !places.has(gamePreviewBucket(gameTid[slot]))
	       && (navSlotBeside(slot, NavBeside::Preview).empty() || (unlooked && navSlotBesideUnread(slot)));
}

bool buildPath(const char *leaf) {
	if (titleBeside) {
		const std::string own = navSlotBeside(CURPOS, NavBeside::Preview);
		if (own.empty() || own.size() >= sizeof(loadPath)) return false;
		strcpy(loadPath, own.c_str());
		return true;
	}
	const char *name = titleKey[0] ? titleKey : titleStem;
	int n = snprintf(loadPath, sizeof(loadPath), "%s/%c/%s/%s",
	                 previewDir(), gamePreviewBucket(name), name, leaf);
	return n > 0 && n < (int)sizeof(loadPath);
}

bool buildIndexedPath(int index, const char *ext) {
	char leaf[16];
	snprintf(leaf, sizeof(leaf), "%d%s", index, ext);
	return buildPath(leaf);
}

void restoreTopScreen(bool keepBatch = false) {
	exitActive = false;
	if (!owningTopScreen) return;
	clipFadeDrop();
	leftEarly = false;
	tex().deferBgSub(true);

	// Put BG3 back to the theme's 16-bit bitmap FIRST - everything below draws
	// 16-bit pixels and would be nonsense in 8-bit paletted mode.
	videoRestoreBg();

	// drawTopBg() repaints the whole top screen from the theme background, so
	// every other element on it is gone. All of them are cache-gated and will
	// not come back on their own, so invalidate each one and redraw it.
	tex().resetProfileName();
	tex().resetCachedBatteryLevel();
	reloadDate = true;
	reloadTime = true;
	boxArtLoaded = false;
	// drawShoulders() writes the top screen too, and nothing else ever redraws
	// it - so without this the L Prev / Next R labels stayed missing after a
	// preview, which is the residual band the capture kept seeing.
	shouldersRendered = false;

	// Clear this first: the draws below are suppressed while it is set.
	owningTopScreen = false;

	// Compose background + username + volume + battery into the shadow buffer
	// and send the lot out with ONE vblank DMA. Done one at a time, each of
	// those spins on VCOUNT and costs a frame of its own, so the top screen
	// would visibly rebuild itself every time the cursor left a preview.
	tex().deferBgSub(true);
	// A complete backdrop, never the photo background's bare key-coloured
	// window (V59r/V59r2: a magenta panel for ~390 ms after B left a running
	// preview, then a strip). With box art on, the navigation stage is what
	// comes back - an object, a case or the empty stage - so use its
	// photo-free backdrop rather than flashing the photo or "No photo." in
	// between (the owner, 2026-09-18). Photo-only mode gets the photo back.
	tex().drawTopBg(ms().showBoxArt != 0);
	// The user name is the one top-screen element whose COLOURS are baked into
	// the bitmap here and then cached, so it cannot recolour itself later. At
	// this point the sub palette is still the video clip's: videoRestoreBg()
	// above only armed the handover, and the VBlank branch that actually does
	// `tonccpy(BG_PALETTE_SUB, videoSavedPalette, ...)` is held off until this
	// whole composite is queued and the defer is dropped. Baking from the
	// hardware palette therefore painted the name in the clip's colours and
	// left it there for good (the pastel theme's name went pink -> cyan and
	// stayed). Hand it the palette that is about to be restored instead.
	tex().drawProfileName(videoRestorePending ? videoSavedPalette : NULL);
	// drawTopBg() above erased the whole top screen, including the volume HUD
	// rect if it was mid-reveal. Paint it back into this SAME deferred
	// composite; it no-ops when the HUD has faded out.
	tex().drawVolumeHudInComposite();
	tex().drawBatteryImageCached();
	tex().drawShoulders(PAGENUM > 0, file_count > 0 && PAGENUM < (file_count - 1) / 40, true);
	// Date and time belong in THIS composite too, not a frame or two later -
	// leaving a preview otherwise showed a status bar with the username and no
	// clock, the in-between screen the owner reported as "missing all the other
	// stuff" (2026-09-20). The plain drawCurrentDate/Time are NOT enough here:
	// they stand down while gamePreviewOwnsTopScreen(), and that stays true
	// through videoRestorePending, which videoRestoreBg() above has just set for
	// every VIDEO preview. So after a video they drew nothing, and the clock
	// arrived only after the vblank handoff and the next main-loop pass. The
	// composite variants write the shadow alone and are not gated on ownership.
	drawCurrentDateInComposite();
	drawCurrentTimeInComposite();
	// The status bar for the screen as it will be once handed back, composed now,
	// while this batch is still deferred, so neither can go out without the other.
	tex().prepareStatusBar(gameCoverActive(), /*forRestore=*/true);
	tex().queueBgSubCommit();
	trackCoverage(0);
	if (!keepBatch) tex().deferBgSub(false);

	// The clock and date write VRAM directly rather than the shadow buffer, so
	// they must not be drawn before that DMA - it would erase them. They are
	// flagged for redraw instead and land on the next frame, which is also how
	// the box art comes back.
}

void resetStills() {
	previewSlots.clearReady();
	frameCount = 0;
	scanDone = false;
	shownFrame = nextFrame = 0;
}

void resetVideo() {
	videoFrameCount = 0;
	videoStartVb = 0;              // every clip waits for its own start (gamePreviewSoundWait)
	videoCurFrame = videoStageFrame = 0;
	videoStageDone = false;
	videoTick = 0;
	videoDataStart = 0;
	videoFpsAcc = 0;
	videoLastWrapVb = 0;
	videoWrapPending = false;
	videoWrapLatched = false;
	videoWrapVb = 0;
	videoWrapLoop = 0;
	pendingCount = 0;
	statPendingDropped = 0;
	statLogTruncated = 0;
	videoWrapFrame = 0;
	videoFlipPending = false;
	videoSwitchPending = false;
	videoPacked = false;
	videoCodec = VcRaw;
	videoIndexed = false;
	videoIndexStart = 0;
	videoRawNeed = 0;
	videoLoop = 0;
	videoFramePos = videoNextPos = 0;
	videoClockIsClip = false;
	// A lid hold belongs to the clip it froze: a new or released one starts free.
	lidHeld = lidFrozen = lidWoken = lidAudioSynced = false;
	lidCarry = 0;
}

// Put BG3 back the way the theme had it. Must happen before anything repaints
// the 16-bit top screen.
void videoRestoreBg() {
	// Disarm FIRST, unconditionally. Releasing while the one-shot mode switch
	// was still armed used to leave it armed, and the IRQ would then flip BG3
	// into 8-bit paletted mode after the theme had already repainted in 16-bit.
	videoFlipPending = false;
	videoSwitchPending = false;
	videoWrapPending = false;   // nothing left to stamp; do not arm the next clip
	if (!video8bpp) {
		if (!videoRestorePending) tex().lockBgSub(false);
		return;
	}
	// Keep VRAM protected until a complete replacement and its mode change
	// can be published together by the VBlank handler.
	videoRestorePending = true;
	video8bpp = false;
}

void reset() {
	closeLoad();
	resetStills();
	resetVideo();
	holdCounter = dissolveStep = 0;
	introToVideo = false;
	navOpenAbort();
	titleStem[0] = titleKey[0] = 0;
	titleBeside = false;
	state = StOff;
#ifdef HOME_GUEST
	roomAsked = 0;
#endif
}

bool featureUsable() {
	// The preview owns the whole top screen, so keep it to the DSi theme, and
	// to consoles with the RAM for a frame cache. Macro mode drives the top
	// screen differently, so stay out of its way.
	return ms().gamePreview != 0 && ms().theme == TWLSettings::EThemeDSi
	       && !ms().macroMode && dsiFeatures();
}

bool stageLeaving() { return navObjectLeaving() || gameCaseLeaving() || HG_GUEST_VALUE(false, clipFadeLeaving()); }   // Home: or the last clip

// Capture whatever is on the top screen right now, so the first image can ease
// in from it rather than cutting.
void captureNow() {
	captureDue = false;
	if (introByLayer) { owningTopScreen = true; return; }
	// A new intro replaces the exit fade. A plate that was only borrowed
	// for that fade is freed here; a still slot used as the plate is not.
	releaseExitPlate();
    introBaseCoverage = (exitActive || videoRestorePending) && coverageQueued &&
        tex().bgSubCommitQueued() && tex().bgSubCommitSeqPending() == coverageTicket
        ? pendingCoverage : gamePreviewDisplayedCoverage();
	// During a return from 8-bit video, VRAM can still contain indexed pixels.
	// Its complete RGB replacement is already in the shadow buffer. Preserve
	// that composite and its queued mode handoff when a new preview interrupts.
	const u16 *current = (exitActive || videoRestorePending)
		? tex().bgSubShadow() : tex().beginBgSubModify();
	if (!(exitActive && exitPlain && exitUnmixed)) wholeCopy(scratch, current, PREVIEW_BYTES);   // else it is what stands there
	exitActive = false;
	owningTopScreen = true;   // Stops the clock and icons drawing over us.
}
// Frame 0 is where it is wanted: its buffer is the second frame's.
void stageSecond() {
	if (introStaged || !loadFile) return;
	introStaged = true;
	loadOffset = 0;
	if (videoFrameCount > 1) { videoStageFrame = 1; videoStageDone = false; videoFramePos = videoNextPos; }
}
#ifdef CLIP_FADES
// The stage the clip will leave behind, made while it comes up: the theme's own, with nothing standing on it. What it covers
// can still hold a folder or a box (the menu's copy of the screen is as it was), and that came back for a moment.
void cleanStage() {
	owningTopScreen = false;               // or the parts below keep out of the way of the clip
	tex().deferBgSub(true);
	tex().drawTopBg(ms().showBoxArt != 0);
	tex().resetProfileName();
	tex().resetCachedBatteryLevel();
	tex().drawProfileName(videoSavedPalette);
	tex().drawVolumeHudInComposite();
	tex().drawBatteryImageCached();
	tex().drawShoulders(PAGENUM > 0, file_count > 0 && PAGENUM < (file_count - 1) / 40, true);
	drawCurrentDateInComposite();
	drawCurrentTimeInComposite();
	tex().deferBgSub(false);
	tex().cancelBgSubCommit();             // it goes out when the clip goes
	owningTopScreen = true;
	stageMade = true;
}
#endif
void introWithoutLayer() {
	if (!introByLayer) return;
	introByLayer = false;
	if (slot(0)) expandInto(reinterpret_cast<const u8 *>(scratch), slot(0));
}
void introPicture() {
	introLayerAsked = false;
#ifndef CLIP_FADES
	expandInto(idxStage, slot(0));
#else
	introByLayer = true;
	memcpy(scratch, idxStage, PREVIEW_IDX_BYTES);
	DC_FlushRange(scratch, PREVIEW_IDX_BYTES);
	clipFadeColours(palette);
#endif
}
bool captureOutgoing() {
	if (!ensureScratch()) return false;
	introStarted = introStaged = false;
	stageMade = false;                     // the last clip's
	introKept = 0;
	dissolveStep = 0;
	state = StIntro;
	captureAskedVb = vblankCount;
	if (exitActive || videoRestorePending) introWithoutLayer();
	captureDue = !exitActive && !videoRestorePending && stageLeaving();
	if (!captureDue) captureNow();
	return true;
}

// --- video helpers -------------------------------------------------------

bool allocVideoBuffers() {
	// One staging buffer for decoded indices; the second frame buffer lives in
	// VRAM as the off-screen page. packBuf is only needed for compressed clips.
#ifdef HOME_GUEST
	return workspace();
#endif
	if (!idxStage) idxStage = new (std::nothrow) u8[PREVIEW_IDX_BYTES];
	if (!idxStage) navTraceState("alloc.fail.preview.indices");
	return idxStage != NULL;
}

// The direct reader moves whole sectors, so the pack buffer carries a sector of slack at
// each end and a frame's bytes sit at (videoFramePos & 511) inside it. Every transfer then
// starts at packBase + a multiple of 512: word aligned, which is what keeps the ARM7 on its
// 5-instruction drain loop instead of the 13-instruction one, and always inside this
// allocation. The slack is only ever written with the file's own neighbouring bytes, because
// buffer address minus file offset is constant for the whole of a frame's read.
bool allocPackSlot(int i) {
#ifdef HOME_GUEST
	return workspace();
#endif
	if (!packAlloc[i]) {
		packAlloc[i] = new (std::nothrow) u8[2 * CARDRUN_SECTOR + 4 + PREVIEW_PACK_MAX + 64];
		if (!packAlloc[i]) { navTraceState("alloc.fail.preview.pack"); return false; }
		packBase[i] = (u8 *)(((u32)packAlloc[i] + 31) & ~31u);
	}
	return true;
}

bool allocPackBuffer() {
	if (!allocPackSlot(0)) return false;
	if (!packBuf) packBuf = packBase[0];
	return true;
}

// LZ4 block format. Bounds-checked on both sides: every write is clamped to the
// 49152-byte frame and every read to the compressed length, so a corrupt block
// is rejected rather than allowed to run off either buffer.
//
// Literals never overlap, so they go through tonccpy. A match whose offset is
// at least its length does not overlap either and takes the same path; only
// genuinely overlapping matches (the RLE case) fall back to a byte loop, which
// is the only way to get LZ4's defined semantics right.
bool lz4BlockDecode(const u8 *src, u32 srcLen, u8 *dst, u32 dstLen) {
	u32 si = 0, di = 0;
	while (si < srcLen) {
		const u8 token = src[si++];

		u32 lit = (u32)(token >> 4);
		if (lit == 15) {
			u8 b;
			do {
				if (si >= srcLen) return false;
				b = src[si++];
				lit += b;
				if (lit > dstLen) return false;
			} while (b == 255);
		}
		if (lit) {
			if (si + lit > srcLen || di + lit > dstLen) return false;
			tonccpy(dst + di, src + si, lit);
			si += lit;
			di += lit;
		}

		if (si >= srcLen) break;            // last sequence carries no match
		if (si + 2 > srcLen) return false;
		const u32 off = (u32)src[si] | ((u32)src[si + 1] << 8);
		si += 2;
		if (off == 0 || off > di) return false;

		u32 mlen = (u32)(token & 15);
		if (mlen == 15) {
			u8 b;
			do {
				if (si >= srcLen) return false;
				b = src[si++];
				mlen += b;
				if (mlen > dstLen) return false;
			} while (b == 255);
		}
		mlen += 4;                          // minmatch
		if (di + mlen > dstLen) return false;

		const u8 *m = dst + di - off;
		if (off >= mlen) {
			tonccpy(dst + di, m, mlen);     // no overlap: word-wide copy
		} else {
			for (u32 k = 0; k < mlen; k++) dst[di + k] = m[k];
		}
		di += mlen;
	}
	return di == dstLen;
}

// PackBits, Apple definition. Bounds-checked on both sides: a corrupt or
// truncated frame returns false and the clip falls back to holding.
bool packbitsDecode(const u8 *src, u32 srcLen, u8 *dst, u32 dstLen) {
	u32 si = 0, di = 0;
	while (si < srcLen && di < dstLen) {
		const u8 n = src[si++];
		if (n == 128) continue;                     // no-op
		if (n < 128) {
			const u32 cnt = (u32)n + 1;             // copy n+1 literals
			if (si + cnt > srcLen || di + cnt > dstLen) return false;
			tonccpy(dst + di, src + si, cnt);
			si += cnt;
			di += cnt;
		} else {
			const u32 cnt = 257u - (u32)n;          // repeat one byte 257-n times
			if (si >= srcLen || di + cnt > dstLen) return false;
			toncset(dst + di, src[si++], cnt);
			di += cnt;
		}
	}
	return di == dstLen;
}

// Parse the TWPV header off an already-open file. No directory access.
bool readVideoHeader(FILE *f, long fileSize) {
	u8 hdr[18];
	if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) return false;
	if (memcmp(hdr, "TWPV", 4) != 0) return false;
	if (hdr[4] != 1) return false;

	const int fps = hdr[5];
	const int frames = hdr[6] | (hdr[7] << 8);
	const int w = hdr[8] | (hdr[9] << 8);
	const int h = hdr[10] | (hdr[11] << 8);
	if (hdr[12] != 8) return false;                  // bpp
	if (w != PREVIEW_W || h != PREVIEW_H) return false;
	if (frames < 1 || fps < 1 || fps > 60) return false;

	if (hdr[13] & 4) videoCodec = VcLz4;             // flags bit 2
	else if (hdr[13] & 1) videoCodec = VcPackBits;   // flags bit 0
	else videoCodec = VcRaw;
	videoPacked = (videoCodec != VcRaw);
	videoIndexed = (hdr[13] & 2) != 0;               // flags bit 1
	videoFileSize = fileSize;

	long headerSize = 0;
	if (videoIndexed) {
		// The table sits at hs+512 and its first entry is the absolute offset of
		// frame 0, which must therefore be exactly past the end of the table.
		// That is an exact check, so it pins the header size down on its own.
		for (int try16 = 1; try16 >= 0 && !headerSize; try16--) {
			const long hs = try16 ? 16 : 18;
			u8 b[4];
			if (fseek(f, hs + 512, SEEK_SET) != 0) continue;
			if (fread(b, 1, 4, f) != 4) continue;
			const u32 first = b[0] | (b[1] << 8) | (b[2] << 16) | ((u32)b[3] << 24);
			if (first == (u32)(hs + 512 + (long)frames * 4)) headerSize = hs;
		}
		if (!headerSize) return false;
		videoIndexStart = (u32)(headerSize + 512);
		if (videoPacked && !allocPackBuffer()) return false;

		// Pull the whole table into RAM - a few hundred bytes for a typical
		// clip. With it, both a frame's offset AND its compressed length are
		// known without touching the card, which is what lets the first read of
		// a frame be exactly the right size.
		if (frames <= PREVIEW_MAX_INDEXED) {
			delete[] videoIndex;
			videoIndex = new (std::nothrow) u32[frames];
			if (videoIndex) {
				if (fseek(f, videoIndexStart, SEEK_SET) != 0
				    || fread(videoIndex, 4, (size_t)frames, f) != (size_t)frames) {
					delete[] videoIndex;
					videoIndex = NULL;
					logPrint("preview: index table would not read (%d frames)\n", frames);
				}
			} else {
				navTraceState("alloc.fail.preview.table");
				// The one that matters with the catalogue live: the tier pools
				// take megabytes this allocation used to have. Without the index
				// videoCanSeek() is false, and everything downstream of that -
				// no catch-up jump, no catalogue open - is a silent behaviour
				// change rather than an error.
				logPrint("preview: index table would not allocate (%d frames, %d bytes)\n",
				         frames, (int)(frames * 4));
			}
		} else {
			logPrint("preview: %d frames is over the %d the index caches; no seeking\n",
			         frames, PREVIEW_MAX_INDEXED);
		}
	} else if (!videoPacked) {
		// Fixed stride, so the file size pins the header size down exactly and
		// a 16- or 18-byte header both load.
		const long long body = (long long)frames * PREVIEW_IDX_BYTES + 512;   // 65,535 frames are more than a long holds
		if (fileSize == body + 16) headerSize = 16;
		else if (fileSize == body + 18) headerSize = 18;
		else return false;
	} else {
		// Compressed frames are variable length, so the size tells us nothing.
		// Probe instead: a sane first compressed length is what confirms where
		// the frame data starts.
		if (!allocPackBuffer()) return false;
		for (int try16 = 1; try16 >= 0; try16--) {
			const long hs = try16 ? 16 : 18;
			u8 lenBytes[4];
			if (fseek(f, hs + 512, SEEK_SET) != 0) continue;
			if (fread(lenBytes, 1, 4, f) != 4) continue;
			const u32 len = lenBytes[0] | (lenBytes[1] << 8) | (lenBytes[2] << 16)
			                | ((u32)lenBytes[3] << 24);
			if (len >= 1 && len <= PREVIEW_PACK_MAX) { headerSize = hs; break; }
		}
		if (!headerSize) return false;
	}

	u8 pal[512];
	if (fseek(f, headerSize, SEEK_SET) != 0) return false;
	if (fread(pal, 1, sizeof(pal), f) != sizeof(pal)) return false;
	for (int i = 0; i < 256; i++)
		palette[i] = (u16)((pal[i * 2] | (pal[i * 2 + 1] << 8)) | BIT(15));

	videoDataStart = (u32)(headerSize + 512);
	if (videoIndexed) videoDataStart += (u32)frames * 4;   // frames follow the table
	videoFramePos = videoDataStart;
	videoNextPos = videoDataStart;
	videoRawNeed = 0;
	videoFrameCount = frames;
	videoFps = fps;
	videoInterval = 60 / fps;
	if (videoInterval < 1) videoInterval = 1;
	return true;
}

// ONE sized read, whichever path serves it, with the hardware timer around it so the log
// can say what the blocking cost actually is instead of estimating it (round 0 of
// ds/async_card_design.md). `fileOff` is the absolute file offset the bytes start at.
//
// `direct` is false for the v1 raw path: that one reads straight into idxStage, which is the
// DMA source for the VRAM page and has no room for sector slack at either end.
//
// A direct read that fails takes this file back to fread on the spot - the frame in progress
// is finished through fread, so a resolver failure costs a log line and nothing else.
size_t previewRead(void *dst, u32 fileOff, u32 want, bool direct) {
#ifdef HOME_GUEST
    const u32 startVb=__hg_vblank_count;
#endif
	const u32 t0 = cardRunTimerTicks();
	const u32 c0 = cardRunDriverCalls();
	size_t got = 0;
	bool stalePos = false;
	if (direct && videoRun.armed) {
		got = cardRunReadSync(&videoRun, dst, fileOff, want);
		if (!got) {
			previewLogQueue("  card: fell back to fread (%s)\r\n", cardRunLastError());
			cardRunDisarm(&videoRun);
			stalePos = true;   // nothing has been moving the FILE while the runs served it
		}
	}
	if (!got) {
		// The pure-fread path is left exactly as it shipped: the caller has already seeked
		// where it always did, and nothing extra happens here.
		if (!stalePos || fseek(loadFile, (long)fileOff, SEEK_SET) == 0)
			got = fread(dst, 1, want, loadFile);
	}
#ifdef NAV_TEST_CARD
	cardRunTestWait(t0, (u32)got);
#endif
	cardRunNoteRead(t0, c0, (u32)got);
#ifdef HOME_GUEST
    ++hgVisit[HV_reads];
    hgVisit[HV_bytes]+=got;
    if (got!=want) ++hgVisit[HV_short_reads];
    hgVisit[HV_read_ticks]+=__hg_vblank_count-startVb;
    hgPeak(HV_peak_ticks,__hg_vblank_count-startVb);
#endif
	return got;
}

// --- round 18b: the whole frame, asynchronously --------------------------------------
//
// The synchronous reader below issues one sized read an iteration and waits for it. This one
// hands the ARM7 a whole frame and comes back; the browse loop then spends that time on the
// frame it already has, and the read lands somewhere inside the next iteration or two.
//
// It needs the frame index, because an asynchronous read has to know its length before it
// starts. Every clip on the cards carries one (flags 0x06); a clip without one keeps the
// synchronous path and nothing else about it changes.
bool videoAsyncWanted() {
	// Intent, not state: cardRunSubmit() arms the engine lazily on the first request, and if
	// it cannot it performs the transfer synchronously and reports it done, so this path is
	// correct either way - it just stops overlapping anything.
	return videoRun.armed && videoPacked && videoIndex != NULL && ms().cardAsync != 0;
}

// Where frame k's bytes live inside slot `slot`, at their own sector skew so the transfer
// starts on a 32-byte boundary of the buffer.
u8 *videoSlotPtr(int slot, u32 fileOff) {
	return packBase[slot] + (fileOff & (CARDRUN_SECTOR - 1));
}

// Put the read for frame k in flight. Returns false if it could not be started, in which
// case the caller uses the synchronous path for this iteration and tries again next time.
bool videoAsyncStart(int k, int slot) {
	if (k < 0 || k >= videoFrameCount) return false;
	if (!allocPackSlot(slot)) return false;
	const u32 start = videoIndex[k];
	const u32 end = (k + 1 < videoFrameCount) ? videoIndex[k + 1] : (u32)videoFileSize;
	if (end <= start) return false;
	u32 len = end - start;
	if (len > 4 + PREVIEW_PACK_MAX) return false;

	const cardRunHandle h = cardRunSubmit(&videoRun, videoSlotPtr(slot, start), start, len);
	if (h < 0) return false;
	// The video's other entry point. A submit costs the ARM9 almost nothing, but it puts
	// the CARD to work, and the prefetch ring's budget is about the card and not about who
	// blocked - so this counts as this iteration's read just as videoReadChunk's does.
	// Below the h < 0 check on purpose: a submit that was refused (queue full, engine
	// disarmed, DLDI) did no card work at all, and spending the budget on it would stand the
	// ring down for an iteration in which the card was never touched. The caller falls back
	// to the synchronous path on that return, and THAT read takes the budget itself.
	navTakeCardBudget();
	videoAsyncH = h;
	videoAsyncFrame = k;
	videoAsyncSlot = slot;
	videoAsyncBytes = len;
	return true;
}

void videoAsyncDrop() {
	if (videoAsyncH >= 0) cardRunCancel(videoAsyncH);
	videoAsyncH = -1;
	videoAsyncFrame = -1;
}

// Decode whatever landed in `slot` for frame k. Same bounds checks as the synchronous path.
bool videoAsyncDecode(int slot, u32 fileOff, u32 bytes) {
	const u8 *p = videoSlotPtr(slot, fileOff);
	if (bytes < 5) return false;
	const u32 len = p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
	if (len < 1 || len > PREVIEW_PACK_MAX || 4 + len > bytes) return false;
	const bool ok = (videoCodec == VcLz4)
	                    ? lz4BlockDecode(p + 4, len, idxStage, PREVIEW_IDX_BYTES)
	                    : packbitsDecode(p + 4, len, idxStage, PREVIEW_IDX_BYTES);
	if (!ok) return false;
	statFramesDecoded++;
#ifdef HOME_GUEST
    ++hgVisit[HV_decoded];
#endif
	return true;
}

// Returns true once a frame is staged, exactly like videoReadChunk().
bool videoReadAsync() {
	if (videoStageDone) return true;

	// A catch-up jump retargeted the reader; the bytes in flight are for a frame that is
	// no longer wanted. Cancelling waits at most one chunk and it is what guarantees the
	// ARM7 cannot write into a buffer we are about to reuse.
	if (videoAsyncH >= 0 && videoAsyncFrame != videoStageFrame) videoAsyncDrop();

	if (videoAsyncH < 0 && !videoAsyncStart(videoStageFrame, videoAsyncSlot)) return false;

	const int rc = cardRunPoll(videoAsyncH);
	// A PENDING poll is deliberately NOT counted as a read: it is an iteration that did no
	// card work at all, which is the whole point. cardRunStatPendingPolls() counts them.
	if (rc == CARDRUN_PENDING) return false;
	if (rc != CARDRUN_DONE) {
		// Cancelled, a card error, or the engine disarmed under us. Give this frame to the
		// synchronous path; it will re-read the same bytes and nothing is lost but time.
		previewLogQueue("  card: async read gave up (%s)\r\n", cardRunLastError());
		// cardRunCancel, not just forgetting the handle: the request still owns an op slot
		// and there are only four of them, so four trips through here would wedge the
		// engine into never accepting another submit.
		videoAsyncDrop();
		return false;
	}

	cardRunDelivered(videoAsyncH);
	const int doneSlot = videoAsyncSlot;
	const u32 doneOff = videoIndex[videoAsyncFrame];
	const u32 doneBytes = videoAsyncBytes;
	videoAsyncH = -1;
	videoAsyncFrame = -1;

	// Start the NEXT frame before decoding this one, into the other slot. That read is then
	// in flight across the ~2ms LZ4 decode and the 48KB VRAM DMA, which is the whole point
	// of having two buffers rather than one.
	videoAsyncSlot = doneSlot ^ 1;
	videoAsyncStart((videoStageFrame + 1) % videoFrameCount, videoAsyncSlot);

	if (!videoAsyncDecode(doneSlot, doneOff, doneBytes)) { loadBroken = true; return false; }

	videoNextPos = (videoStageFrame + 1 >= videoFrameCount) ? videoDataStart : doneOff + doneBytes;
	loadOffset = 0;
	videoRawNeed = 0;
	videoStageDone = true;
	return true;
}

// Read up to PREVIEW_VIDEO_READ_CHUNK of the read-ahead frame. Returns true
// once that frame is complete.
// Exactly ONE fread of at most PREVIEW_VIDEO_READ_CHUNK per call, for either
// layout. A frame that needs more than one call simply takes more iterations;
// it is never chased with a second read, because that is what dropped the
// browse loop to 22 it/s.
bool videoReadChunk() {
	if (!loadFile || videoStageDone) return videoStageDone;

	if (!videoPacked) {
		// v1: fixed stride, seek straight to the frame.
		const u32 framePos = videoDataStart + (u32)videoStageFrame * PREVIEW_IDX_BYTES;
		if (loadOffset == 0) {
			if (fseek(loadFile, framePos, SEEK_SET) != 0) { loadBroken = true; return false; }
		}
		u32 want = PREVIEW_IDX_BYTES - loadOffset;
		if (want > PREVIEW_VIDEO_READ_CHUNK) want = PREVIEW_VIDEO_READ_CHUNK;
		const size_t got = previewRead(idxStage + loadOffset, framePos + loadOffset, want, false);
		// The budget flag is NOT inside cardRunReadSync(): that is the sound
		// clip's only path, and it is synchronous precisely so the clip keeps
		// first claim. It goes at the VIDEO's call sites, which is here and the
		// packed read below - the reader the prefetch ring actually has to
		// stand down for.
		navTakeCardBudget();
		loadOffset += got;
		statBytesRead += got;
		if (got < want) { loadBroken = true; return false; }
		if (loadOffset >= PREVIEW_IDX_BYTES) {
			loadOffset = 0;
			videoStageDone = true;
			return true;
		}
		return false;
	}

	// v2: variable length, read strictly in order. packBuf holds the 4-byte
	// length prefix followed by the compressed payload.
	if (loadOffset == 0) {
		videoRawNeed = 0;
		// Put the frame's bytes at their own sector skew inside the buffer, so every direct
		// transfer starts at packBase + a whole number of sectors. Unarmed, this is packBase
		// and the buffer is used exactly as it shipped.
		packBuf = packBase[0] + (HG_GUEST_VALUE(videoRun.armed, true) ? (videoFramePos & (CARDRUN_SECTOR - 1)) : 0);
		if (!videoRun.armed && HG_GUEST_VALUE(true, ftell(loadFile)!=(long)videoFramePos) && fseek(loadFile, videoFramePos, SEEK_SET) != 0) {
			loadBroken = true;
			return false;
		}
	}

	// One fread, sized to what is actually left. The first read of a frame is
	// larger so that an average frame lands whole in a single iteration.
	u32 want = loadOffset ? PREVIEW_VIDEO_READ_CHUNK : videoFirstRead(videoStageFrame);
	if (videoRawNeed && videoRawNeed - loadOffset < want) want = videoRawNeed - loadOffset;
	if (want > 4 + PREVIEW_PACK_MAX - loadOffset) want = 4 + PREVIEW_PACK_MAX - loadOffset;
	const size_t got = previewRead(packBuf + loadOffset, videoFramePos + loadOffset, want, true);
	navTakeCardBudget();
	loadOffset += got;
	statBytesRead += got;
	if (got == 0) { loadBroken = true; return false; }

	if (!videoRawNeed && loadOffset >= 4) {
		const u32 len = packBuf[0] | (packBuf[1] << 8) | (packBuf[2] << 16)
		                | ((u32)packBuf[3] << 24);
		if (len < 1 || len > PREVIEW_PACK_MAX) { loadBroken = true; return false; }
		videoRawNeed = 4 + len;
	}

	if (videoRawNeed && loadOffset >= videoRawNeed) {
		const bool ok = (videoCodec == VcLz4)
		                    ? lz4BlockDecode(packBuf + 4, videoRawNeed - 4, idxStage, PREVIEW_IDX_BYTES)
		                    : packbitsDecode(packBuf + 4, videoRawNeed - 4, idxStage, PREVIEW_IDX_BYTES);
		if (!ok) { loadBroken = true; return false; }
		statFramesDecoded++;
#ifdef HOME_GUEST
    ++hgVisit[HV_decoded];
#endif
		// Frames are sequential; wrap to the first one after the last.
		videoNextPos = (videoStageFrame + 1 >= videoFrameCount)
		                   ? videoDataStart
		                   : videoFramePos + videoRawNeed;
		loadOffset = 0;
		videoRawNeed = 0;
		videoStageDone = true;
		return true;
	}
	return false;
}

// One iteration's worth of reading, whichever engine is doing it.
bool videoRead() {
	if (videoAsyncWanted()) {
		if (videoReadAsync()) return true;
		if (videoAsyncH >= 0) return false;   // in flight; this iteration has nothing to do
		// Could not start one at all - fall through and read synchronously this time.
	}
	return videoReadChunk();
}

// Hand the staged frame to the off-screen VRAM page and ask for a flip. VRAM
// cannot be written a byte at a time, so this is a 48KB word DMA - about
// 0.75ms, and it is the only per-frame work left.
// Absolute file offset of frame k. Only meaningful when the clip carries an
// index; without one the frames can only be read in order.
u32 videoFrameOffset(int k) {
	if (!videoPacked) return videoDataStart + (u32)k * PREVIEW_IDX_BYTES;
	if (videoIndex && k >= 0 && k < videoFrameCount) return videoIndex[k];
	return videoDataStart;             // sequential clips: frame 0 is all we can find
}

// Bytes to pull for the first read of frame k: exactly the frame when the index
// tells us its size, otherwise a speculative read that covers the average.
u32 videoFirstRead(int k) {
	if (videoIndex && k >= 0 && k < videoFrameCount) {
		const u32 start = videoIndex[k];
		const u32 end = (k + 1 < videoFrameCount) ? videoIndex[k + 1] : (u32)videoFileSize;
		if (end > start) {
			const u32 whole = end - start;
            // A frame whose size is known is read whole, in one browse pass, in the menu as in Home. Cut at 32 KB,
            // a bigger one took two passes, 3 vblanks of the 3 a frame has at 20 fps: one late pass and the reader
            // was behind, threw the half-read frame away for a later one, and never caught up (console, 21 Dec:
            // 7 of 28 frames shown). Half of the 403 clips of that card have such frames.
            if (whole <= 4 + PREVIEW_PACK_MAX) return whole;
		}
	}
	return PREVIEW_VIDEO_FIRST_CHUNK;
}

// True when we can jump straight to any frame.
//
// The test is the cached TABLE, not the header flag. videoFrameOffset() can
// only answer for frame k out of videoIndex, and that allocation is allowed to
// fail - a clip with more than PREVIEW_MAX_INDEXED frames, or simply no RAM,
// leaves videoIndexed true and videoIndex NULL. Trusting the flag there would
// have videoRetarget() seek to videoDataStart and then read frame 0's picture
// while calling it frame k: the wrong frame on screen, and a player that
// believes it is back in step.
bool videoCanSeek() { return !videoPacked || videoIndex != NULL; }

// The one fopen. Everything else about the clip - the header, the index, the
// palette - is read exactly as the stock probe would have read it, so nothing
// downstream can tell the difference.
// Split across two ease-in ticks: the fopen on the first, the header and index
// on the second. Round 3's rule is one blocking filesystem call per menu frame
// (twilight_engineering.md:769-786), and readVideoHeader is several seeks plus
// a 512-byte palette plus frameCount*4 of index table - stacking it on the
// fopen, on a tick that is already doing a 49,152-pixel blend, is exactly the
// pile-up that made quick d-pad taps go missing in the first place.
FILE *navPendingFile = NULL;
long navPendingSize = 0;

// Arm the direct sector reader for a clip that has just been opened, and SAY SO,
// whichever way it goes. Run 18 is why this is a function: cardRunOpen() lived
// inside StProbeVideo, the catalogue path never enters that state, and so on the
// first run with a live catalogue the reader was never armed - and neither of
// the two log lines was printed either, because they lived in the same branch.
// A reader that silently was not armed is a 1.5x loop-rate regression that looks
// like nothing at all in the log.
//
// Every return path from here writes exactly one line. That is the property, not
// the arming: two entry points that both call this cannot drift apart again, and
// a fallback that does not say why cannot happen.
void videoArmDirectReader(FILE *f) {
	if (!videoPacked) {
		// Not a refusal and not a failure: a raw v1 clip's reads land in
		// idxStage, which is the VRAM DMA source and has no room for the sector
		// slack a direct read needs. It is out of scope by construction, and the
		// line says so in those words so nobody goes hunting for a resolver bug.
		previewLogQueue("  card: fread (raw v1 layout)\r\n");
		return;
	}
	if (cardRunOpen(&videoRun, loadPath, f)) {
		if (!cardGeomLogged) {
			cardGeomLogged = true;
			previewLogQueue("  card: %s\r\n", cardRunGeometryLine());
		}
		previewLogQueue("  card: direct runs %d size %luKB selfcheck ok\r\n",
		                videoRun.runCount, (unsigned long)(videoRun.size >> 10));
		return;
	}
	previewLogQueue("  card: fread (%s)\r\n", cardRunLastError());
	// preview.log is only written once playback produces a stats block. When the
	// preview never starts, that file does not exist and the reason is invisible
	// - so say it here too.
	logPrint("card: fread (%s)\n", cardRunLastError());
}

// 0 = failed, 1 = progressed (call again next tick), 2 = done.
int navOpenClipStep() {
	if (!navPendingFile) {
		if (!buildPath("clip.pv")) return 0;
		navPendingFile = fopen(loadPath, "rb");
		navTakeCardBudget();
		if (!navPendingFile) return 0;
		fseek(navPendingFile, 0, SEEK_END);
		navPendingSize = ftell(navPendingFile);
		fseek(navPendingFile, 0, SEEK_SET);
		return 1;   // header on the next tick
	}
	FILE *f = navPendingFile;
	const long size = navPendingSize;
	navPendingFile = NULL;
	navTakeCardBudget();
	if (!allocVideoBuffers()) {
		logPrint("preview: %s no video, buffers would not allocate\n", titleStem);
		fclose(f);
		return 0;
	}
	if (!readVideoHeader(f, size)) {
		logPrint("preview: %s no video, clip.pv header rejected\n", titleStem);
		fclose(f);
		return 0;
	}
	// Without a cached index there is no way to say where frame 1 starts, and
	// guessing would show frame 0 twice while calling it frame 1. Fall back.
	//
	// This arm LATCHES: the caller turns the title into a single still and
	// gamePreviewSelect's cached-stills fast path then keeps it that way, so the
	// video does not come back on its own. It was silent until Run 18 made it
	// matter - videoIndex is new (std::nothrow) behind a frame-count gate, and
	// the catalogue's tier pools make the heap it allocates from tighter than it
	// has ever been. Say which of the two it was.
	if (!videoCanSeek() || videoFrameCount < 2) {
		logPrint("preview: %s no video, %s (frames %d, index %s)\n", titleStem,
		         videoCanSeek() ? "fewer than two frames" : "no seek index",
		         videoFrameCount, videoIndex ? "cached" : "NOT cached");
		fclose(f);
		return 0;
	}
	// Same position StProbeVideo arms in, deliberately: one clip's reads are then
	// all on one path, which is what keeps `per read` and the read histogram
	// meaning what they say.
	videoArmDirectReader(f);
	loadFile = f;
	loadOffset = 0;
	videoStageFrame = 0;
	videoStageDone = true;          // frame 0 is already staged, from RAM
	// videoReadChunk() would have left this pointing at frame 1; the catalogue
	// path never ran it, so say it here.
	videoNextPos = videoFrameOffset(1);
	return 2;
}

// Abandon a half-finished open. Every reset path calls this: a FILE* left in
// navPendingFile would otherwise survive into a game launch.
void navOpenAbort() {
	if (navPendingFile) { fclose(navPendingFile); navPendingFile = NULL; }
	navPendingSize = 0;
	navOpenPending = false;
}

// Vblanks from the video's zero to frame 0 of loop `n`, by exactly the integer
// rule the player paces on: wantSeq = (elapsed*fps)/60 first reaches
// n*frameCount at the smallest elapsed with elapsed*fps >= 60*n*frameCount.
// At 160 frames and 20fps that is a flat 480*n, but the rounding matters for
// any fps that does not divide 60.
u32 videoLoopVblanks(u32 n) {
	if (videoFps <= 0) return 0;
	return (u32)(((u64)n * (u32)videoFrameCount * 60u + (u32)videoFps - 1) / (u32)videoFps);
}

// Abandon whatever is being read and start on frame `k` instead.
void videoRetarget(int k) {
	videoStageFrame = k;
	videoStageDone = false;
	loadOffset = 0;
	videoRawNeed = 0;
	videoFramePos = videoFrameOffset(k);
}

void videoStageToVram() {
	if (launchLayer) memcpy(launchVideoStash, idxStage, PREVIEW_IDX_BYTES);
	else {
	DC_FlushRange(idxStage, PREVIEW_IDX_BYTES);
	const int irq = enterCriticalSection();
	if (leftEarly) { leaveCriticalSection(irq); return; }   // its pages are the stage's again
#ifdef HG_PAINTED
    // Only the back page changes. The BG3 base flip marks the new front
    // dirty in the presenter. Touching the front now redraws the old frame.
    memcpy(__hg_bg_sub+videoBackPage*8192,idxStage,PREVIEW_IDX_BYTES);
#elif defined(HOME_GUEST_HW)
    topClipWrite(hwPage(videoBackPage), idxStage, 0, TopOams);   // the page not shown, as sprite tiles (topSprites.h)
#else
    topBoxDrop();   // its layer lies in page B
    dmaCopyWords(3, idxStage, videoPage(videoBackPage), PREVIEW_IDX_BYTES);
#endif
	videoFlipPending = true;
	leaveCriticalSection(irq);
	}
	videoStageDone = false;
	loadOffset = 0;
	videoStageFrame = (videoStageFrame + 1) % videoFrameCount;
	videoFramePos = videoIndexed ? videoFrameOffset(videoStageFrame) : videoNextPos;
}

// The change from the ease-in's 16-bit picture to the clip's own mode, with the staged frame. The IRQ does palette +
// frame + mode together, so the 8-bit page is never shown holding anything else. Everything that writes 16-bit
// pixels to the sub screen is locked out from here until release - the ease-in image lives in this very VRAM, and
// displaying it through the 8-bit path is what produced doubled pixels and a garbled clock. idxStage is the IRQ's
// until then: no frame is read or unpacked before it has run (videoSwitchPending).
void videoSwitchToClip() {
#ifndef HOME_GUEST_HW
	videoSavedBg3Cnt = REG_BG3CNT_SUB;
#endif
	tonccpy(videoSavedPalette, clipFadeText() ? clipFadeText() : BG_PALETTE_SUB, sizeof(videoSavedPalette));
	tex().cancelBgSubCommit();   // drop the ease-in's last commit
	tex().lockBgSub(true);
	DC_FlushRange(idxStage, PREVIEW_IDX_BYTES);
	hwArmSwitch();
	videoSwitchPending = true;
	videoStageDone = false;
	loadOffset = 0;
	videoStageFrame = (videoStageFrame + 1) % videoFrameCount;
	videoFramePos = videoIndexed ? videoFrameOffset(videoStageFrame) : videoNextPos;
	stageMade = false;
}

// One step of the frame after the one on show: at most ONE card read (videoRead()).
void videoReadAhead() {
	if (videoStageDone || videoFrameCount <= 1) return;
	videoRead();
	if (loadBroken) {
		loadBroken = false;
		closeLoad();
		videoFrameCount = 1;   // hold the last frame
	}
}

// --- stills helpers ------------------------------------------------------

// Decode a PNG straight into still slot `index`. One blocking call, so it
// gets a tick to itself. The slot is taken only after the file is known to
// be present, so a miss does not reserve 96KiB.
// Returns 1 when the full frame is in the slot and marked ready, 0 when the
// file is missing or unusable, and -1 when the slot could not be allocated
// (nothing was published; the caller must not treat that as "no preview").
int decodePngInto(int index) {
	if (!buildIndexedPath(index, ".png")) return 0;

	// Reject by file size before decoding. lodepng allocates width*height*4 and
	// the build is -fno-exceptions, so a failed allocation inside the decoder
	// goes straight to abort() and hangs the menu.
	struct stat st;
	if (stat(loadPath, &st) != 0 || st.st_size <= 0 || st.st_size > 192 * 1024) return 0;

	if (!previewSlots.ensureStill(index) || !slot(index)) {
		navTraceState("alloc.fail.preview.cache");
		return -1;
	}
	u16 *dst = slot(index);

	std::vector<unsigned char> image;
	unsigned w = 0, h = 0;
	if (!pngFits(loadPath, PREVIEW_W, PREVIEW_H, 192 * 1024)) return 0;
	if (lodepng::decode(image, w, h, loadPath) != 0) return 0;
	if (w == 0 || h == 0 || w > PREVIEW_W || h > PREVIEW_H) return 0;

	toncset16(dst, 0x8000, PREVIEW_PIXELS);   // Opaque black letterbox.
	const unsigned xOff = (PREVIEW_W - w) / 2;
	const unsigned yOff = (PREVIEW_H - h) / 2;
	for (unsigned y = 0; y < h; y++) {
		for (unsigned x = 0; x < w; x++) {
			const unsigned s = ((y * w) + x) * 4;
			dst[((y + yOff) * PREVIEW_W) + x + xOff] =
				(u16)((image[s] >> 3) | ((image[s + 1] >> 3) << 5) | ((image[s + 2] >> 3) << 10) | BIT(15));
		}
	}
	return previewSlots.markReady(index) ? 1 : -1;
}

// Open a .bin still. One fopen, no access() first - a failed open is the miss.
bool openBin(int index) {
	if (!buildIndexedPath(index, ".bin")) return false;
	FILE *f = fopen(loadPath, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	const long size = ftell(f);
	if (size != PREVIEW_BYTES) { fclose(f); return false; }
	fseek(f, 0, SEEK_SET);
	loadFile = f;
	loadSlot = index;
	loadOffset = 0;
	return true;
}

bool continueBinLoad() {
	if (!loadFile) return false;
	// The slot is ensured before the first byte. A missing slot aborts the
	// read and does not publish: null plus an offset is not a destination.
	u16 *frame = slot(loadSlot);
	if (!frame || loadSlot < 0 || loadSlot >= GAMEPREVIEW_MAX_FRAMES) {
		closeLoad();
		loadBroken = true;
		return false;
	}
	u8 *dst = (u8 *)frame + loadOffset;
	const size_t want = (PREVIEW_BYTES - loadOffset) < PREVIEW_READ_CHUNK
	                        ? (PREVIEW_BYTES - loadOffset)
	                        : PREVIEW_READ_CHUNK;
	const size_t got = fread(dst, 1, want, loadFile);
	// Every reader spends the iteration's card budget, and this is a reader: a 12KB-ish
	// chunk of a still through libfat. Gate 2 already stands the ring down for the states
	// this runs in (StLoadFirst is inside gamePreviewBusy()), so like gate 5 this is
	// expected to change nothing today - but the invariant is only worth stating if it is
	// true of every reader without exception.
	navTakeCardBudget();
	loadOffset += got;
	if (got < want) { closeLoad(); loadBroken = true; return false; }
	if (loadOffset >= PREVIEW_BYTES) {
		// ffmpeg's bgr555le output leaves the top bit clear, and the DS reads
		// bit 15 of a bitmap background as "opaque". Setting it here keeps the
		// asset recipe down to a single ffmpeg command.
		u16 *px = slot(loadSlot);
		if (!px) { closeLoad(); loadBroken = true; return false; }
		for (int i = 0; i < PREVIEW_PIXELS; i++) px[i] |= BIT(15);
		// closeLoad clears the active slot; retain its identity before closing.
		const int finishedSlot = loadSlot;
		closeLoad();
		// Publish only the finished frame. A short read never reaches here.
		return previewSlots.markReady(finishedSlot);
	}
	return false;
}

// Make sure still slot `index` is loaded. At most one filesystem call per
// invocation. *missing is set when the frame does not exist.
bool ensureStill(int index, bool *missing) {
	*missing = false;
	if (index < 0 || index >= GAMEPREVIEW_MAX_FRAMES) { *missing = true; return false; }
	if (previewSlots.ready(index)) return true;

	if (loadFile && loadSlot == index) {
		// Allocate before the first byte lands. Failure closes the file so
		// the next tick can retry, and does not mark the frame missing or ready.
		if (!previewSlots.ensureStill(index) || !slot(index)) {
			closeLoad();
			navTraceState("alloc.fail.preview.cache");
			return false;
		}
		if (continueBinLoad()) return true;
		if (loadBroken) { loadBroken = false; *missing = true; }
		return false;
	}
	if (loadFile) return false;   // Busy elsewhere; try again next tick.

	if (openBin(index)) return false;   // Opened; the read starts next tick.

	const int png = decodePngInto(index);
	if (png == 1) return true;
	if (png < 0) return false;   // No slot: do not publish, do not call it missing.

	*missing = true;
	return false;
}

} // namespace

char gamePreviewBucket(const char *stem) {
	if (!stem || !stem[0]) return '_';
	unsigned char c = (unsigned char)stem[0];
	if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
	if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return (char)c;
	return '_';
}

// Called from the VBlank IRQ. Everything here is a register write or a DMA that
// has to land at the top of vblank; nothing else touches BG3 while a video runs.
void gamePreviewVBlank(void) {
#ifdef HOME_GUEST_HW
	if (clipFadeBusy()) { clipFadeTop(); return; }
#endif
	if (videoRestorePending) {
		if (tex().bgSubDeferred() || !tex().bgSubCommitQueued()) return;
		tex().lockBgSub(false);
#ifdef HOME_GUEST_HW
		// The clip's pages lay over the picture's blocks: the twelve places are bitmap sprites again, then every
		// row of the still. The entries first, as in topSpritesRelease: the copy can take longer than the blank and
		// runs ahead of the beam. Only the backdrop colour was the clip's (clipFadeStands).
		topClipOff(videoSavedPalette[0]);
		tex().bgSubCommitWholePicture();
		tex().flushBgSubCommit();
#else
		// The layer first, then what it shows: the copy runs ahead of the beam. The other way round a copy that began late in the
		// blank left the upper rows to the clip's page, written over already.
		REG_BG3CNT_SUB = videoSavedBg3Cnt;
		// All 256 entries, not just the backdrop: the switch below overwrites
		// the whole sub palette, and BG_PALETTE_SUB is also the top screen's
		// font palette (fontHandler.cpp) - the clock/date compositor and the
		// Details hint strip both read it back by index.
		clipFadeTextBack();
		const int from = launchColourHasFirst(videoSavedPalette[0]);       // the first colour is the whole screen then: it was black for one picture
		tonccpy(BG_PALETTE_SUB + from, videoSavedPalette + from, sizeof(videoSavedPalette) - from * 2);
		tex().flushBgSubCommit();
#endif
		videoRestorePending = false;
		return;
	}
	if (videoSwitchPending) {
		// The whole change inside one vblank, in this order:
		//   1. palette  - an 8-bit bitmap with the theme's palette is the wrong
		//                 colours, so this must be in place before the mode flips
		//   2. frame 0   - written to page B, which is NOT the page the 16-bit
		//                 ease-in image was being displayed from
		//   3. mode+base - BG3 becomes an 8-bit bitmap pointing at page B
		// Nothing is scanned out between these, so no partial state is visible.
#ifdef HOME_GUEST_HW
		// The same in a hardware visit: the colours, the rest of frame 0 (places 8..11 were written
		// when the switch was armed, hwArmSwitch), and the twelve places show the clip's page.
		clipFadeStands(palette);
		topClipWrite(hwPage(PREVIEW_PAGE_B), idxStage, 0, 8);
		topClipShow(hwPage(PREVIEW_PAGE_B));
#else
		clipFadeDrop();
		clipFadeTextKept();
		for (int i = 0; i < 256; i++) BG_PALETTE_SUB[i] = palette[i];
		topBoxDrop();   // its layer lies in this page
		dmaCopyWords(3, idxStage, videoPage(PREVIEW_PAGE_B), PREVIEW_IDX_BYTES);
		REG_BG3CNT_SUB = video8Cnt(PREVIEW_PAGE_B);
#endif
		videoFrontPage = PREVIEW_PAGE_B;
		videoBackPage = PREVIEW_PAGE_A;
		video8bpp = true;
		displayedCoverage = 32;
		coverageQueued = false;
		videoSwitchPending = false;
		return;
	}
	if (videoFlipPending) {
		// The flip is one register write - no copying, so it cannot tear.
		const int t = videoFrontPage; videoFrontPage = videoBackPage; videoBackPage = t;
#ifdef HOME_GUEST_HW
		topClipShow(hwPage(videoFrontPage));
#else
		REG_BG3CNT_SUB = video8Cnt(videoFrontPage);
#endif
		videoFlipPending = false;
		statFlips++;
#ifdef HOME_GUEST
    ++hgVisit[HV_flips];
#endif
		if (videoWrapPending) {
			// The first flip of a new pass through the clip. Usually that is
			// frame 0, but if frames were skipped across the loop boundary it
			// is whichever frame was due when the player caught up - the main
			// loop records which one in videoWrapFrame. Stamp the vblank it
			// really happened on; that is the whole job here.
			videoWrapVb = vblankCount;
			videoWrapPending = false;
			videoWrapLatched = true;
		}
	}
}

#ifdef HOME_GUEST_HW
bool gamePreviewChangeDue() {
	return clipFadeBusy() || videoSwitchPending || videoFlipPending || (videoRestorePending && !tex().bgSubDeferred() && tex().bgSubCommitQueued());
}
void gamePreviewAside() {
	gamePreviewRelease(false);
	// Twice at most: the commit may sit out one turn (ThemeTextures::flushBgSubCommit).
	for (int i = 0; i < 2 && (videoRestorePending || tex().bgSubCommitQueued()); i++) {
		gamePreviewVBlank();
		tex().flushBgSubCommit();
	}
}
#endif

void gamePreviewFlushLog(void) { previewLogFlushPending(); }

// Queue a note and write it out with whatever else is pending. Used for events
// that happen on the way out of the browse loop and would otherwise never reach
// preview.log at all - the launch duck is the one that matters, because S8 is
// the row of the matrix that cannot be checked any other way on a rig with no
// audio. (It is also in log.txt, which is where it has always gone; this puts
// it in the file that carries the rest of the preview and clip evidence.)
void gamePreviewLogNote(const char *text) {
	if (!text || !text[0]) return;
	previewLogQueue("  %s\r\n", text);
	previewLogFlushPending();
}

bool gamePreviewOwnsTopScreen(void) { return owningTopScreen || videoRestorePending; }
#ifdef CLIP_FADES
bool gamePreviewWaits() { return owningTopScreen && state == StIntro && introByLayer && !introLayerAsked; }
#else
bool gamePreviewWaits() { return false; }
#endif
bool gamePreviewRestorePending(void) { return videoRestorePending; }
#ifndef HOME_GUEST
bool gamePreviewHasTime() {
	if (state == StShowing) return true;
	if (state != StVideoPlay || !video8bpp || !videoStartVb || !videoStageDone || videoFlipPending || videoFps <= 0) return false;
	const u32 now = vblankCount - videoStartVb;
	if ((now + 1) * (u32)videoFps / 60 <= videoShownIndex) return true;
	return now * (u32)videoFps / 60 <= videoShownIndex && (REG_VCOUNT + 71) % 263 < 191;      // due at the next blank (line 192, where a refresh begins): the pass after it hands it over, and till then the loop only waits
}
#endif
bool gamePreviewLeaving() { return exitActive || clipFadeLeaving(); }
#ifdef HOME_GUEST
void gamePreviewTrimIdle() {
	if (!gamePreviewGiveRoom()) return;
	previewSlots.freeAll();
	HomeRoom::trimIdle();
}
bool gamePreviewGiveRoom() {
	if (state != StOff || owningTopScreen || exitActive || captureDue || navOpenPending || launchHeld || lidHeld || leftEarly || earlyBack
	    || videoRestorePending || videoFlipPending || videoSwitchPending || videoAsyncH >= 0 || clipFadeBusy()) return false;
	freeWorkspace();
#ifdef HOME_GUEST_HW
	clipFadeRoomBack();
#endif
	return true;
}
#endif
#ifdef CLIP_FADES
// Only from the clip itself or its way in, and with nothing holding its picture still (a launch, the lid).
static bool layerMayLeave() {
	return owningTopScreen && introToVideo && scratch && HG_GUEST_VALUE(true, stageMade || !video8bpp) && !launchHeld && !lidHeld && !exitActive && !videoRestorePending && !videoSwitchPending
	    && ((state == StVideoPlay && video8bpp) || (state == StIntro && introByLayer && introLayerAsked));
}
static u8 *layerSpare() { return reinterpret_cast<u8 *>(scratch) + PREVIEW_IDX_BYTES; }
bool gamePreviewEarlyLeave() {
	if (leftEarly) return true;
	if (!layerMayLeave() || !clipFadeOut(video8bpp ? reinterpret_cast<const u8 *>(videoPage(videoFrontPage)) : nullptr, layerSpare())) return false;
	videoFlipPending = false;
	return leftEarly = true;
}
void gamePreviewEarlyBack() {
	if (!leftEarly) return;
	// The stage stands there already: the clip starts over when the row has rested.
	earlyBack = true;
}
#else
bool gamePreviewEarlyLeave() { return false; }
void gamePreviewEarlyBack() {}
#endif
static u32 exitHoldEnd;
static bool releaseHolds;   // the next release's picture stands until gamePreviewExitHold(0)
void gamePreviewReleaseHeld() { releaseHolds = true; }
void gamePreviewExitHold(unsigned frames) {
#ifdef CLIP_FADES
    if (!frames) clipFadeOutGoesOn();
#endif
    if (!frames) gamePreviewExitTick(true);   // the frames it stood are none of its fade
    exitHoldEnd = vblankCount + frames;
}

unsigned gamePreviewDisplayedCoverage() {
#ifdef CLIP_FADES
    if (launchLayer) return 32;                      // a start: the row below keeps its words where they are, B may bring the clip back
    if (clipFadeBusy()) return clipFadeAmount();
#endif
    // A loading request or a composed-but-unpublished frame changes nothing.
    if (coverageQueued && (s32)(tex().bgSubCommitSeqDone() - coverageTicket) >= 0) {
        displayedCoverage = pendingCoverage;
        coverageQueued = false;
    }
    // A later complete background commit may supersede the restore's ticket
    // (clock/shoulder redraw or another selection). Once that restore has
    // finished, an old partially covered value must not survive indefinitely.
    if (!owningTopScreen && !videoRestorePending && !tex().bgSubDeferred() && !tex().bgSubCommitQueued()) {
        displayedCoverage = 0;
        coverageQueued = false;
    }
    return displayedCoverage;
}

bool gamePreviewNotNow = false;
bool gamePreviewCaseFallback() {
#ifdef HOME_GUEST
	if (homeMenuHeldBox()) return true;
#endif
	// A clip added since the catalogue was made is there all the same.
	if (unavailable || gamePreviewNotNow) return true;
	const bool noneFound = probeLookup(titleStem) <= PkNone;
	return (noneFound && navPreviewKnownAbsent(CURPOS + PAGENUM * 40)) || noPlaceFor(CURPOS, noneFound);
}
// The same of any tile of the page, without the card: the catalogue knows, or there is no folder it could lie in. (By the catalogue alone nothing was ever read ahead on a card without one. In "Recently played" one may still lie beside the game: its box is then read for nothing.)
bool gamePreviewNoneFor(int slot) { return navPreviewKnownAbsent(slot + PAGENUM * 40) || noPlaceFor(slot, true); }
// The folder itself or anything in it; not preview.log beside it, which the menu writes all the time.
void gamePreviewNoteChange(const char *path) {
	const char *const at = path ? strstr(path, "/preview") : nullptr;
	if (!path || (at && (!at[8] || at[8] == '/'))) places.known = places.asked = false, places.step = 0;
}

bool gamePreviewSuppressCover() {
	return featureUsable() && !gameCaseInDetails() && !gamePreviewCaseFallback();
}


// Compose on the main thread; the IRQ only publishes complete frames.
// Keeping the endpoints untouched also makes interruption capture continuous.

__attribute__((target("arm"))) static void blendPresentation(const u16 *background, const u16 *picture, unsigned amount, bool entering) {
    const u32 started = navTrace() ? navTicks() : 0;
    tex().cancelBgSubCommit();
    u16 *out = tex().bgSubShadow();
#ifdef HOME_GUEST_HW
    if (entering) PreviewMotion::arrive(out, background, picture, amount, reinterpret_cast<u8 *>(PreviewMotion::columns));
    else
#endif
    PreviewMotion::compose(out, background, picture, amount, entering, PreviewMotion::columns);
    const unsigned covers = entering ? introBaseCoverage + (32 - introBaseCoverage) * amount / 32 : exitBaseCoverage * (32 - amount) / 32;
    // A press that came meanwhile most likely lets this preview go: it must not get stronger first. If not, the next step shows it.
    introKept = entering && amount < 32 && navInputPending() ? covers : 0;
    if (introKept) return;
    tex().queueBgSubCommit();
    trackCoverage(covers);
    static unsigned traced = 0;
    if (navTrace() && traced++ < 48) {
        char note[96];
        snprintf(note,sizeof(note),"preview motion: %s amount=%u us=%lu ticket=%lu",entering?"in":"out",amount,
                 (unsigned long)navTicksToUs(navTicks()-started),(unsigned long)coverageTicket);
        navLogNote(note);
    }
}

void gamePreviewExitTick(bool deferFrame) {
    // A start that asks something first (a notice) leaves the picture to whoever has the screens meanwhile: it goes to its end.
    if(launchHeld) { if(launchFrozen && !launchReturning) gamePreviewAdvanceLaunch(); return; }
    if (!exitActive || exitLastVb == vblankCount) return;
    if (deferFrame || (s32)(exitHoldEnd - vblankCount) > 0) {
        exitStartVb += vblankCount - exitLastVb;
        exitLastVb = vblankCount;
        return;
    }
    // The fade reads exitPlate, which is slot 2 only when that still was
    // already allocated. A missing plate or scratch ends the fade instead of
    // blending through a null slot.
    if (!exitPlate || !scratch) {
        releaseExitPlate();
        exitActive = owningTopScreen = false;
        reloadDate = reloadTime = true;
        shouldersRendered = boxArtLoaded = false;
        return;
    }
    exitLastVb = vblankCount;
    const u32 age = vblankCount - exitStartVb;
    // Each mix is made for the refresh it will be seen in, and the steps are even. From a third up there is one between, also when
    // the copies before it took all the time there was.
    const u32 at = age + 1, length = std::max(exitFrom >= 8 ? 5u : 1u, (PreviewMotion::ExitFrames * exitFrom + 31) / 32);
    const unsigned even = exitPlain && at < length ? exitFrom * (length - at) / length : 0, left = exitUnmixed && exitFrom > 9 ? std::max(even, exitFrom * 2 / 5) : even;
    // (less than 4 of 32 is not seen, and what comes next waits for it)
    if (exitPlain ? left < 4 : age >= PreviewMotion::ExitFrames) {
        tex().drawTopImage(exitPlate);
        trackCoverage(0);
        releaseExitPlate();
        exitActive = owningTopScreen = false;
        reloadDate = reloadTime = true;
        shouldersRendered = false; boxArtLoaded = gameCaseReadAhead();
        return;
    }
    if (exitPlain) {
        exitUnmixed = false;
        tex().cancelBgSubCommit();
        PreviewMotion::fade(tex().bgSubShadow(), exitPlate, scratch, 32 * left / exitHeld);
        tex().queueBgSubCommit();
        trackCoverage(left);
    } else blendPresentation(exitPlate, scratch, PreviewMotion::amount(age, PreviewMotion::ExitFrames), false);
}

void gamePreviewBeginLaunch() {
    if(launchHeld) return;
    launchHeld=true;launchFrozen=launchReturning=launchSwitched=launchResumeRequested=false;
    launchFade=0;launchFrameVb=vblankCount;launchLayer=launchBackAsked=false;
    gameSfxPauseForLaunch();
}
bool gamePreviewLaunchHidden() {
    return launchHeld && launchFrozen && launchFade==PreviewMotion::ExitFrames && !videoRestorePending && !clipFadeBusy();
}
void gamePreviewCancelLaunch(){if(launchHeld){launchReturning=true;if(launchFilm)launchFade=0;}}
bool gamePreviewLaunchRestored(){return !launchHeld;}

#ifdef CLIP_FADES
// The top screen is the menu's again: under a clip that goes by itself lies the stage as it was when the clip came.
static void stageIsBack(bool lost, bool drawn = true) {
	video8bpp = false;
	owningTopScreen = captureDue = false;
	displayedCoverage = 0; coverageQueued = false;
	tex().lockBgSub(false);
	if (lost) tex().queueBgSubCommit();
	if (drawn) {
		tex().prepareStatusBar(gameCoverActive(), /*forRestore=*/true);
	}
	reloadDate = reloadTime = true;
	shouldersRendered = false;
	boxArtLoaded = gameCaseReadAhead();
}
#endif
#ifdef CLIP_FADES
// From the blank, with the screen's change to the clip's colours. The main loop used to note it in its next step: a key in between
// found no clip to leave, the wall came back in the clip's 256 colours, and every clip after it took those for the wall's own.
void gamePreviewClipLanded() {
	videoFrontPage = HG_GUEST_VALUE(PREVIEW_PAGE_A, PREVIEW_PAGE_B); videoBackPage = HG_GUEST_VALUE(PREVIEW_PAGE_B, PREVIEW_PAGE_A);
	video8bpp = true;
	displayedCoverage = 32; coverageQueued = false;
}
#endif
static bool clipStands() {
    return state==StVideoPlay && video8bpp && owningTopScreen && introToVideo && slot(0) && scratch
       && !lidHeld && !exitActive && !videoSwitchPending && !videoRestorePending && !clipFadeBusy();
}
#ifdef HOME_GUEST
bool gamePreviewClipUp() { return clipStands(); }      // (the large cover)
#else
#ifdef LAUNCH_CARD
bool gamePreviewClipUp() { return !launchHeld && clipStands(); }
bool gamePreviewClipComes() { return !launchHeld && !exitActive && !lidHeld && clipFadeBusy() && !clipFadeLeaving(); }
bool gamePreviewLaunchCard() {
    if(launchHeld || !clipStands()) return false;
    gamePreviewBeginLaunch();
    const int irq=enterCriticalSection();
    videoFlipPending=videoWrapPending=false;          // the page on the screen is the one that goes
    leaveCriticalSection(irq);
    const u16 *const front=videoPage(videoFrontPage);
    tonccpy(slot(0),front,PREVIEW_IDX_BYTES);
    launchCardClip(front,reinterpret_cast<const u8 *>(slot(0)),palette);
    launchVideoStash=slot(0);launchLayer=launchByCard=true;
    stageIsBack(false,false);
    return true;
}
// What its bar says now, once the clip is on its way.
void gamePreviewLaunchStage() {
    tex().prepareStatusBar(gameCoverActive(), /*forRestore=*/true);
    launchCardStageMade();
}
#endif
static void launchLeaves() {
    if(launchReturning || !clipStands()) return;
    const int irq=enterCriticalSection();
    videoFlipPending=videoWrapPending=false;          // the page on the screen is the one that goes
    leaveCriticalSection(irq);
    tonccpy(slot(0),videoPage(videoFrontPage),PREVIEW_IDX_BYTES);
    if(!clipFadeOut(reinterpret_cast<const u8 *>(videoPage(videoFrontPage)),layerSpare())) return;
    launchVideoStash=slot(0);launchLayer=true;
    stageIsBack(false);
}
// B: the kept picture comes in as a clip does. True: it is up, and the clip's own page A again.
static bool launchComesBack() {
#ifdef LAUNCH_CARD
    if(launchByCard && !launchBackAsked) {                // the card has grown into it again
        if(!launchCardLanded(reinterpret_cast<const u8 *>(launchVideoStash))) return false;
        owningTopScreen=launchBackAsked=true;
        gameSfxResumeFromLaunch();
        cleanStage();
        return false;
    }
#endif
    if(!launchBackAsked) {
        if(clipFadeBusy() || tex().bgSubCommitQueued() || tex().bgSubDeferred()) return false;
        DC_FlushRange(launchVideoStash,PREVIEW_IDX_BYTES);
        if(!clipFadeIn(reinterpret_cast<const u8 *>(launchVideoStash))) return false;
        tex().lockBgSub(true);
        owningTopScreen=launchBackAsked=true;
        gameSfxResumeFromLaunch();                      // heard about when the picture is up
        cleanStage();
        return false;
    }
    if(!launchByCard && !clipFadeLanded()) return false;
    videoFrontPage=PREVIEW_PAGE_A;videoBackPage=PREVIEW_PAGE_B;
    video8bpp=true;
    displayedCoverage=32;coverageQueued=false;
    return true;
}
#endif
static void launchFreeze();
#ifdef HOME_GUEST_HW
bool gamePreviewFilmUp() {
    return !launchHeld && state==StVideoPlay && video8bpp && owningTopScreen && introToVideo && slot(0) && scratch && idxStage
        && !lidHeld && !exitActive && !videoSwitchPending && !videoRestorePending && !clipFadeBusy();
}
const u16 *gamePreviewFilm(u16 *bar,int rows) {
    if(!gamePreviewFilmUp()) return nullptr;
    gamePreviewBeginLaunch();
    const int irq=enterCriticalSection();
    videoFlipPending=videoWrapPending=false;          // the page on the screen is the one that goes
    leaveCriticalSection(irq);
    launchFilm=true;filmBar=bar;filmRows=rows;
    launchFreeze();
    filmBar=nullptr;
    launchFade=PreviewMotion::ExitFrames;             // it stands; nothing here touches the screen any more
    return scratch;
}
void gamePreviewFilmGoes() {
    owningTopScreen=false;                            // what is there is the scene's: the release paints nothing over it
    gamePreviewCommitLaunch();
}
#endif
// The clip stops where it is: its picture, its place and its decoder are kept.
static void launchFreeze() {
    videoAsyncDrop();
    launchFreezeVb=launchFrameVb=vblankCount;
    launchVideo=video8bpp || launchLayer;
    launchAudioCursor=gamesfx_play_ptr;launchVideoFrame=videoCurFrame;
    launchPicture=!launchLayer && owningTopScreen && scratch && previewSlots.any();
    launchCoverage=gamePreviewDisplayedCoverage();
    launchBackground=nullptr;launchBackgroundOwned=false;
    if(launchLayer) memcpy(reinterpret_cast<u8 *>(launchVideoStash) + PREVIEW_IDX_BYTES, idxStage, PREVIEW_IDX_BYTES);
    if(launchPicture) {
        if(launchVideo) {
            // Slot 0 and idxStage already exist for every displayed video.
            // Borrow the now-unused RGB intro slot for BOTH the front page
            // and partially decoded next frame. Preserving cancel requires
            // no new allocation. A missing optional backdrop only skips
            // the blend; it cannot discard the saved decoder or video mode.
            launchVideoStash = slot(0);
#ifdef HOME_GUEST_HW
            topClipRead(hwPage(videoFrontPage), reinterpret_cast<u8 *>(launchVideoStash));
#else
            tonccpy(launchVideoStash, videoPage(videoFrontPage), PREVIEW_IDX_BYTES);
#endif
            memcpy(reinterpret_cast<u8 *>(launchVideoStash) + PREVIEW_IDX_BYTES, idxStage, PREVIEW_IDX_BYTES);
            expandInto(reinterpret_cast<const u8 *>(launchVideoStash), scratch);
            launchBackground = slot(2);
            if (!launchBackground && !launchFilm) {
                launchBackground = new(std::nothrow) u16[PREVIEW_PIXELS];
                launchBackgroundOwned = launchBackground != nullptr;
            }
        } else {
            // Legacy still sets can occupy all three slots. One bounded
            // backdrop exists only during this transaction; decode/cache
            // positions remain untouched. Allocation failure skips the
            // backdrop blend, never the user's game or cancellation.
            launchBackground=new(std::nothrow) u16[PREVIEW_PIXELS];
            launchBackgroundOwned=launchBackground!=nullptr;
            wholeCopy(scratch,tex().beginBgSubModify(),PREVIEW_BYTES);
        }
        restoreTopScreen(true);
        if(launchBackground) wholeCopy(launchBackground,tex().bgSubShadow(),PREVIEW_BYTES);
#ifdef HOME_GUEST_HW
        if(launchFilm && filmBar) memcpy(filmBar,tex().bgSubShadow(),sizeof(u16)*256*filmRows);
#endif
        tex().drawTopImage(scratch);trackCoverage(launchCoverage);
        tex().deferBgSub(false);owningTopScreen=true;
    }
    launchFrozen=true;
    if(!launchPicture) launchFade=launchReturning && !launchLayer?0:PreviewMotion::ExitFrames;
    navLogNote(launchVideo?"launch transport: video and decoder retained":"launch transport: still/probe retained");
}
void gamePreviewAdvanceLaunch() {
    if(!launchHeld) return;
#if defined(LAUNCH_CARD) && !defined(HOME_GUEST)
    const bool cardBack=launchByCard && launchReturning;
#else
    constexpr bool cardBack=false;
#endif
#ifndef HOME_GUEST
    // The pass that does it does no more: the bar below stood with its old words among the new ones for that long.
    if(!launchFrozen && !launchLayer) { launchLeaves(); if(launchLayer) return; }
#ifdef LAUNCH_CARD
    // Called back, the card covers the clip: its footage need not wait for its sound to end, nor its sound for the card to have
    // landed. It is asked for so long before that both are there together (the picture stood still for the queue's length).
    if(cardBack && launchFrozen && launchCardBackLeft()<=int(gameSfxLatencyVblanks())) gameSfxResumeFromLaunch();
#endif
    if(launchFrozen && launchLayer && launchReturning && !launchSwitched) {
        if(!launchComesBack()) return;
        launchSwitched=true;launchFade=0;
    }
#endif
    if(!launchFrozen) {
        // Continue the footage while the existing sound ring fades. Freeze
        // only after those samples reach the speakers, not when requested.
        if((!cardBack && !gameSfxLaunchMuted()) || videoFlipPending || videoSwitchPending || clipFadeBusy()) {
            gamePreviewTick();return;
        }
        launchFreeze();
        return;
    }
    if(videoRestorePending) return;
    // The cartridge owns this surface after the exit. Repainting the cached
    // backdrop here erased a live case frame whenever two service calls fell
    // in one VBlank and its renderer correctly skipped the duplicate tick.
    if(!launchReturning && launchFade==PreviewMotion::ExitFrames) return;
    if(launchReturning && launchFade==0) {
        if(!launchResumeRequested) {
            if(launchPicture && !launchSwitched) {
                tex().drawTopImage(scratch);trackCoverage(launchCoverage);owningTopScreen=true;
            }
            if(launchVideo && !launchSwitched) {
                if (launchVideoStash && idxStage) {
                    memcpy(idxStage, launchVideoStash, PREVIEW_IDX_BYTES);
                    DC_FlushRange(idxStage, PREVIEW_IDX_BYTES);
                    tex().cancelBgSubCommit();tex().lockBgSub(true);hwArmSwitch();videoSwitchPending=true;
                    launchSwitched=true;
                    return;
                }
                // No stash: do not copy from a still slot video never allocated.
                launchSwitched=true;
            }
            if(videoSwitchPending) return;
            if(launchVideo && launchVideoStash && idxStage)
                memcpy(idxStage, reinterpret_cast<u8 *>(launchVideoStash) + PREVIEW_IDX_BYTES, PREVIEW_IDX_BYTES);
            gameSfxResumeFromLaunch();launchResumeRequested=true;
        }
        if(!gameSfxLaunchResumed()) return;
        const u32 held=vblankCount-launchFreezeVb;
        const u32 clockShift=gameSfxAudible()?gameSfxLaunchPauseDuration():held;
        if(videoStartVb) videoStartVb+=clockShift;
        if(videoLastWrapVb) videoLastWrapVb+=clockShift;
        if(videoWrapLatched) videoWrapVb+=clockShift;
        if(state==StIntro) {
            // A partially revealed intro resumes from its frozen composite.
            // It never jumps back to the original, now-obsolete background.
            introStartVb=introLastVb=vblankCount;
            introBaseCoverage=launchCoverage;
        }
        if(exitActive) exitStartVb+=held;
        lastVblank=statLogVb=vblankCount;
        releaseLaunchHold();
        launchHeld=launchFrozen=false;
        if(navTrace()) {
            char note[160];snprintf(note,sizeof(note),"launch transport: resume frame=%d/%d audio=%lu->%lu held=%luVB shift=%luVB",launchVideoFrame,videoCurFrame,(unsigned long)launchAudioCursor,(unsigned long)gamesfx_play_ptr,(unsigned long)held,(unsigned long)clockShift);navLogNote(note);
        }
        return;
    }
    const unsigned elapsed=std::min(3u,unsigned(vblankCount-launchFrameVb));
    if(!elapsed) return;
    launchFrameVb=vblankCount;
    launchFade=std::clamp(launchFade+(launchReturning?-int(elapsed):int(elapsed)),0,int(PreviewMotion::ExitFrames));
    if(!launchCoverage) launchFade=launchReturning?0:int(PreviewMotion::ExitFrames);   // nothing of it was seen yet: the fade would be the stage over itself
    if(!launchPicture) return;
    if(launchFade==PreviewMotion::ExitFrames) {
        if(launchBackground)tex().drawTopImage(launchBackground);
        else {owningTopScreen=true;restoreTopScreen();}
        trackCoverage(0);owningTopScreen=false;
        reloadDate=reloadTime=true;shouldersRendered=false;
    } else if(launchBackground) {
        exitBaseCoverage=launchCoverage;
        blendPresentation(launchBackground,scratch,PreviewMotion::amount(launchFade,PreviewMotion::ExitFrames),false);
        owningTopScreen=true;
    }
}
// A committed launch that was refused before any hand-over (main.cpp, launchRefusedBackToMenu): the launch
// left its last picture on the top screen and nothing owns it. Paint the top as it is between previews,
// the same way the launch fade does when it has no backdrop of its own.
void gamePreviewRestoreTopAfterRefusedLaunch() {
    owningTopScreen=true;restoreTopScreen();
    trackCoverage(0);owningTopScreen=false;
    reloadDate=reloadTime=true;shouldersRendered=false;
}
void gamePreviewCommitLaunch() {
    // Release only after the seating commitment. No decoder/file can survive
    // into nds-bootstrap, and releasing must not repaint over the cartridge.
    releaseLaunchHold();
    launchHeld=launchFrozen=false;
    gameSfxUnload();gamePreviewRelease(false);
}

// ---- The lid (customSleep, main.cpp) -------------------------------------------
// Closing the lid used to release the preview (stopStream), so opening it put the
// theme's top screen back and started the title over: a fresh ease-in, frame 0,
// the clip from its first sample. Now nothing is released. The sound holds its
// place in the mixer (SoundControl::pauseStreamForLid); the footage plays on into
// the fade until that hold is silent at the speaker, and stops on the frame that
// goes with the last sound heard. Opening the lid, the frame waits - still on
// screen - until the sound, picking up from the very next sample, reaches the
// speaker, and both go on from there together.
//
// Every clock here is a vblankCount stamp, and vblankCount runs on through the
// sleep, so resuming is shifting the stamps: the video's by the gap the listener
// heard when the picture follows the clip, by the time the picture was stopped
// otherwise; the ease-in and the exit fade by the latter. The listener's gap is
// counted by the mixer in samples - the silence it handed maxmod in place of
// the mix - and the speaker plays 280095/N of them a vblank (gameSfx.cpp's
// divider note; N as the linked maxmod computes it, SoundControl::streamTimerN),
// so the gap is rarely a whole number of vblanks: the part the
// shift cannot take is carried to the next lid, or every open would leave the
// sound a fraction of a vblank further ahead of the picture than the last.
#define PREVIEW_VBLANK_HALFCLKS 280095u   // a vblank, in the sound timer's half-clocks
namespace {
void lidShiftVideoClock(u32 d) {
	if (videoStartVb) videoStartVb += d;
	if (videoLastWrapVb) videoLastWrapVb += d;
	if (videoWrapLatched) videoWrapVb += d;
}
void lidFreeze() {
	lidFrozen = true;
	lidFreezeVb = vblankCount;
	lidAudioSynced = state == StVideoPlay && videoStartVb != 0 && videoClockIsClip && gameSfxAudible();
}
void lidTrace(const char *what, u32 d) {
	if (!navTrace()) return;
	char note[128];
	snprintf(note, sizeof(note), "preview lid: %s state=%d frame=%d clock=%s shift=%luVB audio=%ld",
	         what, int(state), videoCurFrame, lidAudioSynced ? "clip" : "vblank", (unsigned long)d, (long)gamesfx_play_ptr);
	navLogNote(note);
}
// The frame waits for the sound; then both run from the same moment.
bool lidReleaseWithSound() {
#ifdef HOME_GUEST_HW
	const bool heard = homeSoundLidHeard();
#else
	const bool heard = snd().streamLidHeard();
#endif
	// Fail safe: never hold the picture more than two seconds for a sound that
	// has gone (the stream reloaded or stopped under it).
	const bool late = vblankCount - lidWakeVb > 120;
	if (!heard && !late) return false;
	u32 d = vblankCount - lidFreezeVb;
#ifdef HOME_GUEST_HW
	// Home's mixer says which sample is at the speaker: the picture's zero is taken from that anew, so
	// nothing is carried from one lid to the next.
	if (heard) d = homeSoundClipStartVb() - videoStartVb;
#else
	if (heard) {
		// To the nearest vblank; what is left over (within half a vblank either
		// way) waits for the next lid, so the picture never drifts from the sound.
		const s64 exact = (s64)((snd().streamLidHeldSamples() - lidHeldBase) * snd().streamTimerN()) + lidCarry;
		d = (u32)((exact + PREVIEW_VBLANK_HALFCLKS / 2) / PREVIEW_VBLANK_HALFCLKS);
		lidCarry = (s32)(exact - (s64)d * PREVIEW_VBLANK_HALFCLKS);
	}
#endif
	lidShiftVideoClock(d);
	lidHeld = false;
	lidTrace(heard ? "resume with the sound" : "resume, sound never heard", d);
	return true;
}
}

void gamePreviewLidClose() {
	// Closed again before the last opening's sound was heard: the picture is
	// still waiting on that hold, and the two are one hold.
	if (lidHeld && lidFrozen && lidWoken) { lidWoken = false; return; }
	lidHeld = true;
	lidFrozen = lidWoken = lidAudioSynced = false;
	// Before the sound is asked to hold (customSleep's order): the count starts
	// ahead of the first silent sample.
	lidHeldBase = snd().streamLidHeldSamples();
	// Only footage the browse loop was driving plays on into the fade; one that
	// was already still (under a dialog, or frozen by a launch) stays still.
	lidLive = state != StOff && !launchFrozen && vblankCount - lastTickVb <= 8;
}

void gamePreviewLidService(bool soundSilent) {
	if (!lidHeld || lidFrozen) return;
	if (soundSilent || !lidLive) { lidFreeze(); lidTrace("stop", 0); return; }
	gamePreviewTick();
}

void gamePreviewLidBlack() {
	if (lidHeld && !lidFrozen) { lidFreeze(); lidTrace("stop at black", 0); }
}

void gamePreviewLidOpen() {
	if (!lidHeld) return;
	if (!lidFrozen) lidFreeze();
	lidWoken = true;
	lidWakeVb = vblankCount;
	// A launch that had already frozen the footage restores it itself, and its
	// held time (vblankCount - launchFreezeVb) spans this sleep.
	if (launchFrozen) { lidHeld = false; return; }
	const u32 slept = vblankCount - lidFreezeVb;
	if (state == StIntro && introStarted) { introStartVb += slept; introLastVb += slept; }
	if (exitActive) { exitStartVb += slept; exitLastVb += slept; }
	if (statLogVb) statLogVb += slept;
	lastVblank += slept;
	if (!lidAudioSynced) {
		lidShiftVideoClock(slept);
		lidHeld = false;
		lidTrace("resume", slept);
	}
	// Otherwise gamePreviewTick() holds the frame until the sound is heard.
}

bool gamePreviewLidHolding() { return lidHeld; }

bool gamePreviewCanPrepareAudio() {
    return state == StIntro && introToVideo && !navOpenPending;
}

// THE SOUND WAITS FOR THE PICTURE, once, at the start. The clip used to start as soon as it was primed: its first
// sample was at the speaker 8 vblanks later (2 in Home), the ease-in needs 12 and more, and the second frame was
// only read after it. So the clock ran before the picture could move, and nearly every preview began by dropping
// frames (console, preview.log of 21 Dec: 8 shown, 8 skipped in Super Princess Peach's first 0.7 s). Now the clip is
// primed first, waits here, and starts so that its first sample is heard StartSlack vblanks after the ease-in ends:
// the second frame is there by then (introStaged). From then on the sound is the fixed clock, as before.
constexpr u32 StartSlack = 1, StartPatience = 60;
bool gamePreviewSoundWait() {
	if (videoStartVb || !introToVideo || (state != StIntro && state != StVideoPlay)) return false;
	if (!introStarted) return true;
	const u32 age = vblankCount - introStartVb;
#ifdef HOME_GUEST_HW
	if (clipFadeGrowsFor() > int(gameSfxLatencyVblanks())) return age < StartPatience;      // out of a box it lands when that has grown, and that waited for the box's last picture
#endif
	return age < StartPatience && age + gameSfxLatencyVblanks() + 1 < PreviewMotion::IntroFrames + StartSlack;
}

bool gamePreviewBusy(void) {
	// StIntro is included: its two ticks each do a full-screen blend, and we do
	// not want a clip's directory lookup landing on the same frame.
	return state == StProbeVideo || state == StProbeStill || state == StProbePng
	       || state == StLoadFirst || state == StIntro;
}

void gamePreviewFreeIndex(void) {
	delete[] videoIndex;
	videoIndex = NULL;
}

#ifdef CLIP_FADES
// The clip goes by itself (or has begun to, with the press): the stage lies in ThemeTextures' copy as it was when the
// clip came, and goes under it whole. What the menu draws from here on is drawn into that.
static bool releaseByLayer(bool hold) {
	if (!leftEarly && !(layerMayLeave() && clipFadeOut(video8bpp ? reinterpret_cast<const u8 *>(videoPage(videoFrontPage)) : nullptr, layerSpare(), hold))) return false;
	leftEarly = false;
	videoFlipPending = videoSwitchPending = videoWrapPending = false;
	stageIsBack(!video8bpp);                         // half-way in: the stage was on the screen, but for what was still queued
	return true;
}
#endif
void gamePreviewRelease(bool animate, bool sameTitle) {
	const bool traceRelease = state != StOff || exitActive || videoRestorePending;
	if (traceRelease) navTraceState("preview.release.begin", animate, state);
	// Keeps every still slot and its pixels. Video does not gain slots 1 or 2.
	previewSlots.keepAcrossRelease();
	// Repeated navigation retargets selection without restarting the same exit.
	if (animate && exitActive) { unavailable &= sameTitle; if (traceRelease) navTraceState("preview.release.retarget"); return; }
#ifdef CLIP_FADES
	const bool byLayer = (animate || leftEarly) && releaseByLayer(animate && releaseHolds);
	releaseHolds = false;
#else
	constexpr bool byLayer = false;
#endif
	// The preview has the screen from the moment its picture is ready, but a clip waits then for its sound and a still for its
	// first step. Let go in between, nothing of it was ever seen: the way out took the stage itself for the picture that goes
	// and shrank it, half transparent, over the stage.
	const u32 asked = vblankCount;
	const unsigned seen = gamePreviewDisplayedCoverage();
	const bool freeze = !byLayer && animate && owningTopScreen && scratch && previewSlots.any() && (coverageQueued ? pendingCoverage : seen) > 0;
	if (freeze) { exitBaseCoverage = seen; videoFlipPending = videoSwitchPending = false; }   // first: the blank turns video8bpp on
	const bool plain = freeze && introStarted && !introByLayer && !video8bpp && !videoRestorePending && !stageMade && !launchHeld
	                && (state == StIntro || (state == StVideoPlay && introToVideo));
	if (freeze) exitPlain = plain;
	if (plain) {
		exitHeld = introKept ? introKept : coverageQueued ? pendingCoverage : seen;
		tex().cancelBgSubCommit();
		exitFrom = std::min(exitHeld, gamePreviewDisplayedCoverage());   // asked again: the blank may just have shown it
		coverageQueued = false;
		// Before its first mix `scratch` is what stands there, and the menu's copy may hold the bare stage of the one before.
		if (state != StIntro || dissolveStep) wholeCopy(scratch, ThemeTextures::bgSubStands(), PREVIEW_BYTES);
	} else if (freeze) {
#ifdef HOME_GUEST_HW
		// The shown page back as rows into the upper half of the scratch picture, then expanded from
		// there: dot i is read (byte 49152 + i) before bytes 2i, 2i + 1 are written, for every i.
		if (video8bpp) {
			u8 *const rows = reinterpret_cast<u8 *>(scratch) + PREVIEW_IDX_BYTES;
			topClipRead(hwPage(videoFrontPage), rows);
			expandInto(rows, scratch);
		}
#else
		if (video8bpp) expandInto(reinterpret_cast<const u8 *>(videoPage(videoFrontPage)), scratch);
#endif
		else wholeCopy(scratch, tex().beginBgSubModify(), PREVIEW_BYTES);
	}
	unavailable &= sameTitle;
	if (statFramesShown || statFramesHeld || statIterations) {
		previewLogStats("release");
		logPrint("preview: frames shown %lu held %lu interval %d\n",
		         (unsigned long)statFramesShown, (unsigned long)statFramesHeld, videoInterval);
		logPrint("iter vblanks: 1x%lu 2x%lu 3x%lu 4+x%lu\n",
		         (unsigned long)statIterVb[0], (unsigned long)statIterVb[1],
		         (unsigned long)statIterVb[2], (unsigned long)statIterVb[3]);
		logPrint("read %lu ticks %lu vb, expand %lu ticks %lu vb, idle %lu ticks %lu vb\n",
		         (unsigned long)statReadTicks, (unsigned long)statReadVb,
		         (unsigned long)statExpandTicks, (unsigned long)statExpandVb,
		         (unsigned long)statPlainTicks, (unsigned long)statPlainVb);
		statFramesShown = statFramesHeld = statFramesSkipped = 0;
		statIterations = statBytesRead = 0;
		videoStartVb = videoShownIndex = 0;
		for (int i = 0; i < 4; i++) statIterVb[i] = 0;
		statReadTicks = statReadVb = statExpandTicks = statExpandVb = 0;
		statPlainTicks = statPlainVb = 0;
		cardRunStatsReset();
	}
	// Give the top screen back but keep whatever stills we already decoded.
	// Coming back to the same title then costs nothing at all.
	gameSfxSetVideoMaster(false);   // the clip owns its own loop again
	// Cancel, wait for the ARM7 to go quiet, disarm. This function is called unconditionally
	// on every key press before anything else happens (fileBrowse.cpp:3659) precisely so
	// that nothing survives into a launch, which makes it the right choke point: after it,
	// no transfer can land in main RAM while runNds copies a loader over the top of it.
	cardRunShutdown();
	restoreTopScreen(freeze);
	closeLoad();
	gamePreviewFreeIndex();
	resetVideo();
	holdCounter = 0;
	dissolveStep = 0;
	introToVideo = introByLayer = false;
	// MUST be cleared here as well as in the prime. Left armed, the next
	// title's StIntro - the STOCK one, which has already opened clip.pv in
	// StProbeVideo - would open it a second time and overwrite loadFile,
	// leaking the first handle into a game launch. navOpenAbort() also closes
	// a half-finished open's own FILE*.
	navOpenAbort();
	if (state != StOff) state = StOff;
	// Drop a fade plate from an exit this release is replacing. A still slot
	// used as that plate is not freed; a buffer owned only for the fade is.
	releaseExitPlate();
	if (freeze) {
		// The outgoing picture is already in scratch. A 3-frame still already
		// owns slot 2, which is where this backdrop has always been written.
		// Video and shorter still sets never reserve that slot, so the fade
		// borrows one frame and frees it when the fade ends.
		u16 *plate = slot(2);
		bool owned = false;
		if (!plate) {
			plate = new (std::nothrow) u16[PREVIEW_PIXELS];
			owned = plate != NULL;
		}
		if (!plate || !scratch) {
			navTraceState("alloc.fail.preview.cache");
			tex().deferBgSub(false);
		} else {
			exitPlate = plate;
			exitPlateOwned = owned;
			resetStills();
			tex().deferBgSub(true);
			wholeCopy(exitPlate, tex().bgSubShadow(), PREVIEW_BYTES);
			exitUnmixed = plain;
			if (plain) {                                // what is on the screen stays there until the first mix is whole
				tex().cancelBgSubCommit();
				displayedCoverage = exitFrom; coverageQueued = false;
			} else {
				tex().drawTopImage(scratch);
				trackCoverage(exitBaseCoverage);
			}
			tex().deferBgSub(false);
			owningTopScreen = exitActive = true;
			exitLastVb = vblankCount;
			exitStartVb = plain ? asked : exitLastVb;    // the copies above are part of its time
		}
	}
	if (traceRelease) navTraceState("preview.release.end");
}

void gamePreviewSelect(const char *stem) {
	if (!featureUsable() || !stem || !stem[0]) return;
	if (strlen(stem) >= sizeof(titleStem)) return;

	if (state != StOff && strncmp(titleStem, stem, sizeof(titleStem) - 1) == 0)
		return;   // Already on this title.

	const bool sameTitle = (strncmp(titleStem, stem, sizeof(titleStem) - 1) == 0);

	if (!exitActive) restoreTopScreen();
	closeLoad();
	resetVideo();
	holdCounter = dissolveStep = 0;
	introToVideo = false;
	navOpenAbort();   // this is the stock path; it opens its own file

	// No slot is taken here. Video ensures slot 0 when frame 0 is stored.
	// Each still ensures only that frame. Release keeps the bytes, so coming
	// back to the same stills does not allocate or decode again.

	if (!sameTitle) resetStills();

	strncpy(titleStem, stem, sizeof(titleStem) - 1);
	titleStem[sizeof(titleStem) - 1] = 0;

	// Known from a previous visit: go straight to what this title actually has
	// instead of probing for it again.
	int known = probeLookup(stem);
	titleKey[0] = 0;
	titleBeside = known == PkUnknown ? !navSlotBeside(CURPOS, NavBeside::Preview).empty() : known >= PkBeside;
	if (known >= PkBeside) known -= PkBeside;
	if (known >= PkByKey) { known -= PkByKey; strcpy(titleKey, navGameKey(CURPOS, Kept::Clip)); }
	const bool knownTitle = (known != PkUnknown);
	if (known == PkNone || (known == PkUnknown && noPlaceFor(CURPOS))) { reset(); unavailable = true; return; }

	// Cached stills from a previous visit: straight back up, no card access.
	if (sameTitle && previewSlots.ready(0)) {
		shownFrame = nextFrame = 0;
		captureOutgoing();
		return;
	}

	// No filesystem work here on purpose. The first probe happens on the next
	// tick, so this iteration stays short and the d-pad keeps responding.
	if (knownTitle && known == PkBin) state = StProbeStill;
	else if (knownTitle && known == PkPng) state = StProbePng;
	else state = StProbeVideo;
#ifdef HOME_GUEST
	roomAsked = 0;
#endif
}

bool gamePreviewLz4Frame(const u8 *src, u32 srcLen, u8 *dst, u32 dstLen) {
	return lz4BlockDecode(src, srcLen, dst, dstLen);
}

// Put frame 0 up from a copy that is already in RAM. Enters StIntro on THIS
// call with zero card reads, which is the whole point: the design's timeline
// has the rest fire at vblank 9 and frame 0 at 100% by vblank 12, and a probe
// tick plus a 24KB frame read cannot fit inside that.
bool gamePreviewPrimeFrame0(const char *stem, const u8 *frame, const u16 *pal, int fps, int frames) {
	if (!featureUsable() || !stem || !stem[0] || !frame || !pal) return false;
	if (fps < 1 || fps > 60 || frames < 1) return false;
	if (strlen(stem) >= sizeof(titleStem)) return false;
	if (state != StOff && strncmp(titleStem, stem, sizeof(titleStem) - 1) == 0) return false;

	if (!exitActive) restoreTopScreen();
	closeLoad();
	resetVideo();
	holdCounter = dissolveStep = 0;
	introToVideo = false;
	navOpenAbort();

	// Video needs slot 0 and the blend scratch, not still slots 1 and 2.
	if (!ensureVideoWorkspace()) return false;
	if (!allocVideoBuffers()) return false;
#ifdef HOME_GUEST
	HomeRoom::keep();
#endif

	resetStills();
	strncpy(titleStem, stem, sizeof(titleStem) - 1);
	titleStem[sizeof(titleStem) - 1] = 0;
	titleKey[0] = 0;
	titleBeside = false;
	probeRemember(titleStem, PkVideo);

	wholeCopy(idxStage, frame, PREVIEW_IDX_BYTES);
	for (int i = 0; i < 256; i++) palette[i] = (u16)(pal[i] | BIT(15));
	videoFps = fps;
	videoInterval = 60 / fps;
	if (videoInterval < 1) videoInterval = 1;
	videoFrameCount = frames;
	videoCurFrame = 0;
	videoTick = 0;

	if (!slot(0)) return false;
	introPicture();
	shownFrame = nextFrame = 0;
	// ready(0) is NOT set here. Setting it for a VIDEO title arms
	// gamePreviewSelect's cached-stills fast path at the top of this file, so
	// coming back to the same title after its f0 slot had been evicted would
	// show a frozen frame 0 with no video at all. The failure arm in StIntro
	// sets it, which is the only case that wants it.
	introToVideo = true;
	navOpenPending = true;
	if (!captureOutgoing()) return false;   // -> StIntro
	return true;
}

void gamePreviewMarkRest(void) {
	navSpanBegin(NavSpanRestToF0);
	navVbSpanBegin(NavVbRestToFirst);
}

void gamePreviewTick(void) {
    if(launchFrozen) return;
	// The lid: stopped from the moment its sound went silent until the sound
	// that follows it is heard again (see gamePreviewLidClose()).
	if (lidHeld && (lidFrozen || lidWoken) && !(lidWoken && lidReleaseWithSound())) return;
	lastTickVb = vblankCount;
	if (earlyBack) { earlyBack = false; if (leftEarly) { gamePreviewRelease(true, true); return; } }
	static State sampledState = StOff;
	if (state != sampledState) {
		const char *tags[] = {"preview.off", "preview.probe.video", "preview.probe.still", "preview.probe.png",
		    "preview.load", "preview.intro", "preview.still", "preview.dissolve", "preview.play"};
		navTraceState(state >= StOff && state <= StVideoPlay ? tags[state] : "preview.invalid.state");
		sampledState = state;
	}
	if (state == StOff) {
#ifdef HOME_GUEST
		// Home asks for this list before it opens a clip (it may have to make room for one), and read at the first clip its 250 sectors kept
		// that one waiting a dozen refreshes. Read while the row rests, a few names a tick, it is there by then.
		static u32 moved = 0;
		if (!moved || navTransitionActive() || navInputPending()) moved = vblankCount | 1;
		else if (vblankCount - moved > 40 && featureUsable() && !exitActive && !cardRunBusy()) placesLook();
#endif
		return;
	}

	if (!featureUsable()) { gamePreviewRelease(); return; }

	// How many vblanks did the PREVIOUS browse-loop iteration cost? This runs
	// once per iteration, so the delta is exactly that. Attribute it to what
	// that iteration actually did, so the log says whether the card read or the
	// palette expansion is the expensive half.
	cardRunTick();   // the watchdog that notices an ARM7 that has stopped answering

	{
		const u32 now = vblankCount;
		u32 delta = now - lastVblank;
		lastVblank = now;
		if (delta > 0 && state == StVideoPlay) {
			statIterVb[delta > 4 ? 3 : delta - 1]++;
			if (prevDidRead && prevDidExpand) { statReadTicks++; statReadVb += delta;
			                                    statExpandTicks++; statExpandVb += delta; }
			else if (prevDidRead)   { statReadTicks++;   statReadVb += delta; }
			else if (prevDidExpand) { statExpandTicks++; statExpandVb += delta; }
			else                    { statPlainTicks++;  statPlainVb += delta; }
		}
	}

	switch (state) {
		case StProbeVideo: {
#ifdef HOME_GUEST
			if (placesLook()) {
				if (noPlaceFor(CURPOS)) { probeRemember(titleStem, PkNone); reset(); unavailable = true; }
				break;
			}
			// All a clip writes to is there before its file is opened: no read, and no note "has no clip", for want of room.
			// The case may still be closing with it: the clip waits. Nothing came in a second: the case stays in the clip's
			// place, and the next visit asks again.
			const bool hadRoom = scratch, had0 = previewSlots.allocated(0);
			if (!ensureVideoWorkspace()) {
				if (!hadRoom) freeWorkspace();
				if (!roomAsked) roomAsked = vblankCount | 1;
				else if (vblankCount - roomAsked > RoomWait) {
					logPrint("preview: %s waits for room no longer; asked again at the next visit\n", titleStem);
					reset();
					unavailable = true;
				}
				break;
			}
			roomAsked = 0;
#endif
			// Exactly one fopen. No access() first: a failed open is the miss.
			if (buildPath("clip.pv")) {
				FILE *f = fopen(loadPath, "rb");
				if (f) {
					fseek(f, 0, SEEK_END);
					const long size = ftell(f);
					fseek(f, 0, SEEK_SET);
					if (allocVideoBuffers() && readVideoHeader(f, size)) {
						probeFound(PkVideo);
#ifdef HOME_GUEST
						HomeRoom::keep();
#endif
						logPrint("preview: %s video %d frames %dfps interval %d\n",
						         titleStem, videoFrameCount, 60 / videoInterval, videoInterval);
						loadFile = f;
						// Resolve the clip to sector runs, once, and say so. The raw (v1)
						// layout stays on fread: its reads land in idxStage, which is the
						// VRAM DMA source and has no room for sector slack.
						videoArmDirectReader(f);
						loadOffset = 0;
						videoStageFrame = 0;
						videoStageDone = false;
						state = StLoadFirst;
						introToVideo = true;
						break;
					}
					fclose(f);
				}
			}
#ifdef HOME_GUEST
			if (!hadRoom) freeWorkspace();   // no clip here: what was taken for it goes back
			if (!had0) previewSlots.freeSlot(0);
#endif
			if (titleBeside) { titleBeside = false; break; }   // not there after all: the usual places, next tick
			state = StProbeStill;
			break;
		}

		case StProbeStill:
#ifndef HOME_GUEST
			// Only for a game without a clip: before it, the list kept the first clip after a start waiting for a dozen refreshes.
			if (placesLook()) {
				if (noPlaceFor(CURPOS)) { probeRemember(titleStem, PkNone); reset(); unavailable = true; }
				break;
			}
#endif
			if (openBin(0)) {
				probeFound(PkBin);
				logPrint("preview: %s stills(bin)\n", titleStem);
				state = StLoadFirst;
				introToVideo = false;
			} else {
				state = StProbePng;
			}
			break;

		case StProbePng: {
			if (!previewSlots.ready(0)) {
				const int png = decodePngInto(0);   // One decode, once.
				if (png < 0) break;   // No slot. Retry; this is not "no preview".
				if (png != 1) {
					if (!titleKey[0]) {   // nothing under this file's name: once more, by ID, if anything is kept under it. Asked
						strcpy(titleKey, navGameKey(CURPOS, Kept::Clip));   // here in one go: three more ticks would hold the case back
						const int n = titleKey[0] ? snprintf(loadPath, sizeof(loadPath), "%s/%c/%s", previewDir(), gamePreviewBucket(titleKey), titleKey) : 0;
						if (n > 0 && n < (int)sizeof(loadPath) && access(loadPath, F_OK) == 0) { state = StProbeVideo; break; }
					}
					probeRemember(titleStem, PkNone);
					logPrint("preview: %s none\n", titleStem);
					reset();   // Nothing for this title.
					unavailable = true;
					break;
				}
				probeFound(PkPng);
				logPrint("preview: %s stills(png)\n", titleStem);
			}
			frameCount = 1;
			shownFrame = nextFrame = 0;
			introToVideo = false;
			captureOutgoing();
			break;
		}

		case StLoadFirst: {
			// Nothing is drawn until the first image is complete, so the
			// theme's top screen stays put rather than flashing.
			if (introToVideo) {
				if (videoRead()) {
					// Frame 0 is staged. Expand it once into still slot 0 so
					// the 16-bit ease-in has something to blend towards; the
					// switch to 8-bit paging happens when the ease-in ends.
					// Slot 0 only: slots 1 and 2 stay unallocated for video.
					if (!ensureVideoWorkspace() || !slot(0)) break;
					introPicture();
					videoCurFrame = 0;
					videoTick = 0;
					captureOutgoing();
				} else if (loadBroken) {
					closeLoad();
					introToVideo = false;
					state = StProbeStill;
				}
			} else {
				bool missing = false;
				if (ensureStill(0, &missing)) {
					frameCount = 1;
					shownFrame = nextFrame = 0;
					captureOutgoing();
				} else if (missing) {
					state = StProbePng;
				}
			}
			break;
		}

		case StIntro: {
			// The clip's own file, on an ease-in tick: one blocking call on a
			// tick that would otherwise only blend.
			if (navOpenPending) {
				const int step = navOpenClipStep();
                if (step == 1) break;   // preparation stays behind the outgoing cover
				if (step == 2) {
					navOpenPending = false;
                    // Let the browse loop request audio next. Keep the cover
                    // visible while its file opens, rather than freezing an
                    // already revealed video frame during that work.
                    break;
				} else if (step == 0) {
					// No clip file, or one without an index. Frame 0 is already
					// expanded into slot 0, so hold it as a single still rather
					// than showing nothing - and never enter the 8-bit video
					// path believing it can seek.
					navOpenAbort();
					introWithoutLayer();
					// This is a LATCH, not a retry: slotReady[0] arms
					// gamePreviewSelect's cached-stills fast path, so coming back
					// to this title shows the same frozen frame 0 and the video
					// never returns on its own. navOpenClipStep() has just said
					// which of its three reasons it was; this says what happened
					// as a result, because "the video stopped coming back" is
					// what the rig actually observes.
					logPrint("preview: %s held as a single still; video will not resume for this title\n",
					         titleStem);
					introToVideo = false;
					if (previewSlots.markReady(0)) {
						frameCount = 1;
						shownFrame = nextFrame = 0;
						scanDone = true;   // one frame is all there is; do not probe for 1.bin
					}
				}
			}
#ifdef CLIP_FADES
            if (introToVideo && !introStarted && !introByLayer) {
                // The clip is looked up and primed first; primed, it waits for this ease-in (gamePreviewSoundWait).
                if (gameSfxPriming() && !gameSfxReady()) break;
                // Then the clip's second frame: frame 0 is in slot 0 by now, so its buffer is free.
                stageSecond();
                if (introStaged && loadFile && !videoStageDone && videoFrameCount > 1 && vblankCount - captureAskedVb < StagePatience) { videoReadAhead(); break; }
            }
#endif
            // Shown now it would stand on its first picture until the start-up sound is over.
            if (introByLayer && !introLayerAsked && gameSfxUnderStartSound()) break;
            if (captureDue) {
                if (stageLeaving() && vblankCount - captureAskedVb < LeavePatience) break;
                captureNow();
            }
#ifdef CLIP_FADES
            if (introByLayer) {
                if (!introLayerAsked) {
                    // From here nothing but the mixer touches this screen's memory.
                    if (tex().bgSubCommitQueued() || tex().bgSubDeferred() || navRowMayRun()) break;
#ifndef HOME_GUEST_HW
                    videoSavedBg3Cnt = REG_BG3CNT_SUB;
#endif
                    tonccpy(videoSavedPalette, clipFadeText() ? clipFadeText() : BG_PALETTE_SUB, sizeof(videoSavedPalette));
                    if (!clipFadeIn(reinterpret_cast<const u8 *>(scratch))) break;
                    gameCaseToClip(reinterpret_cast<const u8 *>(scratch), palette);      // where a box stands, it becomes the clip
                    tex().lockBgSub(true);
                    introLayerAsked = introStarted = true;
                    introStartVb = introLastVb = vblankCount;
                    dissolveStep = 1;
                    navVbSpanEnd(NavVbRestToFirst);
                    if (HG_GUEST_VALUE(true, false)) cleanStage();     // (Home mixes with that copy itself: once the clip is up, below)
                    break;
                }
                // It comes by itself: meanwhile its sound is found and primed, and its second frame read.
                if (!clipFadeLanded()) {
                    if (gameSfxPriming() && !gameSfxReady()) break;
                    stageSecond();
                    videoReadAhead();
                    break;
                }
#ifdef HOME_GUEST
                ++hgVisit[HV_clip_id];
#endif
                stageSecond();
                gamePreviewClipLanded();
                videoShownIndex = 0;
                statFramesShown = 1;
                videoTick = 0;
                state = StVideoPlay;
                navSpanEnd(NavSpanRestToF0);
                break;
            }
#endif
            if (!introStarted) {
                introStarted = true;
                introStartVb = introLastVb = vblankCount;
                break;
	            }
	            if (introLastVb == vblankCount) break;
	            // A d-pad edge can arrive after the browser's checkpoint and just
	            // before this full-screen compose. Leave the last complete frame
	            // published and let the polling loop consume the edge first.
	            if (navInputPending()) {
	                introStartVb += vblankCount - introLastVb;
	                introLastVb = vblankCount;
	                break;
	            }
	            introLastVb = vblankCount;
	            const u32 age = vblankCount - introStartVb;
            if (age >= PreviewMotion::IntroFrames) {
				// The open did not finish inside the ease-in. Hold frame 0
				// rather than arming a video path with no file behind it.
				if (introToVideo && (navOpenPending || !loadFile)) {
					navOpenAbort();
					introToVideo = false;
					if (previewSlots.markReady(0)) {
						frameCount = 1;
						shownFrame = nextFrame = 0;
						scanDone = true;
					}
				}
				if (introToVideo && scratch && slot(0)) {
					// Frame 0 whole, still as the 16-bit picture; the clip's own mode begins with the
					// frame after it (videoSwitchToClip).
					blendPresentation(scratch, slot(0), 32, true);
					videoShownIndex = 0;
					statFramesShown = 1;
#ifdef HOME_GUEST
    ++hgVisit[HV_clip_id];
					stageSecond();
#endif
					state = StVideoPlay;
				} else if (slot(0)) {
					tex().drawTopImage(slot(0));
					trackCoverage(32);
					holdCounter = 0;
					state = StShowing;
				} else {
					// No frame to publish. Leave the intro instead of reading a null slot.
					state = StOff;
				}
				videoTick = 0;
				navSpanEnd(NavSpanRestToF0);   // frame 0 at 100%
				} else if (scratch && slot(0)) {
	                blendPresentation(scratch, slot(0), PreviewMotion::amount(age + HG_GUEST_VALUE(0, 1), PreviewMotion::IntroFrames), true);
	                if (dissolveStep++ == 0) navVbSpanEnd(NavVbRestToFirst);
				}
			break;
		}

		case StVideoPlay: {
			videoTick++;
			statIterations++;

			if (videoSwitchPending) break;   // waiting for the IRQ to change mode
#ifdef HOME_GUEST_HW
			if (video8bpp && !stageMade) { cleanStage(); break; }
#endif

			// --- anchor the video clock to the AUDIO clock -------------------
			// Audio is the fixed clock: it starts when it primes and is never
			// held back for the video. The video takes its zero from the clip's
			// first audible sample, plus the time that sample spends inside
			// maxmod's stream buffer before anyone hears it.
			if (videoStartVb == 0) {
				if (gameSfxAudible()) {
					gameSfxSetVideoMaster(true);
					videoStartVb = gameSfxStartVblank() + gameSfxLatencyVblanks();
					videoClockIsClip = true;
					videoLoop = 0;
				} else if ((!gameSfxSettling() && (videoStageDone || videoFrameCount < 2)) || videoTick > 90) {
					videoStartVb = vblankCount;   // no clip, or it never arrived: from the second frame's being there
					videoClockIsClip = false;
					videoLoop = 0;
				} else {
					// The clip is still being found (it has the card alone), or waits for this picture: hold
					// frame 0 briefly, and have the next one ready for the moment the clock starts.
					if (!gameSfxPriming() || gameSfxReady() || videoStageDone) videoReadAhead();
					break;
				}
				statLogVb = vblankCount;
				// Say, once, whether the two loops are the same length. This is
				// the whole of the phase question: if they agree the clip and
				// the picture cannot come apart, because both clocks are the
				// same crystal divided by an integer. If they do not, the per-
				// wrap `calc` column below walks by exactly this many samples a
				// loop - which is the check that the arithmetic is right, and
				// the only fix is to re-cut the asset.
				if (videoFrameCount > 1 && videoFps > 0) {
					const u32 loopVb = videoLoopVblanks(1);
					const s32 loopSamples = (s32)gameSfxExpectedSamples(loopVb);
					const s32 clipLen = (s32)gameSfxClipSamples();
					previewLogQueue("  clip %ld samples vs video loop %ld samples over %lu vblanks "
					                "at %lu/%lu = %luHz (stream %luHz): %s%+ld\r\n",
					                (long)clipLen, (long)loopSamples, (unsigned long)loopVb,
					                (unsigned long)GAMEPREVIEW_SOUND_CLOCK,
					                (unsigned long)gameSfxSoundTimer(),
					                (unsigned long)gameSfxActualRate(),
					                (unsigned long)gameSfxStreamRate(),
					                !clipLen ? "no clip " : (clipLen == loopSamples ? "matched " : "off by "),
					                (long)(clipLen ? loopSamples - clipLen : 0));
					// Say what the per-wrap columns are, so nobody has to guess which
					// of them is evidence. MEASURED: late (the ISR stamp against the
					// due vblank) and consumed/loud/dry (the mixer against the vblank
					// clock). `calc` is arithmetic and will walk by the figure above
					// whatever the audio does - it is the check that the two lengths
					// agree, not a reading of the hardware.
					previewLogQueue("  per-wrap columns: MEASURED = late, consumed, loud, dry; "
					                "calc = expected(%lu*n) mod clip length, centred "
					                "(+ audio ahead, - audio behind), walks %+ld a loop\r\n",
					                (unsigned long)loopVb,
					                (long)(clipLen ? loopSamples - clipLen : 0));
				}
			}
#ifdef HOME_GUEST_HW
			// Inside a game the sound goes out through the DSi's second sound processor, whose pace is its own
			// (the emulator's is 1 % under the regular channel's). The sound stays the fixed clock and is never
			// touched: twice a second the picture's zero is moved a vblank towards the sample that is at the
			// speaker, or all the way after a stall. The footage has 3 vblanks a frame: no step is seen.
			if (videoClockIsClip && gameSfxAudible() && vblankCount - videoSoundVb >= 30) {
				videoSoundVb = vblankCount;
				const s32 off = (s32)(homeSoundClipStartVb() - videoStartVb);
				if (off > 8 || off < -8) videoStartVb += off;
				else if (off > 1) videoStartVb++;
				else if (off < -1) videoStartVb--;
			}
#endif
			if (vblankCount < videoStartVb) { videoReadAhead(); break; }   // clock has not started yet

			// --- which frame should be on screen right now --------------------
			// Wrap bookkeeping, from the vblank the ISR actually flipped on.
			// INSTRUMENTATION ONLY. Nothing measured here is fed back into the
			// audio, or into the video's own clock: the numbers are composed
			// into a pending line and written out with the next stats block.
			if (videoWrapLatched) {
				videoWrapLatched = false;
				const u32 wrapVb = videoWrapVb;
				const u32 n = videoWrapLoop;
				// The vblank frame 0 of loop n was DUE on, by exactly the rule
				// wantSeq uses: (elapsed*fps)/60 reaches n*count at the first
				// elapsed with elapsed*fps >= 60*n*count.
				const u32 dueVb = videoLoopVblanks(n);
				const s32 late = (s32)(wrapVb - videoStartVb) - (s32)dueVb;
				const u32 span = videoLastWrapVb ? (wrapVb - videoLastWrapVb) : 0;

				if (gameSfxAudible()) {
					// `pos` and `calc` are ARITHMETIC, not measurements, and they are
					// taken from the vblank the wrap was DUE on, not the one it
					// flipped on. Taking them from the flip folds the flip latency
					// into them - one vblank late is 534 samples - so a perfectly
					// steady clip would wobble +534/+1069 line to line and bury the
					// walk that is the whole point of the column. Lateness has its
					// own column, measured, right here.
					//
					// pos  = output samples of the clip that should have been heard
					//        by then. videoStartVb IS the clip's audible zero - it was
					//        set to the vblank the clip's first sample was queued on
					//        plus the time that sample spends in maxmod's buffer - so
					//        no other offset applies, and while `dry` is 0 the mixer
					//        takes samples at exactly 280095/N a vblank and never
					//        stops, so the vblank count IS the sample count.
					// calc = pos mod the clip's data length, centred in (-L/2, L/2]:
					//        0 = the clip is exactly at its start when the pass
					//        begins, + = already past it (audio ahead), - = it has not
					//        reached it yet (audio behind). It walks by
					//        (video loop - clip length) a loop and by nothing else.
					//
					// The MEASURED quantities on this line are late, consumed, loud
					// and dry. If `dry` is not 0 the mixer stopped taking samples and
					// `calc` is no longer where the clip really is - which is exactly
					// what `dry` is on the line for.
					const u32 pos = gameSfxExpectedSamples(dueVb);
					const u32 clipLen = gameSfxClipSamples();
					s32 calc = 0;
					if (clipLen) {
						calc = (s32)(pos % clipLen);
						if (calc > (s32)(clipLen / 2)) calc -= (s32)clipLen;
					}
					// samples -> tenths of a millisecond, at the real rate.
					const long ms10 = (long)(((s64)calc * 10000 * (s64)gameSfxSoundTimer())
					                         / (s64)GAMEPREVIEW_SOUND_CLOCK);
					const long msa = ms10 < 0 ? -ms10 : ms10;
					previewLogQueue("  wrap %lu vb %lu span %lu late %+ld frame %d: pos %lu "
					                "calc %+ld samples (%s%ld.%ld ms) clip %lu "
					                "consumed %lu loud %lu dry %lu\r\n",
					                (unsigned long)n, (unsigned long)wrapVb,
					                (unsigned long)span, (long)late, videoWrapFrame,
					                (unsigned long)pos, (long)calc,
					                ms10 < 0 ? "-" : "+", msa / 10, msa % 10,
					                (unsigned long)clipLen,
					                (unsigned long)gamesfx_stat_consumed,
					                (unsigned long)gamesfx_stat_loud,
					                (unsigned long)gamesfx_stat_dry);
				} else {
					previewLogQueue("  wrap %lu vb %lu span %lu late %+ld frame %d: no clip\r\n",
					                (unsigned long)n, (unsigned long)wrapVb,
					                (unsigned long)span, (long)late, videoWrapFrame);
				}
				videoLastWrapVb = wrapVb;
			}

			const u32 elapsed = vblankCount - videoStartVb;
			const u32 wantSeq = (elapsed * (u32)videoFps) / 60;

			if (videoFrameCount > 1 && wantSeq > videoShownIndex) {
				const int want = (int)(wantSeq % (u32)videoFrameCount);
				const u32 loop = wantSeq / (u32)videoFrameCount;
				// The frame the read-ahead should be working on: in step, the
				// staged frame is either the one due now (about to be shown) or
				// the one after it (being read).
				const int ahead = (want + 1) % videoFrameCount;

				if (videoStageDone && videoStageFrame == want && !videoFlipPending) {
					// Mark the wrap BEFORE arming the flip. videoStageToVram()
					// sets videoFlipPending, and the VBlank IRQ can land between
					// the two calls - the wrap frame would then flip unstamped
					// and the stamp would come off the NEXT flip, which is the
					// 483/477 span pair. Both flags are reset in resetVideo()
					// and disarmed in videoRestoreBg().
					if (loop != videoLoop) {
						videoLoop = loop;
						videoWrapLoop = loop;
						// Which frame this pass actually starts on. It is 0 unless
						// frames were skipped across the boundary, and the log has
						// to say so: `late` is measured against the loop's due
						// vblank and would otherwise read those skipped frames as
						// lateness of the flip.
						videoWrapFrame = want;
						videoWrapPending = true;
					}
					const bool first = !video8bpp && !launchLayer;
					if (first) videoSwitchToClip(); else videoStageToVram();
					// Jump the counter to now rather than stepping: missed
					// frames are dropped, never played late.
					if (wantSeq > videoShownIndex + 1)
						statFramesSkipped += (u32)(wantSeq - videoShownIndex - 1);
#ifdef HOME_GUEST
    if (wantSeq > videoShownIndex + 1) hgVisit[HV_skipped]+=(u32)(wantSeq-videoShownIndex-1);
#endif
					videoShownIndex = wantSeq;
					statFramesShown++;
					if (first) break;   // its buffer is the blank's until the change (videoSwitchPending)
				} else if (videoCanSeek() && videoStageFrame != want && videoStageFrame != ahead) {
					// Behind. Whatever is staged or part-read is too late to
					// show, so abandon it - and go for the frame AFTER the one
					// due now, not the one due now. Targeting `want` gives the
					// read the remainder of a frame period to land in, and with
					// iterations costing ~31ms against a 50ms frame it only made
					// it about a third of the time, so recovery stumbled through
					// several more skipped frames. Targeting `ahead` gives it a
					// whole frame period, which puts the read-ahead pipeline
					// back in step on the first try.
					videoRetarget(ahead);
					statFramesSkipped++;
#ifdef HOME_GUEST
    ++hgVisit[HV_retarget];
#endif
				} else {
					// Either the read for this frame has not landed yet, or the
					// frame after it is already staged and we are waiting for
					// its turn. Hold the last complete frame - never a torn one.
					statFramesHeld++;
#ifdef HOME_GUEST
    ++hgVisit[HV_held];
#endif
				}
			}

			// --- read ahead: EXACTLY one fread per iteration ------------------
			// Never gated on the audio. The two clocks never wait for each
			// other; the clip simply gets the card first, in gameSfxService().
			videoReadAhead();

			if (vblankCount - statLogVb >= 300) { previewLogStats("playing"); statLogVb = vblankCount; }
			break;
		}

		case StShowing: {
			// While one still is on screen, quietly get the next one ready.
			// Waiting until it has been up a while keeps the card quiet right
			// after the preview appears, when the user is most likely to scroll.
			if (!scanDone && holdCounter > (GAMEPREVIEW_HOLD_FRAMES / 4)) {
				if (frameCount >= GAMEPREVIEW_MAX_FRAMES) {
					scanDone = true;
				} else {
					bool missing = false;
					if (ensureStill(frameCount, &missing)) frameCount++;
					else if (missing) scanDone = true;
				}
			}

			statIterations++;
			if (statLogVb == 0) statLogVb = vblankCount;
			if (vblankCount - statLogVb >= 300) { previewLogStats("stills"); statLogVb = vblankCount; }

			if (holdCounter < GAMEPREVIEW_HOLD_FRAMES) { holdCounter++; break; }

			if (frameCount <= 1) { holdCounter = 0; break; }   // Single still.

			const int candidate = (shownFrame + 1) % frameCount;
			if (!previewSlots.ready(candidate)) { holdCounter = 0; break; }   // Hold, don't flicker.

			nextFrame = candidate;
			dissolveStep = 0;
			state = StDissolve;
			break;
		}

		case StDissolve: {
			dissolveStep++;
			const u16 *a = slot(shownFrame);
			const u16 *b = slot(nextFrame);
			if (!a || !b || !scratch) {
				// Never blend a missing slot. Hold the frame already on screen.
				holdCounter = 0;
				dissolveStep = 0;
				state = StShowing;
				break;
			}
			if (dissolveStep >= PREVIEW_DISSOLVE_STEPS) {
				tex().drawTopImage(b);
				shownFrame = nextFrame;
				holdCounter = 0;
				state = StShowing;
			} else {
				blendInto(scratch, a, b);
				tex().drawTopImage(scratch);
			}
			break;
		}

		default:
			break;
	}
}
