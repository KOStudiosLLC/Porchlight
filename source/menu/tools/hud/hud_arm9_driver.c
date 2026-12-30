/*
 * hud_arm9_driver.c - drives hudCore.h for tools/hud/hud-arm9-cost.sh, which
 * counts the ARM9 Thumb instructions one hudTick() call executes.
 *
 * One file, built several ways by hud-arm9-cost.sh:
 *   ARM9, bare metal (no C library, no libgcc: the link fails if any library
 *   symbol is needed), once with the menu's flags (C++ -O2) and once with
 *   Home's (C -Os). thumb_count.py interprets the Thumb code and counts every
 *   instruction from the BL into tick_once() until it returns: tick_once() is
 *   hudTick() and nothing else, and the driver stores and hashes the frame
 *   outside it.
 *   host (-DHUD_ARM9_HOST): the same scenarios, printing the digest of every
 *   HudFrame; the interpreted ARM builds must reproduce it exactly.
 *   -DHUD_ARM9_SELFTEST: the interpreter's unit tests instead (see the end).
 *
 * Freestanding on ARM: only <stdint.h>, no struct assignment, no switch and no
 * if-chains on one variable (each can become a memcpy or a libgcc call).
 */
#include <stdint.h>

#ifdef __cplusplus
#define DRV_C extern "C"
#else
#define DRV_C
#endif

/* noipa: no clone, no pure/const discovery, no call elision: the call and the
 * standard calling convention stay exactly as a real call site has them. */
#if defined(__GNUC__) && !defined(__clang__)
#define DRV_NOINLINE __attribute__((noinline, noipa))
#else
#define DRV_NOINLINE __attribute__((noinline))
#endif

#if !defined(HUD_ARM9_SELFTEST)
#include "common/hudCore.h"

/* ---- The scenarios. ---- */
enum { SC_IDLE = 0, SC_SINGLE = 1, SC_WORST = 2, SC_WORST6 = 3, NSCEN = 4 };
#define MAXF 320

/* One scripted event, turned into a HudEvent field by field (no dispatch). */
typedef struct ScriptEv {
    uint16_t frame;
    uint8_t  type, flags;
    int8_t   sign;
    uint8_t  prio, chars, width, lines, sound;
    uint16_t key, value, aux;
} ScriptEv;

#define EV_BAR(f, v)             { f, HUD_EV_BAR, 0, 0, 0, 0, 0, 0, 0, 0, v, 0 }
#define EV_VOL_SEED(f, v)        { f, HUD_EV_VOLUME, HUD_EVF_QUIET, 0, 0, 0, 0, 0, 0, 0, v, 0 }
#define EV_VOL(f, v, press)      { f, HUD_EV_VOLUME, 0, press, 0, 0, 0, 0, 0, 0, v, 0 }
#define EV_LINK(f, status, gesture, width, sound, refusal) \
                                 { f, HUD_EV_LINK, 0, refusal, 0, 0, width, 0, sound, 0, status, gesture }
#define EV_NOTICE(f, key, prio, chars, width, lines, sound, refusal) \
                                 { f, HUD_EV_NOTICE, 0, refusal, prio, chars, width, lines, sound, key, 0, 0 }
#define EV_POWER(f, key, chars, sound) \
                                 { f, HUD_EV_POWER_TAP, 0, 0, 0, chars, 0, 0, sound, key, 0, 0 }

/* SINGLE: seed the volume quietly, then one step up: the 10-frame entry
 * (frames 10-19), the hold, the exit from frame 100 (in the tick), idle at
 * 107, the settling tick at 108, quiet from 109. */
static const ScriptEv kSingle[] = {
    EV_VOL_SEED(0, 16),
    EV_VOL(10, 17, 1),
};

/* WORST: every lane busy at once, and scheduled changes firing inside the tick
 * (on frames with nothing posted, as when the main loop has stalled).
 *   notice: N1 (P2) shown from 14 with N2 (P2) and N3 (P3) waiting behind it;
 *           frame 104: N1's hold ends -> N2 promoted in place (width and
 *           height roll, sound); N4 (P2, a refusal) queues ahead of N3 at 106.
 *   reply:  POWER hammered every 3 frames, 62..101 (entry at 62, repeats,
 *           nudges, the spaced "wrong" sound).
 *   level:  enters at 100 with the fill spring kicked twice (100, 102), then
 *           pressed past the limit (103: nudge; 106: runs on; 110: restarts).
 *   status: bar hidden at 0; the piece enters at 101, changes state in place
 *           at 105 (width 44 -> 84), a refused gesture at 110 (nudge, sound).
 *   frame 200: five changes in one tick - level, status and reply holds end
 *           (three exits start), N3's P3 wait runs out (dropped), N2's hold
 *           ends -> N4 promoted (refusal nudge and sound, size roll).
 *   frame 207: the three exits land (three more changes in one tick).
 *   frame 305: N4's hold ends, the notice leaves; idle 312, quiet from 314. */
static const ScriptEv kWorst[] = {
    EV_BAR(0, 0),
    EV_VOL_SEED(0, 20),
    EV_NOTICE(14, 0x201, HUD_P2, 14, 120, 1, 0, 0),
    EV_NOTICE(15, 0x202, HUD_P2, 17, 160, 2, 5, 0),
    EV_NOTICE(20, 0x203, HUD_P3, 14, 100, 1, 0, 0),
    EV_POWER(62, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(65, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(68, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(71, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(74, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(77, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(80, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(83, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(86, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(89, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(92, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(95, 0, 18, HUD_SOUND_WRONG),
    EV_POWER(98, 0, 18, HUD_SOUND_WRONG),
    EV_VOL(100, 30, 1),
    EV_POWER(101, 0, 18, HUD_SOUND_WRONG),
    EV_LINK(101, 1, 0, 30, 0, 0),
    EV_VOL(102, 31, 1),
    EV_VOL(103, 31, 1),
    EV_LINK(105, 2, 0, 70, 0, 0),
    EV_VOL(106, 31, 1),
    EV_NOTICE(106, 0x204, HUD_P2, 20, 0, 1, HUD_SOUND_WRONG, -1),
    EV_VOL(110, 31, 1),
    EV_LINK(110, 2, 1, 70, 7, 1),
};

/* WORST6: the other way to stack changes into one tick - six at frame 200:
 * the level, status and reply holds end (three exits start), both waiting P3
 * notices time out (two drops) and the shown notice's hold ends (a fourth
 * exit). Before it the same busy mix: the level pill enters at 108 with the
 * spring kicked and a press past the limit at 110, the status piece enters at
 * 108 and changes state in place at 110, POWER taps 101-110. The exits land
 * at 207; quiet from 209. */
static const ScriptEv kWorst6[] = {
    EV_BAR(0, 0),
    EV_VOL_SEED(0, 20),
    EV_NOTICE(20, 0x301, HUD_P2, 45, 150, 1, 0, 0),
    EV_NOTICE(20, 0x302, HUD_P3, 14, 100, 1, 0, 0),
    EV_NOTICE(20, 0x303, HUD_P3, 14, 110, 2, 0, 0),
    EV_POWER(101, 0, 14, HUD_SOUND_WRONG),
    EV_POWER(104, 0, 14, HUD_SOUND_WRONG),
    EV_POWER(107, 0, 14, HUD_SOUND_WRONG),
    EV_VOL(108, 30, 1),
    EV_LINK(108, 1, 0, 30, 0, 0),
    EV_VOL(109, 31, 1),
    EV_POWER(110, 0, 14, HUD_SOUND_WRONG),
    EV_VOL(110, 31, 1),
    EV_LINK(110, 2, 0, 60, 0, 0),
};

typedef struct Scenario { const ScriptEv *ev; int nev, frames; } Scenario;
static const Scenario kScenarios[NSCEN] = {
    { kSingle, 0, 200 },                                        /* IDLE: nothing posted */
    { kSingle, (int)(sizeof kSingle / sizeof kSingle[0]), 130 },
    { kWorst, (int)(sizeof kWorst / sizeof kWorst[0]), MAXF },
    { kWorst6, (int)(sizeof kWorst6 / sizeof kWorst6[0]), 240 },
};

/* ---- What thumb_count.py and the host build read. Definitions, not
 * extern "C" (that would only declare them in C++); a global-namespace
 * variable's symbol is its plain name in C++ too. ---- */
volatile uint32_t g_scenario;                  /* scenario_begin()'s argument */
uint32_t g_frames[NSCEN];                      /* frames run per scenario */
uint32_t g_digest[NSCEN];                      /* running digest of every frame */
uint32_t g_frame_digest[NSCEN][MAXF];          /* each frame's digest */
volatile uint32_t g_done;                      /* 0x600D when every scenario ran */

static HudCore hud;

/* The measured call: hudTick() and nothing else. */
DRV_C DRV_NOINLINE const HudFrame *tick_once(uint32_t now) { return hudTick(&hud, now); }
/* hudPost(), counted separately for context. */
DRV_C DRV_NOINLINE void post_once(const HudEvent *e, uint32_t now) { hudPost(&hud, e, now); }
/* A marker the interpreter sees: the ticks that follow belong to scenario `id`. */
DRV_C DRV_NOINLINE void scenario_begin(uint32_t id) { g_scenario = id; }

/* ---- The digest: every field of every HudFrame, in order. ---- */
static uint32_t mix(uint32_t h, uint32_t v) {
    h ^= v;
    h *= 0x01000193u;
    return h ^ (h >> 13);
}
static uint32_t frame_digest(const HudFrame *fr) {
    uint32_t d = 0x811C9DC5u;
    int i;
    d = mix(d, fr == &hud.out);
    d = mix(d, fr->now);
    d = mix(d, fr->powerTaps);
    d = mix(d, fr->overflow);
    d = mix(d, fr->droppedP2);
    d = mix(d, fr->active);
    d = mix(d, fr->teardown);
    d = mix(d, fr->quiet);
    for (i = 0; i < HUD_LANES; ++i) {
        const HudLaneFrame *l = &fr->lane[i];
        d = mix(d, (uint32_t)(int32_t)l->pose);
        d = mix(d, (uint32_t)(int32_t)l->x);
        d = mix(d, (uint32_t)(int32_t)l->y);
        d = mix(d, (uint32_t)(int32_t)l->w);
        d = mix(d, (uint32_t)(int32_t)l->h);
        d = mix(d, (uint32_t)(int32_t)l->dx);
        d = mix(d, (uint32_t)(int32_t)l->dy);
        d = mix(d, l->sound);
        d = mix(d, l->prio);
        d = mix(d, l->changed);
        d = mix(d, l->axis);
        d = mix(d, (uint32_t)(int32_t)l->stepDir);
        d = mix(d, l->key);
        d = mix(d, l->value);
        d = mix(d, l->max);
        d = mix(d, l->age);
        d = mix(d, l->keyAge);
        d = mix(d, l->stepAge);
        d = mix(d, l->repeats);
        d = mix(d, (uint32_t)l->fill);
    }
    return d;
}

static void make_event(HudEvent *e, const ScriptEv *s) {
    hudEv(e, s->type);
    e->flags = s->flags; e->sign = s->sign; e->prio = s->prio;
    e->key = s->key; e->value = s->value; e->aux = s->aux;
    e->chars = s->chars; e->width = s->width; e->lines = s->lines; e->sound = s->sound;
}

/* hudInit at frame 0, then per frame: that frame's posts, then one tick. */
static void run_scenario(uint32_t id) {
    const Scenario *sc = &kScenarios[id];
    uint32_t d = 0x811C9DC5u;
    int f, k = 0;
    scenario_begin(id);
    hudInit(&hud, 0, HUD_OWNER_MENU, HUD_REPLY_CHANNEL);
    for (f = 0; f < sc->frames; ++f) {
        const HudFrame *fr;
        uint32_t fd;
        while (k < sc->nev && sc->ev[k].frame == f) {
            HudEvent e;
            make_event(&e, &sc->ev[k]);
            post_once(&e, (uint32_t)f);
            ++k;
        }
        fr = tick_once((uint32_t)f);
        fd = frame_digest(fr);
        g_frame_digest[id][f] = fd;
        d = mix(d, fd);
    }
    g_frames[id] = (uint32_t)sc->frames;
    g_digest[id] = d;
}

static void run_all(void) {
    uint32_t s;
    for (s = 0; s < NSCEN; ++s) run_scenario(s);
    g_done = 0x600D;
}

#if defined(HUD_ARM9_HOST)
#include <stdio.h>
int main(void) {
    int s, f;
    run_all();
    printf("hud-arm9-driver host digests\n");
    for (s = 0; s < NSCEN; ++s) {
        printf("scenario %d frames %u digest %08x\n", s, (unsigned)g_frames[s], (unsigned)g_digest[s]);
        for (f = 0; f < (int)g_frames[s]; ++f) printf("frame %d %d %08x\n", s, f, (unsigned)g_frame_digest[s][f]);
    }
    return g_done == 0x600D ? 0 : 1;
}
#else
/* Entry: thumb_count.py sets SP and PC here; BKPT 0xAB ends the run. */
DRV_C void _start(void) __attribute__((noreturn, used));
void _start(void) {
    run_all();
    for (;;) __asm__ volatile("bkpt #0xab");
}
#endif

#else /* HUD_ARM9_SELFTEST */
/*
 * ---- The interpreter's unit tests. ----
 * ARM build: every case runs real Thumb code and stores what it produced.
 * Host build: the same cases, with the expected values computed on the host
 * (C for everything; on an arm64 host the add/subtract flags also come from
 * the host CPU's own NZCV, and must agree with the C). thumb_count.py compares
 * the two record by record.
 *   1. ALU cases: one hand-written Thumb instruction per case (op_* below) on
 *      every pair of 20 operands, from 4 entry flag states; the result and
 *      all 14 condition codes, read back with conditional branches (which
 *      tests every branch condition, taken and not).
 *   2. Memory forms: every Thumb load/store addressing form (register
 *      offsets non-zero), sign extension, SP-relative, STMIA/LDMIA with
 *      write-back and LDMIA with its base in the list (no write-back),
 *      PUSH/POP, and PC-relative LDR and ADR from both a 4-aligned and a
 *      2-mod-4 address.
 *   3. Compiled C: loops, sign extension, signed and unsigned shifts,
 *      comparisons, 64-bit add/subtract/compare, multiply, recursion (BL and
 *      POP {pc}), calls through pointers (BLX), built with the same flags as
 *      the measured code.
 */

/* name, the Thumb instruction(s) under test (r0 = a, r1 = b, result in r0;
 * several instructions are separated by newlines: in a GAS macro argument a
 * semicolon would end the macro call itself) */
#define ST_OPS(X) \
    X(adds_rrr,   "adds r0, r0, r1") \
    X(subs_rrr,   "subs r0, r0, r1") \
    X(adds_i3_0,  "adds r0, r1, #0") \
    X(adds_i3_1,  "adds r0, r1, #1") \
    X(adds_i3_7,  "adds r0, r1, #7") \
    X(subs_i3_0,  "subs r0, r1, #0") \
    X(subs_i3_1,  "subs r0, r1, #1") \
    X(subs_i3_7,  "subs r0, r1, #7") \
    X(movs_i8_0,  "movs r0, #0") \
    X(movs_i8_200, "movs r0, #200") \
    X(cmp_i8_0,   "cmp r0, #0") \
    X(cmp_i8_1,   "cmp r0, #1") \
    X(cmp_i8_128, "cmp r0, #128") \
    X(cmp_i8_255, "cmp r0, #255") \
    X(adds_i8_0,  "adds r0, #0") \
    X(adds_i8_1,  "adds r0, #1") \
    X(adds_i8_255, "adds r0, #255") \
    X(subs_i8_0,  "subs r0, #0") \
    X(subs_i8_1,  "subs r0, #1") \
    X(subs_i8_255, "subs r0, #255") \
    X(movs_rr,    "movs r0, r1") \
    X(lsls_i1,    "lsls r0, r1, #1") \
    X(lsls_i4,    "lsls r0, r1, #4") \
    X(lsls_i31,   "lsls r0, r1, #31") \
    X(lsrs_i1,    "lsrs r0, r1, #1") \
    X(lsrs_i4,    "lsrs r0, r1, #4") \
    X(lsrs_i31,   "lsrs r0, r1, #31") \
    X(lsrs_i32,   "lsrs r0, r1, #32") \
    X(asrs_i1,    "asrs r0, r1, #1") \
    X(asrs_i4,    "asrs r0, r1, #4") \
    X(asrs_i31,   "asrs r0, r1, #31") \
    X(asrs_i32,   "asrs r0, r1, #32") \
    X(ands,       "ands r0, r1") \
    X(eors,       "eors r0, r1") \
    X(lsls_r,     "lsls r0, r1") \
    X(lsrs_r,     "lsrs r0, r1") \
    X(asrs_r,     "asrs r0, r1") \
    X(adcs,       "adcs r0, r1") \
    X(sbcs,       "sbcs r0, r1") \
    X(rors,       "rors r0, r1") \
    X(tst,        "tst r0, r1") \
    X(negs,       "negs r0, r1") \
    X(cmp_rr,     "cmp r0, r1") \
    X(cmn,        "cmn r0, r1") \
    X(orrs,       "orrs r0, r1") \
    X(muls,       "muls r0, r1, r0") \
    X(bics,       "bics r0, r1") \
    X(mvns,       "mvns r0, r1") \
    X(cmp_hi_n,   "mov ip, r0\n cmp ip, r1") \
    X(cmp_hi_m,   "mov ip, r1\n cmp r0, ip") \
    X(add_hi_m,   "mov ip, r1\n add r0, ip") \
    X(add_hi_d,   "mov ip, r0\n add ip, r1\n mov r0, ip") \
    X(mov_hi,     "mov ip, r1\n mov r0, ip")

#define ST_ENUM(name, body) ST_##name,
enum { ST_OPS(ST_ENUM) ST_NOPS };
#undef ST_ENUM

/* Operands: the carry, overflow and shift-amount edges. */
static const uint32_t kStVal[] = {
    0u, 1u, 2u, 16u, 31u, 32u, 33u, 0x7Fu, 0x80u, 0xFFu, 0x100u, 0x120u,
    0x8000u, 0x7FFFFFFFu, 0x80000000u, 0x80000001u, 0xFFFFFFFEu, 0xFFFFFFFFu,
    0x12345678u, 0xEDCBA987u,
};
#define ST_NVAL ((int)(sizeof kStVal / sizeof kStVal[0]))
/* Entry flags: "adds x, x, y" of these pairs sets NZCV = 0100, 1001, 0110, 0111. */
static const uint32_t kStSetup[4][2] = {
    { 0u, 0u }, { 0x7FFFFFFFu, 1u }, { 0xFFFFFFFFu, 1u }, { 0x80000000u, 0x80000000u },
};
#define ST_ALU_MAX (ST_NOPS * ST_NVAL * ST_NVAL)
#define ST_MEM_N 28
#define ST_C_MAX 160

/* What thumb_count.py reads (ARM) and the host prints: per ALU case
 * {op, a, b, setup, result, condition mask}. */
uint32_t g_st_alu[ST_ALU_MAX][6];
uint32_t g_st_alu_n;
uint32_t g_st_mem[ST_MEM_N];
uint32_t g_st_c[ST_C_MAX];
uint32_t g_st_c_n;
volatile uint32_t g_done;

#if !defined(HUD_ARM9_HOST)
/* ---- ARM: the cases as Thumb code. The condition mask is built with the
 * flag-preserving hi-register ADD only: r8 doubles, then gains r9 (= 1) when
 * the condition holds, for EQ NE CS CC MI PL VS VC HI LS GE LT GT LE in turn
 * (EQ ends up in bit 13). */
__asm__(
"   .pushsection .text.st_ops, \"ax\", %progbits\n"
"   .syntax unified\n"
"   .thumb\n"
"   .macro ST_CAPT inv\n"
"   add r8, r8\n"
"   b\\inv 1f\n"
"   add r8, r9\n"
"1:\n"
"   .endm\n"
"   .macro ST_CAPTURE\n"
"   ST_CAPT ne\n   ST_CAPT eq\n   ST_CAPT cc\n   ST_CAPT cs\n   ST_CAPT pl\n   ST_CAPT mi\n   ST_CAPT vc\n"
"   ST_CAPT vs\n   ST_CAPT ls\n   ST_CAPT hi\n   ST_CAPT lt\n   ST_CAPT ge\n   ST_CAPT le\n   ST_CAPT gt\n"
"   .endm\n"
/* void op_x(uint32_t io[6]): io[0] a, io[1] b, io[2] + io[3] set the entry flags;
 * io[4] result, io[5] condition mask. ST_PRE, the instruction(s), ST_POST. */
"   .macro ST_PRE name\n"
"   .global \\name\n"
"   .type \\name, %function\n"
"   .p2align 1\n"
"   .thumb_func\n"
"\\name:\n"
"   push {r4, r5, r6, r7, lr}\n"
"   mov r4, r8\n"
"   mov r5, r9\n"
"   push {r4, r5}\n"
"   movs r7, r0\n"
"   movs r2, #1\n"
"   mov r9, r2\n"
"   movs r2, #0\n"
"   mov r8, r2\n"
"   ldr r0, [r7, #0]\n"
"   ldr r1, [r7, #4]\n"
"   ldr r2, [r7, #8]\n"
"   ldr r3, [r7, #12]\n"
"   adds r2, r2, r3\n"
"   .endm\n"
"   .macro ST_POST name\n"
"   ST_CAPTURE\n"
"   str r0, [r7, #16]\n"
"   mov r0, r8\n"
"   str r0, [r7, #20]\n"
"   pop {r4, r5}\n"
"   mov r8, r4\n"
"   mov r9, r5\n"
"   pop {r4, r5, r6, r7, pc}\n"
"   .size \\name, . - \\name\n"
"   .endm\n"
#define ST_ASM(name, body) "   ST_PRE op_" #name "\n   " body "\n   ST_POST op_" #name "\n"
ST_OPS(ST_ASM)
#undef ST_ASM
/* void st_mem_forms(uint32_t *buf (16 words, zero), uint32_t *out) */
"   .global st_mem_forms\n"
"   .type st_mem_forms, %function\n"
"   .p2align 2\n"
"   .thumb_func\n"
"st_mem_forms:\n"
"   push {r4, r5, r6, r7, lr}\n"
"   sub sp, #16\n"
"   movs r4, r0\n"
"   movs r5, r1\n"
"   ldr r2, =0x80FF7F01\n"
"   str r2, [r4, #0]\n"
"   ldrb r3, [r4, #0]\n"
"   str r3, [r5, #0]\n"
"   ldrb r3, [r4, #3]\n"
"   str r3, [r5, #4]\n"
"   ldrh r3, [r4, #2]\n"
"   str r3, [r5, #8]\n"
"   movs r6, #2\n"
"   ldrsb r3, [r4, r6]\n"
"   str r3, [r5, #12]\n"
"   movs r6, #3\n"
"   ldrsb r3, [r4, r6]\n"
"   str r3, [r5, #16]\n"
"   movs r6, #1\n"
"   ldrsb r3, [r4, r6]\n"
"   str r3, [r5, #20]\n"
"   movs r6, #2\n"
"   ldrsh r3, [r4, r6]\n"
"   str r3, [r5, #24]\n"
"   movs r6, #0\n"
"   ldrsh r3, [r4, r6]\n"
"   str r3, [r5, #28]\n"
"   movs r6, #2\n"
"   ldrh r3, [r4, r6]\n"
"   str r3, [r5, #32]\n"
"   movs r6, #3\n"
"   ldrb r3, [r4, r6]\n"
"   str r3, [r5, #36]\n"
"   movs r6, #4\n"
"   str r2, [r4, r6]\n"
"   movs r3, #0xAB\n"
"   movs r6, #5\n"
"   strb r3, [r4, r6]\n"
"   ldr r3, [r4, #4]\n"
"   str r3, [r5, #40]\n"
"   ldr r3, =0x1234CDEF\n"
"   movs r6, #6\n"
"   strh r3, [r4, r6]\n"
"   movs r6, #4\n"
"   ldr r3, [r4, r6]\n"
"   str r3, [r5, #44]\n"
"   movs r3, #0x5A\n"
"   strb r3, [r4, #9]\n"
"   ldr r3, =0xBEEF\n"
"   strh r3, [r4, #10]\n"
"   ldr r3, [r4, #8]\n"
"   str r3, [r5, #48]\n"
"   str r2, [sp, #0]\n"
"   ldr r3, =0x0BADF00D\n"
"   str r3, [sp, #12]\n"
"   ldr r3, [sp, #0]\n"
"   str r3, [r5, #52]\n"
"   ldr r3, [sp, #12]\n"
"   str r3, [r5, #56]\n"
"   add r3, sp, #12\n"
"   ldr r3, [r3, #0]\n"
"   str r3, [r5, #60]\n"
"   movs r6, r4\n"
"   adds r6, #16\n"
"   movs r0, #1\n"
"   movs r1, #2\n"
"   movs r2, #3\n"
"   stmia r6!, {r0, r1, r2}\n"
"   movs r3, r6\n"
"   subs r3, r3, r4\n"
"   str r3, [r5, #64]\n"
"   subs r6, #12\n"
"   ldmia r6!, {r0, r1, r2}\n"
"   lsls r1, r1, #8\n"
"   lsls r2, r2, #16\n"
"   orrs r0, r1\n"
"   orrs r0, r2\n"
"   str r0, [r5, #68]\n"
"   subs r6, r6, r4\n"
"   str r6, [r5, #72]\n"
"   movs r0, #7\n"
"   movs r1, #8\n"
"   movs r2, #9\n"
"   push {r0, r1, r2}\n"
"   movs r0, #0\n"
"   movs r1, #0\n"
"   movs r2, #0\n"
"   pop {r0, r1, r2}\n"
"   lsls r1, r1, #8\n"
"   lsls r2, r2, #16\n"
"   orrs r0, r1\n"
"   orrs r0, r2\n"
"   str r0, [r5, #76]\n"
"   movs r6, r4\n"
"   adds r6, #16\n"
"   ldmia r6, {r0, r6}\n"            /* base in the list: no write-back, r6 = buf[5] */
"   lsls r6, r6, #4\n"
"   orrs r0, r6\n"
"   str r0, [r5, #80]\n"
"   add sp, #16\n"
"   pop {r4, r5, r6, r7, pc}\n"
"   .ltorg\n"
"   .size st_mem_forms, . - st_mem_forms\n"
/* void st_lit_align(uint32_t *out): LDR literal and ADR from a 2-mod-4 and a
 * 4-aligned address (the base is the PC + 4 rounded down to a word). */
"   .global st_lit_align\n"
"   .type st_lit_align, %function\n"
"   .p2align 2\n"
"   .thumb_func\n"
"st_lit_align:\n"
"   push {r4, r5, r6, lr}\n"          /* +0  (4-aligned)  */
"   ldr r1, .Lst_k1\n"                /* +2  (2 mod 4)    */
"   ldr r2, .Lst_k2\n"                /* +4  (4-aligned)  */
"   str r1, [r0, #0]\n"
"   str r2, [r0, #4]\n"
"   adr r3, .Lst_k1\n"                /* +10 (2 mod 4)    */
"   adr r4, .Lst_k2\n"                /* +12 (4-aligned)  */
"   ldr r5, .Lst_k1a\n"
"   subs r3, r3, r5\n"
"   str r3, [r0, #8]\n"
"   ldr r5, .Lst_k2a\n"
"   subs r4, r4, r5\n"
"   str r4, [r0, #12]\n"
"   pop {r4, r5, r6, pc}\n"
"   .p2align 2\n"
".Lst_k1: .word 0x11223344\n"
".Lst_k2: .word 0x55667788\n"
".Lst_k1a: .word .Lst_k1\n"
".Lst_k2a: .word .Lst_k2\n"
"   .size st_lit_align, . - st_lit_align\n"
"   .popsection\n"
);
#define ST_DECL(name, body) DRV_C void op_##name(uint32_t *io);
ST_OPS(ST_DECL)
#undef ST_DECL
DRV_C void st_mem_forms(uint32_t *buf, uint32_t *out);
DRV_C void st_lit_align(uint32_t *out);
typedef void (*StOpFn)(uint32_t *io);
#define ST_PTR(name, body) op_##name,
static StOpFn const kStOps[ST_NOPS] = { ST_OPS(ST_PTR) };
#undef ST_PTR

static void st_run_op(int op, uint32_t *io) { kStOps[op](io); }

static void st_run_mem(void) {
    static uint32_t buf[16];
    int i;
    for (i = 0; i < 16; ++i) ((volatile uint32_t *)buf)[i] = 0;
    st_mem_forms(buf, g_st_mem);
    st_lit_align(g_st_mem + 24);
}

#else /* HUD_ARM9_HOST */
/* ---- Host: the expected value of every case. ---- */
#include <stdio.h>
#include <stdlib.h>

typedef struct StFl { uint32_t n, z, c, v; } StFl;

/* a + b + carry, with the flags as ARM defines them. */
static StFl st_add(uint32_t a, uint32_t b, uint32_t cin, uint32_t *res) {
    const uint64_t r = (uint64_t)a + b + cin;
    const uint32_t x = (uint32_t)r;
    StFl f;
    f.n = x >> 31; f.z = x == 0; f.c = (uint32_t)(r >> 32); f.v = ((a ^ x) & (b ^ x)) >> 31;
    *res = x;
    return f;
}
/* a - b - !carry = a + ~b + carry. */
static StFl st_sub(uint32_t a, uint32_t b, uint32_t cin, uint32_t *res) { return st_add(a, ~b, cin, res); }

#if defined(__aarch64__)
/* The host CPU's own flags for the same operations: an oracle independent of
 * the C above (AArch64 ADCS/SBCS set NZCV exactly as AArch32 does). */
static int st_hw_checks;
static void st_hw_check(StFl f, uint32_t res, uint32_t a, uint32_t b, uint32_t cin, int sub) {
    uint64_t nzcv_in = (uint64_t)cin << 29, nzcv;
    uint32_t r;
    if (sub)
        __asm__ volatile("msr nzcv, %2\n\tsbcs %w0, %w3, %w4\n\tmrs %1, nzcv" : "=&r"(r), "=&r"(nzcv) : "r"(nzcv_in), "r"(a), "r"(b) : "cc");
    else
        __asm__ volatile("msr nzcv, %2\n\tadcs %w0, %w3, %w4\n\tmrs %1, nzcv" : "=&r"(r), "=&r"(nzcv) : "r"(nzcv_in), "r"(a), "r"(b) : "cc");
    ++st_hw_checks;
    if (r != res || ((nzcv >> 31) & 1) != f.n || ((nzcv >> 30) & 1) != f.z || ((nzcv >> 29) & 1) != f.c || ((nzcv >> 28) & 1) != f.v) {
        fprintf(stderr, "host C flag model disagrees with the host CPU: %s %08x %08x c%u\n", sub ? "sbcs" : "adcs", a, b, cin);
        exit(3);
    }
}
#define ST_HW(f, res, a, b, cin, sub) st_hw_check(f, res, a, b, cin, sub)
#else
#define ST_HW(f, res, a, b, cin, sub) ((void)0)
#endif

static StFl st_addf(uint32_t a, uint32_t b, uint32_t cin, uint32_t *res) {
    const StFl f = st_add(a, b, cin, res);
    ST_HW(f, *res, a, b, cin, 0);
    return f;
}
static StFl st_subf(uint32_t a, uint32_t b, uint32_t cin, uint32_t *res) {
    const StFl f = st_sub(a, b, cin, res);
    ST_HW(f, *res, a, b, cin, 1);
    return f;
}
static void st_nz(StFl *f, uint32_t x) { f->n = x >> 31; f->z = x == 0; }

/* Shift by an immediate (1..32) or by a register's bottom byte. */
static uint32_t st_lsl(uint32_t v, uint32_t n, StFl *f) {
    if (n == 0) return v;
    if (n < 32) { f->c = (v >> (32 - n)) & 1; return v << n; }
    f->c = n == 32 ? (v & 1) : 0;
    return 0;
}
static uint32_t st_lsr(uint32_t v, uint32_t n, StFl *f) {
    if (n == 0) return v;
    if (n < 32) { f->c = (v >> (n - 1)) & 1; return v >> n; }
    f->c = n == 32 ? (v >> 31) : 0;
    return 0;
}
static uint32_t st_asr(uint32_t v, uint32_t n, StFl *f) {
    const uint32_t fill = (v & 0x80000000u) ? 0xFFFFFFFFu : 0u;
    if (n == 0) return v;
    if (n < 32) { f->c = (v >> (n - 1)) & 1; return (v >> n) | (fill << (32 - n)); }
    f->c = v >> 31;
    return fill;
}
static uint32_t st_ror(uint32_t v, uint32_t amount, StFl *f) {
    const uint32_t n = amount & 31;
    if (amount == 0) return v;
    if (n == 0) { f->c = v >> 31; return v; }
    f->c = (v >> (n - 1)) & 1;
    return (v >> n) | (v << (32 - n));
}

static uint32_t st_mask(StFl f) {
    const int c[14] = {
        (int)f.z, !f.z, (int)f.c, !f.c, (int)f.n, !f.n, (int)f.v, !f.v,
        f.c && !f.z, !f.c || f.z, f.n == f.v, f.n != f.v, !f.z && f.n == f.v, f.z || f.n != f.v,
    };
    uint32_t m = 0;
    int i;
    for (i = 0; i < 14; ++i) m = (m << 1) | (uint32_t)(c[i] != 0);
    return m;
}

static void st_run_op(int op, uint32_t *io) {
    const uint32_t a = io[0], b = io[1];
    uint32_t r = a, t;
    StFl f = st_addf(io[2], io[3], 0, &t);          /* the entry flags */
    switch (op) {
    case ST_adds_rrr:   f = st_addf(a, b, 0, &r); break;
    case ST_subs_rrr:   f = st_subf(a, b, 1, &r); break;
    case ST_adds_i3_0:  f = st_addf(b, 0, 0, &r); break;
    case ST_adds_i3_1:  f = st_addf(b, 1, 0, &r); break;
    case ST_adds_i3_7:  f = st_addf(b, 7, 0, &r); break;
    case ST_subs_i3_0:  f = st_subf(b, 0, 1, &r); break;
    case ST_subs_i3_1:  f = st_subf(b, 1, 1, &r); break;
    case ST_subs_i3_7:  f = st_subf(b, 7, 1, &r); break;
    case ST_movs_i8_0:  r = 0; st_nz(&f, r); break;
    case ST_movs_i8_200: r = 200; st_nz(&f, r); break;
    case ST_cmp_i8_0:   f = st_subf(a, 0, 1, &t); break;
    case ST_cmp_i8_1:   f = st_subf(a, 1, 1, &t); break;
    case ST_cmp_i8_128: f = st_subf(a, 128, 1, &t); break;
    case ST_cmp_i8_255: f = st_subf(a, 255, 1, &t); break;
    case ST_adds_i8_0:  f = st_addf(a, 0, 0, &r); break;
    case ST_adds_i8_1:  f = st_addf(a, 1, 0, &r); break;
    case ST_adds_i8_255: f = st_addf(a, 255, 0, &r); break;
    case ST_subs_i8_0:  f = st_subf(a, 0, 1, &r); break;
    case ST_subs_i8_1:  f = st_subf(a, 1, 1, &r); break;
    case ST_subs_i8_255: f = st_subf(a, 255, 1, &r); break;
    case ST_movs_rr:    r = b; st_nz(&f, r); break;
    case ST_lsls_i1:    r = st_lsl(b, 1, &f); st_nz(&f, r); break;
    case ST_lsls_i4:    r = st_lsl(b, 4, &f); st_nz(&f, r); break;
    case ST_lsls_i31:   r = st_lsl(b, 31, &f); st_nz(&f, r); break;
    case ST_lsrs_i1:    r = st_lsr(b, 1, &f); st_nz(&f, r); break;
    case ST_lsrs_i4:    r = st_lsr(b, 4, &f); st_nz(&f, r); break;
    case ST_lsrs_i31:   r = st_lsr(b, 31, &f); st_nz(&f, r); break;
    case ST_lsrs_i32:   r = st_lsr(b, 32, &f); st_nz(&f, r); break;
    case ST_asrs_i1:    r = st_asr(b, 1, &f); st_nz(&f, r); break;
    case ST_asrs_i4:    r = st_asr(b, 4, &f); st_nz(&f, r); break;
    case ST_asrs_i31:   r = st_asr(b, 31, &f); st_nz(&f, r); break;
    case ST_asrs_i32:   r = st_asr(b, 32, &f); st_nz(&f, r); break;
    case ST_ands:       r = a & b; st_nz(&f, r); break;
    case ST_eors:       r = a ^ b; st_nz(&f, r); break;
    case ST_lsls_r:     r = st_lsl(a, b & 0xFF, &f); st_nz(&f, r); break;
    case ST_lsrs_r:     r = st_lsr(a, b & 0xFF, &f); st_nz(&f, r); break;
    case ST_asrs_r:     r = st_asr(a, b & 0xFF, &f); st_nz(&f, r); break;
    case ST_adcs:       f = st_addf(a, b, f.c, &r); break;
    case ST_sbcs:       f = st_subf(a, b, f.c, &r); break;
    case ST_rors:       r = st_ror(a, b & 0xFF, &f); st_nz(&f, r); break;
    case ST_tst:        st_nz(&f, a & b); break;
    case ST_negs:       f = st_subf(0, b, 1, &r); break;
    case ST_cmp_rr:     f = st_subf(a, b, 1, &t); break;
    case ST_cmn:        f = st_addf(a, b, 0, &t); break;
    case ST_orrs:       r = a | b; st_nz(&f, r); break;
    case ST_muls:       r = a * b; st_nz(&f, r); break;   /* ARMv5: C and V unchanged */
    case ST_bics:       r = a & ~b; st_nz(&f, r); break;
    case ST_mvns:       r = ~b; st_nz(&f, r); break;
    case ST_cmp_hi_n:   f = st_subf(a, b, 1, &t); break;
    case ST_cmp_hi_m:   f = st_subf(a, b, 1, &t); break;
    case ST_add_hi_m:   r = a + b; break;                 /* hi-register ADD/MOV: flags unchanged */
    case ST_add_hi_d:   r = a + b; break;
    case ST_mov_hi:     r = b; break;
    default: fprintf(stderr, "unknown op %d\n", op); exit(2);
    }
    io[4] = r;
    io[5] = st_mask(f);
}

static void st_put(uint8_t *m, int o, uint32_t v, int n) { int i; for (i = 0; i < n; ++i) m[o + i] = (uint8_t)(v >> (8 * i)); }
static uint32_t st_get(const uint8_t *m, int o, int n) { uint32_t v = 0; int i; for (i = n - 1; i >= 0; --i) v = (v << 8) | m[o + i]; return v; }
static uint32_t st_sx(uint32_t v, int bits) { return (v ^ (1u << (bits - 1))) - (1u << (bits - 1)); }

/* The same sequence as st_mem_forms and st_lit_align, on a byte array. */
static void st_run_mem(void) {
    uint8_t buf[64];
    const uint32_t w = 0x80FF7F01u;
    uint32_t *o = g_st_mem;
    int i;
    for (i = 0; i < 64; ++i) buf[i] = 0;
    st_put(buf, 0, w, 4);
    o[0] = buf[0]; o[1] = buf[3]; o[2] = st_get(buf, 2, 2);
    o[3] = st_sx(buf[2], 8); o[4] = st_sx(buf[3], 8); o[5] = st_sx(buf[1], 8);
    o[6] = st_sx(st_get(buf, 2, 2), 16); o[7] = st_sx(st_get(buf, 0, 2), 16);
    o[8] = st_get(buf, 2, 2); o[9] = buf[3];
    st_put(buf, 4, w, 4); buf[5] = 0xAB; o[10] = st_get(buf, 4, 4);
    st_put(buf, 6, 0x1234CDEFu, 2); o[11] = st_get(buf, 4, 4);
    buf[9] = 0x5A; st_put(buf, 10, 0xBEEFu, 2); o[12] = st_get(buf, 8, 4);
    o[13] = w; o[14] = 0x0BADF00Du; o[15] = 0x0BADF00Du;
    o[16] = 28; o[17] = 0x030201u; o[18] = 28; o[19] = 0x090807u;
    o[20] = 1u | (2u << 4);                        /* ldmia r6, {r0, r6} of buf[4], buf[5] = 1, 2 */
    o[21] = 0; o[22] = 0; o[23] = 0;               /* unused */
    o[24] = 0x11223344u; o[25] = 0x55667788u; o[26] = 0; o[27] = 0;
}
#endif /* HUD_ARM9_HOST */

/* ---- 3. Compiled C, the same on both sides. No switch, no divide, no
 * struct copy, no 64-bit multiply or variable 64-bit shift (library calls),
 * and every argument computed before the call (argument order is unspecified). */
static uint32_t st_lcg = 12345u;
static uint32_t st_rand(void) { st_lcg = st_lcg * 1103515245u + 12345u; return st_lcg ^ (st_lcg >> 15); }

typedef struct StRec { int8_t s8; uint8_t u8; int16_t s16; uint16_t u16; int32_t s32; } StRec;
static StRec st_recs[24];
static int8_t st_tab8[32];
static int16_t st_tab16[32];

DRV_NOINLINE static void ct_fill(void) {
    int i;
    for (i = 0; i < 24; ++i) {
        const uint32_t r = st_rand();
        st_recs[i].s8 = (int8_t)r; st_recs[i].u8 = (uint8_t)(r >> 8); st_recs[i].s16 = (int16_t)(r >> 3);
        st_recs[i].u16 = (uint16_t)(r >> 11); st_recs[i].s32 = (int32_t)r;
    }
    for (i = 0; i < 32; ++i) { const uint32_t r = st_rand(); st_tab8[i] = (int8_t)(r >> 4); st_tab16[i] = (int16_t)(r >> 9); }
}
DRV_NOINLINE static uint32_t ct_sum_signed(int n) {
    int32_t s = 0;
    int i;
    for (i = 0; i < n; ++i) s += st_recs[i].s8 * 3 - st_recs[i].s16 + (st_recs[i].s32 >> 7);
    return (uint32_t)s;
}
DRV_NOINLINE static uint32_t ct_sum_unsigned(int n) {
    uint32_t s = 0;
    int i;
    for (i = 0; i < n; ++i) s = s * 31u + st_recs[i].u8 + ((uint32_t)st_recs[i].u16 << 5) + ((uint32_t)st_recs[i].s32 >> 9);
    return s;
}
DRV_NOINLINE static uint32_t ct_index(uint32_t seed) {   /* register-offset signed loads */
    int32_t s = 0;
    uint32_t i, k = seed;
    for (i = 0; i < 40; ++i) { k = k * 69069u + 1u; s += st_tab8[k >> 27] - st_tab16[(k >> 22) & 31]; }
    return (uint32_t)s;
}
DRV_NOINLINE static uint32_t ct_shift(uint32_t x, uint32_t k) {   /* k in 0..31 */
    const int32_t sx = (int32_t)x;
    return (uint32_t)(sx >> k) ^ ((x >> k) * 3u) ^ (x << k) ^ (uint32_t)(sx >> (31u - k));
}
DRV_NOINLINE static uint32_t ct_cmp(int32_t a, int32_t b) {
    const uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
    uint32_t m = 0;
    if (a < b) m |= 1u;
    if (a <= b) m |= 2u;
    if (a > b) m |= 4u;
    if (a >= b) m |= 8u;
    if (ua < ub) m |= 16u;
    if (ua <= ub) m |= 32u;
    if (ua > ub) m |= 64u;
    if (ua >= ub) m |= 128u;
    if (a == b) m |= 256u;
    if (a != b) m |= 512u;
    if (a < 0) m |= 1024u;
    return m;
}
DRV_NOINLINE static uint32_t ct_64(uint32_t a, uint32_t b) {
    const uint64_t x = ((uint64_t)a << 32) | b, y = ((uint64_t)b << 29) ^ a;
    const uint64_t s = x + y, d = x - y;
    uint32_t r = (uint32_t)(s >> 32) ^ (uint32_t)s ^ (uint32_t)(d >> 7) ^ (uint32_t)(d >> 40);
    if (x < y) r ^= 0x5A5A5A5Au;
    if ((int64_t)x < (int64_t)y) r += 7u;
    return r;
}
DRV_NOINLINE static uint32_t ct_mul(uint32_t a, uint32_t b) { return a * b + (a * 0x9E3779B1u) - (b * 7u); }
DRV_NOINLINE static uint32_t ct_fib(uint32_t n) { return n < 2u ? n : ct_fib(n - 1u) + ct_fib(n - 2u); }
static uint32_t ct_f1(uint32_t x) { return x * 5u + 1u; }
static uint32_t ct_f2(uint32_t x) { return x ^ (x >> 3); }
static uint32_t ct_f3(uint32_t x) { return (x << 7) | (x >> 25); }
typedef uint32_t (*CtFn)(uint32_t);
static CtFn volatile ct_fns[3] = { ct_f1, ct_f2, ct_f3 };
DRV_NOINLINE static uint32_t ct_calls(uint32_t x) {   /* calls through a pointer: BLX */
    uint32_t i, j = 0, r = x;
    for (i = 0; i < 9; ++i) { r = ct_fns[j](r) + i; j = j == 2u ? 0u : j + 1u; }
    return r;
}

static void st_compiled(void) {
    uint32_t k = 0, i, j = 3;
    ct_fill();
    g_st_c[k++] = ct_sum_signed(24);
    g_st_c[k++] = ct_sum_unsigned(24);
    g_st_c[k++] = ct_index(7u);
    for (i = 0; i < 32; ++i) { const uint32_t x = st_rand(); g_st_c[k++] = ct_shift(x, i); }
    for (i = 0; i < (uint32_t)ST_NVAL; ++i) {
        const uint32_t a = kStVal[i], b = kStVal[j];
        g_st_c[k++] = ct_cmp((int32_t)a, (int32_t)b);
        g_st_c[k++] = ct_cmp((int32_t)a, (int32_t)a);
        j += 7u;                                   /* j = (7i + 3) mod n, without a divide */
        if (j >= (uint32_t)ST_NVAL) j -= (uint32_t)ST_NVAL;
    }
    for (i = 0; i < 16; ++i) { const uint32_t a = st_rand(), b = st_rand(); g_st_c[k++] = ct_64(a, b); }
    for (i = 0; i < 16; ++i) { const uint32_t a = st_rand(), b = st_rand(); g_st_c[k++] = ct_mul(a, b); }
    g_st_c[k++] = ct_fib(15u);
    g_st_c[k++] = ct_calls(0x1234u);
    g_st_c_n = k;
}

static void st_run_all(void) {
    uint32_t io[6], n = 0;
    int op, i, j;
    for (op = 0; op < ST_NOPS; ++op)
        for (i = 0; i < ST_NVAL; ++i)
            for (j = 0; j < ST_NVAL; ++j) {
                const int s = (i + j + op) & 3;
                io[0] = kStVal[i]; io[1] = kStVal[j]; io[2] = kStSetup[s][0]; io[3] = kStSetup[s][1];
                io[4] = 0xDEADDEADu; io[5] = 0xDEADDEADu;
                st_run_op(op, io);
                g_st_alu[n][0] = (uint32_t)op; g_st_alu[n][1] = io[0]; g_st_alu[n][2] = io[1];
                g_st_alu[n][3] = (uint32_t)s; g_st_alu[n][4] = io[4]; g_st_alu[n][5] = io[5];
                ++n;
            }
    g_st_alu_n = n;
    st_run_mem();
    st_compiled();
    g_done = 0x600D;
}

#if defined(HUD_ARM9_HOST)
int main(void) {
    uint32_t i;
    st_run_all();
    printf("hud-arm9-driver host selftest\n");
    for (i = 0; i < g_st_alu_n; ++i)
        printf("alu %u %u %08x %08x %u %08x %04x\n", (unsigned)i, (unsigned)g_st_alu[i][0], (unsigned)g_st_alu[i][1],
               (unsigned)g_st_alu[i][2], (unsigned)g_st_alu[i][3], (unsigned)g_st_alu[i][4], (unsigned)g_st_alu[i][5]);
    for (i = 0; i < ST_MEM_N; ++i) printf("mem %u %08x\n", (unsigned)i, (unsigned)g_st_mem[i]);
    for (i = 0; i < g_st_c_n; ++i) printf("c %u %08x\n", (unsigned)i, (unsigned)g_st_c[i]);
#if defined(__aarch64__)
    printf("oracle arm64-nzcv checks %d\n", st_hw_checks);
#else
    printf("oracle c-only\n");
#endif
    return 0;
}
#else
DRV_C void _start(void) __attribute__((noreturn, used));
void _start(void) {
    st_run_all();
    for (;;) __asm__ volatile("bkpt #0xab");
}
#endif

#endif /* HUD_ARM9_SELFTEST */
