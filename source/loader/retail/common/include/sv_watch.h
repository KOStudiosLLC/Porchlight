/* sv_watch.h - the note of what a game last wrote to the second engine's write-only words (interface 2.7, section 6e).
 *
 * That engine's picture can only be painted (sv_paint.h), and a picture needs the game's scroll, rotation, window and
 * blend words, which nothing can read back. So one unused region of the game's own memory protection makes that engine's
 * page of registers readable only: a store to it comes to the handler in sv_watch_abort.s through the console's exception
 * code, is done there as the game meant it, and noted here. Nothing is ever guessed: a word that was written while the
 * watch did not stand has no value, and then there is no picture.
 *
 * A word that changes while a picture is drawn and then stays is no line effect: the held engine shows all of the picture with it. A word
 * that changes twice in one picture, or in it and again in the blank after it, is - if the picture before had it too:
 * then there is no photo (HsvWatch.split). Once alone is a layer switched off while its picture is loaded; the held engine shows what came last. Which
 * picture it is the ARM7 counts (HsvHud.pictures), so what was long ago is known to be over although the game wrote nothing since.
 *
 * It stands only while it is of use: from the game's first card read on (nothing has been drawn before that), away after
 * HWT_TOP_RUN stores in a row with the main engine on the top screen if they came faster than HWT_FEW a picture (pictures with a
 * line effect do not count; game 59 has 17, shows a menu for as long as the player likes, swaps the
 * screens and never writes its scroll again), away in
 * a picture with more than HWT_MANY stores on its way down, or with more than HWT_LINES once it has sat out HWT_EFFECTS of
 * those (line effects), and back at a card read with the main engine below. A block transfer is seen by no protection unit: the game's are noted at their
 * start, in its library's own routine (sv_watch.c hook). For one that comes from elsewhere a channel that still points
 * into the page is looked for at every card read and at the press, and whether the words that can be read back are what
 * was noted; then what is not known is forgotten. */
#ifndef SV_WATCH_H
#define SV_WATCH_H
#include <stdint.h>
#include <stdbool.h>
#include "sv_paint.h"


#ifndef HWT_TOP_RUN
#define HWT_TOP_RUN  8192u                   /* four seconds of a busy game; many show their first pages with the main engine on top */
#endif
#define HWT_FEW      32u                     /* so many stores a picture cost at most 1 % of the game's time (about 360 cycles each) */
#define HWT_LINES    64u                     /* more stores than this on the way down one picture: a line effect */
#define HWT_MANY     256u                    /* more than this: away at once */
#define HWT_EFFECTS  600u                    /* pictures with a line effect it sits out in all, ten seconds: an opening
                                              * with one may write words that are never written again */
#define HWT_TRIES    8u                      /* so often it may be put back after line effects */


enum { HWT_OK = 0, HWT_OFF, HWT_NOT_YET, HWT_NO_REGION, HWT_NO_UNIT, HWT_TOP, HWT_LINE_EFFECTS, HWT_UNDECODED, HWT_TRANSFER, HWT_TAKEN };
#define LEND_WIDE 8u                         /* kprLend (k9_state.h OTHER_LEND): region 0 has to be made wide for it */
typedef struct HsvWatch {
    uint32_t magic;                          /* 'WTCH', for the tools */
    uint32_t on;                             /* it stands (as far as this side knows) */
    uint32_t region, word;                   /* the region's number, its register's word */
    uint32_t was[4];                         /* that region's word, rights, cache and buffer bits as the game had them */
    uint32_t vector, before;                 /* where the console looks for the handler of exceptions; whose it was */
    uint32_t why;                            /* HWT_*: why it does not stand */
    uint32_t count, stands, lost, undone;    /* stores noted; times put up; times found taken away by the game; stores not decoded */
    uint32_t topRun;                         /* stores in a row with the main engine on top */
    uint32_t tries;                          /* times it went for line effects */
    uint16_t in;                             /* stores while the picture was drawn */
    uint16_t moved;                          /* set by hsvWatchStands: a word went two ways on the way down the picture just shown */
    uint16_t splitBefore;                    /* the picture before `split` in which a word went two ways */
    uint8_t  look, hookTries;                /* a transfer into the page has shown itself (sv_watch.c hook); times its routine was looked for */
    uint8_t  recent, reset;                  /* a word changed while a picture was drawn, not long ago; the library's own reset (hsvWatchNote) */
    uint8_t  dealt;                          /* channels whose clear was that reset's, its four words written since (a bit each) */
    uint8_t  wide;                           /* regions changed to make room for it: 1 = 0, 1 and 3 (sv_watch.c widen), 2 = 0 alone (join) */
    uint8_t  known[0x58];                    /* 1 = the byte's value is noted, 2 = the top line's is, a list has it from there on (sv_watch.c hsvWatchSent) (at 80: the tools read it) */
    uint8_t  value[0x58];
    uint32_t drawn, split;                   /* pictures (hsvWatchNote): the last with a store on its way down; the last in which a word went two ways */
    uint16_t mid[0x58];                      /* and for each byte the last in which it changed on the way down */
    uint32_t sent[4][2];                     /* each channel's last transfer that came through the hooks: from, to */
    uint32_t effects;                        /* pictures with a line effect so far */
    uint8_t  hooked, compared, quiet, topped; /* hooks in place; the picture (its low byte) in which a card read last compared the words that can be read; stores that changed nothing; channels (a bit each) that began with the entry before their list in place (hsvWatchSent) */
    uint32_t runFrom;                        /* the picture in which topRun began (or before it) */
    uint32_t entry;                          /* what stands in the exception pointer: two words of ce9's that lead to the handler (exceptionHandler.s) */
    uint8_t  begun[4];                       /* the picture (its low byte) in which each channel's list for the line ends was last started */
    uint8_t  hot, next, both, pad;           /* line effects of the game's own are looked after (sv_lines.h); how long the short look will do (sv_watch.c hsvWatch);
                                              * inside the hold: it covers the first engine's page too, for one picture (kept_lines.h) */
#ifdef KPR_PART
    uint32_t lent;                           /* 1: a program without a card engine: it stands only while line effects are noted (hsvWatchLend) */
#endif
} HsvWatch;
extern HsvWatch hsvWatchState;
#define HSV_WATCH_STACK 208u                 /* its own stack in the console's exception mode; right behind it lies what it puts aside, then the state (homehud.ld) */
#define HSV_WATCH_SAVE  72u
/* Painter and watch are part of the pill's file (homehud): the supervisor finds them here (HsvImageHeader.top; 0: not there or switched off). */
typedef struct HsvTop {
    HsvWatch *state;
    bool (*words)(SvPaint *in, uint64_t need, uint64_t *unknown);
    uint32_t (*stands)(const uint32_t *cp15);
    uint64_t (*needs)(const SvPaint *in, uint32_t *why);
    void (*lines)(SvPaint *in, uint16_t *out, uint32_t from, uint32_t to);
    /* the painter runs in the processor's own fast memories (three times as quick): in and out around its lines, with the
     * supervisor's memory map. dtcm: where the game has its; keep: HSV_PAINT_KEEP bytes of the supervisor's. Sets in->pal and in->work. */
    void (*begin)(SvPaint *in, uint32_t dtcm, uint32_t *keep);
    void (*end)(uint32_t dtcm, const uint32_t *keep);
    /* after stands: is what this repeating transfer (the address of its control word's upper half) does known, line by line? */
    bool (*lined)(uint32_t cntHigh);
    /* the second engine's picture of the held game out of what is put aside of it, while Home runs (homeGuestAbi.h HGA_DISP_PAINTS): HGA_LOWER_ROWS rows from
     * row `from` on into the picture at `to`; false: that game has none that can be painted. from 0 begins, the others follow. room: HSV_PAINT_ROOM bytes that
     * nobody else touches in between. The supervisor's memory map, no interrupts. */
    bool (*aside)(SvPaint *in, uint32_t to, uint32_t from, uint32_t dtcm, uint32_t *keep, uint8_t *room);
} HsvTop;
#define HSV_PAINT_ROOM 0xBFA0u
#define HSV_PAINT_KEEP 0x5000u
extern const HsvTop hsvTop;

void hsvWatchLend(uint32_t vector, uint32_t *entry);  /* homebrew, once, before the program begins. vector: where its console's exception code looks */
void hsvWatch(uint32_t valueBits, uint32_t *entry);   /* under the game's memory map, by ce9 at each card read; entry: ce9's two words (exceptionHandler.s) */
/* the words the picture needs, from the notes: true if every one of them is known (in->hidden filled) */
bool hsvWatchWords(SvPaint *in, uint64_t need, uint64_t *unknown);
/* does it stand in the game's registers as hsvCp15Read kept them? 0, or why the notes are worth nothing (HWT_*) */
uint32_t hsvWatchStands(const uint32_t *cp15);
#endif
