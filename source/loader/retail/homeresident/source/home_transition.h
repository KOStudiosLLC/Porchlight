/* Transition B — "Under glass", tier 0.
 *
 * One band of light travels from the top of the top screen, across the hinge,
 * to the foot of the bottom screen. Above the hinge it leaves the frozen game
 * picture cooled and dimmed (a tonal night-light map, no blur, every pixel
 * exactly where the artist put it). Below the hinge it leaves Home's own UI.
 * Resume runs the same light back the other way; Home or B pressed mid-flight
 * reverses from the row the light is on, with no jump.
 *
 * Tier 0 means: the only things this asks of the hardware are the things the
 * shipping Home already does — a full-screen 15-bit bitmap on the top screen
 * published from an arena frame in dirty ROW BANDS, the same for the bottom,
 * and MASTER_BRIGHT. No mode change, no second VRAM bank, no sprites, no
 * 2D blend stage on the top screen (VRAM display mode 2 bypasses it).
 *
 * Everything here is integer. No floating point, no libm, no division in the
 * per-frame path. The spring integrators are closed-form with constants baked
 * at build time, so `exp` is never called on the device.
 *
 * The same source compiles for the host oracle; nothing is #ifdef'd out of the
 * device build except the oracle's own observation hooks.
 */
#ifndef HOME_TRANSITION_H
#define HOME_TRANSITION_H

#include <stdint.h>

#define TB_W 256
#define TB_H 192

/* Hinge used for the combined two-screen edge space. 24 is the value the
 * study's frame tables were printed with; 85 is the measured physical gap
 * (TIMING.md §7). Changing it changes only this constant and the edge's
 * stiffness — see TB_SPRING_SW1_OUT. */
#ifndef TB_HINGE
#define TB_HINGE 24
#endif

#define TB_BAND 44                                  /* intermediate step at the edge */
#define TB_COMBINED (TB_H + TB_HINGE + TB_H + TB_BAND)
#define TB_BOTTOM_OFFSET (TB_H + TB_HINGE)          /* start of the bottom screen in combined space */

/* Light band riding the edge: +/-18 rows at EVY 4, +/-8.1 rows at EVY 8. */
#define TB_LIGHT_H 18
#define TB_LIGHT_INNER_NUM 45                       /* 0.45 * TB_LIGHT_H, kept as a ratio */
#define TB_LIGHT_INNER_DEN 100
#define TB_LIGHT_EVY_OUTER 4
#define TB_LIGHT_EVY_INNER 8

/* Fixed point: Q16.16 everywhere a spring is involved. */
#define TB_FP_BITS 16
#define TB_ONE (1 << TB_FP_BITS)

typedef struct {
    int32_t a, b, c, d;   /* closed-form step matrix, Q16.16 */
} tb_step_k;

typedef struct {
    int32_t x, v, target; /* Q16.16 */
    const tb_step_k *k;
} tb_spring;

/* Theme colours, already RGB555 with bit 15 set, as the frames store them. */
typedef struct {
    uint16_t key;    /* the theme's key colour: the held rule under the picture */
    uint16_t edge;   /* the theme's light rim colour: the pause chip's border */
    uint16_t dim;    /* the measured modal background of that theme's carousel */
} tb_theme;

/* Night-light parameters. The map is
 *     out_c = ( M*in_c + N*lum + O_c ) * vignette(x, y)
 * with lum the 0.299/0.587/0.114 luma. M and N are the same for every channel
 * because everything after the desaturation is per-channel affine; only the
 * additive term carries the theme's warm tint. Derived in NOTES.md. */
typedef struct {
    int32_t warmR, warmG, warmB;          /* O_c, Q16.16: the only theme-dependent terms */
    uint8_t up[17][32];                   /* MASTER_BRIGHT / BLDY brightness-increase */
} tb_luts;

enum { TB_PHASE_OUT = 0, TB_PHASE_IN = 1 };
enum {
    TB_STATE_IDLE = 0,   /* nothing running */
    TB_STATE_RUN  = 1,   /* the light is travelling */
    TB_STATE_REST = 2,   /* settled: night light + Home, breathing */
    TB_STATE_LIVE = 3    /* resume finished: the frozen picture is back, hand the game over */
};

/* Row composition codes, one byte per row per screen. */
enum { TB_ZONE_AHEAD = 0, TB_ZONE_MID = 1, TB_ZONE_BEHIND = 2 };

typedef struct {
    /* --- wiring ---------------------------------------------------------- */
    uint16_t *sharp;    /* the capture, 256x192 RGB555, never written after entry */
    uint16_t *treated;  /* its night-light copy, 256x192 RGB555 */
    uint16_t *top;      /* arena top frame: the composed output */
    uint16_t *bottom;   /* arena bottom frame: the composed output */
    tb_theme  theme;
    /* Home's own bottom UI for rows [y0, y1). The payload draws it with the
     * ordinary Home draw path clipped to that band; the oracle copies from a
     * reference image. Called only for rows the light has already passed. */
    void (*draw_home_band)(void *ctx, int y0, int y1);
    void *ctx;

    /* --- motion ---------------------------------------------------------- */
    tb_spring sw1;      /* the light, in combined two-screen space */
    tb_spring chip;     /* the pause chip and the held rule */
    tb_spring dip;      /* the acknowledgement, in MASTER_BRIGHT steps of 1/16 */

    /* --- bookkeeping ----------------------------------------------------- */
    uint8_t  phase;
    uint8_t  state;
    uint8_t  chipDrawn;             /* the chip is currently on the top frame */
    uint8_t  reverseArmed;
    uint8_t  topCode[TB_H];
    uint8_t  botCode[TB_H];
    uint8_t  botNew[TB_H];
    int32_t  restPhase;             /* Q16.16 turns, the 0.25 Hz breath */
    uint32_t seq;                   /* last publisher sequence consumed */
    uint32_t frameNo;               /* displayed frames since this phase began */
    uint32_t pendingPress;          /* key edges seen between advances */
    uint32_t prevKeys;
    /* outputs for the caller, per advanced frame */
    int      dirtyTop0, dirtyTop1;  /* [y0, y1), empty when y1 <= y0 */
    int      dirtyBot0, dirtyBot1;
    int      brightMain;            /* MASTER_BRIGHT value to write for the top engine */
    int      brightSub;             /* and for the bottom engine */
    uint32_t publishedBytes;        /* this frame, both screens: what the band cost */
    uint32_t rowsComposed;          /* rows actually rewritten this frame */
    int32_t  edgeRow;               /* the light's row in combined space, Q16.16 */
    int32_t  reverseRow;            /* the same, sampled at the instant of a reversal */
    const tb_luts *lut;
} tb_state;

/* Build the lookup tables for one theme. `warm` is the tint the night light
 * pushes toward, 8-bit RGB. Call once at entry, before tb_treat. */
void tb_build_luts(tb_luts *l, int warmR, int warmG, int warmB);

/* One software pass over the capture: sharp -> treated. 49 152 pixels. */
void tb_treat(const tb_luts *l, const uint16_t *sharp, uint16_t *treated);

/* Arm a suspend. `top` is filled with the sharp capture and `bottom` with the
 * theme's flat colour; both are reported wholly dirty. */
void tb_begin_suspend(tb_state *s);

/* Arm a resume from the resting state. */
void tb_begin_resume(tb_state *s);

/* Advance one displayed frame. `seq` must be a counter that increases exactly
 * once per displayed frame (the supervisor's publish counter). Calls with an
 * unchanged `seq` only buffer input and return 0; the buffered press is
 * consumed by the next real advance. Returns 1 when the frame advanced. */
int tb_step(tb_state *s, uint32_t keys, uint32_t seq);

/* True once the resume has reached the frozen picture again: what is on the
 * glass is the capture, bit for bit, so the game may be handed back. */
int tb_at_identity(const tb_state *s);

#endif
