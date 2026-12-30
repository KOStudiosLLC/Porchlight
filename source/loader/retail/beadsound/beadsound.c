#include "beadsound.h"
#ifdef BS_HOST                          /* on a desk: tools/pack.py listens to what would go into the registers */
extern uint32_t bsReg[16][4];
extern void bsKeyed(int channel);
#define CR(c)    bsReg[c][0]
#define SOURCE(c, a) (bsReg[c][1] = (uint32_t)(a))
#define TIMER(c, v)  (bsReg[c][2] = (v))
#define WORDS(c, v)  (bsReg[c][3] = (v))
#define KEYED(c) bsKeyed(c)
#define PLACE(f, a) (a)
extern int bsLost;
#define LOST(n)  (bsLost += (int)(n))
#else
#define CR(c)    (*(volatile uint32_t *)(0x04000400u + (c) * 16))
#define SOURCE(c, a) (*(volatile uint32_t *)(0x04000404u + (c) * 16) = (a))
#define TIMER(c, v)  (*(volatile uint32_t *)(0x04000408u + (c) * 16) = (v))      /* and the loop's start, 0 */
#define WORDS(c, v)  (*(volatile uint32_t *)(0x0400040Cu + (c) * 16) = (v))
#define KEYED(c) ((void)0)
#define LOST(n)  ((void)0)
#define PLACE(f, a) ((uint32_t)(f) + (a))
#endif
static int play(BeadSound *s, const BsFile *f, unsigned first, unsigned count)
{
    int c = BS_FIRST, last = 0;
#ifndef BS_HOST
    if (!(*(volatile uint16_t *)0x04000500 >> 15)) *(volatile uint16_t *)0x04000500 = 0x807F;       /* the sound unit is off if no launch sound rings on */
#endif
    for (; count; --count, ++first) {
        const BsEvent *e = &f->event[first];
        const BsSample *p = &f->sample[e->sample & 15];
        while (c < 16 && CR(c) >> 31) ++c;
        if (c == 16) { LOST(count); break; }    /* all taken: the last ones of a beat are the ones that count least */
        CR(c) = 0; SOURCE(c, PLACE(f, p->at)); TIMER(c, e->timer); WORDS(c, p->words);
        CR(c) = 1u << 31 | (uint32_t)p->format << 29 | 2u << 27 | 64u << 16 | (uint32_t)(e->sample >> 4) << 8 | e->volume;
        KEYED(c); s->mine |= 1u << c; last = c++;
    }
    return last;
}
#define VOICE 200u                      /* the longest launch sound of a theme rings 105 pictures, 90 from the click: only a channel that is stuck is waited for no longer */
#define BREATH 12u                      /* pictures between its end and the first note: with 6 a single bead of the pouring came right behind the voice, or not, as the card had it */
/* Does a sound of somebody else still ring: the theme's voice of the start? A sound that goes round in a loop is none, it would never end. */
int bsOthers(const BeadSound *s)
{
    int c;
    for (c = 0; c < 16; ++c) if (!(s->mine >> c & 1) && CR(c) >> 31 && (CR(c) >> 27 & 3) == 2 && CR(c) & 127) return 1;
    return 0;
}
#define DOWN 656u                       /* 41 dB in sixteenths: so far under its top the end is at the white */
static uint16_t softer(uint32_t loud, unsigned by) { for (; by; --by) loud -= loud * 59 >> 13; return (uint16_t)loud; }    /* a sixteenth of a decibel each */
/* The last bead lies: the end begins. One note where the picture was built quickly, the chord where it took longer; as loud as fits what was heard before. Too little time to fall in: it begins softer, for it may not be pulled down. */
static void end(BeadSound *s, const BsFile *f, unsigned left)
{
    const unsigned a = s->low ? f->mark[s->low - 1].end : 0, b = f->mark[(s->done ? s->done : f->brief) - 1].light;
    unsigned by = 0;
    s->ending = s->t < f->quick * 2u ? 0xC0 : 0x40; s->endAt = s->next = s->t; s->extra = 0;
    if (left && left != BS_UNKNOWN) {
        const unsigned can = f->fall * f->hold + f->steep * (left + f->grace > f->hold ? left + f->grace - f->hold : 0);
        if (can < DOWN) by = DOWN - can < 160 ? DOWN - can : 160;
        s->extra = by;
    }
    s->loud = softer((a > b ? a : b) << 8 | 255, by);
}
/* It rings by itself. If the white comes sooner than it would be gone, it falls faster, evenly, never in a step, not even after pictures that the ARM7 missed. */
static void ring(BeadSound *s, const BsFile *f, unsigned left)
{
    const unsigned small = s->ending >> 7, count = f->endCount[small], since = (s->t - s->endAt) & 0xFFFF, gone = since * f->fall + s->extra;
    unsigned k = s->ending & 7, i, want = 0, room;
    if (left && left != BS_UNKNOWN) {                          /* the white, as far as is known. Home names the fewest pictures and falls silent some before it; the scene then names them exactly: never later than thought at first */
        const uint16_t at = s->t + left + f->grace;
        if (s->next == s->endAt || (uint16_t)(s->next - at) < 0x8000) s->next = at;
    }
    left = (uint16_t)(s->next - s->t);
    for (; k < count && (small || since >= f->after[k]); ++k) { const unsigned c = play(s, f, f->endFirst[small] + k, 1); s->chans = (s->chans & ~(15u << 4 * k)) | c << 4 * k; }
    s->ending = (s->ending & 0xF8) | k;
    if (since > f->hold && left - 1 < 400 && gone < DOWN) {
        for (room = DOWN - gone; room >= left; room -= left) ++want;
        if (want > f->fall) { want -= f->fall; s->extra += want; s->loud = softer(s->loud, want); }
    }
    for (i = 0; i < k; ++i) {
        const unsigned c = s->chans >> 4 * i & 15; const BsEvent *e = &f->event[f->endFirst[small] + i];
        uint32_t v = e->volume * (uint32_t)s->loud >> (0x4210 >> (e->sample >> 4) * 4 & 15), d = 0;
        if (!c || !(CR(c) >> 31)) continue;
        if (v < 8u << 16) { v <<= 4; d = 3; } else if (v < 32u << 16) { v <<= 2; d = 2; }           /* the finest steps the hardware has */
        CR(c) = (CR(c) & ~0x37Fu) | d << 8 | v >> 16;
    }
}
void bsPicture(BeadSound *s, const BsFile *f, unsigned t, unsigned landed, unsigned all, unsigned left)
{
    const BsMark *m;
    unsigned i, k, first;
    s->t = t;
    if (landed >= all) { if (all && !s->ending) end(s, f, left); if (s->ending) ring(s, f, left); return; }
    if (t < VOICE && bsOthers(s)) {                              /* the theme's voice has the start for itself */
        while (s->poured < f->pours && t + BREATH >= f->pourAt[s->poured]) ++s->poured;
        s->next = t + BREATH; return;
    }
    if (s->poured < f->pours && t >= f->pourAt[s->poured]) {   /* none any more when the last beads are already in the air */
        if (t < f->pourAt[s->poured] + 6u && left == BS_UNKNOWN) { play(s, f, f->pourFirst + s->poured, 1); s->next = t + f->pace - 1; }
        ++s->poured;
    }
    if (landed != s->landed) { s->landed = landed; s->landedAt = t; }
    while (landed && s->slot < f->marks && (landed << 8) >= f->mark[s->slot].share * all) ++s->slot;       /* slot, done: one more than the mark, 0 for none */
    if (left != BS_UNKNOWN) {                                  /* the last beads are in the air: from here the notes walk in even steps from the last one struck to the last bead, which is the end. As many as fit without hurrying, and never the same one twice running */
        const unsigned pace = s->done ? f->mark[s->done - 1].pace : f->pace, since = s->low ? (uint16_t)(t - s->endAt) : 4 * pace;
        unsigned steps = 0, more = 0;
        if (left < 2 * pace + pace * 3 / 4) {
            for (k = since + left; k >= pace - 1; k -= pace - 1) ++steps;
            for (k = left; k >= pace - 1; k -= pace - 1) ++more;                                  /* notes from this one to the end, this one counted */
            if (t < s->next && !s->low) return;
            if (steps < 2 || since * steps + steps / 2 < since + left || left + 3 < pace) return;
            if (!s->low) { if (more > 2) return; s->beat = more == 2 && !s->lead ? 1 : 2; s->lead = 1; }      /* nothing was built: two plain beats */
            else if (more < 2 && !s->beat) s->beat = 1;                                           /* not the key note just before the end, that is the end's own */
            else if (more == 2 && s->beat == 2) s->beat = 3;                                      /* it would come to that: these two change places */
            s->done = s->low ? s->slot : f->brief;                                                /* as full as the picture is by now */
            goto strike;
        }
    }
    if (!landed) return;
    if (!s->beat) {
        const int again = s->done > f->again;
        if (!(s->slot > s->done || again) || t < s->next) return;
        if (t - s->landedAt > (again ? f->air : 2u)) return;
        s->done = s->slot;
    } else {
        if (t < s->next) return;
        if (s->slot >= s->done + 3) s->done = s->slot;                                            /* the picture has run ahead */
    }
strike:
    m = &f->mark[s->done - 1];
    k = s->beat == 3 ? 0 : s->beat;
    for (first = m->first, i = 0; i < k; ++i) first += m->count[i];
    play(s, f, first, m->count[k]);
    if (!k) s->low = s->done;
    if (s->beats < 255) ++s->beats;
    s->next = t + m->pace; s->endAt = t; s->beat = s->beat == 3 ? 2 : k == 2 ? 0 : k + 1;         /* endAt: until the end, when the last note was struck */
}
_Static_assert(sizeof(BeadSound) == 28 && sizeof(BsFile) == 32 + 48 + 96 + 384, "the frame around it keeps 28 bytes; tools/pack.py writes this table");
int bsWord(BeadSound *s, const BsFile *f, uint32_t word, unsigned all)
{
    const unsigned count = word >> 22, landed = word & 1023, step = (count - s->word) & 1023;
    const unsigned cue = word >> 18 & 15, left = word >> 10 & 255;
    if (!word || (s->word == count && s->all)) return 1;
    s->t += s->all && step < 60 ? step : 1;                    /* another program counts on from its own number */
    s->word = count; s->all = all;
    if (cue == BS_SAY_HUSH) return bsHush(s);
    bsPicture(s, f, s->t, landed, all, left >= 100 && left != BS_UNKNOWN ? 0 : left);       /* the scene's count goes round when the last bead is a picture late: 127 to 254 is 0. Nothing is ever truly so far */
    return 1;
}
int bsHush(BeadSound *s)
{
    int c, on = 0;
    for (c = BS_FIRST; c < 16; ++c) if (s->mine >> c & 1 && CR(c) >> 31) { const uint32_t v = (CR(c) & 127) >> 3; if (v) { CR(c) = (CR(c) & ~127u) | v; on = 1; } else CR(c) = 0; }
    return on;
}
void bsServe(BsPlace *p)
{
    uint32_t word;
    if (p->magic != BS_PLACE) return;                          /* called with somebody else's place (the look's box): nothing is touched */
    word = *p->word;
    if (word == p->seen) return;
    p->seen = word;
#ifndef BS_HOST
    *(volatile uint16_t *)0x04000304 |= 1;                     /* the visit has switched the sound's power off (the hold of a paused game); here no game is paused. On the way back the loader's own word returns */
#endif
    bsWord(&p->state, p->file, word, p->all);
}
