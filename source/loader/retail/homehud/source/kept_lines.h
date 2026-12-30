/* kept_lines.h - notes one picture's line effects for the visit (home_lines.h). Part of sv_watch.c, in the resident part of a program inside the hold.
 *
 * A program that lets an interrupt come at the end of a line, or at one line, changes scroll, windows or colours from there. While it is held nobody
 * does, and its picture would jump. So once a visit is asked for, one more picture is played with both engines' pages (0x04000000-0x04001FFF) closed to
 * stores by the watch's region: its handler does each of them as ever, and what it changes is noted here with the line it is seen from. That costs the
 * program some 300 cycles a store; only a program with such an interrupt switched on is asked for it.
 *
 * Most of those stores are not the picture's: the first engine's page has the interrupts' and the divider's registers too, and the DSi library puts
 * all of the latter back at the end of every interrupt, 16 stores a line (games 103, 374). An interrupt then takes longer than a line: its values
 * come a line late, and every eighth is missing. So if one came late, a second picture is noted: the first one has shown behind which of those
 * stores nothing for the picture followed before the next interrupt, and from there on the first engine's page is open until that one comes. And while
 * the first one is played, the interrupt behind one that took longer than its line runs with both pages open: it catches up, and the picture on the
 * screen stays right. */
#include "home_keeper.h"
#include "home_lines.h"
#define NOTED ((KprLines *)KPR_LINES)
_Static_assert(KPR_LINES + sizeof(KprLines) <= KPR_LINES_ROWS, "the notes and their lists");
#define BOTH_WORD HLN_BOTH_WORD
#define OPEN_WORD HLN_OPEN_WORD
#define LINES_WAIT 6u                        /* pictures: the notes end by themselves if nobody asks for them any more */

SMALL static void linesStop(uint32_t why)
{
    KprLines *l = NOTED;
    HsvWatch *w = &hsvWatchState;
    if (!w->both) return;
    const bool ours = w->on && GET(w->region) == w->word;
    w->both = 0;
    if (ours) { w->word = PAGE_WORD; PUT(w->region, PAGE_WORD); }
    if (!ours || !l->stood) down(w, ours ? l->was : HWT_TAKEN);
    l->why = why;
    l->state = why == HLN_OK || why == HLN_FULL ? HLN_THERE : HLN_NONE;
}

SMALL static void linesFresh(uint32_t picture)
{
    KprLines *l = NOTED;
    l->picture = picture;
    l->count = 0;
    for (uint32_t i = 0; i < HLN_HALVES; ++i) { l->flags[0][i] &= HLN_KNOWN | HLN_HALF; l->flags[1][i] &= HLN_KNOWN | HLN_HALF; }
}
void linesPage(uint32_t word);
SMALL void linesPage(uint32_t word)
{
    HsvWatch *w = &hsvWatchState;
    if (!w->on || w->word == word || GET(w->region) != w->word) return;
    w->word = word;
    PUT(w->region, word);
}
/* The line a store of now is seen from: behind a line's end the next one */
SMALL static uint32_t linesBeam(void)
{
    const uint32_t y = REG16(0x04000006u), ends = REG16(0x04000004u) >> 1 & 1u, again = REG16(0x04000006u);
    return again != y ? again : y + ends;
}
/* The same, but an interrupt's stores (here: 1, they come with interrupts off) are all for the line it came for, also those that a trap has held up
 * beyond it. The old homebrew library's interrupts run with interrupts on, and without themselves among those that may come. */
SMALL static uint32_t linesLine(uint32_t here)
{
    KprLines *l = NOTED;
    uint32_t y = linesBeam();
    if (y - l->at < 3u) {
        if (y != l->at) l->over = 1;
        if (here || (l->may & ~REG32(0x04000210u))) y = l->at;
    }
    return y;
}
/* a store that is no picture's, at this place of the program */
SMALL static void linesHouse(uint32_t o, uint32_t v, uint32_t pc)
{
    KprLines *l = NOTED;
    uint32_t i = 0;
    pc &= ~1u;
    if (o == 0x214u && (v & 6u)) l->at = linesBeam();     /* a line's interrupt is taken from the pending ones: perhaps not the one that called (game 103) */
    while (i < l->houses && l->house[i] != pc) ++i;
    if (l->pass == 2u) {
        if (i < l->houses && !(l->follow >> i & 1u)) linesPage(PAGE_WORD);
        return;
    }
    linesLine(0);
    if (i == HLN_HOUSES) return;
    if (i == l->houses) { l->house[i] = pc; l->houses++; }
    l->seen |= 1u << i;
}
/* From the handler, with the store done (hsvWatchNote). pc: the program's place, bit 0: with interrupts off */
SMALL static void linesNote(uint32_t a, uint32_t v, uint32_t size, uint32_t pc)
{
    KprLines *l = NOTED;
    HsvWatch *w = &hsvWatchState;
    const uint32_t e = a >> 12 & 1u, o = a & 0xFFFu;
    if (!e && o >= 2u * HLN_HALVES) { linesHouse(o, v, pc); return; }
    if (o < 2u * HLN_HALVES) l->follow |= l->seen;
    if (e) for (uint32_t i = 0; i < size && o + i < 0x56u; ++i) { w->value[o + i] = (uint8_t)(v >> (8u * i)); w->known[o + i] = 1; }
    if (o >= 2u * HLN_HALVES) return;
    const uint32_t y = linesLine(pc & 1u), n = pictures();
    const bool drawing = y < 192u;
    if (drawing) {
        l->drawn = 1;
        if (n != l->picture) linesFresh(n);
    } else if (n - l->from > LINES_WAIT) { linesStop(HLN_LATE); return; }
    for (uint32_t i = 0; i < (size + 1u) / 2u; ++i, v >>= 16) {
        const uint32_t h = (o >> 1) + i;
        if (h >= HLN_HALVES || h == 2u || h == 3u) continue;    /* (the beam's own two) */
        uint16_t *const now = &l->now[e][h], x = size != 1u ? (uint16_t)v : (o & 1u) ? (uint16_t)((*now & 0xFFu) | (v & 0xFFu) << 8) : (uint16_t)((*now & 0xFF00u) | (v & 0xFFu));
        uint8_t *const f = &l->flags[e][h];
        if (size == 1u) {                                       /* one byte of the two: a value only when the other one has come, too */
            *f |= (uint8_t)(HLN_LOW << (o & 1u));
            if (!(*f & HLN_KNOWN) && (*f & HLN_HALF) != HLN_HALF) { *now = x; return; }
        }
        if (drawing && (!(*f & HLN_KNOWN) || *now != x || HLN_START(h))) {
            if (!(*f & HLN_CHANGED)) { l->first[e][h] = *now; *f |= *f & HLN_KNOWN ? HLN_CHANGED | HLN_FIRST : HLN_CHANGED; }
            if (l->count < HLN_EVENTS) l->event[l->count++] = x | y << 16 | h << 24 | e << 30;
            else l->why = HLN_FULL;
        } else if (!drawing && l->drawn && (*f & (HLN_KNOWN | HLN_CHANGED | HLN_FIRST)) == HLN_KNOWN && *now != x) {
            l->first[e][h] = *now;
            *f |= HLN_FIRST;
        }
        *now = x;
        *f |= HLN_KNOWN;
    }
}
/* the same of a transfer that came through the library's routine (hsvWatchSent) */
SMALL static void linesSent(uint32_t from, uint32_t to, uint32_t count, uint32_t size, uint32_t how, bool good)
{
    for (; count && (to & 0xFFFu) < 2u * HLN_HALVES; --count, to += size) {
        if (good) linesNote(to, size == 4u ? REG32(from) : REG16(from), size, 0);
        else for (uint32_t i = 0; i < size; i += 2u) NOTED->flags[to >> 12 & 1u][((to & 0xFFFu) + i) >> 1] &= (uint8_t)~(HLN_KNOWN | HLN_HALF);
        if (!how) from += size;
    }
}

SMALL bool kprLinesSeen(void)
{
    KprLines *l = NOTED;
    if (!hsvWatchState.both) return false;
    const bool drawing = REG16(0x04000006u) < 192u, late = !(REG16(0x04000004u) & 2u) && (REG32(0x04000210u) & REG32(0x04000214u) & 2u);    /* (that line's end is over) */
    const bool open = drawing && l->pass == 1u && (late || l->over);
    const uint32_t beam = linesBeam();
    if (drawing && (l->may & 2u) && beam - l->at - 2u < 192u) l->late |= HLN_SKIPPED;       /* (the last one came for a line further up than the one before) */
    l->at = beam;
    l->seen = l->over = 0;
    linesPage(open ? OPEN_WORD : BOTH_WORD);
    if (!drawing) return !l->drawn && pictures() - l->from < 3u;
    l->drawn = 1;
    if (late || open) l->late |= HLN_CAME_LATE;
    return true;
}
SMALL bool kprLinesReady(uint32_t seq)
{
    KprLines *l = NOTED;
    HsvWatch *w = &hsvWatchState;
    if (w->magic != 0x48435457u) return true;                  /* no watch in this program, and this memory is not ours either */
    if (w->both) {
        if (l->seq == seq && !l->drawn && pictures() - l->from < 3u && REG16(0x04000006u) >= 192u) return false;     /* (another interrupt in the same blank) */
        if (l->seq == seq && l->pass == 1u && (l->late & HLN_CAME_LATE) && l->count && l->houses && REG16(0x04000006u) >= 192u && w->on) {
            l->pass = 2;
            l->drawn = l->late = 0;
            l->from = pictures();
            linesFresh(l->from);
            return false;
        }
        linesStop(REG16(0x04000006u) < 192u ? HLN_LATE : l->why);
        if (l->seq == seq) return true;
    }
    if (l->seq != seq) l->tries = 0;
    l->seq = seq;
    l->state = HLN_NONE;
    l->why = HLN_OK;
    l->count = 0;
    /* an interrupt at the end of each line or at one line, switched on on both sides */
    if (!((REG32(0x04000210u) >> 1) & (REG16(0x04000004u) >> 4) & 3u) || REG16(0x04000006u) < 192u || ++l->tries > 4u) return true;
    l->may = (uint8_t)(REG32(0x04000210u) & (REG16(0x04000004u) >> 3) & 6u);
    l->stood = (uint8_t)w->on;
    l->was = (uint8_t)w->why;
    if (!w->on && w->vector) up(w, w->vector);
    if (!w->on || GET(w->region) != w->word) { l->why = HLN_NO_WATCH; return true; }
    for (uint32_t i = 0; i < HLN_HALVES; ++i) l->flags[0][i] = l->flags[1][i] = 0;
    for (uint32_t e = 0; e < 2u; ++e) {                        /* the words that can be read, and the second engine's from the watch's notes */
        static const uint8_t back[8] = { 0x00, 0x02, 0x08, 0x0A, 0x0C, 0x0E, 0x48, 0x4A };
        for (uint32_t i = 0; i < 8u; ++i) { l->now[e][back[i] >> 1] = REG16(0x04000000u + (e << 12) + back[i]); l->flags[e][back[i] >> 1] = HLN_KNOWN; }
    }
    if (l->stood) for (uint32_t o = 0x10; o < 0x56u; o += 2u) if (w->known[o] & w->known[o + 1u]) {
        l->now[1][o >> 1] = (uint16_t)(w->value[o] | w->value[o + 1u] << 8);
        l->flags[1][o >> 1] = HLN_KNOWN;
    }
    l->drawn = l->late = l->over = l->houses = 0;
    l->follow = l->seen = 0;
    l->at = 0x1000;                          /* (no interrupt yet) */
    l->pass = 1;
    l->from = l->picture = pictures();
    w->both = 1;
    w->word = BOTH_WORD;
    PUT(w->region, BOTH_WORD);
    return false;
}
