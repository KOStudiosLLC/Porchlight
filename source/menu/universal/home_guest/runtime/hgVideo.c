// The Home display backend (Stage 2): the menu's display hardware in RAM, and
// the frames made from it (study sections 4b and 13; homeGuestVideo.h says
// what the menu's code sees).
//
// The menu draws its two screens exactly as it does outside Home: into VRAM,
// palette and OAM windows and display registers, which in a guest are the RAM
// copies below. Once per frame the backend composes the virtual engine that
// drives the screen present() shows (homeGuestAbi.h section 6: the paused
// game's engine A screen) into one 256x192 frame and presents it, and, with
// ABI 2.3's present2() (section 6b), the other engine to the other screen
// (without it that screen keeps the game's picture, dimmed). hgCompose.c
// composes each as the DS 2D engine does: the bitmap BGs (BG3 16-bit, BG2
// 8-bit), the software gl2d's 3D layer as the main engine's BG0 (the bottom
// screen's carousel, hgGl2d.c), normal 4/8-bit 1D sprites, by priority, with
// BLDCNT/BLDALPHA/BLDY (tools/home-guest/display-parity checks it against the
// real engines). A screen the menu has not turned on (display off, forced
// blank) is never presented; master brightness is not applied (Home's
// transition is its own). Not composed: text and tiled BGs, affine, bitmap
// and window sprites, windows, mosaic.
#include <calico/types.h>
#include <calico/arm/common.h>
#include <calico/nds/lcd.h>
#include <calico/system/thread.h>
#include <string.h>
#include <stdlib.h>
#include "hgHomeMotion.h"
#include "hgHomePixels.h"
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#include "common/homeGuestVideo.h"
#include "hgCompose.h"

volatile HgVirtualVideo __hg_vv;
u16 __hg_palette[1024] __attribute__((aligned(32)));
u16 __hg_oam[1024] __attribute__((aligned(32)));
u16 __hg_bg_main[HG_BG_MAIN_BYTES / 2] __attribute__((aligned(32)));
u16 __hg_bg_sub[HG_BG_SUB_BYTES / 2] __attribute__((aligned(32)));
u16 __hg_obj_main[HG_OBJ_BYTES / 2] __attribute__((aligned(32)));
u16 __hg_obj_sub[HG_OBJ_BYTES / 2] __attribute__((aligned(32)));
u8 __hg_touch[HG_TOUCH_COUNT];


void hgCopy32(const void *src, void *dst, u32 bytes)
{
	memmove(dst, src, bytes & ~3u);
}

void hgCopy16(const void *src, void *dst, u32 bytes)
{
	memmove(dst, src, bytes & ~1u);
}

void hgFill32(u32 value, void *dst, u32 bytes)
{
	u32 *d = (u32 *)dst;
	for (u32 n = bytes / 4; n; n--)
		*d++ = value;
}

void hgFill16(u16 value, void *dst, u32 bytes)
{
	u16 *d = (u16 *)dst;
	for (u32 n = bytes / 2; n; n--)
		*d++ = value;
}

// bgGetGfxPtr(): a bitmap layer's pixels start at its map base (16 KiB units)
// in the engine's BG VRAM.
u16 *hgBgGfxPtr(int id)
{
	const bool sub = id >= 4;
	__hg_touch[sub ? HG_TOUCH_BG_SUB : HG_TOUCH_BG_MAIN] = 1;   // homeGuestVideo.h
	const u16 cnt = sub ? __hg_vv.bgcntSub[id & 3] : __hg_vv.bgcnt[id & 3];
	return (sub ? __hg_bg_sub : __hg_bg_main) + 0x2000u * ((cnt >> 8) & 31u);
}

// The rendering and presenting below is the whole-menu guest's (guest hello
// draws its own frames).
#if defined(HOME_GUEST_MENU)
static u16 s_frame[256 * 192] __attribute__((aligned(32)));
// Keep a constant fill above the complete lower screen. A shifted
// 192-row view remains aligned for present2, with no in-place frame move.
static u16 s_lowerStorage[HC_W * (HC_H + MO_HOME_SNAP_LOWER)] __attribute__((aligned(32)));
#define s_frameOther (s_lowerStorage + HC_W * MO_HOME_SNAP_LOWER)
static const u16 *s_lowerView;   // present2()'s (ABI 2.3)
static u32 s_rendered, s_published, s_publishedOther;

// ---------------------------------------------------------------------------
// One engine, rendered (hgCompose.c: the layers by priority, the colour
// effects, and on the main engine the software gl2d's 3D layer as BG0)
// ---------------------------------------------------------------------------
typedef struct Engine {
	u32 dispcnt;
	u16 bright;
} Engine;

static Engine engine(bool sub)
{
	Engine e;
	e.dispcnt = sub ? __hg_vv.dispcntSub : __hg_vv.dispcnt;
	e.bright = sub ? __hg_vv.masterBrightSub : __hg_vv.masterBright;
	return e;
}

// A rotation/bitmap layer whose matrix was never programmed reads as all
// zero here (the registers are RAM that starts cleared); bgInit gives it the
// identity (guestVideoStubs.cpp, as libnds does), and a layer set up any
// other way is taken as the identity too.
static void affine(HgEngineView *v, int i, s16 pa, s16 pb, s16 pc, s16 pd, s32 x, s32 y)
{
	if (!pa && !pb && !pc && !pd) {
		pa = pd = 0x100;
		x = y = 0;
	}
	v->bgpa[i] = pa;
	v->bgpb[i] = pb;
	v->bgpc[i] = pc;
	v->bgpd[i] = pd;
	v->bgx[i] = x;
	v->bgy[i] = y;
}

static void view(bool sub, HgEngineView *v)
{
	v->dispcnt = sub ? __hg_vv.dispcntSub : __hg_vv.dispcnt;
	for (int i = 0; i < 4; i++)
		v->bgcnt[i] = sub ? __hg_vv.bgcntSub[i] : __hg_vv.bgcnt[i];
	if (sub) {
		affine(v, 0, 0, 0, 0, 0, 0, 0);
		affine(v, 1, __hg_vv.bg3paSub, __hg_vv.bg3pbSub, __hg_vv.bg3pcSub, __hg_vv.bg3pdSub, __hg_vv.bg3xSub,
		       __hg_vv.bg3ySub);
		v->bldcnt = __hg_vv.bldcntSub;
		v->bldalpha = __hg_vv.bldalphaSub;
		v->bldy = __hg_vv.bldySub;
		v->bgVram = (const u8 *)__hg_bg_sub;
		v->bgVramBytes = HG_BG_SUB_BYTES;
		v->objVram = (const u8 *)__hg_obj_sub;
		v->oam = __hg_oam + 512;
		v->bgPal = __hg_palette + 512;
		v->objPal = __hg_palette + 768;
	} else {
		affine(v, 0, __hg_vv.bg2pa, __hg_vv.bg2pb, __hg_vv.bg2pc, __hg_vv.bg2pd, __hg_vv.bg2x, __hg_vv.bg2y);
		affine(v, 1, __hg_vv.bg3pa, __hg_vv.bg3pb, __hg_vv.bg3pc, __hg_vv.bg3pd, __hg_vv.bg3x, __hg_vv.bg3y);
		v->bldcnt = __hg_vv.bldcnt;
		v->bldalpha = __hg_vv.bldalpha;
		v->bldy = __hg_vv.bldy;
		v->bgVram = (const u8 *)__hg_bg_main;
		v->bgVramBytes = HG_BG_MAIN_BYTES;
		v->objVram = (const u8 *)__hg_obj_main;
		v->oam = __hg_oam;
		v->bgPal = __hg_palette;
		v->objPal = __hg_palette + 256;
	}
	v->objVramBytes = HG_OBJ_BYTES;
	v->engineA = !sub;
}

// Whether the virtual engine shows its graphics (display mode 1, not forced
// blank). A screen that would be white or blank is never presented: that is a
// foreign frame (DECISIONS rows 175, 203).
static bool showing(const Engine *e)
{
	return ((e->dispcnt >> 16) & 3u) == 1 && !(e->dispcnt & 0x80);
}

static void render(bool sub, u16 *out)
{
	HgEngineView v;
	view(sub, &v);
	hgComposeFrame(&v, out);
}

// ---------------------------------------------------------------------------
// The frame for the present() screen
// ---------------------------------------------------------------------------
// Which of the menu's engines drives the physical screen present() shows: the
// menu puts its main engine on the bottom (lcdMainOnBottom), so its top screen
// is the sub engine; present() shows the paused game's engine A screen, the
// top one when boot->displayFlags says so.
bool hgVideoPresentsSub(void)
{
	const HomeGuestBoot *b = hgBoot();
	const bool presentOnTop = b && (b->displayFlags & HGA_DISP_ENGINE_A_TOP);
	const bool menuMainOnTop = __hg_vv.mainOnTop != 0;
	return presentOnTop != menuMainOnTop;
}

u16 *hgVideoRender(void)
{
	render(hgVideoPresentsSub(), s_frame);
	s_rendered++;
	return s_frame;
}

// Renders and presents the menu's screen, unless it is not showing anything
// (0 then: the previous frame stays up). The menu's own fades (its
// MASTER_BRIGHT, from white at start-up) are not applied: Home's transition is
// its own; MASTER_BRIGHT A stays normal.
//
// With ABI 2.3's present2() the menu's other engine goes to the other screen
// in the same VBlank: both frames are rendered before either copy, so
// present2() starts as soon as present()'s copy ends (about 32 lines from line
// 192 at 133 MHz) and its own copy stays ahead of the beam. The other screen
// is taken over only once the menu shows something there (its engine on and
// a bitmap layer, sprites or the 3D layer enabled); until then the paused
// game's picture stays up there, dimmed.
uint32_t hgVideoPresent(void)
{
	const bool sub = hgVideoPresentsSub();
	const Engine e = engine(sub);
	if (!showing(&e))
		return 0;
	render(sub, s_frame);
	s_rendered++;
	const Engine o = engine(!sub);
	const bool other = hgOtherReady() && showing(&o) && (o.dispcnt & (0x1Fu << 8));
	if (other) {
		render(!sub, s_frameOther);
		s_rendered++;
	}
	const uint32_t n = hgTopPublish(s_frame);
	if (n)
		s_published++;
	if (other && hgOtherPublish(s_frameOther))
		s_publishedOther++;
	return n;
}

uint32_t hgVideoFramesRendered(void) { return s_rendered; }
uint32_t hgVideoFramesShownOther(void) { return s_publishedOther; }

// ---------------------------------------------------------------------------
// The presenter (Stage 3): both screens kept current from the VBlank path
// ---------------------------------------------------------------------------
// The menu's own loops (browse, Details, dialogs) draw and wait for VBlanks as
// they do outside Home, and its VBlank handler (run from hgVBlankHook) draws
// the carousel's 3D layer and commits the top screen at every VBlank. Each
// frame the menu shows must reach both screens even while the main loop is
// busy for many frames (a folder listing, icons, box art from the card), so
// composing and presenting is a thread above the main one, woken by the VBlank
// (present() is called from SYS mode, never from the IRQ entry: ABI section 6):
//   - right after the VBlank interrupt it presents what it composed before
//     (present(), then present2(), each only while the beam is early enough in
//     the VBlank for the copy to start at once; the other waits a VBlank), then
//   - composes the engines that changed since they were last composed (their
//     registers, palettes and OAM compared with what that frame was made from;
//     BG and OBJ VRAM by the touch marks, homeGuestVideo.h; the 3D layer by a
//     new flushed list or changed texel/palette memory, hgGl2d.h) and nothing
//     else, so a menu at rest costs a compare a frame;
//   - defer one refresh after a long round to reserve menu and input time.
// A composition the VBlank handler's commits land in the middle of stays
// marked changed and is composed again. After a leave is asked
// (hgRequestLeave) nothing more is presented; the presenter takes the exit at
// its next VBlank unless an SD request is out (hgLeaveIfSafe).
#define HG_PRESENTER_PRIO   0x10u       // above the main thread (MAIN_THREAD_PRIO 0x1C)
#define HG_PRESENTER_STACK  0x2000u
#define HG_PRESENT_LAST_LINE 244u       // present() starts at once up to line 250; its copy is ~32 lines
// Leave time for input and the menu after long composition rounds.
#define HG_ROUND_LIMIT 214u

typedef struct Snap {
	HgEngineView view;                  // registers (and the engine's fixed memory pointers)
	u32 gx[4];                          // the 3D registers the rendering engine latches (main engine)
	u32 mainOnTop;
	u16 pal[512];                       // BG then OBJ palette
	u16 oam[512];
	bool valid;
} Snap;

static Snap s_snap[2];                  // [0] the main engine, [1] the sub engine
static bool s_pending[2];               // a composed frame waiting for its VBlank: [0] present(), [1] present2()
static u8 s_touchRounds[2];             // compositions still owed to a touch of the engine's VRAM
static u32 s_nextRound;                 // the VBlank count from which the next composition may start
static u32 s_presentFirst;              // which screen goes first when only one copy fits
static Thread s_presenter;
static u8 s_presenterStack[HG_PRESENTER_STACK] __attribute__((aligned(8)));
static u32 s_firstShownVblank;

volatile HgPresenterStats __hg_presenter;

static HgHomeMotion s_motion;
static u16 *s_motionHome;
// Save the resting pixels once at the end of entry, before glint and badge.
// They never change during this session. No resampling in the idle loop.
static u16 s_still[HG_HOME_BASE_CUT_PIXELS] __attribute__((aligned(32)));

static bool s_motionPrepared, s_motionEnabled;
static volatile bool s_resumeMotion, s_cardVisible = true, s_cardDirty;
static u32 s_resumeDetail;
static u32 s_landingStep;
static bool s_landingActive;
// The pose and frame buffers always follow physical screen order.
// Only the two final copies depend on the paused game's engine mapping.
static bool s_aBelow, s_twoScreens;
static const u16 *s_motionSource;
static bool available(unsigned screen) {
    return s_twoScreens || screen==(unsigned)s_aBelow;
}
static u32 publishPhysical(unsigned screen, const u16 *frame) {
    return screen==(unsigned)s_aBelow ? hgTopPublish(frame) : hgOtherPublish(frame);
}
// The other screen shows a frame through bitmap sprites: there a pixel
// without bit 15 is transparent. The card's sampler, shadow, edge, light and
// badge write colour only, so mark their rows when the top frame goes there.
static void opaqueCard(int p) {
    if (!s_aBelow || !s_twoScreens) return;
    HcRect f={0,0,HC_W,HC_H};
    if (p) f=hc_card_footprint(p);
    typedef u32 __attribute__((may_alias)) Pair;
    Pair *row=(Pair *)(s_frame+f.y0*HC_W);
    for (u32 left=(u32)(f.y1-f.y0)*(HC_W/2); left; --left) *row++ |= 0x80008000u;
}
// 1 capture above, 2 neutral matte, 3 capture below, 4 single screen.
volatile u32 hgHomeEntryMode, hgHomeMotionProgress, hgHomeMotionPairs, hgHomeMotionLate;
// Bounded session diagnostics, in the same VBlank-relative scanline clock as
// the existing presenter stats. Each committed pair: compose begin/end,
// top-copy begin/end, bottom-copy end, Q12 pose (bit31 marks return).
volatile u32 hgHomeMotionTrace[16][6], hgHomeMotionTraceCount;
static u32 nowLine(void);

bool hgVideoMotionBusy(void) { return s_motion.active || s_resumeMotion; }
void hgVideoSetCardVisible(bool visible)
{
	if (s_cardVisible != visible) { s_cardVisible = visible; s_cardDirty = true; }
}

void hgVideoBeginEntry(void)
{
    s_aBelow=!(hgBoot()->displayFlags & HGA_DISP_ENGINE_A_TOP);
    s_twoScreens=hgOtherReady();
    s_motionSource=hgPausedFrame();
    hgHomeEntryMode=!s_twoScreens ? 4u : !s_motionSource ? 2u : s_aBelow ? 3u : 1u;
    hgVisit[HV_entry]=hgHomeEntryMode;
    s_motionHome=malloc(HG_HOME_BASE_BYTES);
    if (!s_motionHome) hgExit(HG_FAULT_NO_MEMORY,HG_HOME_BASE_BYTES);
    hgBandReset(s_motionSource);
    if (!s_motionSource) {
        // No bank was safe to capture. The row cache is idle in this case.
        // Use a neutral pause tile. Never sample a bank owned by the game.
        _Static_assert(HG_BAND_PIXELS>=HC_W*HC_H,"matte storage");
        u16 *matte=hgBands.pixels;
        for (int y=0;y<HC_H;y++) {
            const u16 colour=0x8000 | 9 | (10<<5) | (13<<10);
            for (int x=0;x<HC_W;x++)
                matte[y*HC_W+x]=(y>=68 && y<124 && ((x>=106 && x<121) ||
                                   (x>=135 && x<150))) ? 0xf7bd : colour;
        }
        s_motionSource=matte;
    }
    s_motionEnabled=true;
    hgHomeMotionBegin(&s_motion);
}

bool hgVideoRequestResume(uint32_t detail)
{
	if (!s_motionEnabled) return false;
	s_resumeDetail = detail;
	s_resumeMotion = true;
	return true;
}

// Both prepared frames are complete, live menu compositions. No loading or
// provisional background is ever used as the base of the stroke.
static void prepareMotionBase(void)
{
	// Entry must render both engines. At rest, this presenter already owns
	// both complete compositions. Freeze those pictures on B, not a later
	// redraw of a possibly moving menu. The first expanding card covers
	// every pixel of the smaller card, including badge, glint and shadow.
	// If a future motion curve breaks containment, render a clean base.
	const HcRect first = hc_card_rect(mo_snap_toward(MO_Q,0));
	const HcRect old = hc_card_footprint(MO_Q);
	if (!s_resumeMotion || !s_motionPrepared || s_motion.progress != MO_Q ||
	    first.x0>old.x0 || first.x1<old.x1 || first.y0>old.y0 || first.y1<old.y1) {
		const bool sub = !__hg_vv.mainOnTop;
		render(sub, s_frame);
		render(!sub, s_frameOther);
	}
	// Mark the picture and its constant extension opaque once.
	for (u32 i = 0; i < 256u * 192u; ++i) s_frameOther[i] |= 0x8000u;
	hgHomeBackdropCapture(s_motionHome, s_frame);
	for (u32 i = 0; i < HC_W * MO_HOME_SNAP_LOWER; ++i)
        s_lowerStorage[i] = s_frameOther[0];
	s_motionPrepared = true;
	s_pending[0] = s_pending[1] = false;
}

static void composeMotion(void)
{
	const u32 trace = hgHomeMotionTraceCount;
	const bool reusePublishedReturn = s_motion.returning && !s_resumeMotion &&
		!s_pending[0] && !s_pending[1];
	if (trace < 16u) hgHomeMotionTrace[trace][0] = nowLine();
	if (s_resumeMotion) {
		// A return from rest captures the current complete view. A reversal
		// during entry keeps the original base and its published progress.
		if (!s_motion.active) prepareMotionBase();
		hgHomeMotionReturn(&s_motion);
		s_resumeMotion = false;
	}
	if (!s_motionPrepared) prepareMotionBase();
	const int p = hgHomeMotionPrepare(&s_motion);
	hgHomeCardComposeFromPose(s_frame, s_motionHome, s_motionSource,
		reusePublishedReturn ? s_motion.progress : -1, p);
    opaqueCard(p);
	s_lowerView = s_frameOther - HC_W * mo_riding(MO_HOME_SNAP_LOWER, p);
	s_pending[0] = s_pending[1] = true;
	if (trace < 16u) {
		hgHomeMotionTrace[trace][1] = nowLine();
		hgHomeMotionTrace[trace][5] = (u32)p | (s_motion.returning ? 0x80000000u : 0u);
	}
}

static void presentMotion(void)
{
	const u32 line = REG_VCOUNT & 0x1FF;
	// With the menu's IRQ drawing paused, two ~32-line copies fit one
	// VBlank. Defer the whole pair if scheduling arrived too late.
	if (line < 192u || line > 200u) { hgHomeMotionLate++; ++hgVisit[HV_late_pairs]; return; }
	// A resume edge may arrive in the VBlank we just waited for. These
	// buffers then belong to the preceding ordinary/entry composition, not
	// the return stroke. Keep the last published pose until composeMotion
	// consumes the edge and prepares the first return pair.
	if (s_resumeMotion) return;
	if (!s_pending[0] || !s_pending[1]) return;
	const u32 trace = hgHomeMotionTraceCount;
	if (trace < 16u) hgHomeMotionTrace[trace][2] = nowLine();
	if (available(0) && !publishPhysical(0,s_frame)) return;
	if (trace < 16u) hgHomeMotionTrace[trace][3] = nowLine();
	hgHomeMotionShown(&s_motion, 0);
	if (available(1) && !publishPhysical(1,s_lowerView)) {
		hgExit(HG_FAULT_DISPLAY, 2); // fail loudly; never advance half a pose
	}
	hgHomeMotionShown(&s_motion, 1);
	if (trace < 16u) {
		hgHomeMotionTrace[trace][4] = nowLine();
		hgHomeMotionTraceCount = trace + 1;
	}
	s_pending[0] = s_pending[1] = false;
	s_published++; if (s_twoScreens) s_publishedOther++;
	if (!s_firstShownVblank) s_firstShownVblank = __hg_vblank_count;
	hgHomeMotionProgress = s_motion.progress;
	hgHomeMotionPairs++;
    if (s_twoScreens) ++hgVisit[s_motion.returning ? HV_return_pairs : HV_entry_pairs];
    else ++hgVisit[s_motion.returning ? HV_return_solo : HV_entry_solo];
    hgVisit[HV_pose]=hgHomeMotionProgress;
	if (!s_motion.active) {
		if (s_motion.returning) {
			// Keep the exact full-screen endpoint for one visible frame.
			// The next presenter wake requests the normal safe supervisor exit.
			s_motionPrepared = false;
		} else {
			for (int y = HG_HOME_BASE_TOP; y < HG_HOME_BASE_BOTTOM; ++y)
				memcpy(s_still + (y - HG_HOME_BASE_TOP) * HG_HOME_BASE_CUT_WIDTH,
				       s_frame + y * HC_W + HG_HOME_BASE_X, 2 * HG_HOME_BASE_CUT_WIDTH);
			s_landingStep = 0;
			s_landingActive = true;
			s_snap[0].valid = s_snap[1].valid = false;
		}
	}
}


static void snapTake(bool sub, Snap *s)
{
	memset(s, 0, sizeof(*s));
	view(sub, &s->view);
	if (!sub) {
		s->gx[0] = __hg_3d.disp3dcnt;
		s->gx[1] = __hg_3d.clearColor;
		s->gx[2] = __hg_3d.clearDepth;
		s->gx[3] = __hg_3d.alphaTest;
	}
	s->mainOnTop = __hg_vv.mainOnTop;
	hgCopy32(__hg_palette + (sub ? 512 : 0), s->pal, sizeof(s->pal));
	hgCopy32(__hg_oam + (sub ? 512 : 0), s->oam, sizeof(s->oam));
	s->valid = true;
}

static bool snapDiffers(bool sub)
{
	const Snap *old = &s_snap[sub];
	if (!old->valid)
		return true;
	HgEngineView v;
	memset(&v, 0, sizeof(v));
	view(sub, &v);
	if (memcmp(&v, &old->view, sizeof(v)) || old->mainOnTop != __hg_vv.mainOnTop)
		return true;
	if (!sub && (old->gx[0] != __hg_3d.disp3dcnt || old->gx[1] != __hg_3d.clearColor ||
	             old->gx[2] != __hg_3d.clearDepth || old->gx[3] != __hg_3d.alphaTest))
		return true;
	return memcmp(__hg_palette + (sub ? 512 : 0), old->pal, sizeof(old->pal)) ||
	       memcmp(__hg_oam + (sub ? 512 : 0), old->oam, sizeof(old->oam));
}

// The line count since VBlank count 0's line 192, for timing rounds.
static u32 nowLine(void)
{
	u32 vb, v;
	do {
		vb = __hg_vblank_count;
		v = REG_VCOUNT & 0x1FF;
	} while (vb != __hg_vblank_count);
	// the count moves at line 192: lines 192..262 belong to it, 0..191 to the frame before the next
	return vb * 263u + (v >= 192u ? v - 192u : v + 71u);
}

static bool movingNow(void) {
    return hgVisit[HV_moves] && __hg_vblank_count<=hgVisit[HV_move_until];
}

static u32 clipGeneration, clipPresentation, lastClip, lastMoving, moveGeneration;
static void composeRound(void)
{
	if ((s32)(__hg_vblank_count - s_nextRound) < 0)
		return;
	u8 touch[HG_TOUCH_COUNT];
	{
		const u32 irq = armIrqLockByPsr();   // the VBlank handler touches too
		for (int i = 0; i < HG_TOUCH_COUNT; i++) {
			touch[i] = ((volatile u8 *)__hg_touch)[i];
			((volatile u8 *)__hg_touch)[i] = 0;
		}
		armIrqUnlockByPsr(irq);
	}
	if (touch[HG_TOUCH_BG_MAIN] || touch[HG_TOUCH_OBJ_MAIN])
		s_touchRounds[0] = 2;
	if (touch[HG_TOUCH_BG_SUB] || touch[HG_TOUCH_OBJ_SUB])
		s_touchRounds[1] = 2;
	const bool gx = hgGl3dTakeChanges();
	const bool presSub = !__hg_vv.mainOnTop;
	const u32 startVb = __hg_vblank_count;
	const u32 start = nowLine();
    bool composed = false;
    const bool moving=movingNow();
    // Movement first. The other engine keeps its dirty state until it
    // can be drawn. Never make the menu repay an unbounded rendering debt.
    const unsigned bottom=1;
    for (unsigned k=0;k<2;k++) {
        const unsigned screen=k^(moving ? bottom : 0);
        static unsigned deferredTop;
        if (screen==0) {
            // Give a continuous slide up to one animation interval.
            // The top cannot starve on a held or repeating direction.
            if (moving && k && composed && nowLine()-start>92u && deferredTop<16) {
                ++deferredTop;
                break;
            }
            deferredTop=0;
        }
		const bool sub = screen == 0 ? presSub : !presSub;
		const Engine e = engine(sub);
		if (!showing(&e))
			continue;                       // nothing shown there: the previous frame (or the game's) stays up
		if (!available(screen) || !(e.dispcnt & (0x1Fu << 8)))
			continue;
		const bool layers = s_touchRounds[sub] || snapDiffers(sub);
		const bool gl = !sub && gx;
		if (!layers && !gl && !(screen == 0 && (s_cardDirty || s_landingActive)))
			continue;
		snapTake(sub, &s_snap[sub]);
        if (screen == 0)
            clipGeneration=hgVisit[HV_flips];
		// Only reuse the existing lower image when all non-GL inputs and
		// screen ownership still match. Never reuse the composited top card.
		if (screen == 1 && gl && !layers) {
			HgEngineView v;
			view(false, &v);
			hgComposeRefresh(&v, s_frameOther, true, 192);
		} else if (screen == 0 && sub && s_motionEnabled && s_cardVisible) {
			// No background pixels below the status strip can reach the
			// display while the captured card owns the stage.
			HgEngineView v;
			view(true, &v);
			hgComposeRefresh(&v, s_frame, false, 24);
		} else {
			render(sub, screen == 0 ? s_frame : s_frameOther);
		}
		if (screen == 0 && s_motionEnabled && s_cardVisible) {
			// The entry backdrop predates every cover, folder and case. Keep
			// the live status strip, and restore the clean stage underneath.
			memcpy(s_motionHome, s_frame, 24 * HC_W * sizeof(u16));
			if (s_landingActive || s_cardDirty || !sub) {
			for (int y = 24; y < HC_H; ++y) {
				const u16 *src = s_motionHome + hgHomeBackdropRow(y);
				u16 *dst = s_frame + y * HC_W;
				if (y < HG_HOME_BASE_TOP || y >= HG_HOME_BASE_BOTTOM) {
					memcpy(dst, src, HC_W * 2);
				} else {
					memcpy(dst, src, HG_HOME_BASE_X * 2);
					memcpy(dst + HG_HOME_BASE_X, s_still + (y - HG_HOME_BASE_TOP) * HG_HOME_BASE_CUT_WIDTH,
					       HG_HOME_BASE_CUT_WIDTH * 2);
					memcpy(dst + HC_W - HG_HOME_BASE_X, src + HG_HOME_BASE_X, HG_HOME_BASE_X * 2);
				}
			}
			hc_card_shadow(s_frame, MO_Q);
			hc_card_edge(s_frame, MO_Q);
			if (s_landingActive) hc_glint(s_frame, (int)s_landingStep + 1);
			if (hgPausedFrame()) hc_badge(s_frame, MO_Q, s_landingActive ? (int)s_landingStep - 1 : HC_BADGE_STEPS);
			opaqueCard(MO_Q);
			}
		}
        if (screen==0) s_cardDirty=false;
        s_rendered++;
        s_pending[screen] = true;
		if (s_touchRounds[sub])
			s_touchRounds[sub]--;
		__hg_presenter.composed[screen]++;
		composed = true;
	}
	if (!composed)
		return;
	const u32 cost = nowLine() - start;
	// A round already spanning a VBlank has paid its delay.
    s_nextRound = startVb + (cost > HG_ROUND_LIMIT && !moving ? 2u : 1u);
	__hg_presenter.rounds++;
    ++hgVisit[HV_rounds];
    if (cost>HG_ROUND_LIMIT) ++hgVisit[HV_expensive];
    hgVisit[HV_total_lines]+=cost;
    hgPeak(HV_peak_lines,cost);
    if (startVb<=hgVisit[HV_move_until]) {
        hgVisit[HV_moving_lines]+=cost;
        ++hgVisit[HV_moving_rounds];
    }
	__hg_presenter.lastCostLines = cost;
	__hg_presenter.sumCostLines += cost;
	if (cost > __hg_presenter.maxCostLines)
		__hg_presenter.maxCostLines = cost;
}

static void presentPending(void)
{
    if (movingNow()) s_presentFirst=1;
	for (u32 k = 0; k < 2; k++) {
		const u32 screen = s_presentFirst ^ k;
		if (!s_pending[screen])
			continue;
		const u32 v = REG_VCOUNT & 0x1FF;
		if (v < 192u || v > HG_PRESENT_LAST_LINE) {
			__hg_presenter.late++;
            ++hgVisit[HV_late];
            if (__hg_vblank_count<=hgVisit[HV_move_until]) ++hgVisit[HV_moving_late];
			s_presentFirst = screen;        // it goes first at the next VBlank
			return;
		}
		if (screen == 0) {
			if (publishPhysical(0,s_frame)) {
				s_published++;
				if (s_landingActive && (++s_landingStep >= HC_GLINT_STEPS + 2 || !s_cardVisible))
					s_landingActive = false;
				if (!s_firstShownVblank)
					s_firstShownVblank = __hg_vblank_count;
			}
            else { ++hgVisit[HV_failed]; continue; }
		} else if (publishPhysical(1,s_frameOther)) {
			if (s_twoScreens) s_publishedOther++; else s_published++;
		} else { ++hgVisit[HV_failed]; continue; }
        const u32 vb=__hg_vblank_count;
        if (screen == 0) {
            ++hgVisit[HV_top];
            if (clipPresentation != clipGeneration) {
                if (lastClip && hgVisit[HV_clip_id]==hgVisit[HV_clip_interval])
                    hgPeak(HV_clip_gap,vb-lastClip);
                lastClip=vb;
                hgVisit[HV_clip_interval]=hgVisit[HV_clip_id];
                ++hgVisit[HV_clip_shown];
                clipPresentation=clipGeneration;
            }
        } else {
            ++hgVisit[HV_bottom];
            if (vb<=hgVisit[HV_move_until]) {
                if (moveGeneration==hgVisit[HV_moves] && vb>lastMoving) {
                    u32 delta=vb-lastMoving;
                    ++hgVisit[HV_gap1+(delta<4 ? delta-1 : 3)];
                    hgPeak(HV_max_gap,delta);
                }
                lastMoving=vb;
                moveGeneration=hgVisit[HV_moves];
                ++hgVisit[HV_motion_shown];
            }
        }
		s_pending[screen] = false;
		__hg_presenter.presented[screen]++;
	}
	s_presentFirst = 0;
}

static int presenterMain(void *arg)
{
	(void)arg;
	for (;;) {
		if (!hgLeaveRequested()) {
			if (s_motion.returning && !s_motion.active && !s_motionPrepared)
				hgRequestLeave(HGA_EXIT_RESUME, s_resumeDetail);
			else if (hgVideoMotionBusy()) {
				if (s_resumeMotion || (!s_pending[0] && !s_pending[1])) composeMotion();
			} else {
                composeRound();
                // Leave most of the refresh to input and the menu. A cache
                // miss on an early B never waits for background preparation.
                if (s_motionEnabled && !s_resumeMotion && !hgLeaveRequested() && !movingNow() &&
                    nowLine() % 263u < 180u)
                    hgBandPrepare(hgPausedFrame());
            }
		}
		threadWaitForVBlank();
		if (hgLeaveRequested()) {
			hgLeaveIfSafe();
			continue;
		}
		if (hgVideoMotionBusy()) presentMotion();
		else presentPending();
	}
	return 0;
}

void hgVideoStartPresenter(void)
{
	if (s_presenter.prio)
		return;
	threadPrepare(&s_presenter, presenterMain, NULL, &s_presenterStack[sizeof(s_presenterStack)], HG_PRESENTER_PRIO);
	threadAttachLocalStorage(&s_presenter, NULL);
	threadStart(&s_presenter);
}

uint32_t hgVideoFirstShownVblank(void) { return s_firstShownVblank; }
#endif
