/* pill9.c: THE LEVEL PILL OVER THE BEADS. The volume or the brightness is changed while a game starts: the pill comes in over the scene as it does in
 * the menu and in the game (hudCore.h: when and where it moves; hud_look.h, hud_art.h: its dots). It lies in the sound's piece (voice.h) because
 * that is there for exactly as long, and because the scene's own memory is full. Built for the ARM9, called once a picture by the scene; the ARM7's half is in voice.c.
 *
 * Four sprites, 0 to 3, which the scene leaves alone, before all of its own. Their dots lie in block F behind what is known of the
 * beads; their colours are colour 0 of each of the sixteen lines, which no bead can show: a sprite of 256 colours has them as 16, 32, 48 ...
 * What it has to remember lies behind the last bead's words in block B, which takes no single bytes.
 *
 * left: so many pictures until the scene's picture stands for Home (stands.h), which draws the last beads into it and nothing else. The pill goes before that, or it would
 * stand there for more than a second; a press from then on comes in when the scene goes on. */
#include "../common/include/home_supervisor.h"
#include "../common/include/home_hud.h"
#include "../common/include/hudCore.h"
#include "../homehud/source/hud_art.h"
#include "../homehud/source/hud_look.h"
#include "voice.h"
#include "../waitscene/waitscene.h"
#ifndef HW
#define HW(a) (a)                             /* tools/home_pill_test.py puts its own memory here */
#endif
#define REG16(a)  (*(volatile uint16_t *)HW(a))
#define KEPT_AT   0x0683D800u                 /* wait.c MOVING, hand.h HAND_UNDER: both end before it */
#define TILES_AT  0x06402000u                 /* wait.c LIE ends before it */
#define TILES     256u
#define KEPT      0x504C4950u                 /* "PILP" */
#define ROW0      74                          /* what it can cover of a picture: rows 76 to 139 and 2 more with the bump */
#define ROW1      143

typedef struct {
    uint32_t magic, seen, on;                 /* HsvHud.seq as far as it is told; on: something is to be drawn, or taken away */
    uint32_t now, count;                      /* pictures; the scene's own count at the last look */
    HudMotion at;
    uint32_t armed, stepAt, bumpAt;
    int32_t  off, vel;                        /* the level's spring, as in hudCore.h */
    int32_t  level[2], kind, shown, dir, bump;    /* shown: 0 nothing, 1 it is there, 2 on its way out */
    int32_t  rows, look, late;                /* what is drawn; look 0: nothing yet */
} Pill;

#ifdef __arm__
#define ENTRY __attribute__((section(".pill"), used))
__attribute__((target("arm"), noinline)) static void fresh(const volatile void *line) { __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" : : "r"(line)); }
__asm__(".section .mark, \"a\"\n .word 0x314C4950\n .text\n");       /* PILL_MARK */
#else
#define ENTRY
#define fresh(line) (void)(line)
#endif
static void level(Pill *p, int kind, int value, int dir)       /* hudCore.h hud_level_event() */
{
    const int old = p->level[kind], was = p->kind;
    p->level[kind] = value; p->armed = p->now;
    if (p->shown && was != kind) p->off = p->vel = 0;
    if (p->shown != 1) hudMotionTo(&p->at, HUD_POSE_FULL, p->now);
    p->shown = 1; p->kind = kind; p->on = 1;
    if (value != old) { p->off += (old - value) * 256; p->dir = value > old ? 1 : -1; p->stepAt = p->now; }
    if ((value == old || (kind && !(value & 3))) && (!p->bump || hud_diff(p->now, p->bumpAt) >= HUD_BUMP_MID)) { p->bump = -dir; p->bumpAt = p->now - 1; }      /* (the press that gets to the brightness's end, too) */
}
static void glide(Pill *p)                                     /* hud_glide_step() */
{
    const int32_t limit = (p->kind ? HUD_BRIGHTNESS_MAX : HUD_VOLUME_MAX) * 256;
    if (!p->off && !p->vel) return;
    p->vel += hud_div4(-p->off) - hud_div3(p->vel);
    p->off = hud_clamp(p->off + p->vel, -limit, limit);
    if (p->off > -4 && p->off < 4 && p->vel > -3 && p->vel < 3) p->off = p->vel = 0;
}
/* Row y of 64: 24 dots, four bits each. */
static void dots(uint32_t *w, const uint32_t *base, int y, int rows, uint32_t alpha)
{
    const uint32_t *t = base + (y >> 5) * 64 + (y >> 3 & 3) * 16 + (y & 7), *u = base + 128 + (y >> 3) * 8 + (y & 7);
    if ((unsigned)(y - HA_TRACK_Y) < HA_TRACK_H) { t = hudRow(y - HA_TRACK_Y, rows, alpha); w[0] = t[0]; w[1] = t[1]; w[2] = t[2]; }
    else { w[0] = t[0]; w[1] = t[8]; w[2] = u[0]; }
}
static void tile(volatile uint32_t *to, uint32_t v)            /* eight dots, a byte each: colour 16 for 1 and so on */
{
    for (int i = 0; i < 2; ++i, v >>= 16) { uint32_t u = v & 0xFFFFu; u = (u | u << 8) & 0x00FF00FFu; u = (u | u << 4) & 0x0F0F0F0Fu; to[i] = u << 4; }
}

ENTRY void pill9(int left, uint32_t word)
{
    const volatile HsvHud *const m = (const volatile HsvHud *)HW(PILL_PRESS);
    volatile uint32_t *const kept = (volatile uint32_t *)HW(KEPT_AT);
    Pill p; uint32_t *const w = (uint32_t *)&p; uint16_t colour[15]; int rows;
    fresh(m);
    const uint32_t seq = m->seq;
    if (!seq || ((WaitPlayer *)HW(WAIT_CODE))->part < WAIT_IN_FIRST) { if (kept[0]) kept[0] = 0; return; }      /* (the boot helper is still on its way: that place is not cleared yet) */
    if (kept[0] == KEPT) { if (kept[1] == seq && !kept[2]) return; for (unsigned i = 0; i < sizeof p / 4; ++i) w[i] = kept[i]; }
    else {
        for (unsigned i = 0; i < sizeof p / 4; ++i) w[i] = 0;
        p.magic = KEPT; p.now = 1000; p.count = word >> 22; p.level[0] = m->volumeWas; p.level[1] = m->lightWas; hudMotionSnap(&p.at, 0, 1000);
    }
    uint32_t n = ((word >> 22) - p.count) & 1023u; p.count = word >> 22;
    if (!n || n > 30u) n = 1;                                  /* the count is another's */
    const int goes = left <= HUD_EXIT_FRAMES + 1;
    for (; n; --n) {
        ++p.now;
        if (p.shown == 1 && (goes || hud_diff(p.now, p.armed) >= HUD_HOLD_FRAMES)) { hudMotionTo(&p.at, 0, p.now); p.shown = 2; }
        if (p.shown == 2 && (left <= 1 || hud_diff(p.now, p.at.began) >= HUD_EXIT_FRAMES)) p.shown = 0;
        if (n == 1 && p.seen != seq && !goes) { const int light = m->kind == HSV_HUD_LIGHT; p.seen = seq; level(&p, light, light ? m->light : m->volume, m->dir); }
        glide(&p);
    }
    const int x = HUD_LEVEL_X - HUD_LEVEL_TRAVEL - 1 + HUD_LEVEL_TRAVEL * hudMotionAt(&p.at, p.now) / HUD_POSE_FULL;
    const int32_t age = hud_diff(p.now, p.bumpAt); const uint32_t step = p.now - p.stepAt;
    const int y = HUD_LEVEL_Y - 1 + (p.bump && age < HUD_BUMP_FRAMES ? hudBump((uint32_t)age, (int)p.bump) : 0);
    const int top = p.kind ? HUD_BRIGHTNESS_MAX : HUD_VOLUME_MAX, fill = hud_clamp((int)p.level[p.kind] * 256 + (int)p.off, 0, top * 256);
    const uint32_t alpha = hudRows(p.kind ? fill * HUD_VOLUME_MAX >> 2 : fill, &rows);
    const uint32_t *const base = p.kind ? haSun : p.level[0] ? haVolume : haMute;
    const int look = 1 | (int)alpha << 1 | (step <= 10 ? (int)step + 1 : 0) << 9 | (p.dir > 0) << 13 | (p.kind ? 2 : !p.level[0]) << 14, line = REG16(0x04000006);
    if (!p.shown) p.on = 0;
    if (line >= ROW0 - 4 && line < ROW1 && !p.late && left > 1) p.late = 1;      /* the beam is just there: a picture later, once */
    else {
        p.late = 0;
        if (look != p.look || rows != p.rows) {
            const int all = (look ^ p.look) >> 14 || !p.look, from = all ? 0 : HA_TRACK_Y + HA_TRACK_H - 1 - (rows > p.rows ? rows : (int)p.rows), to = all ? 64 : HA_TRACK_Y + HA_TRACK_H - (rows < p.rows ? rows : (int)p.rows);
            for (int r = from; r < to; ++r) {
                uint32_t d[3]; volatile uint32_t *t = (volatile uint32_t *)HW(TILES_AT) + (r >> 5) * 128 + (r >> 3 & 3) * 32 + (r & 7) * 2;
                dots(d, base, r, rows, alpha);
                tile(t, d[0]); tile(t + 16, d[1]); tile((volatile uint32_t *)HW(TILES_AT) + 256 + (r >> 3) * 16 + (r & 7) * 2, d[2]);
            }
            static const uint32_t plain[3] = HUD_LOOK_PLAIN; const uint32_t *const look3 = ((const Voice *)HW(VOICE_AT))->look;
            hudColours(colour, *look3 ? (const HudLook *)look3 : (const HudLook *)plain, alpha, (int)(step < 11u ? step : 11u), p.dir);
            for (int i = 0; i < 15; ++i) REG16(0x05000220 + i * 32) = colour[i];
        }
        for (int i = 0; i < 4; ++i) {
            volatile uint16_t *const o = (volatile uint16_t *)HW(0x07000000) + i * 4; const int right = i >> 1;
            if (!p.on) { o[0] = 0x0200; continue; }
            o[1] = (uint16_t)(((x + right * 16) & 0x1FF) | (right ? 0x4000 : 0x8000)); o[2] = (uint16_t)(TILES + (i & 1) * (right ? 8 : 16) + right * 32);
            o[0] = (uint16_t)((y + (i & 1) * 32) | 0xA000);
        }
        p.rows = rows; p.look = look;
    }
    if (!p.on && p.late) p.on = 1;                             /* it is still to be taken away */
    for (unsigned i = 0; i < sizeof p / 4; ++i) kept[i] = w[i];
}
