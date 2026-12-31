/*
 * hudCore.h - one system for every pill, HUD and notice.
 *
 * The rules of HUD-SYSTEM-SPEC.md (sections 4.1-4.8), as code that both the menu
 * and Home run. It decides WHEN and WHERE things show; it never draws. Each tick
 * returns a HudFrame: per lane, the pose, the body's place and size, the content
 * key, the nudge offset and the sound to play. Each platform draws that however
 * it can (the menu with top-screen sprites, Home by painting into its frame).
 *
 * The contract, which the host test (tools/host-tests/hud_timeline_test.py)
 * checks property by property:
 *   - Header only. Valid C11 and C++17. Integer only, no C library calls (not
 *     even a divide helper: every divide is by a power of two or is done with a
 *     proven multiply). No global state: the caller owns every struct. Tables
 *     are constant. Home's copy (home-suspend/retail/common/include/hud_core.h)
 *     is generated from this file by tools/hud/sync-hud-core.sh and must stay
 *     byte for byte the same apart from its banner.
 *   - Time, not frames rendered. Every pose is a function of the frame number and
 *     the events so far, never of how often hudTick() ran. The menu ticks from
 *     the VBlank interrupt every frame, so a stalled main loop never freezes or
 *     steps a pill; Home ticks from its scanline clock (HudLineClock) whenever
 *     it paints, and lands on the same poses.
 *   - The first moved pixel is on the frame of the event: an event posted for
 *     frame c already moves on frame c (curves are sampled from t = 1 there).
 *     With one frame to reach the next VBlank that is the spec's 2-frame budget.
 *   - Never restart, never jump: every retarget starts from the pose that was on
 *     screen on the frame before (hudMotionTo). The only cuts are the ones the
 *     spec allows: lid removal at black, launch teardown at black, a change of
 *     screen owner, and the status piece handing over to the bar in the same
 *     VBlank the bar lands.
 *
 * How the platforms drive it:
 *   hudInit(&hud, now, owner, route)       once;
 *   hudPost(&hud, &event, now)             for every event, in time order. In the
 *                                          menu the interrupt side (volume, lid,
 *                                          fade) and the main loop (notices, Dev
 *                                          Link, previews) both post; the two
 *                                          must not interleave (post with the
 *                                          VBlank IRQ masked, or from the IRQ);
 *   frame = hudTick(&hud, now)             once per displayed frame, then publish
 *                                          the frame and only then play its sounds.
 * An event stamped at or before the last ticked frame is applied on the next
 * frame instead, so a published frame is never rewritten; one stamped before
 * an event already applied is applied at that later frame, so a main loop that
 * read the frame counter just before an interrupt posted cannot run time back.
 *
 * Content rule: pictures are composed by the platform. A lane may show its new
 * content key on the frame it is posted, so a notice's picture must be ready
 * when it is posted (the main loop composes, then posts) or be resident (the
 * POWER reply). The level lane's fill is allowed to catch up (spec 4.6).
 */
#ifndef HUD_CORE_H
#define HUD_CORE_H

#include <stdint.h>

/* ---- The vocabulary (spec 4.4). Starting points, tuned from 1x/3x clips. ---- */
#define HUD_POSE_FULL           256  /* a lane's pose: 0 hidden .. 256 at rest   */
#define HUD_ENTER_FRAMES        10   /* cubic ease-out, from the lane's edge     */
#define HUD_EXIT_FRAMES         8    /* quadratic ease-in, back to the edge      */
#define HUD_HOLD_FRAMES         90   /* level and status: after the last change  */
#define HUD_UPDATE_FRAMES       8    /* in place: size and label roll (= Reel)   */
#define HUD_NUDGE_FRAMES        14   /* the "no" nudge table's length            */
#define HUD_NUDGE_MID           7    /* a repeat restarts the nudge only from here */
#define HUD_BUMP_FRAMES         8    /* the level pill's end bump (D5): its table's length */
#define HUD_BUMP_MID            4    /* a repeat restarts the bump only from here */
#define HUD_MIN_SHOWN           30   /* before a notice may be replaced or dismissed */
#define HUD_TEXT_HOLD_BASE      45   /* text hold = clamp(45 + 3 x chars, 90, 240) */
#define HUD_TEXT_HOLD_PER_CHAR  3
#define HUD_TEXT_HOLD_MIN       90
#define HUD_TEXT_HOLD_MAX       240
#define HUD_P3_WAIT_MAX         180  /* a background notice waiting longer is dropped */
#define HUD_P2_REQUEUE_MIN      60   /* a preempted result keeps at least this much hold */
#define HUD_SOUND_GAP           8    /* the "wrong" sound, at most once per 8 frames */
#define HUD_QUEUE_DEPTH         2    /* notices waiting behind the one shown     */
#define HUD_LATENCY_MENU        2    /* event to first moved pixel, frames       */
#define HUD_LATENCY_HOME        3
#define HUD_AMP_LABEL           1    /* nudge amplitude by size, px              */
#define HUD_AMP_PILL            2
#define HUD_AMP_TILE            3
#define HUD_GLIDE_STIFF         4    /* the level fill's spring: navObjectMotion.h's */
#define HUD_GLIDE_DAMP          3    /* wobble(), same constants and snap        */
#define HUD_GLIDE_CATCHUP       64   /* the spring settles in <= 42 steps (tested) */
#define HUD_DIM_BLACK           16   /* the fade level at which the screen is black */
#define HUD_LINES_PER_FRAME     263  /* DS scanlines per frame (Home's clock)    */
#define HUD_VOLUME_MAX          31
#define HUD_BRIGHTNESS_MAX      4

/* ---- Where the lanes sit (spec 4.2), top-screen pixels. ---- */
#define HUD_LEVEL_X             4    /* capsule 22x62 at x 4-25, rows 77-138 */
#define HUD_LEVEL_Y             77
#define HUD_LEVEL_W             22
#define HUD_LEVEL_H             62
#define HUD_LEVEL_TRAVEL        32   /* enters from the left edge: body x -28 .. 4 */
#define HUD_STATUS_Y            6    /* capsule 20 high, rows 6-25, top centre */
#define HUD_STATUS_H            20
#define HUD_STATUS_PAD          14   /* width = content + 14, at most 124 */
#define HUD_STATUS_WMAX         124
#define HUD_STATUS_TRAVEL       32   /* enters from the top edge: body y -26 .. 6 */
#define HUD_NOTICE_H1           20   /* one line; two lines are 32 high */
#define HUD_NOTICE_H2           32
#define HUD_NOTICE_WMAX         188
#define HUD_NOTICE_GAP          4    /* top edge at bar height + 4 (about row 28) */
#define HUD_BAR_HEIGHT          24
/* No actionable layout may sit under the level lane while it is in use. */
#define HUD_LEVEL_CLEAR_X0      0
#define HUD_LEVEL_CLEAR_X1      29
#define HUD_LEVEL_CLEAR_Y0      72
#define HUD_LEVEL_CLEAR_Y1      144

/* ---- Names. ---- */
enum { HUD_LANE_LEVEL = 0, HUD_LANE_STATUS = 1, HUD_LANE_NOTICE = 2, HUD_LANE_REPLY = 3, HUD_LANES = 4 };
/* Priorities (spec 4.5): P1 replies to a physical press, P2 the result of an
 * operation (never dropped), P3 background (dropped after waiting 180 frames). */
enum { HUD_P1 = 1, HUD_P2 = 2, HUD_P3 = 3 };
enum { HUD_PHASE_IDLE = 0, HUD_PHASE_SHOWN = 1, HUD_PHASE_LEAVING = 2 };
enum { HUD_LEVEL_VOLUME = 1, HUD_LEVEL_BRIGHTNESS = 2 };
/* Who owns the top screen. NONE: a game or another program; nothing shows. */
enum { HUD_OWNER_NONE = 0, HUD_OWNER_MENU = 1, HUD_OWNER_HOME = 2 };
/* Where the POWER reply is drawn. CHANNEL: its own lane (HUD_LANE_REPLY) for a
 * client other than the notice lane - the approved "huh?" reply, drawn on the
 * selected object by the FX layer. NOTICE: as a P1 text notice ("No game
 * paused"), the fallback. The event, its timing and its rules are the same.
 * What the reply's client reads from frame.lane[HUD_LANE_REPLY]:
 *   pose     0..256 on the lane curves (enter 10, exit 8), to use or ignore;
 *   age      frames since the reply began - hammering never resets it, so the
 *            turn and the "?" pop are never restarted;
 *   repeats  taps coalesced into it so far (frame.powerTaps counts every
 *            accepted tap since hudInit, for a first-press-ever cue);
 *   dx       the system nudge (spec 4.5: a repeat inside its first half runs
 *            on, from the midpoint it starts again);
 *   sound    the "wrong" sound, once per tap, never under 8 frames apart;
 *   x, y, w, h are 0: the client places it on the object.
 * It is dropped at lid black, ignored after a launch commit and while the lid
 * is shut or the screen fades back in, and any key after 30 frames ends it. */
enum { HUD_REPLY_CHANNEL = 0, HUD_REPLY_NOTICE = 1 };
enum { HUD_CURVE_ENTER = 0, HUD_CURVE_EXIT = 1, HUD_CURVE_UPDATE = 2, HUD_CURVE_CUT = 3 };
enum { HUD_AXIS_X = 0, HUD_AXIS_Y = 1 };

#define HUD_SOUND_NONE          0
#define HUD_SOUND_WRONG         1    /* the theme's "wrong" sound; other ids are the platform's */
#define HUD_KEY_NOTHING_PAUSED  0x0101  /* the POWER reply when no game is paused */

/* ---- The input: one small plain event (build it with the hudEv* helpers). ---- */
enum {
    HUD_EV_NONE = 0,
    HUD_EV_VOLUME,      /* value = live level, aux = max (0: 31), sign = press (+1 up, -1 down, 0 polled) */
    HUD_EV_BRIGHTNESS,  /* the same, for SELECT + volume (aux 0: 4) */
    HUD_EV_LINK,        /* value = the state shown, aux = gesture serial, width = content px,
                           sound = its cue, sign != 0: the gesture could do nothing */
    HUD_EV_NOTICE,      /* key, prio, chars, width (0: 188), lines (1 or 2), sound, sign != 0: a refusal */
    HUD_EV_POWER_TAP,   /* a POWER tap with nothing paused: the P1 reply. key (0: HUD_KEY_NOTHING_PAUSED),
                           chars (0 for a wordless reply), sign (0: +1), sound */
    HUD_EV_KEY,         /* a keypad press: dismisses text after 30 frames. Never consumed. */
    HUD_EV_BAR,         /* value 1: the status bar lands on this frame; 0: it is hidden (preview) */
    HUD_EV_LID,         /* value 1: shut; 0: open */
    HUD_EV_DIM,         /* value 0 lit .. 16 black: the screen's fade level */
    HUD_EV_LAUNCH,      /* launch committed (A on Play) */
    HUD_EV_OWNER        /* value = HUD_OWNER_*: the screen changes hands */
};
#define HUD_EVF_QUIET 1  /* track the value, show nothing (boot seed, Home entry) */

typedef struct HudEvent {
    uint8_t  type, flags;
    int8_t   sign;
    uint8_t  prio;
    uint16_t key, value, aux;
    uint8_t  chars, width, lines, sound;
} HudEvent;

/* ---- The output: one HudFrame per tick. ---- */
typedef struct HudLaneFrame {
    int16_t  pose;      /* 0 hidden .. 256 at rest */
    int16_t  x, y;      /* the body's top-left at this pose, before the nudge (reply: 0) */
    int16_t  w, h;      /* the body's size, moved in place on a content change (reply: 0) */
    int8_t   dx, dy;    /* the nudge's offset, px */
    uint8_t  sound;     /* play this once the frame is published; 0 none */
    uint8_t  prio;      /* notice and reply: HUD_P1..HUD_P3 */
    uint8_t  changed;   /* the content differs from the previous tick: compose */
    uint8_t  axis;      /* the nudge's axis, HUD_AXIS_* */
    int8_t   stepDir;   /* level: the last step's direction */
    uint8_t  pad_;
    uint16_t key;       /* content key; level: HUD_LEVEL_*; status: the display status; 0 none */
    uint16_t value;     /* level: the live value */
    uint16_t max;       /* level: the value's maximum */
    uint16_t age;       /* frames since this item was first shown; never reset by repeats */
    uint16_t keyAge;    /* frames since the content key changed (the label roll's clock) */
    uint16_t stepAge;   /* level: frames since the last step */
    uint16_t repeats;   /* repeats coalesced into this item */
    int32_t  fill;      /* level: value x 256, gliding on the spring */
} HudLaneFrame;

typedef struct HudFrame {
    uint32_t now;
    uint8_t  quiet;     /* nothing happened: this frame equals the previous one */
    uint8_t  active;    /* some lane is visible, moving or sounding */
    uint8_t  teardown;  /* launch: the screen is fully faded; the layer may be torn down */
    uint8_t  pad_;
    uint16_t overflow;  /* P2 results the queue could not keep: must stay 0 */
    uint16_t droppedP2; /* P2 results dropped by a launch or a change of owner */
    uint32_t powerTaps; /* POWER taps accepted since hudInit (the reply client's first-press cue) */
    HudLaneFrame lane[HUD_LANES];
} HudFrame;

/* ---- Small integer helpers. ---- */
/* a - b as a signed frame difference, wrap-safe and fully defined. */
static inline int32_t hud_diff(uint32_t a, uint32_t b) {
    const uint32_t d = a - b;
    return d < 0x80000000u ? (int32_t)d : -(int32_t)(~d) - 1;
}
static inline uint16_t hud_age(uint32_t now, uint32_t since) {
    const int32_t d = hud_diff(now, since);
    return (uint16_t)(d <= 0 ? 0 : d >= 0xFFFF ? 0xFFFF : d);
}
static inline uint32_t hud_later(uint32_t a, uint32_t b) { return hud_diff(a, b) >= 0 ? a : b; }
static inline int hud_min(int a, int b) { return a < b ? a : b; }
static inline int hud_max(int a, int b) { return a > b ? a : b; }
static inline int hud_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
/* n / 4 and n / 3 exactly as C truncates them, with no divide: a Thumb divide is
 * a library call. /3 is exact for |n| <= 98303 (tested); the spring stays under 3000. */
static inline int32_t hud_div4(int32_t n) { return n >= 0 ? (n >> 2) : -((-n) >> 2); }
static inline int32_t hud_div3(int32_t n) {
    return n >= 0 ? (int32_t)(((uint32_t)n * 43691u) >> 17) : -(int32_t)(((uint32_t)(-n) * 43691u) >> 17);
}

/* ---- Curves (spec 4.4), sampled on whole frames, 0..256. ---- */
/* Tables, not a chain of tests: a Thumb -Os chain on `curve` can become a
 * libgcc jump-table call, and a lookup is also the cheapest thing per frame. */
static inline int hudCurveFrames(int curve) {
    static const uint8_t kFrames[4] = {HUD_ENTER_FRAMES, HUD_EXIT_FRAMES, HUD_UPDATE_FRAMES, 1};
    return kFrames[curve & 3];
}
/* ENTER: floor(256 (1 - (1 - t/10)^3)), the menu's Motion.  EXIT: 256 (t/8)^2.
 * UPDATE: floor(256 (1 - (1 - t/8)^3)), a counter's roll.  CUT: one frame.
 * Rows run past their curve's length with 256; hudCurve never reads them there. */
static inline int hudCurve(int curve, int t) {
    static const uint16_t k[3][HUD_ENTER_FRAMES + 1] = {
        {0, 69, 124, 168, 200, 224, 239, 249, 253, 255, 256},   /* enter, 10 frames */
        {0, 4, 16, 36, 64, 100, 144, 196, 256, 256, 256},       /* exit, 8 frames */
        {0, 84, 148, 193, 224, 242, 252, 255, 256, 256, 256},   /* update, 8 frames */
    };
    if (t <= 0) return 0;
    if (t >= hudCurveFrames(curve)) return HUD_POSE_FULL;
    return k[curve & 3][t];
}

/* ---- HudMotion: a value moving on a curve, retargeted from what was shown. ---- */
typedef struct HudMotion {
    int16_t  from, to;
    uint8_t  curve, pad_[3];
    uint32_t began;     /* the frame at which the value is `from` (t = 0) */
} HudMotion;

static inline void hudMotionSnap(HudMotion *m, int value, uint32_t at) {
    m->from = (int16_t)value; m->to = (int16_t)value; m->curve = HUD_CURVE_CUT; m->began = at - 1;
}
static inline int hudMotionAt(const HudMotion *m, uint32_t now) {
    const int32_t t = hud_diff(now, m->began);
    if (t <= 0) return m->from;
    if (t >= hudCurveFrames(m->curve)) return m->to;
    return m->from + ((m->to - m->from) * hudCurve(m->curve, (int)t)) / HUD_POSE_FULL;
}
/* Head for `to` from frame `at`. The motion starts from the value shown on the
 * frame before, so nothing jumps, and it is already one frame in on `at` itself,
 * so the first moved pixel is on the frame of the event (the old Motion lagged
 * a frame here). Up uses the enter curve, down the exit curve. */
static inline void hudMotionTo(HudMotion *m, int to, uint32_t at) {
    const int p = hudMotionAt(m, at - 1);
    m->from = (int16_t)p;
    m->to = (int16_t)to;
    m->curve = (uint8_t)(to > p ? HUD_CURVE_ENTER : HUD_CURVE_EXIT);
    m->began = at - 1;
}
/* An in-place change (size, row): the same start rule, on the 8-frame update curve. */
static inline void hudMotionUpdate(HudMotion *m, int to, uint32_t at) {
    const int p = hudMotionAt(m, at - 1);
    if (p == to && m->to == to) return;
    m->from = (int16_t)p; m->to = (int16_t)to; m->curve = HUD_CURVE_UPDATE; m->began = at - 1;
}
/* An allowed cut: `to` from frame `at` exactly, with nothing in between. */
static inline void hudMotionCut(HudMotion *m, int to, uint32_t at) {
    m->from = (int16_t)hudMotionAt(m, at - 1); m->to = (int16_t)to; m->curve = HUD_CURVE_CUT; m->began = at - 1;
}

/* ---- The "no" nudge (spec 4.4): one table for every refusal. ---- */
/* {0,3,3,-3,-3,3,3,-2,-2,1,1,-1,0,0} x amplitude / 3, rounded half away from
 * zero (truncating would flatten the 1 px label nudge after its third swing).
 * age 0 is the frame before the event; the event's own frame shows age 1. */
static inline int hudNudge(uint32_t age, int amplitude, int sign) {
    static const int8_t k[3][HUD_NUDGE_FRAMES] = {
        {0, 1, 1, -1, -1, 1, 1, -1, -1, 0, 0, 0, 0, 0},
        {0, 2, 2, -2, -2, 2, 2, -1, -1, 1, 1, -1, 0, 0},
        {0, 3, 3, -3, -3, 3, 3, -2, -2, 1, 1, -1, 0, 0},
    };
    int v;
    if (age >= HUD_NUDGE_FRAMES || amplitude <= 0) return 0;
    v = k[(amplitude > 3 ? 3 : amplitude) - 1][age];
    return sign < 0 ? -v : v;
}

/* ---- The text hold (spec 4.4): clamp(45 + 3 x characters, 90, 240). ---- */
static inline int hudTextHold(int chars) {
    return hud_clamp(HUD_TEXT_HOLD_BASE + HUD_TEXT_HOLD_PER_CHAR * hud_max(chars, 0), HUD_TEXT_HOLD_MIN, HUD_TEXT_HOLD_MAX);
}

/* ---- Contrast (spec 4.3). The same arithmetic as the menu's navFooterInk.h
 * (checked equal over every colour by the host test), so a PASS means the same
 * thing in both places. RGB15 colours, integer only. ---- */
#define HUD_CONTRAST_FLOOR   60   /* Rec.601 luma, of 255: ink, accent and keyline */
#define HUD_LIGHT_MIDPOINT   155  /* the 3:6:1 light/dark midpoint, of 310 */
static inline int hudExpand5(int c) { return (c << 3) | (c >> 2); }
static inline int hudLuma601(uint16_t c) {
    const int r = hudExpand5(c & 31), g = hudExpand5((c >> 5) & 31), b = hudExpand5((c >> 10) & 31);
    return (77 * r + 150 * g + 29 * b) >> 8;
}
static inline int hudCodeLuma(uint16_t c) { return 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31); }
static inline int hudContrast(uint16_t a, uint16_t b) {
    const int d = hudLuma601(a) - hudLuma601(b);
    return d < 0 ? -d : d;
}
static inline int hudIsDark(uint16_t c) { return hudCodeLuma(c) < HUD_LIGHT_MIDPOINT; }
/* Text and glyph ink on a body: the theme's own ink when it clears the floor,
 * else light ink on a dark body and dark ink on a light one (nav_footer_ink). */
static inline uint16_t hudInk(uint16_t themeInk, uint16_t body) {
    if (hudContrast(themeInk, body) >= HUD_CONTRAST_FLOOR) return themeInk;
    return hudIsDark(body) ? (uint16_t)(31 | (31 << 5) | (31 << 10)) : (uint16_t)(3 | (4 << 5) | (5 << 10));
}
/* `a` mixed toward `b` by w/256, per channel, rounded. */
static inline uint16_t hudMix(uint16_t a, uint16_t b, int w) {
    uint16_t out = 0;
    int shift;
    for (shift = 0; shift <= 10; shift += 5) {
        const int ca = (a >> shift) & 31, cb = (b >> shift) & 31;
        out = (uint16_t)(out | (((ca * (256 - w) + cb * w + 128) >> 8) << shift));
    }
    return out;
}
/* The 1 px outer keyline: the body moved toward white (dark body) or black
 * (light body) just far enough to clear the floor, so it reads on any art. */
static inline uint16_t hudKeyline(uint16_t body) {
    const uint16_t far = hudIsDark(body) ? (uint16_t)0x7FFF : (uint16_t)0;
    int w;
    for (w = 32; w < 256; w += 32) {
        const uint16_t k = hudMix(body, far, w);
        if (hudContrast(k, body) >= HUD_CONTRAST_FLOOR) return k;
    }
    return far;
}

/* ---- Home's clock: DS scanlines to frames, with no divide. ---- */
typedef struct HudLineClock { uint32_t lines, frames, phase; } HudLineClock;
/* `lines` is Home's monotonic scanline count; `phase` how many lines past the
 * start of VBlank it is, so frame boundaries fall where the menu's do. */
static inline void hudLineClockStart(HudLineClock *c, uint32_t lines, uint32_t frames, uint32_t phase) {
    while (phase >= 16u * HUD_LINES_PER_FRAME) phase -= 16u * HUD_LINES_PER_FRAME;
    while (phase >= HUD_LINES_PER_FRAME) phase -= HUD_LINES_PER_FRAME;
    c->lines = lines; c->frames = frames; c->phase = phase;
}
static inline uint32_t hudLineClockFrames(HudLineClock *c, uint32_t lines) {
    uint32_t p = c->phase + (lines - c->lines);
    c->lines = lines;
    while (p >= 16u * HUD_LINES_PER_FRAME) { p -= 16u * HUD_LINES_PER_FRAME; c->frames += 16; }
    while (p >= HUD_LINES_PER_FRAME) { p -= HUD_LINES_PER_FRAME; ++c->frames; }
    c->phase = p;
    return c->frames;
}

/* ---- Lanes. ---- */
#define HUD_ITEM_TEXT     1   /* words on it: any key dismisses it after 30 frames */
#define HUD_ITEM_SOUNDED  2   /* its sound has had its one chance */
#define HUD_ITEM_REPLY    4   /* a POWER reply: key-dismissable in either route */

typedef struct HudItem {
    uint16_t key, hold, value, max;
    uint32_t posted;    /* when it was posted (a P3's wait) */
    uint8_t  prio, flags, sound, w, h;
    int8_t   sign;      /* a refusal's nudge sign; 0: not a refusal */
    uint8_t  pad_[2];
} HudItem;

/* HudLane: one lane's item, hold, queue and motion (spec 4.5). Every lane runs
 * the same rules; the level and status lanes simply never queue. */
typedef struct HudLane {
    HudMotion motion;             /* the container, 0..256 */
    HudMotion width, height;      /* the body's size, moved in place */
    HudItem   cur;                /* what the lane shows (key 0: nothing) */
    HudItem   wait[HUD_QUEUE_DEPTH];
    uint32_t  shownAt;            /* cur first shown (min shown, age) */
    uint32_t  armed;              /* cur's hold runs from here */
    uint32_t  keyAt;              /* the content key last changed */
    uint32_t  nudgeAt;            /* the nudge's age 0 */
    uint32_t  soundAt;
    uint32_t  stepAt;             /* level: the last step */
    uint32_t  fillAt;             /* level: the spring has been stepped through here */
    int32_t   fillOff, fillVel;   /* level: the spring, in value x 256 */
    uint16_t  repeats;
    uint8_t   id, phase, nwait, sound, nudgeOn, nudgeAmp;
    int8_t    nudgeSign, stepDir;
    uint8_t   roll;               /* the last key change was in place: the label rolls */
    uint8_t   idleOut;            /* its frame is already the idle frame: nothing to recompute */
} HudLane;

/* An idle tick reads and writes only lastTick, quiet, out.now and out.quiet:
 * they come first, so they share one cache line when the caller aligns the
 * struct to 32 bytes (the VBlank interrupt runs with a cold cache). */
typedef struct HudCore {
    uint32_t lastTick;            /* the last frame ticked (published) */
    uint8_t  quiet, pad0_[3];
    uint32_t lastPost;            /* the latest frame an event was applied at */
    HudFrame out;                 /* the frame hudTick() returns */
    HudLane  lane[HUD_LANES];
    uint32_t refusalAt;           /* the last "wrong" sound */
    uint32_t powerTaps;
    uint16_t levelValue[2], levelMax[2];
    uint16_t linkStatus, linkGesture;
    uint16_t overflow, droppedP2;
    uint8_t  levelSeeded[2], linkSeeded, refusalValid;
    uint8_t  owner, route, barShown, barHeight;
    uint8_t  lidShut, awaitLit, launching, teardown;
    uint8_t  dim, pad_[3];
} HudCore;

static inline void hud_item_clear(HudItem *it) {
    it->key = 0; it->hold = 0; it->value = 0; it->max = 0; it->posted = 0;
    it->prio = 0; it->flags = 0; it->sound = 0; it->w = 0; it->h = 0; it->sign = 0;
    it->pad_[0] = 0; it->pad_[1] = 0;
}
/* Field by field: a struct assignment can become a memcpy call at -Os. */
static inline void hud_item_copy(HudItem *d, const HudItem *s) {
    d->key = s->key; d->hold = s->hold; d->value = s->value; d->max = s->max; d->posted = s->posted;
    d->prio = s->prio; d->flags = s->flags; d->sound = s->sound; d->w = s->w; d->h = s->h; d->sign = s->sign;
    d->pad_[0] = 0; d->pad_[1] = 0;
}
static inline int hud_accepting(const HudCore *h) {
    return h->owner != HUD_OWNER_NONE && !h->lidShut && !h->awaitLit && !h->launching && !h->teardown;
}
static inline int hud_lane_amp(int lane) { return lane == HUD_LANE_STATUS ? HUD_AMP_LABEL : HUD_AMP_PILL; }
/* The level pill's end bump (owner decision D5): a press that cannot move the
 * level because it is already at its end moves the pill 2 px toward the press
 * and back - out in 2 frames, 2 held, back in 2 - whole pixels, one way only (the
 * "no" nudge above shakes both ways). age 0 is the frame before the event. */
static inline int hudBump(uint32_t age, int sign) {
    static const int8_t k[HUD_BUMP_FRAMES] = {0, 1, 2, 2, 2, 1, 1, 0};
    if (age >= HUD_BUMP_FRAMES) return 0;
    return sign < 0 ? -k[age] : k[age];
}

/* A sound belongs to an event and plays once, on the frame that shows it. A
 * refusal's "wrong" sound is spaced at least HUD_SOUND_GAP frames apart. */
static inline void hud_sound(HudCore *h, HudLane *L, int sound, int refusal, uint32_t at) {
    if (!sound) return;
    if (refusal) {
        if (h->refusalValid && hud_diff(at, h->refusalAt) < HUD_SOUND_GAP) return;
        h->refusalValid = 1; h->refusalAt = at;
    }
    L->sound = (uint8_t)sound; L->soundAt = at;
}
static inline void hud_item_sound(HudCore *h, HudLane *L, uint32_t at) {
    if (L->cur.flags & HUD_ITEM_SOUNDED) return;
    L->cur.flags = (uint8_t)(L->cur.flags | HUD_ITEM_SOUNDED);
    hud_sound(h, L, L->cur.sound, L->cur.sign != 0, at);
}
/* A refusal plays the nudge. A repeat inside the nudge's first half lets it run
 * on from where it is; from the midpoint on it starts again. */
static inline void hud_lane_nudge(HudLane *L, int sign, uint32_t at) {
    if (L->nudgeOn && hud_diff(at, L->nudgeAt) < HUD_NUDGE_MID) return;
    L->nudgeOn = 1; L->nudgeAt = at - 1; L->nudgeSign = (int8_t)(sign < 0 ? -1 : 1);
    L->nudgeAmp = (uint8_t)hud_lane_amp(L->id);
}
/* The level lane's end bump: nudgeOn 2 plays hudBump() in the nudge's place. A
 * repeat inside its first half lets it run on; from the midpoint it starts again. */
#define HUD_NUDGE_BUMP 2
static inline void hud_lane_bump(HudLane *L, int sign, uint32_t at) {
    if (L->nudgeOn && hud_diff(at, L->nudgeAt) < (L->nudgeOn == HUD_NUDGE_BUMP ? HUD_BUMP_MID : HUD_NUDGE_MID)) return;
    L->nudgeOn = HUD_NUDGE_BUMP; L->nudgeAt = at - 1; L->nudgeSign = (int8_t)(sign < 0 ? -1 : 1);
}
static inline void hud_lane_leave(HudLane *L, uint32_t at) {
    hudMotionTo(&L->motion, 0, at);
    L->phase = HUD_PHASE_LEAVING;
}
/* Show `it` from frame `at`: from hidden it enters from the lane's edge, from
 * leaving it reverses from the pose on screen, and over another item it
 * replaces it in place (the container does not move; the content rolls). */
static inline void hud_lane_show(HudCore *h, HudLane *L, const HudItem *it, uint32_t at) {
    const int fromIdle = L->phase == HUD_PHASE_IDLE;
    if (fromIdle || L->cur.key != it->key) {
        L->keyAt = at; L->roll = (uint8_t)!fromIdle;
        L->sound = 0;   /* a sound still due for the old picture never plays: that picture is gone */
    }
    hud_item_copy(&L->cur, it);
    L->shownAt = at; L->armed = at; L->repeats = 0;
    if (fromIdle) { hudMotionSnap(&L->width, it->w, at); hudMotionSnap(&L->height, it->h, at); }
    else { hudMotionUpdate(&L->width, it->w, at); hudMotionUpdate(&L->height, it->h, at); }
    if (L->phase != HUD_PHASE_SHOWN) hudMotionTo(&L->motion, HUD_POSE_FULL, at);
    L->phase = HUD_PHASE_SHOWN;
    hud_item_sound(h, L, at);
    if (it->sign) hud_lane_nudge(L, it->sign, at);
}
/* Remove everything at once: only where the spec allows a cut. */
static inline void hud_lane_cut(HudLane *L, uint32_t at) {
    hudMotionCut(&L->motion, 0, at);
    L->phase = HUD_PHASE_IDLE;
    hud_item_clear(&L->cur);
    L->nudgeOn = 0; L->sound = 0; L->repeats = 0; L->roll = 0;
    L->fillOff = 0; L->fillVel = 0; L->fillAt = at - 1;
}

/* ---- The notice queue: depth 2, priority then arrival. ---- */
static inline void hud_queue_remove(HudLane *L, int i) {
    for (; i + 1 < L->nwait; ++i) hud_item_copy(&L->wait[i], &L->wait[i + 1]);
    if (L->nwait) { --L->nwait; hud_item_clear(&L->wait[L->nwait]); }
}
/* Keep `it` waiting. When full, the lowest priority goes - the oldest of equals,
 * so the newest reply or background state wins - and a P2 never goes: if only
 * P2s are left, the newcomer is counted in `overflow`, which must stay 0. */
static inline void hud_queue_push(HudCore *h, HudLane *L, const HudItem *it) {
    int i, drop = -1;
    if (L->nwait >= HUD_QUEUE_DEPTH) {
        for (i = 0; i < L->nwait; ++i) {
            if (L->wait[i].prio == HUD_P2) continue;
            if (drop < 0 || L->wait[i].prio > L->wait[drop].prio ||
                (L->wait[i].prio == L->wait[drop].prio && hud_diff(L->wait[i].posted, L->wait[drop].posted) < 0))
                drop = i;
        }
        if (drop < 0 || (it->prio != HUD_P2 && it->prio > L->wait[drop].prio)) {
            if (it->prio == HUD_P2) ++h->overflow;
            return;   /* the newcomer is the one that goes */
        }
        hud_queue_remove(L, drop);
    }
    for (i = L->nwait; i > 0; --i) {   /* priority first, then arrival */
        if (L->wait[i - 1].prio <= it->prio) break;
        hud_item_copy(&L->wait[i], &L->wait[i - 1]);
    }
    hud_item_copy(&L->wait[i], it);
    ++L->nwait;
}
/* A P2 taken off the screen (preempted, or cut by the lid) waits again with at
 * least HUD_P2_REQUEUE_MIN frames of its hold left. Its sound has been played. */
static inline void hud_requeue_p2(HudCore *h, HudLane *L, uint32_t at) {
    HudItem it;
    const int32_t left = hud_diff(L->armed + L->cur.hold, at);
    hud_item_copy(&it, &L->cur);
    it.hold = (uint16_t)hud_max((int)left, HUD_P2_REQUEUE_MIN);
    hud_queue_push(h, L, &it);
}

/* ---- Scheduled changes: every one happens at a frame computed from the
 * events, so a late tick lands on exactly the same poses (spec 4.1 rule 2). ---- */
static inline int hud_lane_next(const HudLane *L, uint32_t *at) {
    int any = 0, i;
    uint32_t best = 0;
    if (L->phase == HUD_PHASE_SHOWN) {
        const uint32_t minEnd = L->shownAt + (L->id >= HUD_LANE_NOTICE ? HUD_MIN_SHOWN : 0u);
        best = hud_later(L->armed + L->cur.hold, minEnd); any = 1;
    } else if (L->phase == HUD_PHASE_LEAVING) {
        best = L->motion.began + (uint32_t)hudCurveFrames(L->motion.curve); any = 1;
    }
    for (i = 0; i < L->nwait; ++i)
        if (L->wait[i].prio == HUD_P3) {
            const uint32_t t = L->wait[i].posted + HUD_P3_WAIT_MAX;
            if (!any || hud_diff(t, best) < 0) { best = t; any = 1; }
        }
    *at = best;
    return any;
}
/* The current item is done (hold spent, or dismissed by a key): the next one
 * waiting replaces it in place, or the lane leaves. After a launch commit
 * nothing new enters, so it just leaves. */
static inline void hud_lane_end(HudCore *h, HudLane *L, uint32_t at) {
    if (L->nwait && hud_accepting(h)) {
        HudItem it;
        hud_item_copy(&it, &L->wait[0]);
        hud_queue_remove(L, 0);
        hud_lane_show(h, L, &it, at);
        return;
    }
    hud_lane_leave(L, at);
}
static inline void hud_lane_fire(HudCore *h, HudLane *L, uint32_t at) {
    int i;
    for (i = 0; i < L->nwait; ++i)
        if (L->wait[i].prio == HUD_P3 && hud_diff(at, L->wait[i].posted + HUD_P3_WAIT_MAX) >= 0) {
            hud_queue_remove(L, i);
            return;
        }
    if (L->phase == HUD_PHASE_SHOWN) hud_lane_end(h, L, at);
    else if (L->phase == HUD_PHASE_LEAVING) { L->phase = HUD_PHASE_IDLE; hud_item_clear(&L->cur); }
}
/* Apply every scheduled change up to and including frame t, earliest first
 * across all lanes, so shared rules (the sound spacing) see them in time order. */
static inline void hud_advance(HudCore *h, uint32_t t) {
    int guard, i;
    for (guard = 0; guard < 64; ++guard) {
        int best = -1;
        uint32_t bestAt = 0;
        for (i = 0; i < HUD_LANES; ++i) {
            uint32_t at;
            if (!hud_lane_next(&h->lane[i], &at) || hud_diff(at, t) > 0) continue;
            if (best < 0 || hud_diff(at, bestAt) < 0) { best = i; bestAt = at; }
        }
        if (best < 0) return;
        hud_lane_fire(h, &h->lane[best], bestAt);
    }
}

/* ---- The level fill's glide: wobble(), stepped once per frame in time. ---- */
static inline void hud_glide_step(HudLane *L) {
    const int32_t limit = (int32_t)(L->cur.max ? L->cur.max : HUD_VOLUME_MAX) * 256;
    int32_t p;
    L->fillVel += hud_div4(-L->fillOff) - hud_div3(L->fillVel);
    p = L->fillOff + L->fillVel;
    L->fillOff = p < -limit ? -limit : p > limit ? limit : p;
    if (L->fillOff > -4 && L->fillOff < 4 && L->fillVel > -3 && L->fillVel < 3) { L->fillOff = 0; L->fillVel = 0; }
}
static inline void hud_glide_to(HudLane *L, uint32_t t) {
    int32_t n = hud_diff(t, L->fillAt);
    if (n <= 0) return;
    L->fillAt = t;
    if (L->fillOff == 0 && L->fillVel == 0) return;
    if (n > HUD_GLIDE_CATCHUP) { L->fillOff = 0; L->fillVel = 0; return; }   /* long settled */
    while (n-- > 0) hud_glide_step(L);
}
/* The fill jumps to the value (no glide): a different quantity, or nobody saw it. */
static inline void hud_glide_reset(HudLane *L, uint32_t at) { L->fillOff = 0; L->fillVel = 0; L->fillAt = at - 1; }

/* ---- Events. ---- */
static inline void hud_level_event(HudCore *h, const HudEvent *e, uint32_t c) {
    HudLane *L = &h->lane[HUD_LANE_LEVEL];
    const int kind = e->type == HUD_EV_VOLUME ? HUD_LEVEL_VOLUME : HUD_LEVEL_BRIGHTNESS;
    const int k = kind - 1;
    const int max = e->aux ? e->aux : (kind == HUD_LEVEL_VOLUME ? HUD_VOLUME_MAX : HUD_BRIGHTNESS_MAX);
    const int value = hud_min(e->value, max);
    const int old = h->levelValue[k];
    const int seeded = h->levelSeeded[k];
    const int changed = !seeded || value != old;
    const int shownKind = L->phase != HUD_PHASE_IDLE && L->cur.key == kind;
    h->levelValue[k] = (uint16_t)value; h->levelMax[k] = (uint16_t)max; h->levelSeeded[k] = 1;
    if (!changed && e->sign == 0) return;                  /* a poll that saw nothing */
    if ((e->flags & HUD_EVF_QUIET) || !hud_accepting(h)) {
        /* Nothing may enter or re-arm, but a pill on screen shows the live value.
         * A value nobody sees is only tracked: no full tick for it. */
        if (shownKind && changed) {
            h->quiet = 0;
            L->cur.value = (uint16_t)value; L->cur.max = (uint16_t)max; hud_glide_reset(L, c);
        }
        return;
    }
    h->quiet = 0;
    if (!shownKind) {
        HudItem it;
        hud_item_clear(&it);
        it.key = (uint16_t)kind; it.prio = HUD_P1; it.hold = HUD_HOLD_FRAMES;
        it.value = (uint16_t)value; it.max = (uint16_t)max; it.posted = c;
        it.w = HUD_LEVEL_W; it.h = HUD_LEVEL_H;
        if (L->phase != HUD_PHASE_IDLE) hud_glide_reset(L, c);   /* another quantity: no glide across */
        hud_lane_show(h, L, &it, c);
    } else {
        /* Entering, shown or leaving: update in place and re-arm; leaving reverses. */
        L->armed = c; ++L->repeats;
        if (L->phase == HUD_PHASE_LEAVING) { hudMotionTo(&L->motion, HUD_POSE_FULL, c); L->phase = HUD_PHASE_SHOWN; }
        L->cur.value = (uint16_t)value; L->cur.max = (uint16_t)max;
    }
    if (seeded && value != old) {
        hud_glide_to(L, c - 1);                             /* the spring up to the frame before, */
        L->fillOff += (int32_t)(old - value) * 256;          /* kicked; frame c steps it */
        L->stepDir = (int8_t)(value > old ? 1 : -1); L->stepAt = c;
    }
    /* Pressed past the end: bump along the press (up is -y). The console tells nobody of such a press of the brightness
     * (measured on a DSi XL, 31 December 2026: no cause, no interrupt, the level stands): there the press that gets to
     * the end bumps. */
    if (!changed || (k && e->sign && (!value || value == max))) hud_lane_bump(L, -e->sign, c);
}

static inline void hud_link_event(HudCore *h, const HudEvent *e, uint32_t c) {
    HudLane *L = &h->lane[HUD_LANE_STATUS];
    const int changed = !h->linkSeeded || e->value != h->linkStatus || e->aux != h->linkGesture;
    HudItem it;
    h->linkStatus = e->value; h->linkGesture = e->aux; h->linkSeeded = 1;
    if (!changed || (e->flags & HUD_EVF_QUIET)) return;    /* link traffic never re-arms */
    hud_item_clear(&it);
    it.key = e->value; it.prio = HUD_P1; it.hold = HUD_HOLD_FRAMES; it.posted = c;
    it.w = (uint8_t)hud_min(e->width + HUD_STATUS_PAD, HUD_STATUS_WMAX); it.h = HUD_STATUS_H;
    it.sound = e->sound; it.sign = e->sign;
    if (h->barShown) return;                                /* the bar shows it (rule 7): nothing here */
    h->quiet = 0;
    if (e->value == 0) {                                    /* Off: the piece leaves */
        if (L->phase == HUD_PHASE_SHOWN) hud_lane_leave(L, c);
        return;
    }
    if (!hud_accepting(h)) {
        /* Nothing may enter: a piece still on screen shows the live state in
         * place, silently and without re-arming. */
        if (L->phase != HUD_PHASE_IDLE && L->cur.key != e->value) {
            L->keyAt = c; L->roll = 1; L->sound = 0;
            L->cur.key = e->value; L->cur.w = it.w; hudMotionUpdate(&L->width, it.w, c);
        }
        return;
    }
    if (L->phase == HUD_PHASE_IDLE || L->cur.key != e->value) { hud_lane_show(h, L, &it, c); return; }
    /* The same state again (a gesture): re-arm in place; a refusal nudges and sounds. */
    L->armed = c; ++L->repeats;
    if (L->phase == HUD_PHASE_LEAVING) { hudMotionTo(&L->motion, HUD_POSE_FULL, c); L->phase = HUD_PHASE_SHOWN; }
    hud_sound(h, L, e->sound, e->sign != 0, c);
    if (e->sign) hud_lane_nudge(L, e->sign, c);
}

/* A notice or a reply posted into a lane that already shows the same key: it
 * updates in place and re-arms, and is never restarted. Only a refusal speaks
 * (the nudge and the "wrong" sound); a plain update is silent. */
static inline void hud_item_repeat(HudCore *h, HudLane *L, const HudItem *it, uint32_t c) {
    L->armed = c; ++L->repeats;
    L->cur.hold = it->hold; L->cur.w = it->w; L->cur.h = it->h;
    hudMotionUpdate(&L->width, it->w, c); hudMotionUpdate(&L->height, it->h, c);
    if (L->phase == HUD_PHASE_LEAVING) { hudMotionTo(&L->motion, HUD_POSE_FULL, c); L->phase = HUD_PHASE_SHOWN; }
    if (it->sign) { hud_sound(h, L, it->sound, 1, c); hud_lane_nudge(L, it->sign, c); }
}

static inline void hud_notice_item(HudCore *h, const HudItem *it, uint32_t c) {
    HudLane *L = &h->lane[HUD_LANE_NOTICE];
    int i;
    h->quiet = 0;
    if (!hud_accepting(h)) {
        /* While the lid is shut or the screen fades back in, only a P2 waits. */
        if (it->prio == HUD_P2) {
            if (h->owner != HUD_OWNER_NONE && !h->launching && !h->teardown) hud_queue_push(h, L, it);
            else ++h->droppedP2;
        }
        return;
    }
    if (L->phase != HUD_PHASE_IDLE && L->cur.key == it->key) { hud_item_repeat(h, L, it, c); return; }
    for (i = 0; i < L->nwait; ++i)
        if (L->wait[i].key == it->key) {                   /* already waiting: keep the latest words, */
            const uint8_t sounded = (uint8_t)(L->wait[i].flags & HUD_ITEM_SOUNDED);
            const uint8_t prio = L->wait[i].prio;           /* but never its class: a P2 result stays */
            hud_item_copy(&L->wait[i], it);                 /* a P2 (kept over the lid, never dropped) */
            L->wait[i].flags = (uint8_t)(L->wait[i].flags | sounded);
            L->wait[i].prio = prio;
            return;
        }
    if (L->phase == HUD_PHASE_IDLE || L->phase == HUD_PHASE_LEAVING) { hud_lane_show(h, L, it, c); return; }
    if (it->prio < L->cur.prio) {                          /* higher: replaces it in place at once */
        if (L->cur.prio == HUD_P2) hud_requeue_p2(h, L, c);
        hud_lane_show(h, L, it, c);
        return;
    }
    hud_queue_push(h, L, it);                              /* equal or lower: waits its turn */
}

static inline void hud_make_notice(HudItem *it, const HudEvent *e, uint32_t c) {
    hud_item_clear(it);
    it->key = e->key; it->prio = (uint8_t)hud_clamp(e->prio ? (int)e->prio : (int)HUD_P3, HUD_P1, HUD_P3);
    it->hold = (uint16_t)hudTextHold(e->chars); it->posted = c;
    it->w = (uint8_t)(e->width && e->width < HUD_NOTICE_WMAX ? e->width : HUD_NOTICE_WMAX);
    it->h = (uint8_t)(e->lines >= 2 ? HUD_NOTICE_H2 : HUD_NOTICE_H1);
    it->sound = e->sound; it->sign = e->sign;
    it->flags = (uint8_t)(e->chars ? HUD_ITEM_TEXT : 0);
}

/* The POWER tap with nothing paused (D1): a P1 reply. Hammering is coalesced
 * into one reply that is never restarted; it obeys the lid and launch rules. */
static inline void hud_power_event(HudCore *h, const HudEvent *e, uint32_t c) {
    HudLane *L = &h->lane[HUD_LANE_REPLY];
    HudItem it;
    if (!hud_accepting(h)) return;                         /* lid, fade-in, launch: ignored */
    h->quiet = 0;
    hud_make_notice(&it, e, c);
    it.key = e->key ? e->key : (uint16_t)HUD_KEY_NOTHING_PAUSED;
    it.prio = HUD_P1; it.sign = (int8_t)(e->sign ? e->sign : 1);
    it.flags = (uint8_t)(it.flags | HUD_ITEM_REPLY);
    ++h->powerTaps;
    if (h->route == HUD_REPLY_NOTICE) { hud_notice_item(h, &it, c); return; }
    it.flags = (uint8_t)(it.flags & ~HUD_ITEM_TEXT);       /* the channel's client draws no words */
    it.w = 0; it.h = 0;
    if (L->phase != HUD_PHASE_IDLE && L->cur.key == it.key) { hud_item_repeat(h, L, &it, c); return; }
    hud_lane_show(h, L, &it, c);
}

static inline void hud_key_event(HudCore *h, uint32_t c) {
    int i;
    if (!hud_accepting(h)) return;
    for (i = HUD_LANE_NOTICE; i <= HUD_LANE_REPLY; ++i) {
        HudLane *L = &h->lane[i];
        if (L->phase != HUD_PHASE_SHOWN || !(L->cur.flags & (HUD_ITEM_TEXT | HUD_ITEM_REPLY))) continue;
        /* 30 frames from the last (re)arm, not the first show: the press that re-posts a
         * refusal also arrives here as a key, and must not dismiss what it just caused. */
        if (hud_diff(c, L->armed) < HUD_MIN_SHOWN) continue;
        h->quiet = 0;
        hud_lane_end(h, L, c);
    }
}

static inline void hud_cut_all(HudCore *h, uint32_t c) {
    int i;
    for (i = 0; i < HUD_LANES; ++i) hud_lane_cut(&h->lane[i], c);
}
static inline void hud_drop_queues(HudCore *h, int keepP2) {
    int i, j;
    for (i = 0; i < HUD_LANES; ++i) {
        HudLane *L = &h->lane[i];
        for (j = L->nwait - 1; j >= 0; --j) {
            if (L->wait[j].prio == HUD_P2) { if (keepP2) continue; ++h->droppedP2; }
            hud_queue_remove(L, j);
        }
    }
}
/* Lid shut and the fade has reached black: every transient goes at once; only
 * a P2 result is kept, to enter after the lid opens and the screen is lit. A P2
 * cut during its hold comes back; one already leaving has been seen in full. */
static inline void hud_lid_black(HudCore *h, uint32_t c) {
    HudLane *N = &h->lane[HUD_LANE_NOTICE];
    if (N->phase == HUD_PHASE_SHOWN && N->cur.prio == HUD_P2) hud_requeue_p2(h, N, c);
    hud_drop_queues(h, 1);
    hud_cut_all(h, c);
}
/* The screen is lit again after the lid: the next P2 waiting enters now. */
static inline void hud_lit(HudCore *h, uint32_t c) {
    HudLane *N = &h->lane[HUD_LANE_NOTICE];
    h->awaitLit = 0;
    if (N->phase == HUD_PHASE_IDLE && N->nwait) hud_lane_end(h, N, c);
}

/* One handler per event type, dispatched from a constant table in hudPost():
 * a Thumb -Os if-chain or switch on the type becomes a libgcc jump-table call. */
static inline void hud_bar_event(HudCore *h, const HudEvent *e, uint32_t c) {
    h->quiet = 0;
    h->barShown = (uint8_t)(e->value != 0);
    /* Rule 7: the piece goes in the same VBlank the bar lands; not an exit. */
    if (h->barShown) hud_lane_cut(&h->lane[HUD_LANE_STATUS], c);
}
static inline void hud_lid_event(HudCore *h, const HudEvent *e, uint32_t c) {
    h->quiet = 0;
    if (e->value) { h->lidShut = 1; if (h->dim >= HUD_DIM_BLACK) hud_lid_black(h, c); }
    else if (h->lidShut) { h->lidShut = 0; h->awaitLit = 1; if (h->dim == 0) hud_lit(h, c); }
}
/* A P2 result that became current on this very frame never reached the screen:
 * cut now (teardown, change of owner) it counts as dropped, like one waiting. */
static inline void hud_count_unseen_p2(HudCore *h, uint32_t c) {
    const HudLane *N = &h->lane[HUD_LANE_NOTICE];
    if (N->phase != HUD_PHASE_IDLE && N->cur.prio == HUD_P2 && N->shownAt == c) ++h->droppedP2;
}
static inline void hud_teardown(HudCore *h, uint32_t c) {
    hud_count_unseen_p2(h, c); hud_drop_queues(h, 0); hud_cut_all(h, c); h->teardown = 1;
}
static inline void hud_dim_event(HudCore *h, const HudEvent *e, uint32_t c) {
    h->quiet = 0;
    h->dim = (uint8_t)hud_min(e->value, HUD_DIM_BLACK);
    if (h->dim >= HUD_DIM_BLACK) {
        if (h->lidShut) hud_lid_black(h, c);
        if (h->launching && !h->teardown) hud_teardown(h, c);
    } else if (h->dim == 0 && h->awaitLit && !h->lidShut) hud_lit(h, c);
}
static inline void hud_launch_event(HudCore *h, const HudEvent *e, uint32_t c) {
    (void)e;
    h->quiet = 0;
    h->launching = 1;
    if (h->dim >= HUD_DIM_BLACK && !h->teardown) hud_teardown(h, c);
}
static inline void hud_owner_event(HudCore *h, const HudEvent *e, uint32_t c) {
    if (e->value == h->owner) return;
    h->quiet = 0;
    hud_count_unseen_p2(h, c); hud_drop_queues(h, 0); hud_cut_all(h, c);
    h->owner = (uint8_t)e->value; h->barShown = (uint8_t)(e->value == HUD_OWNER_MENU);
    h->lidShut = 0; h->awaitLit = 0; h->launching = 0; h->teardown = 0;
}
static inline void hud_notice_event(HudCore *h, const HudEvent *e, uint32_t c) {
    HudItem it;
    hud_make_notice(&it, e, c);
    hud_notice_item(h, &it, c);
}
static inline void hud_key_post(HudCore *h, const HudEvent *e, uint32_t c) { (void)e; hud_key_event(h, c); }
static inline void hud_none_event(HudCore *h, const HudEvent *e, uint32_t c) { (void)h; (void)e; (void)c; }
typedef void (*HudPostFn)(HudCore *h, const HudEvent *e, uint32_t c);

/* ---- The frame. ---- */
static inline void hud_frame_lane(HudCore *h, int i, uint32_t now, int *busy) {
    HudLane *L = &h->lane[i];
    HudLaneFrame *f = &h->out.lane[i];
    const int pose = hudMotionAt(&L->motion, now);
    const int live = L->phase != HUD_PHASE_IDLE;
    const int w = hudMotionAt(&L->width, now), hh = hudMotionAt(&L->height, now);
    int32_t fill = 0;
    int off = 0, changed;
    if (L->nudgeOn) {
        const int32_t age = hud_diff(now, L->nudgeAt);
        const uint32_t a = (uint32_t)(age < 0 ? 0 : age);
        if (age >= (L->nudgeOn == HUD_NUDGE_BUMP ? HUD_BUMP_FRAMES : HUD_NUDGE_FRAMES)) L->nudgeOn = 0;
        else off = L->nudgeOn == HUD_NUDGE_BUMP ? hudBump(a, L->nudgeSign) : hudNudge(a, L->nudgeAmp, L->nudgeSign);
    }
    if (i == HUD_LANE_LEVEL) {
        hud_glide_to(L, now);
        if (live) fill = hud_clamp((int)L->cur.value * 256 + L->fillOff, 0, (int)L->cur.max * 256);
    }
    changed = f->key != (live ? L->cur.key : 0) || f->value != (live ? L->cur.value : 0) || f->fill != fill ||
              f->w != (live ? w : 0) || f->h != (live ? hh : 0) ||
              (live && L->roll && hud_diff(now, L->keyAt) < HUD_UPDATE_FRAMES);
    f->pose = (int16_t)pose;
    f->key = live ? L->cur.key : 0;
    f->value = live ? L->cur.value : 0;
    f->max = live ? L->cur.max : 0;
    f->fill = fill;
    f->w = (int16_t)(live ? w : 0);
    f->h = (int16_t)(live ? hh : 0);
    f->prio = live ? L->cur.prio : 0;
    f->age = live ? hud_age(now, L->shownAt) : 0;
    f->keyAge = live ? hud_age(now, L->keyAt) : 0;
    f->stepAge = live && i == HUD_LANE_LEVEL ? hud_age(now, L->stepAt) : 0;
    f->stepDir = live && i == HUD_LANE_LEVEL ? L->stepDir : 0;
    f->repeats = live ? L->repeats : 0;
    f->axis = (uint8_t)(i == HUD_LANE_LEVEL ? HUD_AXIS_Y : HUD_AXIS_X);
    f->dx = (int8_t)(i == HUD_LANE_LEVEL ? 0 : off);
    f->dy = (int8_t)(i == HUD_LANE_LEVEL ? off : 0);
    if (i == HUD_LANE_LEVEL) {
        f->x = (int16_t)(HUD_LEVEL_X - HUD_LEVEL_TRAVEL + (HUD_LEVEL_TRAVEL * pose) / HUD_POSE_FULL);
        f->y = HUD_LEVEL_Y;
    } else if (i == HUD_LANE_STATUS) {
        f->x = (int16_t)((256 - f->w) / 2);
        f->y = (int16_t)(HUD_STATUS_Y - HUD_STATUS_TRAVEL + (HUD_STATUS_TRAVEL * pose) / HUD_POSE_FULL);
    } else if (i == HUD_LANE_NOTICE) {
        const int rest = h->barHeight + HUD_NOTICE_GAP, travel = f->h + HUD_NOTICE_GAP;
        f->x = (int16_t)((256 - f->w) / 2);
        f->y = (int16_t)(rest - travel + (travel * pose) / HUD_POSE_FULL);
    } else {
        f->x = 0; f->y = 0;                                  /* the reply: its client places it */
    }
    f->sound = 0;
    if (L->sound && hud_diff(L->soundAt, now) <= 0) {        /* rule 6: only with its picture on screen; */
        if (pose > 0) f->sound = L->sound;                   /* a picture that never showed (in and out  */
        L->sound = 0;                                        /* within one frame) takes its sound with it */
    }
    f->changed = (uint8_t)changed;
    L->idleOut = (uint8_t)!(pose || live || L->nudgeOn || L->sound || f->sound || changed || L->nwait ||
                             (i == HUD_LANE_LEVEL && (L->fillOff || L->fillVel)));   /* the idle frame stays */
    if (!L->idleOut) *busy = 1;
}

static inline int hud_lane_resting(const HudLane *L) {
    return L->idleOut && L->phase == HUD_PHASE_IDLE && !L->nwait && !L->sound && !L->nudgeOn && !(L->fillOff | L->fillVel);
}

/* The full tick, kept out of line so an idle tick (VBlank, cold cache) never
 * pays for the full tick's register saves: GCC hoists them above the quiet test
 * otherwise. `unused` because a file may include this header for the contrast
 * helpers alone; an unreferenced static function is not emitted. */
#if defined(__GNUC__) || defined(__clang__)
#define HUD_OUT_OF_LINE static __attribute__((noinline, unused))
#else
#define HUD_OUT_OF_LINE static inline
#endif
HUD_OUT_OF_LINE const HudFrame *hud_tick_full(HudCore *h, uint32_t now) {
    int i, busy = 0;
    hud_advance(h, now);
    /* A lane at rest whose last frame was already the idle frame keeps it: when one
     * lane animates, the other three cost a test each instead of the full path.
     * hud_frame_lane() has this one call site so the compiler inlines it here. */
    for (i = 0; i < HUD_LANES; ++i)
        if (!hud_lane_resting(&h->lane[i])) hud_frame_lane(h, i, now, &busy);
    h->out.powerTaps = h->powerTaps;
    h->out.overflow = h->overflow;
    h->out.droppedP2 = h->droppedP2;
    h->out.teardown = h->teardown;
    h->out.active = (uint8_t)busy;
    h->out.quiet = 0;
    h->quiet = (uint8_t)!busy;
    return &h->out;
}
/* ---- The API. ---- */
static inline HudEvent *hudEv(HudEvent *e, int type) {
    e->type = (uint8_t)type; e->flags = 0; e->sign = 0; e->prio = 0;
    e->key = 0; e->value = 0; e->aux = 0; e->chars = 0; e->width = 0; e->lines = 0; e->sound = 0;
    return e;
}
static inline HudEvent *hudEvLevel(HudEvent *e, int type, int value, int max, int press) {
    hudEv(e, type); e->value = (uint16_t)value; e->aux = (uint16_t)max; e->sign = (int8_t)press;
    return e;
}
static inline HudEvent *hudEvSign(HudEvent *e, int status, int gesture, int width, int sound, int refusal) {
    hudEv(e, HUD_EV_LINK); e->value = (uint16_t)status; e->aux = (uint16_t)gesture;
    e->width = (uint8_t)width; e->sound = (uint8_t)sound; e->sign = (int8_t)refusal;
    return e;
}
static inline HudEvent *hudEvNotice(HudEvent *e, int key, int prio, int chars, int width, int lines, int sound, int refusal) {
    hudEv(e, HUD_EV_NOTICE); e->key = (uint16_t)key; e->prio = (uint8_t)prio; e->chars = (uint8_t)chars;
    e->width = (uint8_t)width; e->lines = (uint8_t)lines; e->sound = (uint8_t)sound; e->sign = (int8_t)refusal;
    return e;
}
static inline HudEvent *hudEvPowerTap(HudEvent *e, int key, int chars, int sound) {
    hudEv(e, HUD_EV_POWER_TAP); e->key = (uint16_t)key; e->chars = (uint8_t)chars; e->sound = (uint8_t)sound;
    return e;
}
static inline HudEvent *hudEvState(HudEvent *e, int type, int value) {
    hudEv(e, type); e->value = (uint16_t)value;
    return e;
}

/* Everything starts empty. `now` is the current frame; `owner` HUD_OWNER_MENU
 * (the bar is up) or HUD_OWNER_HOME (no bar); `route` where the POWER reply is
 * drawn. No memset: a volatile byte loop cannot be turned into a library call. */
static inline void hudInit(HudCore *h, uint32_t now, int owner, int route) {
    volatile unsigned char *p = (volatile unsigned char *)h;
    unsigned n;
    int i;
    for (n = 0; n < sizeof *h; ++n) p[n] = 0;
    for (i = 0; i < HUD_LANES; ++i) {
        HudLane *L = &h->lane[i];
        L->id = (uint8_t)i;
        hudMotionSnap(&L->motion, 0, now); hudMotionSnap(&L->width, 0, now); hudMotionSnap(&L->height, 0, now);
        L->fillAt = now - 1;
    }
    h->lastTick = now - 1; h->lastPost = now - 1;
    h->owner = (uint8_t)owner; h->route = (uint8_t)route;
    h->barShown = (uint8_t)(owner == HUD_OWNER_MENU); h->barHeight = HUD_BAR_HEIGHT;
    hud_tick_full(h, now - 1);   /* the frame starts as the idle frame, hidden places and all, so a */
    h->out.now = now - 1;        /* quiet tick returns exactly what a full tick would               */
    h->out.quiet = 1;
    h->quiet = 1;
}

/* One event, at frame `now`. Events must come in time order. */
static inline void hudPost(HudCore *h, const HudEvent *e, uint32_t now) {
    static const HudPostFn kPost[] = {   /* indexed by HUD_EV_* */
        hud_none_event, hud_level_event, hud_level_event, hud_link_event, hud_notice_event, hud_power_event,
        hud_key_post, hud_bar_event, hud_lid_event, hud_dim_event, hud_launch_event, hud_owner_event,
    };
    uint32_t c = now;
    if (hud_diff(c, h->lastTick) <= 0) c = h->lastTick + 1;   /* never rewrite a published frame */
    if (hud_diff(c, h->lastPost) < 0) c = h->lastPost;        /* nor go back before a later event:  */
    h->lastPost = c;                                          /* a stale stamp applies now instead  */
    if (h->teardown && e->type != HUD_EV_OWNER) {            /* the layer is gone; a P2 result */
        if (e->type == HUD_EV_NOTICE && e->prio == HUD_P2) { ++h->droppedP2; h->quiet = 0; }   /* is counted */
        return;
    }
    hud_advance(h, c);
    if (e->type < sizeof kPost / sizeof kPost[0]) kPost[e->type](h, e, c);
}

/* One displayed frame. Publish the returned frame, then play its sounds. When
 * nothing is shown, moving or pending this costs a flag test (frame.quiet). */
static inline const HudFrame *hudTick(HudCore *h, uint32_t now) {
    if (hud_diff(now, h->lastTick) < 0) now = h->lastTick;  /* time never runs back */
    h->lastTick = now;
    h->out.now = now;
    if (h->quiet) { h->out.quiet = 1; return &h->out; }
    return hud_tick_full(h, now);
}

#endif /* HUD_CORE_H */
