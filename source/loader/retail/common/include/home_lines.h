/* home_lines.h - the line effects of a program inside the hold (home_keeper.h): what changes in the picture registers from line to line, and goes on
 * changing while the program does not run.
 *
 * Two kinds. Its own transfers at every line's end, out of memory that is Home's during a visit. And what its interrupt handler writes there: noted
 * while one more picture is played, right before the visit (homehud/source/kept_lines.h). Both become lists beside the resident part, a row a line, sent
 * by channels of its own (homekeeper/source9/k9_lines.c); to the visit's supervisor they are the program's repeating transfers like any others. */
#ifndef HOME_LINES_H
#define HOME_LINES_H
#include <stdbool.h>
#include <stdint.h>

#define HLN_HALVES 56u                       /* the halfwords 0x00 to 0x6E of a page of registers */
#define HLN_EVENTS 1536u                     /* eight halfwords that change on every line */
#define HLN_LISTS  4u
#define HLN_HOUSES 16u
enum { HLN_NONE = 0, HLN_THERE = 0x454E494Cu };
enum { HLN_OK = 0, HLN_FULL, HLN_UNDECODED, HLN_NO_WATCH, HLN_LATE };       /* why there are no notes, or not all */
/* late: a call came late, or was let through unnoted; one for a line's end did not come at all, the one before took too long */
enum { HLN_CAME_LATE = 1, HLN_SKIPPED = 2 };
/* flags: `now` is known; it changed on the way down; `first` is known. HLN_FIRST without HLN_CHANGED: the picture had one value from top to bottom, and
 * behind its last line it got another one, which stands there when the visit begins (game 374).
 * HLN_LOW, HLN_HIGH: that byte of `now` alone was stored, and nobody knows the other (a window's edges are set byte by byte): no value yet, in no list,
 * and only this byte may be put back. Both: known. */
enum { HLN_KNOWN = 1, HLN_CHANGED = 2, HLN_FIRST = 4, HLN_LOW = 8, HLN_HIGH = 16, HLN_HALF = 24 };
/* the watch's region: 0x04000000, 8 KiB, on; the same, off */
#define HLN_BOTH_WORD 0x04000019u
#define HLN_OPEN_WORD 0x04000018u
/* a register that is not only a value: the starting points of the two turned layers. A store there begins the count anew, whatever it says */
#define HLN_START(h) (((h) & 0x37u) >= 0x14u && ((h) & 0x34u) == 0x14u)     /* 0x28-0x2E, 0x38-0x3E */
typedef struct HlnList {
    uint32_t from, to, control;              /* the rows; where a row goes; the address of its channel's control word, upper half */
    uint16_t bytes, units, how, pad;         /* of a row; the channel's count and control */
    const uint16_t *left;                    /* what stands in those words when the list is over */
} HlnList;
typedef struct KprLines {
    uint32_t state, why;                     /* HLN_THERE: the events are those of the last whole picture before the visit `seq` asked for */
    uint32_t seq, tries;
    uint32_t from, picture;                  /* the picture's number at the start; the one the events are of */
    uint32_t count;
    uint8_t  drawn, stood, was, may;         /* a line has been drawn since the start; the watch stood before, or why not (HWT_*); its interrupts at a line */
    uint32_t lists, times;                   /* what is played, and how often the rows stand there one behind the other */
    uint32_t left;                           /* words of the second engine's that changed and are in no list */
    HlnList  list[HLN_LISTS];
    uint32_t channel[4][3];                  /* the program's own transfer registers, switched off */
    uint16_t now[2][HLN_HALVES];             /* each word as it stands */
    uint16_t first[2][HLN_HALVES];           /* and as it stood when the picture began, for those that changed then or right behind it */
    uint8_t  flags[2][HLN_HALVES];
    uint32_t event[HLN_EVENTS];              /* in the order of the beam: value | the line it was first seen on << 16 | halfword << 24 | engine << 30 */
    /* the stores into the first engine's page that are no picture's (an interrupt's bookkeeping, the divider), by the program's place: */
    uint32_t house[HLN_HOUSES];
    uint32_t follow, seen;                   /* bits: a store for the picture came after it, before the next interrupt; it came in this one */
    uint8_t  houses, pass, late, over;       /* how many; the first or the second picture; HLN_CAME_LATE, HLN_SKIPPED; the last one took longer than its line */
    uint32_t at;                             /* the line this interrupt's stores are for */
    uint32_t store;                          /* third picture (pass 3, the program stands: lines9.c): void (uint32_t address, uint32_t value, uint32_t size,
                                                const uint32_t *frame), instead of the notes; frame: sv_watch_abort.s, [1] the program's status word, [3] the store's place + 8 */
} KprLines;

/* in an interrupt, a visit asked for: true: it may begin. false: one more picture of play is needed for the notes. Called in a vertical blank */
bool kprLinesReady(uint32_t seq);
bool kprLinesSeen(void);                     /* first thing in every interrupt meanwhile. true: notes are being taken, there is nothing else to do in it */

/* The visit (k9_main.c), its transfers just stopped (stopped: their control words): the lists are made and run. */
void linesHold(const uint32_t *stopped, uint32_t seq);
void linesKeep(void);                        /* again and again, at least once in every blank: from the start for the next picture */
void linesPause(bool on);                    /* the supervisor does that itself meanwhile */
void linesOff(void);                         /* nobody does it for a while: the channels off, too (linesPause(false) goes on) */
void linesEnding(void);                      /* some lines before the end: it is made ready */
void linesFree(void);                        /* the end, behind the last line that is drawn without the program: all as it left it */
uint32_t linesNumbers(void);                 /* for the visit's record */
#endif
