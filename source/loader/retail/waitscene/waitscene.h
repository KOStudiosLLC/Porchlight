#pragma once
/* The scene that fills the wait before a game: beads in the colours of its icon pour onto the lower screen, jump up
 * through the hinge and lay the icon on the upper one; an iron melts them together and the picture leaps into the game.
 * One player (source/wait.c), a program of its own at WAIT_CODE in the ARM9's ITCM, which every program that runs
 * meanwhile leaves alone; each calls it at the vertical blank and tells it how long the loading still takes.
 * lanes/T/DESIGN.md says who draws when. */
#include <stdint.h>
/* THE ONE SWITCH. 2: the beads come by parts of the picture, follow the loading, and Home lays the last of them (source/).
 * 1: the scene as it was up to kit k12j, bit for bit (before/). Home asks the scene what it left, so it goes with both. */
#ifndef WAIT_SCENE
#define WAIT_SCENE 2
#endif

/* THE SOUND of it (beadsound/voice.h), where Home gets ready before a game in DS mode. 1: with it; 0: the scene as without all this. */
#ifndef WAIT_VOICE
#define WAIT_VOICE 1
#endif

/* ---- what the menu leaves in main RAM for the program it starts ------------------------------------------------- */
#define WAIT_BLOCK   0x02001000u
#define WAIT_MAGIC   0x54494157u        /* "WAIT" */
#define WAIT_VERSION 1u
#define WAIT_PAPER   2u                 /* the same, and both screens show their paper already (paper.h): no layer, the first engine above */
#define WAIT_DEEP    (WAIT_SCENE == 1 ? 0u : 4u)   /* added to either by a menu whose theme is dark: the same paper, deep instead of pale, so that nothing flashes */
#define WAIT_BLACK   (WAIT_SCENE == 1 ? 0u : 8u)   /* added too for a program whose first picture is black (a GBA game's): the leap ends in black, not in white */
#define WAIT_ADDED   (WAIT_DEEP | WAIT_BLACK)
/* THE OTHER PLAYER (0still.bin, the same source with this set): no beads. TWO FINISHED PICTURES stand there already, the menu's own, and go on standing: a game that waits comes back
                                         * into them (home_hop.h). The first engine shows block B, 256 x 192 in 15 bit (display mode 2); the second one layer 3 from
                                         * blocks H and I, 256 colours, map word 0x4083 (behind all else: that tells it from the beads), screen word 0x00010805, scale 1; which of them is above is as POWCNT1 says. The block is as ever; its icon is not looked at */
#ifndef WAIT_STILL
#define WAIT_STILL 0
#endif
#ifndef WAIT_TEST_STILL
#define WAIT_TEST_STILL 0               /* 1, 2: a test build draws two grids itself at every start with the scene; 2: the first engine below */
#endif
#define WAIT_GOES_ON 0x4E4F4157u        /* "WAON" in place of the magic: the menu has started the scene, and it is on */
typedef struct {
    uint32_t magic, version;
    uint8_t  code[4];                   /* the game's: settles paper, order and heap */
    uint32_t seed;                      /* its header's CRC, for homebrew with the same code */
    uint16_t palette[16];               /* its icon as it is in the banner; colour 0 is a hole */
    uint8_t  tiles[512];
    uint32_t sum;                       /* waitSum over all before it */
} WaitBlock;
static inline uint32_t waitSum(const void *data, uint32_t bytes)
{
    const uint8_t *b = (const uint8_t *)data;
    uint32_t s = 0x811C9DC5u, i;
    for (i = 0; i < bytes; ++i) s = (s ^ b[i]) * 0x01000193u;
    return s;
}

/* ---- the player's head: the same in every program, at the start of its code -------------------------------------- */
#define WAIT_CODE    0x01002000u        /* up to the end of the ITCM, 24 KB */
#define WAIT_ROOM    0x6000u
#define WAIT_ALIVE   0x45564C41u        /* "ALVE" */
#define WAIT_WORK    8192u              /* bytes of scratch at the start, not needed later */
typedef struct {
    uint32_t alive, dead;               /* WAIT_ALIVE and its complement while the scene is on */
    /* on with it; the block's sum is right. Turns the screens on; both stay white until the first frame */
    int  (*start)(const WaitBlock *block, void *scratch);
    void (*frame)(void);                /* at each vertical blank */
    void (*expect)(int frames, int after);      /* the loading takes about so many frames more, and so many after its present work */
    void (*irq)(void);                  /* the interrupt handler for a program that has none */
    /* what the supervisor's hsvSeal does, with the scene going on: that one needs the ITCM for itself. It follows the
     * reading of the image: *read bytes are there; WAIT_NO_IMAGE ends it */
    uint32_t (*seal)(uint32_t bytes, const volatile uint32_t *read);
    volatile uint32_t over;             /* the leap is done and both screens are white */
    volatile uint32_t part;             /* which program calls it: WAIT_IN_ */
    void (*tell)(void);                 /* its numbers (WaitTold), into the mailbox to the ARM7 */
    /* the menu's last call, for the way into the first program: this processor waits here, with the scene, while the ARM7
     * clears the memory, reads that program and names its start (the menu's boot helper, clearMasterBright on). No
     * protection unit, no caches, the TCMs as host() says in head.h; the block lies at WAIT_BLOCK. Never returns. */
    void (*host)(void);
    uint32_t hosts;                     /* WAIT_HOSTS: the menu asks for this very thing before it calls */
#if WAIT_VOICE && WAIT_SCENE != 1
    void *volatile say;                 /* the sound's piece, once a program has put one in place (Voice); 0: silent */
#endif
} WaitPlayer;
#define WAIT_HOSTS     0x31534F48u      /* "HOS1"; a new number when what the menu does for host() changes */
#define WAIT_IN_HELPER 1                /* 0: kept for the menu */
#define WAIT_IN_FIRST  2
#define WAIT_IN_SECOND 3
/* in expect's frames: they are those until the picture must be whole, because it will stand while Home gets ready; that
 * is now, and after is how long the leap may take then (source/stands.h) */
#define WAIT_STANDS 0x8000
#define WAIT_NOW    0x4000
#define waitPlayer ((WaitPlayer *)WAIT_CODE)
#define WAIT_NO_IMAGE 0xFFFFFFFFu
static inline int waitAliveAt(uint32_t address) { const WaitPlayer *p = (const WaitPlayer *)address; return p->alive == WAIT_ALIVE && p->dead == ~WAIT_ALIVE; }

/* ---- a start in numbers ------------------------------------------------------------------------------------------ */
/* One line for each start in a file on the card, if there is one (WAIT_FILE; lanes/T/tools/waits.py reads it): the oldest
 * line goes. Times in frames since the scene began, 0xFFFF: it never came to that; drawing in ticks of 1024 / 33.5 MHz,
 * about half a line. No scene: all 0 but the game, number and mark. */
#define WAIT_FILE  "sd:/_nds/nds-bootstrap/home/waits.bin"
#define WAIT_LINES 32
typedef struct {
    uint8_t  code[4];                   /* the game's */
    uint16_t beads, setUp;              /* setUp: what start() took, in ticks */
    uint16_t laid, leap, over, now;     /* the last bead lay; the leap began; it ended; the loading was done */
    uint32_t number;                    /* of the start; by the ARM7 */
    struct { uint16_t shown, missed, longest, average; } part[4];     /* pictures drawn and not drawn, by the program */
    uint32_t voice, spare, mark;        /* voice: the last picture in which the menu's launch sound still rang (voice.h, rang) */
} WaitTold;                             /* 64 bytes: the mailbox holds as many */

/* ---- how long a loading still takes: frames, measured (lanes/T/HANDOFF.md); bytes: of the game's main program ------ */
#define WAIT_HELPER 12                                                                              /* the boot helper, and the first program up to its main() */
/* Scene 2 has the numbers of twelve games with the card at the console's pace (lanes/OM/tools/calls.sh); scene 1 keeps the ones it was tried with. */
#define WAIT_FIRST_PROGRAM (WAIT_SCENE == 1 ? 58 : 78)                                              /* the first program, from its first picture */
static inline int waitBinaries(uint32_t bytes) { return WAIT_SCENE == 1 ? 17 + (bytes >> 17) : 21 + bytes / 55400u; }                       /* the second one starts and reads the game's programs */
static inline int waitUnpack(uint32_t bytes) { return 2 + bytes / 19000u; }                         /* it unpacks the main one; bytes: unpacked */
/* A first start looks for the places to patch. done: how many of its four parts are over.
 * Rather too much than too little: a picture that is laid too early has to wait. */
static inline int waitSearch(uint32_t bytes, int done)
{
    static const uint8_t rest[5][2] = {{8, 28}, {4, 15}, {3, 13}, {2, 7}, {2, 0}};         /* and so many 1024ths for each KB */
    return rest[done][0] - (WAIT_SCENE != 1 && !done ? 4 : 0) + (int)((bytes >> 10) * rest[done][1] >> 10);
}
#define WAIT_HOME     (WAIT_SCENE == 1 ? 23 : 33)                                                    /* Home is put in place, with its prepared theme */
static inline int waitPage(uint32_t bytes) { return 5 + WAIT_HOME + (bytes >> 17); }                           /* from the lists and the page file to the end; in it */
#define WAIT_LEAP     16                                                                            /* and the leap after it stood, beside the page file's writing */
#define WAIT_CLEAR    (WAIT_HOME + 2)                                                               /* memory is cleared for the game; then Home is put in place */
#define WAIT_ASK      (WAIT_SCENE == 1 ? 0 : 8)                                                     /* and asks for a picture that stands: the last beads leave the heap by then */
/* In DSi mode the DSi half (bytes: unpacked) is unpacked too, and only Home's resident part is put in place, after everything
 * else (homeKeeperInstall: read, laid on the card, cleared); without a Home the end comes sooner. */
#define WAIT_KEEP     18                                                                            /* that part: 13 to 21 in five titles; the leap must not be cut off */
static inline int waitUnpackHalf(uint32_t bytes) { return bytes / 19000u; }
static inline int waitPageHalf(uint32_t bytes) { return 6 + WAIT_KEEP + (bytes >> 17); }            /* bytes: of both programs */
#define WAIT_CLEAR_HALF (5 + WAIT_KEEP)
/* A homebrew program (bootloaderi3): no page file, no search. The leap goes beside the reading of the program, and the
 * start waits for its end; bytes: of all it reads. */
#define WAIT_BREW_FIRST 22                                                                          /* the first program, once it knows which it is */
#define WAIT_BREW_HOME  26                                                                          /* the second one, until Home is put away: some 31, but a full icon has no time to lose */
static inline int waitBrew(uint32_t bytes) { const int read = 4 + (int)(bytes >> 17); return read > WAIT_LEAP ? read : WAIT_LEAP; }
