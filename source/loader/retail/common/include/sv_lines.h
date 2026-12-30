/* sv_lines.h - line effects a game makes itself, by the first processor at each line's end (interface 2.7, section 6e).
 *
 * The write watch (sv_watch.h) costs the game some 400 cycles for each store into the second engine's page. A game that stores
 * there at the end of every line has no time for that, so the watch used to go away, and with it the picture. Now the stretch
 * of code that does these stores is read: if it is straight on, with interrupts off, and the place of each of its stores is
 * certain, it runs from a copy that opens the page for as long as it takes and writes down what it stored, one row for
 * each run, in a ring that holds more than one picture. All other stores go through the watch as before. The game's own code has
 * one instruction changed, a jump to the copy, and gets it back when the watch goes. Of Thumb code the copy is the same in ARM
 * instructions, and four of its own are changed. Two such routines at each line's end (game 143 while its picture is wiped away)
 * write one row together.
 *
 * At the press the ring has the picture just shown, line by line. Nothing is guessed: rows that are not of
 * that picture, a store between two runs, a word nobody has seen: no picture. */
#ifndef SV_LINES_H
#define SV_LINES_H
#include "home_supervisor.h"
#include "sv_watch.h"

#define HSL_ROWS   256u
#define HSL_ROW    32u                       /* bytes: the display status and line, what was stored (4 .. 27), the status word */
#define HSL_BLOCKS 3u
#define HSL_STORES 8u
#define HSL_WAYS   7u                        /* places of the transfer routine as ARM code: at most seven in 386 game files */
/* why there is no picture */
enum { HSL_OK = 0, HSL_NONE, HSL_NOT_BLANK, HSL_LONG, HSL_OLD, HSL_BETWEEN, HSL_UNKNOWN, HSL_SPRITES, HSL_DIFFERS, HSL_NO_ROOM };
typedef struct HsvLines {
    /* From the watch, in the console's exception mode. seen: a picture has more stores than the watch can bear, this one is from the
     * instruction frame[3] - 8 with the status word frame[1]. True: it is looked after from here on (and a Thumb routine may be led into the copy there). */
    bool (*seen)(HsvWatch *w, const uint32_t *frame);
    void (*noted)(uint32_t o, uint32_t size);          /* a store that came through the watch */
    void (*off)(void);                                 /* the watch goes: the game's code as it was */
    const uint8_t *hot;                                /* for each word of the page (its address / 2): these stores go to it, its note is not what stands there */
    void (*rows)(void);                                /* the power button went down: rows from here on (until then the copy writes none) */
    void (*again)(HsvWatch *w, const uint32_t *frame, uint32_t a, uint32_t *save);     /* a store like this one, to a, of as many bytes as a's upper three bits say (2 or 4), may take the short way for the rest of this picture (sv_again.s) */
    void (*first)(void);                               /* where the handler goes first otherwise: a store in the blank, the library's copy (sv_again.s hsvFirst) */
    void (*place)(uint32_t k, uint32_t *c, uint32_t hook);      /* the hook in the game's transfer routine (sv_hook.c) */
    const uint32_t (*ways)[16];                        /* where its branch leads */
} HsvLines;
extern const HsvLines hsvLines;
typedef struct HsvLinesNeed { uint64_t need, unknown; uint32_t why; } HsvLinesNeed;      /* the words the picture depends on; unknown ones; svPaintNeeds' why */
#ifdef HSV_KEPT                              /* a visit inside the hold: the resident part has them in lists of its own, which run all through it (home_lines.h) */
static inline bool hsvLinesReady(bool now) { return now; }
static inline void hsvLinesTaken(void) {}
static inline uint32_t hsvLinesTake(const HsvWatch *w) { (void)w; return HSL_NONE; }
static inline void hsvLinesRow(SvPaint *in, uint32_t y) { (void)in; (void)y; }
static inline uint32_t hsvLinesHold(SvPaint *in, const HsvTop *top, HsvLinesNeed *N, uint8_t *to, uint32_t bytes, uint32_t free) { (void)in; (void)top; (void)N; (void)to; (void)bytes; (void)free; return HSL_NONE; }
static inline void hsvLinesMove(const uint8_t *from, uint8_t *to) { (void)from; (void)to; }
static inline void hsvLinesArm(HsvRearm *list) { (void)list; }
static inline uint32_t hsvLinesStacks(HsvWatch *w) { (void)w; return 0; }
static inline bool hsvLinesEnd(HsvRearm *list) { (void)list; return false; }
#else
extern uint32_t hsvWays[HSL_WAYS][16];
void hsvPlace(uint32_t k, uint32_t *c, uint32_t hook);
/* From the supervisor, the game paused in a blank before its handler ran: the picture just shown, from the ring. 0 or HSL_* */
bool hsvLinesReady(bool now);
void hsvLinesTaken(void);
uint32_t hsvLinesTake(const HsvWatch *w);
void hsvLinesRow(SvPaint *in, uint32_t y);             /* the painter's words for line y (0 first, then each) */
/* while the game stands: transfers do its line effects (sv_main.c, ps->rearm); elsewhere; and the end, the words as the game had them */
uint32_t hsvLinesHold(SvPaint *in, const HsvTop *top, HsvLinesNeed *N, uint8_t *to, uint32_t bytes, uint32_t free);      /* in 0: the lists alone. 0 or HSL_* */
void hsvLinesMove(const uint8_t *from, uint8_t *to);
void hsvLinesArm(HsvRearm *list);
uint32_t hsvLinesStacks(HsvWatch *w);                  /* the deepest use since the last visit, in bytes: of the watch's stack, and << 16 of the one here */
bool hsvLinesEnd(HsvRearm *list);                      /* true: there were some; their channels are to be put back */
#endif
#endif
