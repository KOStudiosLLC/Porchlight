/* hop7.c - a TRIAL (home_hop.h): the SECOND processor's half of a game that is written to the card whole and taken from there
 * again. Built for that processor (Makefile), called by ce7 from its service loop while the supervisor lends it (romReq.pad), in main memory. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "home_supervisor.h"
#include "home_trace.h"
#include "home_hop.h"
#include "sv_watch.h"
#include "home_hw_words.h"
#define R8(a)  (*(volatile uint8_t *)(a))
#define R16(a) (*(volatile uint16_t *)(a))
#define R32(a) (*(volatile uint32_t *)(a))
#define BOX  ((HopBox *)HOP_BOX_AT)
#define REC  ((HopRecord *)HOP_REC_AT)
#define FILES ((const volatile HopFiles *)(HSV_LINK_BASE + HOP_FILES_AT))
#define LINK ((volatile HsvLink *)HSV_LINK_BASE)
#define DRV  ((const volatile HopDriver *)(HSV_LINK_BASE + HOP_DRIVER_AT))
static HopDriver drv;                                          /* THIS session's, noted at the first turn: with the other game's memory its own come into the link page */
static uint32_t restart, power;
static volatile uint32_t *budget;
extern uint32_t hop7Take(uint32_t *where) __attribute__((returns_twice));
extern void hop7Come(const uint32_t *where, uint32_t from) __attribute__((noreturn));
extern void hop7Copy(uint32_t to, uint32_t from, uint32_t bytes);
extern uint32_t hop7Same(uint32_t at, uint32_t bytes);           /* 1: one word over and over */
extern void hop7Fill(uint32_t at, uint32_t word, uint32_t bytes);
static const HopPart parts[HOP_PART_COUNT] = HOP_PARTS;
_Static_assert(HSV_HW_VIDEO == 0x02A13000u && HGA_HW_VIDEO_BYTES == (HOP_AHEAD_COUNT - HOP_AHEAD_MAIN) * HOP_PIECE, "the picture memory put aside, whole and nothing else (HOP_AHEAD_*)");
_Static_assert(HOP_AHEAD_MAIN * HOP_PIECE == 0x00400000u && (HOP_AHEAD_MAIN + HOP_AHEAD_SKIP) * HOP_PIECE == 0x00410000u, "the first part, and where the second begins");
static uint32_t *const sectorBuffer = (uint32_t *)(HOP_BOX_AT + 0x800u);

#ifndef HOP_SCRIPT
#define HOP_SCRIPT 0                                          /* 1: a test build, home_hop.h HOP_WHERE */
#endif
#ifndef HOP_FAULTS
#define HOP_FAULTS HOP_SCRIPT                                  /* 0: the script without its broken cards (they need room) */
#endif
#if HOP_FAULTS
static uint32_t faultAt;                                       /* a test: the so-many-th piece from now on fails */
#define FAULT_OVER() (faultAt = 0)
#else
#define FAULT_OVER() ((void)0)
#define fault(what, piece) ((void)0)
#endif
/* Home reads the buttons where the service of the second processor puts them once a turn, and one question of Home's (HGA_SD_HOP_ASK) is many reads in one turn:
 * a short press in it was never seen. So the buttons are looked at after each read as well. The pen, POWER and the lid stay as the service left them.
 * Only in a question: once a game is chosen, memory is read and summed, and this page is part of it. */
static bool asked;
static void keysNow(void)
{
    volatile HomeGuestKeys *const k = &LINK->keys;
    k->seq = k->seq + 1u;
    k->held = (uint16_t)((k->held & ~0xFFFu) | (~R16(0x04000130u) & 0x3FFu) | (~R16(0x04000136u) & 3u) << 10);
    k->seq = k->seq + 1u;
}
static bool card(bool write, uint32_t sector, uint32_t at, uint32_t bytes)
{
    while (bytes) {
        const uint32_t n = bytes > 0x10000u ? 0x10000u : bytes;
        int r = 1;
#if HOP_FAULTS
        if (faultAt && !--faultAt) { BOX->error = 0x300u; return false; }
#endif
        *budget = HOP_SD_BUDGET;
        for (unsigned again = 0; again < 3 && r; ++again) r = write ? drv.write(sector, n >> 9, (const uint8_t *)at) : drv.read(sector, n >> 9, (uint8_t *)at);
        *budget = 0;
        if (asked) keysNow();
        if (r) { BOX->error = 0x100u | (uint32_t)write; return false; }
        sector += n >> 9; at += n; bytes -= n;
    }
    return true;
}

static uint32_t table[HOP_TABLE_WORDS];
_Static_assert(HOP_TABLE_VALUES + HOP_PIECES <= HOP_TABLE_WORDS && HOP_TABLE_VALUES * 32u >= HOP_PIECES && HOP_AHEAD_PIECE == HOP_PIECE, "the table holds them all");
static bool same(uint32_t k, uint32_t at, uint32_t bytes)       /* piece k, noted */
{
    table[k >> 5] &= ~(1u << (k & 31u));
    if (!hop7Same(at, bytes)) return false;
    table[k >> 5] |= 1u << (k & 31u); table[HOP_TABLE_VALUES + k] = R32(at);
    return true;
}
/* A part, all of it but the first `ahead` of those that went or came under Home (HOP_AHEAD_*); pieces that lie side by side in one go. k: its first piece,
 * s: its first sector. */
static uint32_t coming[HOP_TABLE_WORDS];                       /* the table of the one that comes, while the other's is still being made */
static bool isSoon(uint32_t k);
static uint32_t soon;                                           /* pieces that came while the 3D chip was still being asked (sooner) */
static const uint32_t *fills = table;                          /* whose table a reading goes by */
static uint32_t lies(const uint32_t *t, uint32_t k) { const uint32_t n = ((const uint8_t *)(t + HOP_TABLE_MAP))[k]; return n ? HOP_STORE_AT + n * HOP_PIECE : 0u; }      /* where piece k has been read ahead to, 0: it is on the card */
static bool part(bool write, const HopPart *p, uint32_t s, uint32_t k, uint32_t ahead)
{
    uint32_t from = 0, n = 0;                                  /* what has come together: offset and length in this part */
    for (uint32_t o = 0; o < p->bytes; o += HOP_PIECE, ++k) {
        const uint32_t b = p->bytes - o < HOP_PIECE ? p->bytes - o : HOP_PIECE;
        if (!write && fills == table) {                        /* 1 to 16 over the last 256 KB, some four refreshes; if much of it has come sooner, over what is left */
            const int32_t f = (int32_t)k - (soon ? 307 : (int32_t)HOP_WRAM_PIECE - 17);
            if (f > 0) BOX->fall = f < 16 ? (uint32_t)f : 16u;
        }
        bool one = HOP_AHEAD_HAS(k, ahead) || (!write && fills == table && isSoon(k));
        if (!one && write) one = same(k, p->from + o, b);
        else if (!one && fills[k >> 5] >> (k & 31u) & 1u) { hop7Fill(p->from + o, fills[HOP_TABLE_VALUES + k], b); one = true; }
        else if (!one && lies(fills, k)) { hop7Copy(p->from + o, lies(fills, k), b); one = true; }
        if (!one) { if (!n) from = o; n += b; }
        if (n && (one || n >= 0x10000u || o + b >= p->bytes)) { if (!card(write, s + (from >> 9), p->from + from, n)) return false; n = 0; }
    }
    return true;
}
/* WHILE THE 3D CHIP IS STILL BEING ASKED (some nineteen pictures) and all else of the game that leaves is written, the card has nothing to do: so what
 * comes to places that are nobody's any more comes then. That is the game's own tables (not their last piece: the BIOS has its stack there) and the two
 * buffers behind HOP_WRAM_AT. Read again later if it fails. Nothing on the card says anything new meanwhile: neither game's place. */
#define SOON_A      316u                                        /* 027C0000: 15 pieces */
#define SOON_A_HAS  15u
#define SOON_B      339u                                        /* HOP_A7_AT + HOP_WRAM_STEP to HOP_TCM_AT's end, side by side in memory and on the card: 21 */
#define SOON_HAS    (SOON_A_HAS + HOP_WRAM_PIECE - SOON_B)
_Static_assert(HOP_A7_AT + HOP_A7_BYTES == HOP_TCM_AT && HOP_WRAM_STEP == 4u * HOP_PIECE, "one piece after the other");
static bool isSoon(uint32_t k) { return (k < SOON_B ? k - SOON_A < SOON_A_HAS ? k - SOON_A : ~0u : k - SOON_B + SOON_A_HAS) < soon; }
static bool sooner(void)                                       /* up to 64 KB more of it. false: there is no more, or not now */
{
    HopBox *b = BOX;
    if (b->mode != HOP_MODE_SWAP || b->done < HOP_DONE || soon >= SOON_HAS) return false;
    const bool first = soon < SOON_A_HAS;
    const uint32_t k = first ? SOON_A + soon : SOON_B - SOON_A_HAS + soon, end = first ? SOON_A_HAS : SOON_HAS, some = end - soon < 4u ? end - soon : 4u, error = b->error;
    const HopPart p = { (first ? 0x027C0000u - SOON_A * HOP_PIECE : HOP_A7_AT + HOP_WRAM_STEP - SOON_B * HOP_PIECE) + k * HOP_PIECE, some * HOP_PIECE };
    fills = coming;
    const bool good = part(false, &p, b->place + HOP_AT_MEMORY + (((first ? 0x4ED000u - SOON_A * HOP_PIECE : 0x543000u - SOON_B * HOP_PIECE) + k * HOP_PIECE) >> 9), k, 0);
    fills = table;
    if (good) soon += some; else b->error = error;
    return good;
}
/* WAITING FOR THE FIRST PROCESSOR. In the BIOS, which is no main memory: this program lies there, and so do the words it waits for, and a game may have given that memory to this
 * processor first (04000204 bit 15; most do). Then a bare loop of ours leaves the first one next to nothing, while it needs that memory for all it does. (ce7's own loop: the same.) */
static void quiet(void) { __asm__ volatile ("mov r0, #128\n lsl r0, r0, #2\n swi 3" : : : "r0", "r1", "r2", "r3", "lr", "cc", "memory"); }
/* How far the leaving of a game came, in its own place on the card: for a console that stands still, where nobody else can say it. */
static void steps(uint32_t at, uint32_t pictures)
{
    uint32_t *const w = (uint32_t *)(HOP_BOX_AT + 0xC00u);     /* (pathBuffer: not in use before all is written) */
    const volatile uint32_t *const nine = (const volatile uint32_t *)HOP_STEP9_AT;
    if (!BOX->sector) return;
    hop7Fill((uint32_t)w, 0, 512u);
    w[0] = 0x50455453u; w[1] = at; w[2] = pictures; for (unsigned i = 0; i < 4u; ++i) w[3u + i] = nine[i];
    w[7] = BOX->gx; w[8] = BOX->error; w[9] = BOX->ahead; w[10] = R16(0x04000204u);
    (void)card(true, BOX->sector + HOP_AT_STEPS, (uint32_t)w, 512u);
}
static void anew(void) __attribute__((noreturn));
#define GX_PATIENCE 360u                                        /* pictures: it needs some nineteen */
static void gxWait(void)
{
    uint32_t pictures = 0, was = R16(0x04000006u);
    steps(2u, 0);
    while (!BOX->gx) {
        quiet();
        const uint32_t row = R16(0x04000006u);
        if (row < was && ++pictures % 60u == 0) steps(2u, pictures);
        was = row;
        if (pictures > GX_PATIENCE) { steps(9u, pictures); anew(); }      /* it does not come back: rather the menu than a picture that stands for ever */
    }
    steps(3u, pictures);
}
/* All parts, to or from the sectors behind `s`. The 3D chip's words go last: the first processor needs some nineteen pictures for them. Returns the
 * sector behind all, 0: the card failed. */
static uint32_t all(bool write, uint32_t s, uint32_t ahead)
{
    uint32_t k = 0, late = 0, lateK = 0;
    const HopPart *p = parts;
    for (; p < parts + HOP_PART_COUNT; s += p->bytes >> 9, k += (p->bytes + HOP_PIECE - 1u) / HOP_PIECE, ++p) {
        if (write && p == parts + HOP_GX_PART) { late = s; lateK = k; }
        else if (!part(write, p, s, k, ahead)) return 0;
    }
    if (late) { while (!BOX->gx && sooner()) {} gxWait(); if (!part(write, parts + HOP_GX_PART, late, lateK, ahead)) return 0; }
    return s;
}

/* HOP_HIGH_FROM: only of a game that has it. After all(): LINK is that game's on both ways. */
static bool high(bool write, uint32_t s) { return LINK->lent.r[0].end > HOP_HIGH_FROM || card(write, s + HOP_HIGH, HOP_HIGH_FROM, HOP_HIGH_BYTES); }

/* HOP_WRAM_FROM, which only the first processor sees: it copies a step of 64 KB to or from HOP_WRAM_AT, we do the rest (hop9.c served). */
_Static_assert(HOP_WRAM_STEP % HOP_PIECE == 0 && HOP_WRAM_BYTES / HOP_WRAM_STEP < 0x100u, "steps of whole pieces");
static void handed(uint32_t step) { BOX->wram = step; while (BOX->wramDone != step) quiet(); }      /* (nothing is cleared: the first processor looks at the two words one after the other) */
static uint32_t wram(bool write, uint32_t s)
{
    uint32_t k = HOP_WRAM_PIECE;
    for (uint32_t n = 0; n < HOP_WRAM_BYTES / HOP_WRAM_STEP; ++n) {
        if (write) handed(n + 1u);
        for (uint32_t o = 0; o < HOP_WRAM_STEP; o += HOP_PIECE, ++k, s += HOP_PIECE >> 9) {
            if (write) { if (!same(k, HOP_WRAM_AT + o, HOP_PIECE) && !card(true, s, HOP_WRAM_AT + o, HOP_PIECE)) return 0; }
            else if (table[k >> 5] >> (k & 31u) & 1u) hop7Fill(HOP_WRAM_AT + o, table[HOP_TABLE_VALUES + k], HOP_PIECE);
            else if (lies(table, k)) hop7Copy(HOP_WRAM_AT + o, lies(table, k), HOP_PIECE);
            else if (!card(false, s, HOP_WRAM_AT + o, HOP_PIECE)) return 0;
        }
        if (!write) handed((n + 1u) | 0x100u);
    }
    return s;
}

/* The four timers as numbers: counter, start value, control. A visit holds them paused against a stopwatch of the chip's, which no
 * card can keep: from here on this visit uses the old way back (homeGuestService.c timers7Restore). They are not the game's after this. */
static void timersOut(void)
{
    volatile HsvTimerPhase *H = (volatile HsvTimerPhase *)(HSV_LINK_BASE + HSV_TIMER_PHASE_OFFSET);
    volatile HsvA7Private *P = &LINK->a7p;
    if (H->mode != HSV_TP_MODE_EXACT) return;                  /* noted in full at the pause */
    P->ifAtSend |= R32(0x04000214u) & 0x78u;                   /* one that ran over between the note and the stop: its sign is the game's, too */
    uint16_t c[4][3];
    for (unsigned t = 0; t < 4; ++t) {
        const uint32_t l = 0x04000100u + 4u * t, h = l + 2u;
        c[t][2] = H->ctl[t];
        if (H->paused[t] && !(H->hiRun && t == H->w + 1u)) {
            c[t][0] = R16(l); R16(h) = 0; R16(h) = 0x0083; c[t][1] = R16(l); R16(h) = 0;
        } else if (t == H->w || t == H->w + 1u) { c[t][0] = H->gameCnt[t - H->w]; c[t][1] = H->gameRel[t - H->w]; }
        else if (t == 0 && H->tm0) { c[t][0] = H->c0; c[t][1] = H->r0; }
        else if (t == H->m) { c[t][0] = H->gameCnt[2]; c[t][1] = H->gameRel[2]; c[t][2] = H->gameCtl[2]; }
        else { c[t][0] = R16(l); c[t][1] = 0; }
    }
    for (unsigned t = 0; t < 4; ++t) for (unsigned i = 0; i < 3; ++i) P->timers[t][i] = c[t][i];
    H->mode = HSV_TP_MODE_LEGACY;
}

static int powerChip(uint32_t reg, uint32_t value) { return ((int (*)(int, int))power)((int)reg, (int)value); }
static uint32_t voice[5];                                      /* the next start's launch voice (HGA_SD_HOP_VOICE): control, source, timer, words; [4]: 1: the restart waits for it, 2: it rings already */
/* The sound chip answers only while its power is on: on, looked at, and off again. THE GAME'S CAPTURES RUN ON in that moment, and what they have together (16 bytes each) goes to
 * its memory: so only while that is there, for a game that another one takes the place of when that is chosen (answerTo), and not again until its captures are stopped (chipsGive). */
static void soundTake(void)
{
    HopRecord *const r = REC;
    uint32_t chip = 0x04000500u;
    __asm__ ("" : "+r" (chip));                                /* (one address, all others from there) */
    if (voice[4] & 2u) return;                                 /* noted at the click: from then on the chip is Home's, and stays so in this visit, also where the start then failed and another game is chosen */
    const uint16_t held = R16(0x04000304u);
    r->powcnt7 = held;
    R16(0x04000304u) = held | 1u;
    r->soundcnt = R16(chip); r->soundbias = R16(chip + 4u); r->capcnt = R16(chip + 8u);
    r->capdad[0] = R32(chip + 0x10u); r->capdad[1] = R32(chip + 0x18u);
    for (unsigned c = 0; c < 16; ++c) r->channel[c] = R32(chip - 0x100u + 16u * c);
    R16(0x04000304u) = held;
    r->sndex = R16(0x04004700u);
}
static void chipsTake(HopRecord *r)
{
    for (unsigned c = 0; c < 4; ++c) for (unsigned i = 0; i < 3; ++i) r->dma7[c][i] = R32(0x040000B0u + 12u * c + 4u * i);
    r->dispstat7 = R16(0x04000004u); r->keycnt7 = R16(0x04000132u); r->rcnt7 = R16(0x04000134u);
    r->ipcsync7 = R16(0x04000180u); r->ipcfifo7 = R16(0x04000184u); r->spicnt7 = R16(0x040001C0u); r->exmem7 = R16(0x04000204u);
    r->ie7 = R32(0x04000210u); r->ime7 = R32(0x04000208u); r->if7 = R32(0x04000214u); r->ie72 = R32(0x04000218u); r->if72 = R32(0x0400021Cu);
    for (r->in7 = 0; r->in7 < 16u && !(R16(0x04000184u) & 0x0100u); ++r->in7) r->queue7[r->in7] = R32(0x04100000u);
    if (!BOX->going) soundTake();                              /* (else it was noted at the choice) */
    const bool busy = r->spicnt7 & 0x0880u;                    /* the game stands in the middle of a word on that bus: nobody's now */
    for (unsigned i = 0; i < 3; ++i) r->power[i] = busy ? ~0u : (uint32_t)powerChip(0x80u | (i ? i + 1u : 0u), 0) & 0xFFu;
}

/* The usual sound program's list of 16 voices (SOUND.md): entries of 0x54 bytes that begin with their number, flags at +3 (1 plays, 2 start). */
static uint8_t *voices(void)
{
    for (uint32_t a = 0x03800000u; a + 16u * 0x54u <= 0x03810000u; a += 4u) {
        unsigned k = 0;
        while (k < 16u && R8(a + k * 0x54u) == k) ++k;
        if (k == 16u) return (uint8_t *)a;
    }
    return NULL;
}

/* The streams: loops the game fills anew all the time. Each goes on where it was: started silent, run fast to its place, then at its own
 * rate; those that began together (left and right, a capture and the channel that plays it) in one go. The chip is on, all else is off.
 * back = sound clocks from here to the end of all this, in which the ones already running go on. */
#define FAST 32u                                               /* sound clocks a sample while it runs to its place */
/* timers 0 and 1, nobody's here (timersOut), run from the first stream to the instant the chip stands again: everything between has its own time on them.
 * (Each wait had a clock of its own once and the copying between them was nobody's: the music came back a fifth of a picture ahead of the game that fills it.) */
static uint32_t soundEnd;                                      /* sound clocks: when the chip stands; 0: no stream */
static void clockOn(void)
{
    R16(0x04000102u) = 0; R16(0x04000106u) = 0; R16(0x04000100u) = 0; R16(0x04000104u) = 0;
    R16(0x04000106u) = 0x0084; R16(0x04000102u) = 0x0080;
}
static __attribute__((noinline)) uint32_t clock(void)                                    /* sound clocks, two of the system's each */
{
    for (;;) { const uint32_t h = R16(0x04000104u), l = R16(0x04000100u); if (R16(0x04000104u) == h) return (h << 16 | l) / 2u; }
}
static void clockTo(uint32_t n) { while (clock() < n) ; }
#define SLACK 6000u                                            /* sound clocks between two groups: more than their registers take */
#define KEPT(k) (captures >> (8u * (k) + 7u) & 1u)
/* This processor divides by hand: the compiler's library routines here are the first one's (blx, clz). */
static __attribute__((noinline)) uint32_t divide(uint32_t n, uint32_t d, uint32_t *rest)
{
    uint32_t q = 0, r = 0;
    for (unsigned i = 32; i--;) { r = r << 1 | (n >> i & 1u); if (r >= d) { r -= d; q |= 1u << i; } }
    *rest = r;
    return q;
}
/* the samples it has to run. later: the sound clocks from its end to the instant the chip stands */
static uint32_t streamPlace(const HopNote *n, uint32_t control, uint32_t now, uint32_t later)
{
    const uint32_t shift = ((control >> 29) & 3u) == 0 ? 2u : ((control >> 29) & 3u) == 1u ? 1u : 3u;   /* samples a word */
    const uint32_t loop = (uint32_t)n->loop << shift, len = n->length << shift, d = n->period ? n->period : 0x10000u;
    if (!len) return 0;
    uint32_t lines = now - n->time, s = 0;
    /* lines * HOP_LINE_CYCLES / d, without 64 bits: in steps that stay whole */
    uint32_t rest = 0;
    while (lines) { const uint32_t k = lines > 4000u ? 4000u : lines; rest += k * HOP_LINE_CYCLES; s += divide(rest, d, &rest); lines -= k; if (s >= loop + len) { divide(s - loop, len, &s); s += loop; } }
    uint32_t over;
    const uint32_t b = divide(later, d, &over);
    if (s >= b) return s - b;
    if (loop) return 0;
    divide(b - s, len, &over);
    return over ? len - over : 0;
}
/* the game's last sound out of a capture's buffer and back: it writes while it runs to its place */
static void lastSound(const HopRecord *r, uint32_t captures, bool back)
{
    uint32_t kept = HOP_SOUND_KEEP;
    for (unsigned k = 0; k < 2u; ++k) if (KEPT(k)) {
        const uint32_t w = ((const HopSound *)(HSV_LINK_BASE + HOP_SOUND_AT))->note[k ? 3 : 1].length;
        if (kept + 4u * w > HOP_SOUND_KEEP_END) continue;
        for (uint32_t i = 0; i < w; ++i, kept += 4u) { if (back) R32(r->capdad[k] + 4u * i) = R32(kept); else R32(kept) = R32(r->capdad[k] + 4u * i); }
    }
}
/* A group's channels, one after the other: the clock and the start. Every stream is started here at the fast clock and put at its own here (where: 3 starts, 2 writes the
 * byte beside it, which is so already), with the same instructions both times: what a channel is late by at its start it is late by at its end, and all of them have run
 * the same number of samples. With other instructions the few clocks between them were whole samples, 16 of them between Mario Kart DS's left and right, which sends all
 * it plays through its captures (28 Dec 2026). */
static __attribute__((noinline)) void go(const HopRecord *r, uint32_t group, uint32_t each, uint32_t where, uint32_t at)
{
    clockTo(at);
    const uint8_t *was = (const uint8_t *)r->channel + where;
    for (uint32_t a = 0x04000400u; group; group >>= 1, a += 16u, was += 4) if (group & 1u) {
        R16(a + 8u) = (uint16_t)(0u - each);
        R8(a + where) = *was;
    }
}
/* The two captures start with one write, as the game's did, for it puts what they take in together again, sample by sample: one sample apart is heard. Their clocks are
 * the channels', which are written one after the other: that has to fall within one of their samples, so these run slower and are stopped early in one. */
#define RUN(g) ((g) & caught ? 128u : FAST)
static uint32_t streams(const HopRecord *r, uint32_t left)     /* the captures it started */
{
    const HopSound *S = (const HopSound *)(HSV_LINK_BASE + HOP_SOUND_AT);
    const uint32_t now = S->blanks * 263u - S->held;
    uint32_t all = 0, caught = 0;                              /* the captures; the same, a bit a channel: channel 1 plays what the first took in, channel 3 the second's */
    for (unsigned c = 1; c < 4u; c += 2u) { const uint32_t bit = 8u << 4u * c; if ((left >> c & 1u) && (r->capcnt & bit) && r->capdad[c >> 1] == S->note[c].address) { all |= bit; caught |= 1u << c; } }
    uint32_t cost[16], groups = 0, later = SLACK;
    uint16_t group[16];
    for (uint32_t todo = left; todo; todo &= ~group[groups++]) {      /* the one found first starts last: what comes after a group is time it goes on in */
        unsigned c = 0; while (!(todo >> c & 1u)) ++c;
        const HopNote *const n = &S->note[c];
        uint32_t g = 0;
        for (unsigned k = c; k < 16; ++k) if ((todo & 1u << k) && S->note[k].time - n->time + 1u <= 2u && S->note[k].period == n->period && S->note[k].length == n->length) g |= 1u << k;
        group[groups] = (uint16_t)g;
        cost[groups] = streamPlace(n, r->channel[c], now, later) * RUN(g);
        later += cost[groups] + SLACK;
    }
    uint32_t at = SLACK, on = r->capcnt & 0x7F7Fu;
    lastSound(r, all, false);
    R16(0x04000508u) = (uint16_t)on;
    clockOn();
    for (uint32_t g = groups; g--;) {
        uint32_t own = 0;
        for (unsigned c = 0; c < 16; ++c) if (group[g] >> c & 1u) {
            const HopNote *n = &S->note[c];
            own = n->period;
            const uint32_t a = 0x04000400u + 16u * c;
            R32(a) = r->channel[c] & 0x7FFF0000u;              /* silent */
            R16(a + 10u) = n->loop; R32(a + 12u) = n->length; R32(a + 4u) = n->address;
            if (caught >> c & 1u) { R32(0x0400050Cu + 4u * c) = n->address; R16(0x04000510u + 4u * c) = (uint16_t)n->length; on |= 8u << 4u * c; }      /* (channel 1's at 0510, channel 3's at 0518) */
        }
        go(r, group[g], RUN(group[g]), 3u, at);
        R16(0x04000508u) = (uint16_t)on;
        at = clock() + cost[g] + 28u;                          /* (28: the first clock is put back 10 to 58 clocks into a sample of 128, the second 48 later: in the same one, or its side runs a sample ahead) */
        go(r, group[g], own, 2u, at);
        at += SLACK;
    }
    for (unsigned c = 0; c < 16; ++c) if (left & 1u << c) R16(0x04000400u + 16u * c) = (uint16_t)r->channel[c];
    soundEnd = at;
    return all;
}

static void chipsGive(const HopRecord *r)
{
    /* the queue between the processors: both sides empty first, then each sends what waited for the other */
    R16(0x04000184u) = 0xC008u;                                /* on, an old error gone, what we had sent gone */
    BOX->step = 1;
    /* (the first processor has just come into the other game with nothing in its caches: it needs the memory for every step. Pink stood still here, 26 Dec 2026) */
    for (uint32_t pictures = 0, was = R16(0x04000006u); BOX->step != 2u;) {
        quiet();
        const uint32_t row = R16(0x04000006u);
        if (row < was && ++pictures > GX_PATIENCE) ((void (*)(void))restart)();
        was = row;
    }
    for (uint32_t i = 0; i < r->in9 && i < 16u; ++i) R32(0x04000188u) = r->queue9[i];
    R16(0x04000184u) = r->ipcfifo7 & 0x8404u;
    R16(0x04000180u) = (uint16_t)((r->ipcsync7 & 0x4F00u) | (r->if9 >> 16 & 1u) << 13);      /* a sign the first processor had not taken yet is given once more */
    BOX->step = 3;
    for (unsigned c = 0; c < 4; ++c) for (unsigned i = 0; i < 3; ++i) R32(0x040000B0u + 12u * c + 4u * i) = r->dma7[c][i];
    R16(0x04000004u) = r->dispstat7; R16(0x04000132u) = r->keycnt7; R16(0x04000134u) = r->rcnt7;
    if ((r->sndex ^ R16(0x04004700u)) & 0x2000u) R16(0x04004700u) = (uint16_t)(R16(0x04004700u) ^ 0x2000u);
    if (r->power[0] <= 0xFFu && !(R16(0x040001C0u) & 0x0880u)) {
        const uint32_t now = (uint32_t)powerChip(0x80u, 0) & 0xFFu, was = (now & ~0x0Fu) | (r->power[0] & 0x0Fu);
        if (now != was) (void)powerChip(0, was);
        for (unsigned i = 1; i < 3; ++i) if (((uint32_t)powerChip(0x81u + i, 0) & 0xFFu) != r->power[i]) (void)powerChip(1u + i, r->power[i]);
    }
    R16(0x040001C0u) = r->spicnt7; R16(0x04000204u) = r->exmem7;
    R32(0x04000218u) = r->ie72;
    R16(0x04000508u) = 0;                                      /* the captures of the game that was here: before the power, and should the chip not hear it then, right after it */
    R16(0x04000304u) = r->powcnt7 | 1u;                        /* every voice off; the program starts its running notes itself */
    R16(0x04000508u) = 0;
    R16(0x04000500u) = 0;
    for (unsigned c = 0; c < 16; ++c) R32(0x04000400u + 16u * c) = 0;
    R16(0x04000504u) = (uint16_t)r->soundbias;
    uint32_t loops = 0;
    for (unsigned i = 0; i < 16; ++i) if ((r->channel[i] >> 31) && ((r->channel[i] >> 27) & 3u) == 1u) loops |= 1u << i;
    uint8_t *v = voices();
    if (v) for (unsigned i = 0; i < 16; ++i, v += 0x54) if ((loops & 1u << i) && (v[3] & 1u)) { v[3] |= 2u; loops &= ~(1u << i); }
    R16(0x04000500u) = (uint16_t)r->soundcnt & 0xFF80u;
    const uint32_t captures = loops ? streams(r, loops) : 0;
    R16(0x04000500u) = (uint16_t)r->soundcnt;
    if (loops) clockTo(soundEnd);
    R16(0x04000304u) = r->powcnt7;
    if (loops) { lastSound(r, captures, true); R16(0x04000102u) = 0; R16(0x04000106u) = 0; }
    R32(0x04000210u) = r->ie7;
    R32(0x04000214u) = R32(0x04000214u) & ~r->if7;             /* nothing the game had not seen coming. What it had not taken yet comes again: the display's by itself; */
    for (unsigned t = 0; t < 4u; ++t) if (r->if7 & ~R32(0x04000214u) & 8u << t) {      /* a timer's runs over once more (they are nobody's yet, timers7Restore): an alarm that is lost is the last one, for the game sets the next in it */
        const uint32_t l = 0x04000100u + 4u * t;
        R16(l + 2u) = 0; R16(l) = 0xFFFFu; R16(l + 2u) = 0x00C0;
        while (!(R32(0x04000214u) & 8u << t)) {}
        R16(l + 2u) = 0;
    }
}

/* The rule for saves, alone and readable by itself (hoprule.h). */
static uint32_t *const ruleFat = (uint32_t *)(HOP_BOX_AT + 0xA00u);
#define RULE_NAME_HERE 1
#define RULE_PART_AT HOP_SPARE_AT
static uint16_t *const ruleName = (uint16_t *)(HOP_BOX_AT + 0x600u);      /* 256 letters, up to the sector buffer */
_Static_assert(sizeof(HopBox) <= 0x5F0u, "the box's own words end before the name");
static bool ruleRead(uint32_t sector, void *to, uint32_t bytes) { return card(false, sector, (uint32_t)to, bytes); }
#include "hoprule.h"
static HopPaths *const pathBuffer = (HopPaths *)(HOP_BOX_AT + 0xC00u);
static const HopPaths *ownPaths(void)                          /* the running game's, as it was started */
{
    const HomeGuestGameInfo *g = (const HomeGuestGameInfo *)HSV_GAME_INFO_ADDR;
    return g->magic == HGA_GAME_INFO_MAGIC && g->flags == HGA_GAME_INFO_PATHS ? (const HopPaths *)g->ndsPath : NULL;
}
_Static_assert(offsetof(HomeGuestGameInfo, savPath) - offsetof(HomeGuestGameInfo, ndsPath) == offsetof(HopPaths, save), "the two paths lie as there");
static HopOthers *const otherBuffer = (HopOthers *)(HOP_BOX_AT + 0xE00u);      /* the sector behind the paths, here as in a place */
#define OWN   ((const volatile uint32_t *)FILES->own)
static HopHead mine;                                           /* the running game's */
static HopOthers minePaths;
/* a waiting game holds return addresses into this file: another one than the one it left through cannot take it back */
extern const uint32_t hopCodeEnd[];                            /* hop.ld: what changes while it runs lies behind it */
static uint32_t codeStamp(void)                                /* once a session, some two refreshes: it lies in our own words, which no game's memory takes along */
{
    static uint32_t is;
    if (!is) { uint32_t s[2] = { 0, 0 }; stamp(s, (const uint32_t *)HOP_CODE_AT, (uint32_t)(hopCodeEnd - (const uint32_t *)HOP_CODE_AT)); is = s[0] ^ s[1]; }
    return is;
}
static bool headAt(uint32_t sector, HopHead *h, uint32_t state)      /* 0: nothing is there */
{
    h->state = state;
    if (!state) hop7Fill((uint32_t)h, 0, 512u);
    return card(true, sector, (uint32_t)h, 512u);
}
#if HOP_FAULTS
static void fault(uint32_t what, uint32_t piece)               /* a test's wish, from the card's mark */
{
    const HopWhere *w = (const HopWhere *)sectorBuffer;
    if (card(false, HOP_WHERE, (uint32_t)w, 512u) && w->magic == HOP_WHERE_MAGIC && w->fault == what) faultAt = piece;
}
#endif
/* The game in the place at that sector: 0: it may come. Its table is in `coming` then, its paths are in pathBuffer: compared here, used as they lie here. */
static uint32_t check(uint32_t at)
{
    HopHead *h = (HopHead *)sectorBuffer;
    uint32_t seal[2];
    if (!card(false, at, (uint32_t)h, 512u)) return HOP_NO_CARD;
    if (h->magic != HOP_HEAD_MAGIC) return HOP_NO_HEAD;
    if (h->state != HOP_WAITS) return HOP_NO_STATE;
    if (h->refused) return h->refused;
    BOX->comesLit = h->lit;
    uint32_t no = HOP_NO_BUILD;
    if (h->code == codeStamp() && sameWords(h->software, mine.software, 2)) {
        if (!card(false, at + HOP_AT_TABLE, (uint32_t)coming, sizeof coming) || !card(false, at + HOP_AT_PATHS, (uint32_t)pathBuffer, 1024u)) return HOP_NO_CARD;
        sealOf(seal, coming, pathBuffer, otherBuffer, h->done);
        no = h->done != HOP_SECTORS || !sameWords(seal, h->seal, 2) ? HOP_NO_WHOLE : ruleCome(h, pathBuffer);
        if (!no) no = othersCome(h, otherBuffer);
    }
    if (ruleGone(no)) { h->refused = no; (void)headAt(at, h, HOP_WAITS); }
    return no;
}
/* It was to come and could not. It is not thrown away without a word: its place says why, and the next start goes to the menu, which tells (homePlace.c). */
static bool refuse(uint32_t at, uint32_t no)
{
    HopHead *h = (HopHead *)sectorBuffer;
    if (!at || !card(false, at, (uint32_t)h, 512u) || h->magic != HOP_HEAD_MAGIC || h->state != HOP_WAITS) return false;
    h->refused = no; h->turn = mine.turn + 1u; words(h->root, mine.root, 2);
    return headAt(at, h, HOP_WAITS);
}
static bool use(void)                                          /* from here on it is the one that runs: all of it has been read. Until then it waits, should the power go */
{
    HopHead *h = (HopHead *)sectorBuffer;
    fault(2u, 2u);
    if (!card(false, BOX->place, (uint32_t)h, 512u) || h->magic != HOP_HEAD_MAGIC || h->state != HOP_WAITS) return false;
    h->turn = mine.turn + 1u; words(h->root, mine.root, 2);
    return headAt(BOX->place, h, HOP_RUNS);
}

/* The console's own restart, for a memory that is no game's any more: the loader's own way, with all that has to be quiet first (cardengine.c
 * rebootConsole). The game that was left is not whole on the card then, or it says WAITS there; the one that was to come says RUNS and starts anew. */
static bool left;                                              /* the running game is in its place, whole */
static void anew(void) __attribute__((noreturn));
static void anew(void)
{
    FAULT_OVER();
    if (!left && BOX->sector) (void)headAt(BOX->sector, (HopHead *)sectorBuffer, HOP_EMPTY);
    (void)refuse(BOX->place, HOP_NO_CARD);
    ((void (*)(void))restart)();
    for (;;) {}
}
/* Can the running game wait? Its files must stand where its start said, and every word must be known that it last wrote to the second engine and nobody
 * can read back (sv_watch.h; 48 to 4B and 50 to 53 can be read, and there is nothing at 4E): else another game's would stand there when it comes back. That may be so for this
 * moment only: HOP_NO_CHIP. */
static uint32_t unknown;                                       /* for a test: the first of those words that is not known, its place in the engine's page */
static uint32_t cannot(void)
{
    const HsvTop *top = (const HsvTop *)((const volatile HsvImageHeader *)HSV_BASE)->top;
    const HopPaths *p = ownPaths();
    if (!p || !top || !top->state) return HOP_NO_GAME;
    if (!top->state->on) return HOP_NO_CHIP;
    for (uint32_t o = 0x10u; o < 0x56u; ++o) if (!top->state->known[o] && o >> 2 != 0x12u && o >> 2 != 0x14u && o >> 1 != 0x27u) { unknown = o; return HOP_NO_CHIP; }
    return ruleLeave(&mine, FILES, p, false);
}
static uint32_t ownOther(uint32_t f)                           /* where the loader's part has it */
{
    static const uint8_t word[HOP_F_COUNT] = { HOP_OWN_PAGE, HOP_OWN_RESET, 0, HOP_OWN_CACHE, HOP_OWN_DUMP, HOP_OWN_SHOTS };
    return f == HOP_F_OVER ? R32(HOP_OVER_RECORD) : OWN[word[f]];
}
/* One piece of the game's memory, if nobody wants anything else. The place says nothing WAITS there before the first one (rule 6 of SAVES.md). */
/* One more piece of the game that comes; or, GO taken back, the last one goes: the running game's own piece is there again, from its place on the card. false: all of it is there. */
static bool oneComes(void)
{
    HopBox *b = BOX;
    const bool go = b->going;
    if (b->done == (go ? HOP_DONE : 0u)) return false;
    if (!go) --b->done;
    const uint32_t *const t = go ? coming : table, k = HOP_AHEAD_PIECES(b->done), at = HOP_AHEAD_FROM(k);
    if (t[k >> 5] >> (k & 31u) & 1u) hop7Fill(at, t[HOP_TABLE_VALUES + k], HOP_PIECE);
    else if (lies(t, k)) hop7Copy(at, lies(t, k), HOP_PIECE);
    else if (!card(false, (go ? b->place : b->sector) + HOP_AT_MEMORY + k * (HOP_PIECE >> 9), at, HOP_PIECE)) anew();
    if (go) ++b->done;
    return true;
}
/* THE PLACES. Looked for anew at every visit, by their names, each checked to be a file of the right length in one piece: so nothing of a hop is ever
 * written anywhere but into a file of its own. */
static uint32_t spot[HOP_SPOTS], waiting;                      /* first sectors, 0: not there; a bit each */
static uint32_t spotAt(uint32_t k)
{
    static char path[] = HOP_SPOT_PATH;
    HopEntry e;
    path[sizeof path - 1u - HOP_DIGIT] = (char)('1' + k);
    if (!atPath(path, &e) || e.bytes != HOP_PLACE_SECTORS * 512u) return 0;
    uint32_t c = e.cluster;
    for (uint32_t left = HOP_PLACE_SECTORS; left > clusterSectors; left -= clusterSectors) { if (nextCluster(c) != c + 1u) return 0; ++c; }
    return nextCluster(c) >= RULE_END ? sectorOf(e.cluster) : 0u;
}
static uint32_t waitsAt(uint32_t k) { return k - 1u < HOP_SPOTS && (waiting >> (k - 1u) & 1u) ? spot[k - 1u] : 0u; }
/* Room for one more that waits: when the next game runs one place is still free, for the one after it. goes: the number of one that ends for it, 0: none. */
static bool roomFor(uint32_t goes)
{
    uint32_t n = goes ? 3u : 2u;
    for (unsigned k = 0; k < HOP_SPOTS; ++k) n += (spot[k] != 0) - (waiting >> k & 1u);
    return n >= 5u;
}
static uint32_t drop(uint32_t k)
{
    const uint32_t at = waitsAt(k);
    if (!at) return HOP_NO_STATE;                              /* (and never sector 0) */
    if (!headAt(at, (HopHead *)sectorBuffer, HOP_EMPTY)) return HOP_NO_CARD;
    waiting &= ~(1u << (k - 1u));
    return 0;
}
/* home_hop.h ONE TOO MANY. root: of the game that starts; 0: taken back */
static uint32_t note(uint32_t k, const uint32_t *root)
{
    HopHead *h = (HopHead *)sectorBuffer;
    const uint32_t at = waitsAt(k);
    if (!at) return HOP_NO_STATE;
    if (!card(false, at, (uint32_t)h, 512u)) return HOP_NO_CARD;
    h->ends[0] = h->ends[1] = h->endsTurn = 0;
    if (root) words(h->ends, root, 2);
    return headAt(at, h, HOP_WAITS) ? 0u : HOP_NO_CARD;
}
/* The look around when Home opens, a step in a turn: Home's own reading goes in between. */
/* WHO ELSE WRITES WHILE HOME STANDS: only Home, and only by its settings' own request; a count of those, done or not. As long as it stands still, what was
 * read of a game's files in this visit is what they are (the running game is paused; the card is not started anew while a game runs, so one that was
 * pulled out answers nothing any more, and the next thing the hop does to it fails). */
static uint32_t writes(void) { return LINK->a7p.sdWrites + LINK->a7p.sdRefused; }
static uint32_t cannotAt, leaves;                              /* writes() when cannot() looked. 1: the running game's save is being read, 2: all that ruleLeave asks for is known, 3: not to be had */
static uint32_t looked, own, stood, ends, endsTurn;                            /* own: the running game's place, 1 to 6; stood: HOP_MAY_GO: where it waits */
#if HOP_SCRIPT
static HopStep wish;
#endif
#define LOOKS (HOP_SPOTS + 2u + HOP_F_COUNT)
static bool theSame(const HopHead *h) { return h->rom.cluster == FILES->romCluster && h->save.cluster == FILES->saveCluster; }      /* the game that runs, and its save: with another save it is another one (homePlace.c) */
static void lookOn(void)
{
    HopBox *b = BOX;
    const uint32_t n = looked++;
    if (!n) {
#if HOP_SCRIPT
        HopWhere *w = (HopWhere *)sectorBuffer;
        if (card(false, HOP_WHERE, (uint32_t)w, 512u) && w->magic == HOP_WHERE_MAGIC && w->at < 40u) wish = w->plan[w->at];
#endif
        b->sector = b->place = b->error = 0;
        cannotAt = writes();
        b->cannot = b->may == HOP_MAY_GO ? 0u : cannot();
#if HOP_TEST_WATCH                                             /* a test build: the watch's own record into the two free sectors behind (at the last visit whose game could not wait) */
        if (b->cannot == HOP_NO_CHIP) (void)card(true, HOP_WHERE + 1u, (uint32_t)((const HsvTop *)((const volatile HsvImageHeader *)HSV_BASE)->top)->state, 1024u);
#endif
#if HOP_SCRIPT
        if (b->cannot && wish.mode) { w->early = b->cannot | unknown << 8 | (w->at + 1u) << 16; (void)card(true, HOP_WHERE, (uint32_t)w, 512u); }
#endif
        return;
    }
    if (n <= HOP_SPOTS) {
        const uint32_t k = n - 1u;
        if ((k == 0 && !volumeRead()) || !clusterSectors) return;
        const uint32_t s = spotAt(k);
        HopHead *h = (HopHead *)sectorBuffer;
        HopOther page;
        if (!s || !card(false, s, (uint32_t)h, 512u)) return;
        spot[k] = s;                                           /* an empty one counts too (roomFor), and has no mark */
        if (h->magic != HOP_HEAD_MAGIC) return;
        if (h->endsTurn) { ends = k + 1u; endsTurn = h->endsTurn; }
        const bool goes = b->may == HOP_MAY_GO;                /* (the loader has looked whether it is for these programs) */
        if (goes && h->turn > mine.turn) mine.turn = h->turn;
        if (!goes && h->state == HOP_WAITS) {
            if (!theSame(h)) waiting |= 1u << k;               /* (the very game that runs: it was to go on and did not come to it. It waits still, unseen here; the next start from the menu settles it) */
        } else if (h->state == (goes ? HOP_WAITS : HOP_RUNS)) {      /* the running game's, or the one's that is to go on? It is, if the file for its resets is this place's */
            otherPathsAt(&minePaths, k, (const uint8_t *)FILES->header);
            if (!otherThere(&page, ownOther(HOP_F_PAGE), minePaths.path[HOP_F_PAGE]) || !page.cluster) return;
            words(mine.software, h->software, 2);
            if (goes) { stood = k + 1u; return; }
            b->sector = s; own = k + 1u;
            mine.turn = h->turn; words(mine.root, h->root, 2);
        }
        return;
    }
    if (n == HOP_SPOTS + 1u) {
        if (!b->cannot && !own) b->cannot = HOP_NO_PLACE;
        if (own) otherPathsAt(&minePaths, own - 1u, (const uint8_t *)FILES->header);
        if (own && ends && endsTurn == mine.turn && FILES->since && !LINK->a7p.powerOff) (void)drop(ends);      /* closed for this game, and Home opens in it: it has really run (not in a visit before its first picture, nor under a held POWER) */
        return;
    }
    const uint32_t f = n - HOP_SPOTS - 2u;
    if (!b->cannot && !otherThere(&mine.other[f], ownOther(f), minePaths.path[f])) b->cannot = HOP_NO_OTHER;
}
/* What Home asks for (homeGuestAbi.h HGA_SD_HOP_*); k: the place's number, `to`: 512 bytes for the paths or 0. */
static bool lentTo(uint32_t at, uint32_t bytes)                /* it is Home's memory */
{
    if (at & 31u) return false;
    for (uint32_t i = 0; i < LINK->lent.count && i < HSV_LINK_LENT_MAX; ++i) if (at >= LINK->lent.r[i].start && at < LINK->lent.r[i].end && LINK->lent.r[i].end - at >= bytes) return true;
    return false;
}
/* The picture of the running game, on its way to its place: a piece in a turn, or all that is left when the choice is made: Home's memory is nobody's then. */
static struct { uint32_t from, at, left, next[2]; } print;    /* the piece that is next: from, to, sectors behind it; the whole pictures that follow on the card and lie elsewhere */
static bool printOn(uint32_t n)                                /* true: there is no more of it */
{
    while (print.left) {
        const uint32_t m = print.left < n ? print.left : n;
        if (!card(true, print.at, print.from, m * 512u)) { print.left = mine.left = BOX->error = 0; break; }      /* only a picture: the game waits without */
        print.at += m; print.from += m * 512u; print.left -= m;
        if (!print.left && print.next[0]) { print.from = print.next[0]; print.next[0] = print.next[1]; print.next[1] = 0; print.left = HOP_WHOLE_SECTORS; }
        if (n == 32u) return false;
    }
    return true;
}
static void list(HopRow *r)
{
    hop7Fill((uint32_t)r, 0, HOP_SPOTS * sizeof *r);
    for (unsigned k = 0; k < HOP_SPOTS; ++k, ++r) {
        const HopHead *h = (const HopHead *)sectorBuffer;
        if (!spot[k] || !card(false, spot[k], (uint32_t)h, 512u) || h->magic != HOP_HEAD_MAGIC || !h->state) continue;
        r->since = h->since; r->sinceHow = h->sinceHow;
        if (k + 1u == own) { r->since = FILES->since; r->sinceHow = FILES->keys; }
        r->state = h->state; r->left = h->left; r->turn = h->turn; r->number = k + 1u; r->refused = h->refused; r->picture = h->left ? spot[k] + HOP_PICTURES : 0u;
        if (!card(false, spot[k] + HOP_AT_PATHS, (uint32_t)sectorBuffer, 512u)) { r->state = 0; continue; }
        words((uint32_t *)r->game, sectorBuffer, 64u);
    }
}
/* The running game shall wait; goes, root: the one that ends for the game that starts: noted also where the running one itself can not wait. */
static uint32_t keep(uint32_t goes, const uint32_t *root)
{
    const uint32_t no = BOX->cannot ? BOX->cannot : roomFor(goes) ? 0u : waiting ? HOP_NO_ROOM : HOP_NO_PLACE;     /* (fewer than three places, and nobody waits: as without any) */
    if (no == HOP_NO_ROOM) return no;
    if (goes) { const uint32_t bad = note(goes, root); if (bad) return bad; }
    if (!no) { (void)printOn(~0u); BOX->mode = HOP_MODE_LEAVE; }
    return no;
}
static uint32_t sure, sureAt;                                  /* the one asked for last, if it may come: its table and its paths lie here (check); writes() then */
static uint32_t storeK, used[8];                               /* the next piece of it that is to be read ahead; which 16 KB of HOP_STORE_AT hold one: a bit each */
#define VOICE_AT 0x04000430u                                   /* the fourth channel: the start's own first step leaves it alone (Home's homeStart7.s) */
static void voiceRings(void)                                   /* the held game's channels are noted down, and nobody hears them any more */
{
    if (!voice[0] || (voice[4] & 2u)) return;
    R16(0x04000500u) = 0; R16(0x04000304u) |= 1u; R16(0x04000500u) = 0;
    for (uint32_t a = 0x04000400u; a < 0x04000500u; a += 16u) { R32(a) = 0; R32(a + 8u) = 0; }
    R16(0x04000508u) = 0; R16(0x04000500u) = 0x807Fu;
    R16(0x04004700u) = (uint16_t)((R16(0x04004700u) & 0xFFF0u) | 8u);
    for (uint32_t i = 1; i < 4u; ++i) R32(VOICE_AT + 4u * i) = voice[i];
    R32(VOICE_AT) = voice[0];
}
static void voiceEnds(void)                                    /* two seconds at the most */
{
    if (!voice[0] || !(voice[4] & 1u)) return;
    for (uint32_t n = 0, was = 0; n < 120u && (R32(VOICE_AT) >> 31); ) { const uint32_t up = R16(0x04000006u) >= 192u; n += up && !was; was = up; }
}
static uint32_t answerTo(uint32_t op, uint32_t k, uint32_t to)
{
    HopBox *b = BOX;
    if (op == HGA_SD_HOP_VOICE) {
        voice[0] = 0; if (!to) return 0;
        if (b->mode != HOP_MODE_LEAVE || !lentTo(to, 32u)) return HOP_NO_NOW;
        if (k & 2u) soundTake();                               /* Home rings it itself, now: what the held game's chip says is noted before that */
        voice[4] = k; for (uint32_t i = 4; i--;) voice[i] = R32(to + 4u * i);
        return 0;
    }
    const bool shut = op == HGA_SD_HOP_GO && (k & HOP_GO_SHUT);
    if (shut) k &= ~HOP_GO_SHUT;
    if (b->may == HOP_MAY_GO) return HOP_NO_NOW;               /* (the visit in which a waiting game comes: Home only gets ready in it, and nobody runs who could wait) */
    if (op == HGA_SD_HOP_LIST) { if (!lentTo(to, HOP_SPOTS * sizeof(HopRow))) return HOP_NO_NOW; list((HopRow *)to); return 0; }
    if (op == HGA_SD_HOP_PRINT) {
        if (b->cannot) return b->cannot;
        if (b->going || !lentTo(to, HOP_SMALL_SECTORS * 512u)) return HOP_NO_NOW;
        volatile uint32_t *const beside = (volatile uint32_t *)(to + 55u * 512u);      /* HOP_PICTURES +55: which screen the game's main engine is on, Home does not know (its own order stands since the tap) */
        print.from = to; print.at = b->sector + HOP_PICTURES; print.left = HOP_PRINT_SECTORS; mine.left = k;
        for (uint32_t i = 0; i < 2u; ++i) { const uint32_t p = beside[1u + i]; print.next[i] = lentTo(p, HOP_WHOLE_SECTORS * 512u) ? p : 0u; }      /* (0 is none of Home's) */
        if (beside[1]) print.left = HOP_SMALL_SECTORS;             /* (named, even where it is none: then nothing lies behind the small one) */
        *beside = (*beside & ~4u) | (((const volatile HsvHwWords *)HSV_HW_WORDS)->powcnt1 >> 15) << 2;
        return 0;
    }
    if (b->may == 2u && (op == HGA_SD_HOP_KEEP || op == HGA_SD_HOP_GO || (op == HGA_SD_HOP_ASK && !k))) return b->no = HOP_NO_CHIP;
    if (op == HGA_SD_HOP_KEEP || (op == HGA_SD_HOP_ASK && !k)) {
        const uint32_t goes = k & 7u;                          /* the one chosen to close for the game that starts now: `to` is that game's path */
        if ((k & HOP_KEEP_BACK) && !b->shut) { b->going = 0; b->mode = HOP_MODE_HOME; return goes ? note(goes, 0) : 0u; }      /* (GO as well: ahead() puts back what the other one had brought) */
        if (b->going) return HOP_NO_NOW;
        if (op != HGA_SD_HOP_KEEP) return b->cannot ? b->cannot : roomFor(0) ? 0u : waiting ? HOP_NO_ROOM : HOP_NO_PLACE;
        uint32_t root[2];
        if (goes) { if (!lentTo(to, 512u)) return HOP_NO_NOW; hopRoot(root, (const char *)to); }
        return keep(goes, root);
    }
    if (b->going) return op == HGA_SD_HOP_GO ? b->no : HOP_NO_NOW;                            /* chosen already */
    if (op == HGA_SD_HOP_DROP) return drop(k);
    const uint32_t at = waitsAt(k);
    if (!at) return HOP_NO_STATE;
    if (op == HGA_SD_HOP_GO) {
        if (b->cannot && !(shut && own)) return b->no = b->cannot;      /* (own: else its start has no count, and which of two ran last could not be told) */
        if (b->error || !b->may || b->done) return b->no = HOP_NO_NOW;
    }
    const bool known = op == HGA_SD_HOP_GO && sure == at && sureAt == writes();
    asked = op == HGA_SD_HOP_ASK;
    const uint32_t no = known ? 0u : check(at);
    asked = false;
    if (!known) { storeK = 0; for (unsigned i = 0; i < 8u; ++i) used[i] = 0; }      /* (its table was read anew: nothing of it is anywhere else) */
    sure = no ? 0u : at; sureAt = writes();
    if (op == HGA_SD_HOP_ASK) { if (!no && to && lentTo(to, 512u)) words((uint32_t *)to, (const uint32_t *)pathBuffer, 128u); return no; }
    b->no = no;
    if (!no) { if (!shut) (void)printOn(~0u); soundTake(); b->shut = shut; b->place = at; b->mode = HOP_MODE_SWAP; b->going = 1u; }
    return no;
}
/* Room for one piece that is read ahead (home_hop.h): its number, 0: there is no more. early: one that will have come before the hop's own buffers are used. */
static uint32_t roomOf(bool early)
{
    uint32_t *const holds = (uint32_t *)BOX->store[0], *const at = (uint32_t *)BOX->store[2];
    int32_t *const count = (int32_t *)BOX->store[1];
    uint32_t best = 0, slot = ~0u;
    int32_t cold = 0x7FFFFFFF;
    if (!BOX->store[3] || BOX->store[4] != HOP_PIECE) return 0;
    for (uint32_t n = early ? HOP_STORE_OWN : HOP_STORE_OWN_END; n < HOP_STORE_OWN_END && !best; ++n) if (!(used[n >> 5] >> (n & 31u) & 1u)) best = n;
    for (uint32_t i = 0; i < BOX->store[3]; ++i) {
        const uint32_t o = at[i] - 0x0A000000u - HOP_STORE_AT, n = o / HOP_PIECE;
        if (best) { if (n == best) { slot = i; break; } continue; }      /* (that room is the visit's own; should the store have a slot there all the same, it is taken out) */
        if ((o & (HOP_PIECE - 1u)) || n < (HOP_AHEAD_END - HOP_STORE_AT) / HOP_PIECE || n >= HOP_STORE_LAST || (used[n >> 5] >> (n & 31u) & 1u)) continue;
        const int32_t c = holds[i] == ~0u ? -1 : count[i];
        if (c < cold) { cold = c; slot = i; }
    }
    if (!best) { if (slot == ~0u) return 0; best = (at[slot] - 0x0A000000u - HOP_STORE_AT) / HOP_PIECE; }
    if (slot != ~0u) { holds[slot] = ~0u; count[slot] = 0; }
    used[best >> 5] |= 1u << (best & 31u);
    return best;
}
/* One more piece of the game the choice stands on. false: there is nothing to do. A failure says nothing: it is read again when it is wanted. */
static bool storeOn(void)
{
    if (!sure || sureAt != writes()) return false;
    while (storeK < HOP_PIECES && (coming[storeK >> 5] >> (storeK & 31u) & 1u)) ++storeK;
    const uint32_t k = storeK;
    if (k >= HOP_PIECES) return false;
    uint32_t s = sure + HOP_AT_MEMORY, bytes = HOP_PIECE, first = 0;
    if (k >= HOP_WRAM_PIECE) s += HOP_SECTORS - (HOP_WRAM_BYTES >> 9) + (k - HOP_WRAM_PIECE) * (HOP_PIECE >> 9);
    else for (const HopPart *p = parts;; ++p) {
        const uint32_t n = (p->bytes + HOP_PIECE - 1u) / HOP_PIECE, o = (k - first) * HOP_PIECE;
        if (k - first < n) { s += o >> 9; if (p->bytes - o < HOP_PIECE) bytes = p->bytes - o; break; }
        first += n; s += p->bytes >> 9;
    }
    const uint32_t room = roomOf(k < HOP_AHEAD_MAIN), error = BOX->error;
    if (!room) { storeK = HOP_PIECES; return false; }
    if (card(false, s, HOP_STORE_AT + room * HOP_PIECE, bytes)) { ((uint8_t *)(coming + HOP_TABLE_MAP))[k] = (uint8_t)room; ++storeK; }
    else { BOX->error = error; storeK = HOP_PIECES; }
    return true;
}
#if HOP_SCRIPT
static void wished(void)                                       /* a test's script in place of a Home that asks */
{
    const HopStep s = wish;
    HopWhere *w = (HopWhere *)sectorBuffer;
    wish.mode = 0;
    if (card(false, HOP_WHERE, (uint32_t)w, 512u)) { ++w->at; (void)card(true, HOP_WHERE, (uint32_t)w, 512u); }
    if ((s.mode & 0xFFu) == 1u) (void)keep(s.mode >> 8, &s.sector);      /* 1 | number << 8, then the two words of the root */
    else if (s.mode < 4u) (void)answerTo(s.mode == 3u ? HGA_SD_HOP_DROP : HGA_SD_HOP_GO, s.sector, 0);
}
#endif
/* HOP_MAY_GO: the game that was started waits: is all as it was left? Then it comes. Else the console starts anew, and the menu tells. If not even that
 * can be written, it begins anew, with its save, and what waits goes on waiting: nothing here ends it. */
static void goOn(void)
{
    HopBox *b = BOX;
    const uint32_t at = stood ? spot[stood - 1u] : 0u;
    b->sector = 0;
    if (!at) { b->no = HOP_NO_STATE; if (FILES->straight) ((void (*)(void))restart)(); return; }
    for (unsigned n = 0; n < 3u; ++n) { b->no = check(at); if (b->no != HOP_NO_CARD && b->no != HOP_NO_FAT) break; }      /* (not read: that says nothing about the game) */
    if (card(false, at + HOP_AT_PATHS, (uint32_t)pathBuffer, 1024u)) hopRoot(mine.root, (const char *)pathBuffer);
    if (!b->no) { b->place = at; b->mode = HOP_MODE_SWAP; b->going = 1u; return; }
    if (refuse(at, b->no) || FILES->straight) ((void (*)(void))restart)();
}
/* The part of ruleLeave that cannot() has left out, the save's bytes, a few sectors in a turn. false: nothing was to be done. */
static bool leavesOn(void)
{
    if (leaves >= 2u || BOX->going || cannotAt != writes()) return false;      /* (Home has written since: all of it is looked at when the game leaves, as ever) */
    if (leaves && on.f != &mine.save) leaves = 0;              /* (a waiting game's files were looked at in between) */
    if (!leaves) { stampBegin(&mine.save, true); leaves = 1u; return true; }
    ruleBad = false;
    const uint32_t r = stampOn();
    if (r != 1u) leaves = r ? 2u : 3u;                         /* 3: not read, or not what it was: it is asked again when the game leaves */
    return true;
}
static void ahead(void)
{
    static uint32_t quiet, seen;
    HopBox *b = BOX;
    volatile HomeGuestSd *sd = (volatile HomeGuestSd *)HSV_RES_SD;
    sd->rep.reserved[0] = b->ahead / HOP_PIECE; sd->rep.reserved[1] = b->done; sd->rep.reserved[2] = HOP_DONE;
    const uint32_t line = R16(0x04000006u), now = sd->req.seq + (LINK->romReq.seq << 16);
    if (sd->req.seq != sd->rep.seq && sd->req.op - HGA_SD_HOP_GO <= HGA_SD_HOP_LAST - HGA_SD_HOP_GO) {
        while (looked < LOOKS) lookOn();
        sd->rep.sectors = answerTo(sd->req.op, sd->req.sector, sd->req.buffer); sd->rep.status = HGA_SD_OK; sd->rep.seq = sd->req.seq;      /* last */
        return;
    }
    if (now != seen || sd->req.seq != sd->rep.seq || LINK->romReq.seq != LINK->romAns.done) { seen = now; quiet = 0; ++b->aheadGaveWay; return; }
    if (++quiet < HOP_AHEAD_QUIET && !b->going) return;
    if (looked < LOOKS) {
        lookOn();
        const uint32_t to = R16(0x04000006u), n = to >= line ? to - line : to + 263u - line;
        if (n > b->beginLines) b->beginLines = n;
        return;
    }
    if (b->may == HOP_MAY_GO) { if (!b->said) { goOn(); b->said = 1u; } else if (b->going) (void)oneComes(); return; }
    if ((b->cannot && !b->shut) || b->error) return;           /* one that can not wait: nothing of it is written */
    if (b->shut) { (void)oneComes(); return; }      /* nor of one that was closed, from then on */
    if (b->ahead < HOP_AHEAD_BYTES) {
        const uint32_t k = HOP_AHEAD_PIECES(b->ahead / HOP_PIECE), at = HOP_AHEAD_FROM(k);
        if (!same(k, at, HOP_AHEAD_PIECE) && !card(true, b->sector + HOP_AT_MEMORY + k * (HOP_PIECE >> 9), at, HOP_AHEAD_PIECE)) { b->going = 0; return; }
        b->ahead += HOP_AHEAD_PIECE; ++b->aheadPieces;
    } else if (!printOn(32u)) {}
    else if (leavesOn()) {}
    else if (oneComes()) {}
    else if (b->going) return;
    else if (!storeOn()) {
#if HOP_SCRIPT
        if (wish.mode) wished();
#endif
        return;
    }
    const uint32_t to = R16(0x04000006u), n = to >= line ? to - line : to + 263u - line;
    if (n > b->aheadLongest) b->aheadLongest = n;
}

static void put(void)
{
    HopRecord *r = REC;
    HopBox *b = BOX;
    timersOut();
    chipsTake(r);
    if (hop7Take(r->cpu7)) {                                   /* back, in this game's memory */
        chipsGive(REC);
        BOX->state = HOP_ST_DONE;
        return;
    }
    if (b->may == HOP_MAY_GO || b->shut) { left = false; b->step = 0; b->state = HOP_ST_DONE; return; }      /* it had not begun; or it was closed: getFirst empties its place */
    const HopPaths *paths = ownPaths();                        /* the save as it is now, no write of it under way (the exit's own rule) */
    const uint32_t no = b->cannot ? b->cannot : !paths || !b->sector ? HOP_NO_GAME : leaves == 2u && cannotAt == writes() ? 0u : ruleLeave(&mine, FILES, paths, true);
    if (no) b->error = no;
    steps(1u, no);
    if (b->mode == HOP_MODE_LEAVE) voiceRings();
    hop7Copy(HOP_A7_AT, HOP_A7_FROM, HOP_A7_FIRST);
    hop7Copy(HOP_A7_AT + HOP_A7_FIRST, 0x03800000u, 0x10000u);
    hop7Copy(HOP_A7_AT + HOP_A7_FIRST + 0x10000u, 0x03000000u, 0x8000u);
    uint32_t s = 0;
    fault(b->mode == HOP_MODE_LEAVE ? 4u : 1u, 6u);
    /* but for what went there while Home stood. The place has not said WAITS since the game runs, and says it when all the rest is there */
    left = !no && (s = all(true, b->sector + HOP_AT_MEMORY, b->ahead / HOP_PIECE)) && b->gx == 1u && (s = wram(true, s)) && s - b->sector - HOP_AT_MEMORY == HOP_SECTORS && high(true, b->sector);
    if (left) {
        words((uint32_t *)pathBuffer, (const uint32_t *)paths, 128u); words((uint32_t *)otherBuffer, (const uint32_t *)&minePaths, 128u);
        mine.magic = HOP_HEAD_MAGIC; mine.done = HOP_SECTORS; mine.code = codeStamp(); mine.lit = BOX->lit; mine.since = FILES->since; mine.sinceHow = FILES->keys;
        sealOf(mine.seal, table, pathBuffer, otherBuffer, mine.done);
        left = card(true, b->sector + HOP_AT_TABLE, (uint32_t)table, sizeof table) && card(true, b->sector + HOP_AT_PATHS, (uint32_t)pathBuffer, 1024u) && headAt(b->sector, &mine, HOP_WAITS);
    }
    FAULT_OVER();
    steps(left ? 5u : 4u, s);
    if (b->mode == HOP_MODE_LEAVE) voiceEnds();
    b->step = 0;
    b->state = left ? HOP_ST_DONE : HOP_ST_FAILED;
}

/* The game that was chosen, all but its first 4 MB, which are here. First what only the first processor can lay down, through a buffer that is somebody's later. */
static __attribute__((noinline)) void held(uint32_t come) { ((void (*)(uint32_t))FILES->held)(come); }      /* POWER is held: off, here */
static void getFirst(void)
{
    held(0);
    if (!left && BOX->sector) (void)headAt(BOX->sector, (HopHead *)sectorBuffer, HOP_EMPTY);       /* the game that was left is not on the card and its memory is gone: only the other one runs */
    fault(3u, 4u);
    steps(6u, left);
    words(table, coming, HOP_TABLE_WORDS);
    if (!wram(false, BOX->place + HOP_AT_MEMORY + HOP_SECTORS - (HOP_WRAM_BYTES >> 9))) anew();
    steps(7u, 0);
    BOX->state = HOP_ST_DONE;
}
static void get(void)
{
    /* of this session, not of the one that wrote: the card's own words (it has another address after a restart), where Home's settings and visits lie, their count */
    uint32_t device[18], saved[18];
    uint32_t *const visits = (uint32_t *)HOP_SPARE_AT, *const settings = coming, last[2];      /* (`coming` has been taken over into `table`) */
    const volatile uint32_t *const map = (const volatile uint32_t *)HSV_SETTINGS_MAP_ADDR;
    _Static_assert(sizeof(HgtStore) <= HOP_REC_AT - HOP_SPARE_AT && sizeof(HsvSettingsMap) == sizeof coming + sizeof last, "both lists fit");
    partHeld = 0;                                              /* (no longer a folder's sectors) */
    const uint32_t ours = (uint32_t)drv.device;
    for (unsigned i = 0; i < 18u; ++i) { device[i] = ((uint32_t *)ours)[i]; saved[i] = LINK->a7p.sdDevice[i]; }
    words(visits, (const uint32_t *)HGT_STORE, sizeof(HgtStore) / 4u); words(settings, map, HOP_TABLE_WORDS); words(last, map + HOP_TABLE_WORDS, 2u);
    if (!all(false, BOX->place + HOP_AT_MEMORY, BOX->done) || !high(false, BOX->place)) anew();
    held(1u);
    if (!use()) anew();
    FAULT_OVER();
    steps(8u, 0);
    for (unsigned i = 0; i < 18u; ++i) { ((uint32_t *)(HOP_A7_AT + ((uint32_t)DRV->device - HOP_A7_FROM)))[i] = device[i];      /* where the game that has come keeps them */
        LINK->a7p.sdDevice[i] = saved[i]; }
    words((uint32_t *)HGT_STORE, visits, sizeof(HgtStore) / 4u); words((uint32_t *)HSV_SETTINGS_MAP_ADDR, settings, HOP_TABLE_WORDS); words((uint32_t *)HSV_SETTINGS_MAP_ADDR + HOP_TABLE_WORDS, last, 2u);
    BOX->state = HOP_ST_MEMORY;                                /* the first processor goes on in the other game now, and waits there for the chips */
    hop7Come(REC->cpu7, HOP_A7_AT);
}

void hop7Main(void)
{
    HopBox *b = BOX;
    if (!drv.magic) { words((uint32_t *)&drv, (const volatile uint32_t *)DRV, sizeof drv / 4u); restart = FILES->anew; power = FILES->power; budget = (volatile uint32_t *)FILES->budget; }
    const uint32_t op = b->op;
    if (op == HOP_OP_AHEAD && b->state == HOP_ST_DONE) { ahead(); return; }
    if (!op || b->state != HOP_ST_IDLE) return;
    b->state = HOP_ST_BUSY;
    if (op == HOP_OP_PUT) put();
    else if (op == HOP_OP_WRAM) getFirst();
    else if (op == HOP_OP_BACK) { if (left) { HopHead *h = &mine; (void)headAt(b->sector, h, HOP_RUNS); } chipsGive(REC); b->state = HOP_ST_DONE; }      /* it goes on here, so it does not wait there */
    else if (op == HOP_OP_GET) get();
    else b->state = HOP_ST_FAILED;
}
