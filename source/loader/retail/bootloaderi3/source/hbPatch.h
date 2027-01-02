/*
 * hbPatch.h - what is changed in a homebrew program when it is loaded, so that
 * Home's resident part (common/include/home_keeper.h) can hold it. The same
 * rules for every program; none is named. Plain C: the tests run it on a
 * computer over whole folders of programs.
 */
#ifndef HB_PATCH_H
#define HB_PATCH_H
#include <stdbool.h>
#include <stdint.h>

typedef struct HbImage {            /* one of the program's binaries, as it lies in memory */
    uint32_t *at;                   /* where it can be read and written */
    uint32_t base, bytes;           /* its address for the program */
} HbImage;

typedef struct HbPlaces {           /* addresses in the resident part */
    uint32_t handler9, handler7;    /* the words that hold the program's own interrupt handlers */
    uint32_t end9;                  /* code: r8 = the smaller of r8 - 0xC000 and the resident part's start; back to lr */
    uint32_t vector9;               /* code: a first processor interrupt that does not come through the BIOS */
    uint32_t end;                   /* the resident part's start: the program's memory ends here */
    uint32_t rights9;               /* code: like vector9, from a stub in the program's fast memory that has opened its protection map; r0 = the map */
    uint32_t side9;                 /* room for HB_SIDE pieces of three instructions */
    uint32_t *side;                 /* the same, where it can be written */
    bool twl;                       /* the program runs in DSi mode */
    uint32_t wait9;                 /* code: 13 pieces of three instructions, one for each register: waits for the vertical blank, takes a request in it */
} HbPlaces;

#define HB_SIDE 8

typedef struct HbFound {
    uint32_t vector9, vector7;      /* literals of the BIOS's interrupt pointer that were redirected */
    uint32_t table9;                /* the program has a vector table of its own: its address, 0 = none */
    uint32_t irq9;                  /* the handler that stood in that table */
    uint32_t fault9;                /* and its code for a fault in it does as the console's: the pointer it calls, 0 = it does not */
    uint32_t end9, end7;            /* places that said where memory ends */
    uint32_t small9;                /* it uses 4 MB only (the oldest library): its protection unit now lets it reach the resident part */
    uint32_t again;                 /* such a program's addresses of the 4 MB that come again behind them: they are at 0x0C000000 now */
    uint32_t map9;                  /* its own protection maps that have a region for the resident part now */
    uint32_t code9;                 /* it makes its vectors by itself in its fast memory: where the address of its interrupt code stood */
    uint32_t area9;                 /* it keeps a file's start in one large area, with the resident part in it: that area is smaller now */
    uint32_t mail;                  /* message loops whose last look at the inbox is now made with interrupts off */
    uint32_t waits;                 /* loops that wait for the vertical blank by looking, for a program part that has interrupts off */
    uint32_t power;                 /* the newest library's thread that asks the power chip by itself when it starts: it reads its number now */
    uint32_t odd;                   /* uses of an interrupt pointer that are none of the known forms: left alone */
} HbFound;

#define HB_HELD9(f) ((f)->vector9 || (f)->table9 || (f)->code9)
#define HB_HELD(f)  (HB_HELD9(f) && (f)->vector7 && ((f)->end9 || (f)->end7 || (f)->small9 || (f)->area9) && !(f)->odd)

/* the part of it that a program needs that is not held: end and side9, side of the places are used */
void hbMemory(const HbImage *arm9, const HbImage *arm7, const HbPlaces *to, HbFound *found);
void hbPatch(const HbImage *arm9, const HbImage *arm7, const HbPlaces *to, HbFound *found);
/* An emulator that gets its game as a disk in memory (home_brewsave.h): where it loads the game's save file, and where its save memory lies then.
 * False: no such emulator, or not all is found: nothing is changed. Its places (save->hook) go to the pieces at around9 then; was: what stood there. */
struct BrewSave;
bool hbSave(const HbImage *arm9, uint32_t around9, struct BrewSave *save, uint32_t was[4]);
/* Where a program has the two words by which it is told that Home comes (brew7.c), 0: it has none */
uint32_t hbPause(const HbImage *arm9);
/* the DSi half of the second processor's program, only if it is held */
void hbPower(const HbImage *arm7i, HbFound *found);
#endif
