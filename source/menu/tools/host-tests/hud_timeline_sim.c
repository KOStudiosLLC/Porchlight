/*
 * hud_timeline_sim.c - drives hudCore.h from a scenario script and prints one
 * line per frame (HUD-SYSTEM-SPEC.md section 6.1). hud_timeline_test.py builds
 * it as C11 and as C++17 (and against Home's generated copy of the header),
 * runs the scenarios, and checks the properties on the printed frames.
 *
 * The menu's split is modelled as it will run: the VBlank interrupt calls
 * hudTick() every frame; the main loop posts (and composes content) only on
 * frames it runs, and a `stall` removes main-loop frames. Interrupt-side
 * sources (volume, lid, the fade) keep flowing during a stall. With --home the
 * same script runs on Home's scanline clock instead: the resident ticks only
 * when its loop comes round, at irregular times.
 *
 *   hud_timeline_sim [--no-stall] [--home SEED] [--home-observed] < script
 *   hud_timeline_sim --selftest
 *
 * Script: one item per line; '#' starts a comment.
 *   route channel|notice      owner menu|home      end <frame>
 *   stall <frame> <frames>
 *   <frame> irq|loop <event> [name=value ...]
 * Events: volume <v> [max= press= quiet=1] | brightness <v> [...]
 *   | link <status> [gesture= width= sound= refusal=]
 *   | notice <key> [prio= chars= width= lines= sound= refusal=]
 *   | power [key= chars= sound=] | key | bar 0|1 | lid 0|1 | dim <0..16>
 *   | fadeout <frames> | fadein <frames> | launch | owner none|menu|home
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef HUD_SIM_HEADER
#include HUD_SIM_HEADER
#else
#include "common/hudCore.h"
#endif
#include "navFooterInk.h"

#define MAXEV 8192
enum { SRC_IRQ = 0, SRC_LOOP = 1 };
typedef struct SimEv { int frame, src, done; HudEvent ev; } SimEv;
static SimEv evs[MAXEV];
static int nev;
static int stallAt[256], stallLen[256], nstall;
static int endFrame = 300, route = HUD_REPLY_CHANNEL, owner = HUD_OWNER_MENU;
static int noStall = 0, homeClock = 0, homeObserved = 0;
static unsigned homeSeed = 1;
static HudCore hud;

static int fail(const char *what, int line) {
    fprintf(stderr, "script line %d: %s\n", line, what);
    exit(2);
}
static int argval(char **tok, int ntok, const char *name, int dflt) {
    int i;
    const size_t n = strlen(name);
    for (i = 0; i < ntok; ++i)
        if (!strncmp(tok[i], name, n) && tok[i][n] == '=') return (int)strtol(tok[i] + n + 1, 0, 10);
    return dflt;
}
static SimEv *add(int frame, int src, int line) {
    if (nev >= MAXEV) fail("too many events", line);
    evs[nev].frame = frame; evs[nev].src = src; evs[nev].done = 0;
    hudEv(&evs[nev].ev, HUD_EV_NONE);
    return &evs[nev++];
}
static int dimNow = 0;   /* the fade level the script has reached, for fadeout/fadein ramps */

static void parse(void) {
    char buf[512];
    int line = 0;
    while (fgets(buf, sizeof buf, stdin)) {
        char *tok[32], *p, *hash;
        int ntok = 0, frame, src;
        ++line;
        hash = strchr(buf, '#');
        if (hash) *hash = 0;
        for (p = strtok(buf, " \t\r\n"); p && ntok < 32; p = strtok(0, " \t\r\n")) tok[ntok++] = p;
        if (!ntok) continue;
        if (!strcmp(tok[0], "route")) { route = ntok > 1 && !strcmp(tok[1], "notice") ? HUD_REPLY_NOTICE : HUD_REPLY_CHANNEL; continue; }
        if (!strcmp(tok[0], "owner")) { owner = ntok > 1 && !strcmp(tok[1], "home") ? HUD_OWNER_HOME : HUD_OWNER_MENU; continue; }
        if (!strcmp(tok[0], "end")) { if (ntok < 2) fail("end needs a frame", line); endFrame = atoi(tok[1]); continue; }
        if (!strcmp(tok[0], "stall")) {
            if (ntok < 3 || nstall >= 256) fail("bad stall", line);
            stallAt[nstall] = atoi(tok[1]); stallLen[nstall] = atoi(tok[2]); ++nstall;
            continue;
        }
        if (ntok < 3) fail("expected: <frame> irq|loop <event>", line);
        frame = atoi(tok[0]);
        src = !strcmp(tok[1], "loop") ? SRC_LOOP : !strcmp(tok[1], "irq") ? SRC_IRQ : -1;
        if (src < 0) fail("source must be irq or loop", line);
        {
            const char *ev = tok[2];
            char **a = tok + 3;
            const int na = ntok - 3;
            SimEv *s;
            if (!strcmp(ev, "volume") || !strcmp(ev, "brightness")) {
                const int vol = !strcmp(ev, "volume");
                if (na < 1) fail("level needs a value", line);
                s = add(frame, src, line);
                hudEvLevel(&s->ev, vol ? HUD_EV_VOLUME : HUD_EV_BRIGHTNESS, atoi(a[0]), argval(a, na, "max", 0), argval(a, na, "press", 0));
            } else if (!strcmp(ev, "link")) {
                if (na < 1) fail("link needs a status", line);
                s = add(frame, src, line);
                hudEvSign(&s->ev, atoi(a[0]), argval(a, na, "gesture", 0), argval(a, na, "width", 30),
                          argval(a, na, "sound", 0), argval(a, na, "refusal", 0));
            } else if (!strcmp(ev, "notice")) {
                if (na < 1) fail("notice needs a key", line);
                s = add(frame, src, line);
                hudEvNotice(&s->ev, atoi(a[0]), argval(a, na, "prio", HUD_P3), argval(a, na, "chars", 14),
                            argval(a, na, "width", 0), argval(a, na, "lines", 1), argval(a, na, "sound", 0),
                            argval(a, na, "refusal", 0));
            } else if (!strcmp(ev, "power")) {
                s = add(frame, src, line);
                hudEvPowerTap(&s->ev, argval(a, na, "key", 0), argval(a, na, "chars", 14), argval(a, na, "sound", HUD_SOUND_WRONG));
            } else if (!strcmp(ev, "key")) {
                s = add(frame, src, line); hudEv(&s->ev, HUD_EV_KEY);
            } else if (!strcmp(ev, "bar") || !strcmp(ev, "lid") || !strcmp(ev, "dim")) {
                const int type = !strcmp(ev, "bar") ? HUD_EV_BAR : !strcmp(ev, "lid") ? HUD_EV_LID : HUD_EV_DIM;
                if (na < 1) fail("state needs a value", line);
                s = add(frame, src, line); hudEvState(&s->ev, type, atoi(a[0]));
                if (type == HUD_EV_DIM) dimNow = atoi(a[0]);
            } else if (!strcmp(ev, "fadeout") || !strcmp(ev, "fadein")) {
                const int n = na ? atoi(a[0]) : 16, target = !strcmp(ev, "fadeout") ? HUD_DIM_BLACK : 0, from = dimNow;
                int k;
                if (n < 1) fail("fade needs frames", line);
                for (k = 1; k <= n; ++k) {
                    s = add(frame + k - 1, src, line);
                    hudEvState(&s->ev, HUD_EV_DIM, from + (target - from) * k / n);
                }
                dimNow = target;
            } else if (!strcmp(ev, "launch")) {
                s = add(frame, src, line); hudEv(&s->ev, HUD_EV_LAUNCH);
            } else if (!strcmp(ev, "owner")) {
                if (na < 1) fail("owner needs a value", line);
                s = add(frame, src, line);
                hudEvState(&s->ev, HUD_EV_OWNER, !strcmp(a[0], "none") ? HUD_OWNER_NONE : !strcmp(a[0], "home") ? HUD_OWNER_HOME : HUD_OWNER_MENU);
            } else {
                fail("unknown event", line);
            }
            if (argval(a, na, "quiet", 0)) evs[nev - 1].ev.flags = HUD_EVF_QUIET;   /* a seed: track, show nothing */
        }
    }
}

static int stalled(int f) {
    int i;
    if (noStall) return 0;
    for (i = 0; i < nstall; ++i) if (f >= stallAt[i] && f < stallAt[i] + stallLen[i]) return 1;
    return 0;
}

static void printFrame(const HudFrame *fr, int frame, int cmp, int up) {
    int i;
    printf("f=%d bar=%d dim=%d lid=%d await=%d launch=%d td=%d q=%d act=%d cmp=%d up=%d taps=%lu ov=%u dp2=%u",
           frame, hud.barShown, hud.dim, hud.lidShut, hud.awaitLit, hud.launching, fr->teardown, fr->quiet, fr->active,
           cmp, up, (unsigned long)fr->powerTaps, (unsigned)fr->overflow, (unsigned)fr->droppedP2);
    for (i = 0; i < HUD_LANES; ++i) {
        const HudLaneFrame *l = &fr->lane[i];
        const HudLane *L = &hud.lane[i];
        printf(" | %c %d %d %d %d %d %d %d %u %u %ld %u %u %u %u %u %u %d %d %ld %u %d %u",
               "LSNR"[i], l->pose, l->x, l->y, l->w, l->h, l->dx, l->dy, (unsigned)l->key, (unsigned)l->value,
               (long)l->fill, (unsigned)l->sound, (unsigned)l->changed, (unsigned)l->age, (unsigned)l->keyAge,
               (unsigned)l->stepAge, (unsigned)l->repeats, L->motion.from, L->motion.to, (long)(int32_t)L->motion.began,
               (unsigned)L->phase, l->prio, (unsigned)L->motion.curve);
    }
    printf("\n");
}

static void runMenu(void) {
    int f, i, dirty[HUD_LANES], pend[HUD_LANES], lastPose[HUD_LANES];
    for (i = 0; i < HUD_LANES; ++i) { dirty[i] = 0; pend[i] = 0; lastPose[i] = 0; }
    hudInit(&hud, 0, owner, route);
    for (f = 0; f <= endFrame; ++f) {
        const HudFrame *fr;
        int cmp = 0, up = 0;
        for (i = 0; i < nev; ++i)
            if (!evs[i].done && evs[i].src == SRC_IRQ && evs[i].frame == f) { hudPost(&hud, &evs[i].ev, (uint32_t)f); evs[i].done = 1; }
        if (!stalled(f)) {
            HudEvent beat;
            hudPost(&hud, hudEv(&beat, HUD_EV_NONE), (uint32_t)f);   /* the loop's pass */
            for (i = 0; i < nev; ++i)
                if (!evs[i].done && evs[i].src == SRC_LOOP && evs[i].frame <= f) { hudPost(&hud, &evs[i].ev, (uint32_t)f); evs[i].done = 1; }
            for (i = 0; i < HUD_LANES; ++i) {
                if (dirty[i] && lastPose[i] > 0) { ++cmp; pend[i] = 1; }
                dirty[i] = 0;
            }
        }
        fr = hudTick(&hud, (uint32_t)f);
        for (i = 0; i < HUD_LANES; ++i) {
            if (pend[i]) { ++up; pend[i] = 0; }
            dirty[i] |= fr->lane[i].changed;
            lastPose[i] = fr->lane[i].pose;
        }
        printFrame(fr, f, cmp, up);
    }
}

/* Home: one loop, ticking whenever it comes round (every 0.6 to 2.7 frames). */
static void runHome(void) {
    HudLineClock clk;
    uint32_t lines = 0, rng = homeSeed;
    int i;
    int f, delivered = -1;
    hudInit(&hud, 0, owner, route);
    hudLineClockStart(&clk, 0, 0, 0);
    for (;;) {
        const uint32_t now = hudLineClockFrames(&clk, lines);
        const HudFrame *fr;
        if ((int)now > endFrame) break;
        for (f = delivered + 1; f <= (int)now; ++f)   /* the frames since the last pass, in time order */
            for (i = 0; i < nev; ++i)
                if (!evs[i].done && evs[i].frame == f) {
                    hudPost(&hud, &evs[i].ev, homeObserved ? now : (uint32_t)f);
                    evs[i].done = 1;
                }
        delivered = (int)now;
        fr = hudTick(&hud, now);
        printFrame(fr, (int)now, 0, 0);
        rng = rng * 1103515245u + 12345u;
        lines += 150u + (rng >> 16) % 551u;
    }
}

/* ---- Self-test: the tables, the arithmetic and the shared contrast rule. ---- */
static int st_fail;
/* Each check names the property it guards; the test charges a failure there. */
static void check(int ok, const char *prop, const char *what) {
    if (!ok) { ++st_fail; printf("SELFTEST FAIL [%s] %s\n", prop, what); }
}
static int ref_wobble_p, ref_wobble_v;
static void refWobble(int limit) {   /* navObjectMotion.h's wobble(), with real divides */
    int p;
    ref_wobble_v += -ref_wobble_p / HUD_GLIDE_STIFF - ref_wobble_v / HUD_GLIDE_DAMP;
    p = ref_wobble_p + ref_wobble_v;
    ref_wobble_p = p < -limit ? -limit : p > limit ? limit : p;
    if ((ref_wobble_p < 0 ? -ref_wobble_p : ref_wobble_p) < 4 && (ref_wobble_v < 0 ? -ref_wobble_v : ref_wobble_v) < 3) { ref_wobble_p = 0; ref_wobble_v = 0; }
}
static int selftest(void) {
    static const int base[HUD_NUDGE_FRAMES] = {0, 3, 3, -3, -3, 3, 3, -2, -2, 1, 1, -1, 0, 0};
    int t, a, n, c, worst = 0, maxEnter = 0, maxExit = 0;
    uint32_t seed = 7;
    for (t = 0; t <= HUD_ENTER_FRAMES; ++t) {
        const int e = 10 - t, want = 256 * (1000 - e * e * e) / 1000;
        check(hudCurve(HUD_CURVE_ENTER, t) == want, "P0", "enter curve = floor(256(1-(1-t/10)^3))");
        if (t) maxEnter = hudCurve(HUD_CURVE_ENTER, t) - hudCurve(HUD_CURVE_ENTER, t - 1) > maxEnter ? hudCurve(HUD_CURVE_ENTER, t) - hudCurve(HUD_CURVE_ENTER, t - 1) : maxEnter;
        if (t) check(hudCurve(HUD_CURVE_ENTER, t) > hudCurve(HUD_CURVE_ENTER, t - 1), "P0", "enter curve strictly rises");
    }
    for (t = 0; t <= HUD_EXIT_FRAMES; ++t) {
        check(hudCurve(HUD_CURVE_EXIT, t) == 256 * t * t / 64, "P0", "exit curve = 256(t/8)^2");
        if (t) maxExit = hudCurve(HUD_CURVE_EXIT, t) - hudCurve(HUD_CURVE_EXIT, t - 1) > maxExit ? hudCurve(HUD_CURVE_EXIT, t) - hudCurve(HUD_CURVE_EXIT, t - 1) : maxExit;
    }
    for (t = 0; t <= HUD_UPDATE_FRAMES; ++t) {
        const int e = 8 - t;
        check(hudCurve(HUD_CURVE_UPDATE, t) == 256 * (512 - e * e * e) / 512, "P0", "update curve = the Reel's cubic");
    }
    printf("maxstep enter=%d exit=%d\n", maxEnter, maxExit);
    for (a = 1; a <= 3; ++a)
        for (t = 0; t < HUD_NUDGE_FRAMES + 3; ++t) {
            const int v = t < HUD_NUDGE_FRAMES ? base[t] * a : 0;
            const int r = v >= 0 ? (2 * v + 3) / 6 : -((-2 * v + 3) / 6);   /* v/3, half away from zero */
            check(hudNudge((uint32_t)t, a, 1) == r && hudNudge((uint32_t)t, a, -1) == -r, "P0", "nudge = table x amplitude / 3, signed");
        }
    {   /* the level pill's end bump (D5): 2 px toward the press and back, whole pixels, one way */
        static const int bumpTable[HUD_BUMP_FRAMES] = {0, 1, 2, 2, 2, 1, 1, 0};
        for (t = 0; t < HUD_BUMP_FRAMES + 3; ++t) {
            const int v = t < HUD_BUMP_FRAMES ? bumpTable[t] : 0;
            check(hudBump((uint32_t)t, 1) == v && hudBump((uint32_t)t, -1) == -v, "P0", "end bump = its table, signed");
        }
        check(HUD_BUMP_FRAMES >= 6 && HUD_BUMP_FRAMES <= 8 && HUD_BUMP_MID == HUD_BUMP_FRAMES / 2, "P0", "end bump: 6-8 frames, repeats restart it from the midpoint");
    }
    for (c = 0; c < 256; ++c) {
        const int want = 45 + 3 * c < 90 ? 90 : 45 + 3 * c > 240 ? 240 : 45 + 3 * c;
        check(hudTextHold(c) == want, "P0", "text hold = clamp(45 + 3 chars, 90, 240)");
    }
    check(hudTextHold(14) == 90 && hudTextHold(44) == 177, "P0", "text hold examples from the spec");
    for (n = -98303; n <= 98303; ++n) {
        if (hud_div3(n) != n / 3 || hud_div4(n) != n / 4) { check(0, "P0", "division-free /3 and /4 equal C's"); break; }
    }
    /* the glide: equal to wobble() step for step, and always settled well inside the catch-up bound */
    {
        HudLane L;
        int k, lim, s;
        memset(&L, 0, sizeof L);
        for (lim = 4; lim <= 31; lim += 27)
            for (k = -lim; k <= lim; ++k) {
                L.cur.max = (uint16_t)lim; L.fillOff = k * 256; L.fillVel = 0;
                ref_wobble_p = k * 256; ref_wobble_v = 0;
                for (s = 0; s < 200 && (L.fillOff || L.fillVel); ++s) {
                    hud_glide_step(&L); refWobble(lim * 256);
                    if (L.fillOff != ref_wobble_p || L.fillVel != ref_wobble_v) { check(0, "P0", "glide equals wobble()"); break; }
                }
                if (s > worst) worst = s;
            }
        for (s = 0; s < 200000; ++s) {   /* random mid-motion states, as a held button leaves them */
            seed = seed * 1103515245u + 12345u;
            L.cur.max = 31; L.fillOff = (int)((seed >> 8) % 15873) - 7936; L.fillVel = (int)((seed >> 3) % 5623) - 2811;
            ref_wobble_p = L.fillOff; ref_wobble_v = L.fillVel;
            hud_glide_step(&L); refWobble(31 * 256);
            if (L.fillOff != ref_wobble_p || L.fillVel != ref_wobble_v) { check(0, "P0", "glide equals wobble() mid-motion"); break; }
        }
        printf("glide settle worst=%d catchup=%d\n", worst, HUD_GLIDE_CATCHUP);
        check(worst < HUD_GLIDE_CATCHUP, "P0", "the glide settles inside HUD_GLIDE_CATCHUP");
    }
    /* contrast: the same numbers as the menu's navFooterInk.h, for every colour */
    check(HUD_CONTRAST_FLOOR == NAV_FOOTER_CONTRAST_FLOOR && HUD_LIGHT_MIDPOINT == NAV_FOOTER_LIGHT_MIDPOINT, "P0", "contrast constants equal navFooterInk.h");
    for (c = 0; c < 32; ++c) check(hudExpand5(c) == nav_ink_expand5(c), "P0", "expand5 equals");
    for (c = 0; c < 32768; ++c) {
        const uint16_t col = (uint16_t)c;
        if (hudLuma601(col) != nav_ink_luma601(col) || hudCodeLuma(col) != nav_ink_code_luma(col)) { check(0, "P0", "luma equals navFooterInk.h"); break; }
        {
            const uint16_t k = hudKeyline(col);
            if (hudContrast(k, col) < HUD_CONTRAST_FLOOR) { check(0, "P0", "keyline clears the floor on every body"); break; }
            if ((hudIsDark(col) && hudLuma601(k) < hudLuma601(col)) || (!hudIsDark(col) && hudLuma601(k) > hudLuma601(col))) { check(0, "P0", "keyline is light on dark bodies, dark on light"); break; }
        }
        for (a = 0; a < 64; ++a) {
            const uint16_t ink = (uint16_t)((a * 0x2A5u + 0x1111u * (unsigned)a) & 0x7FFF);
            if (hudInk(ink, col) != nav_footer_ink(ink, col)) { check(0, "P0", "ink rule equals nav_footer_ink"); a = 64; c = 32768; }
        }
    }
    /* Home's clock against a reference with real divides */
    {
        HudLineClock k;
        uint32_t lines = 0, phase0 = 17, r = 3;
        hudLineClockStart(&k, 0, 0, phase0);
        for (n = 0; n < 100000; ++n) {
            r = r * 1103515245u + 12345u;
            lines += (r >> 16) % 900u;
            if (hudLineClockFrames(&k, lines) != (lines + phase0) / HUD_LINES_PER_FRAME) { check(0, "P0", "line clock = (lines + phase) / 263"); break; }
        }
        hudLineClockStart(&k, 0, 0, 0);
        check(hudLineClockFrames(&k, 263u * 100000u + 5u) == 100000u, "P0", "line clock survives a long gap");
    }
    check(hud_diff(5u, 0xFFFFFFFEu) == 7 && hud_diff(0xFFFFFFFEu, 5u) == -7 && hud_diff(0x80000000u, 0u) == INT32_MIN, "P0", "wrap-safe frame differences");
    /* HudMotion: the event frame already moves, from the pose shown the frame before */
    {
        HudMotion m;
        hudMotionSnap(&m, 0, 10);
        hudMotionTo(&m, HUD_POSE_FULL, 20);
        check(hudMotionAt(&m, 19) == 0 && hudMotionAt(&m, 20) == 69 && hudMotionAt(&m, 29) == HUD_POSE_FULL, "P13", "entry moves on the event frame, lands in 10");
        hudMotionTo(&m, 0, 23);   /* shown at 22: 168; the exit's first step on 23: 168 - 168*4/256 */
        check(m.from == 168 && hudMotionAt(&m, 22) == 168 && hudMotionAt(&m, 23) == 166 && hudMotionAt(&m, 30) == 0, "P5", "a retarget starts from the pose shown before");
    }
    if (st_fail) { printf("SELFTEST FAIL: %d check(s)\n", st_fail); return 1; }
    printf("SELFTEST PASS\n");
    return 0;
}

int main(int argc, char **argv) {
    int i;
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--selftest")) return selftest();
        if (!strcmp(argv[i], "--no-stall")) noStall = 1;
        else if (!strcmp(argv[i], "--home") && i + 1 < argc) { homeClock = 1; homeSeed = (unsigned)strtoul(argv[++i], 0, 10); }
        else if (!strcmp(argv[i], "--home-observed")) homeObserved = 1;
        else { fprintf(stderr, "unknown argument %s\n", argv[i]); return 2; }
    }
    parse();
    if (homeClock) runHome(); else runMenu();
    return 0;
}
