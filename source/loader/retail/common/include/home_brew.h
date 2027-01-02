/*
 * home_brew.h - Home in a homebrew program: what the resident part (home_keeper.h)
 * gets in a game from its card engine, and what a homebrew program has not.
 * It lies right before the resident part, which has the line effects' notes behind it.
 * Contract between the boot code (bootloaderi3) and its part that stays
 * (bootloaderi3/resident), which is built into it.
 */
#ifndef HOME_BREW_H
#define HOME_BREW_H
#include "home_supervisor.h"
#include "home_keeper.h"

#define BREW_BASE   0x02F67000u             /* (a number: the Makefile reads it; also in brew.ld) the program's memory ends here */
#define BREW_END    KPR_BASE
#define BREW_MAGIC  0x57455242u             /* 'BREW' */
#define BREW_WAY_BYTES 256u                 /* the way back to the menu, with home_close.h's words behind it */
#define BREW_SAY_CARD 1u                    /* the card was changed: Home can not open */
#define BREW_SAY_SAVE 2u                    /* this game's progress can not be saved */
#define BREW_SAY_AGAIN 3u                   /* this time it was not: the next visit tries again */
#define BREW_SAY_DEAD 4u                    /* the card does not answer, did not take the program's memory or not give Home: it can not open */
#define BREW_FAST   0x03800000u             /* the second processor's own memory that the exact steps borrow (KprCe7.fast) */

typedef struct BrewHeader {
    uint32_t magic, bytes;                  /* loadable bytes from BREW_BASE */
    uint32_t bssEnd;                        /* zeroed from there up to here */
    /* made by the build */
    uint32_t hand;                          /* const KprCe7 *, for the resident part's second-processor half */
    uint32_t start9;                        /* the first processor's first instruction: puts the entry in place, then goes to entry9 */
    uint32_t end9, vector9;                 /* HbPlaces (hbPatch.h) */
    uint32_t device;                        /* struct mmcdevice: the card as the boot code found it */
    uint32_t way;                           /* char[BREW_WAY_BYTES] */
    /* set by the boot code */
    uint32_t entry9;                        /* the program's own first instruction */
    uint32_t install9;                      /* KprHeader.install of the first processor's half */
    uint32_t handler9;                      /* and its word with the program's interrupt handler */
    uint32_t table9;                        /* the handler of a program with a vector table of its own, 0: it uses the BIOS's */
    uint32_t hotkey;
    uint32_t frontId[2];                    /* the title to restart into, 0: none */
    uint32_t rights9;                       /* HbPlaces: made by the build */
    uint32_t bricked;                       /* the power chip does not answer: another way to restart */
    uint32_t side9;                         /* HbPlaces: made by the build */
    uint32_t wait9;                         /* HbPlaces: made by the build */
    uint32_t other9;                        /* KprHeader.other: made by the build */
    uint32_t taken9, stack9;                /* KprHeader.taken, and the stack for it: set by the boot code */
    uint32_t say9;                          /* void (uint32_t BREW_SAY_*): a few words to the player (say9.c): made by the build */
    uint32_t save, around9;                 /* BrewSave, and the pieces of code around what an emulator does with its save memory (home_brewsave.h, BSV_AROUND): made by the build */
    uint32_t filed;                         /* BrewFiled: made by the build */
    uint32_t tick9;                         /* a word for the program's handler, in place of handler9, when a save is to be looked after at each vertical blank
                                               (self9.c, brew.s brewTick9): made by the build */
    uint32_t ticks;                         /* 1: it is to be so: set by the boot code */
    uint32_t pause;                         /* the two words by which the program is told that Home comes (brew7.c), 0: it has none. Set by the boot code */
} BrewHeader;

/* What a program's card driver reads into one area of memory is noted (home_keeper.h KPR_FILED). */
typedef struct BrewFiled {
    uint32_t page9;                         /* code: KprHeader.filed; made by the build */
    uint32_t start, end;                    /* the area; set by the boot code */
    uint32_t stayed, again;                 /* for the tests: pages that were not written, in all visits; of these, read again */
} BrewFiled;
extern unsigned long long brewSum(unsigned int start, unsigned int end, unsigned long long sum);        /* sum.s; 0 to begin with, then what came */
static inline unsigned int brewSumEnd(unsigned long long sum)
{
    const unsigned int s = (unsigned int)sum, t = (unsigned int)(sum >> 32);
    return (s ^ (t >> 15 | t << 17)) * 0xFB15u;
}

#endif
