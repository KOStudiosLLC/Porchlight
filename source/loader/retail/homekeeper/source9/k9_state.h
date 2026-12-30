/* What the first processor's part of the resident code keeps of a program for a visit. For it (k9_main.c) and for the part that
 * only homebrew has (bootloaderi3/resident/other9.c). */
#ifndef K9_STATE_H
#define K9_STATE_H
#include <stdint.h>
typedef struct HsvState {
    uint32_t lastSeq, sessions;
    uint32_t ime, ie, ifEntry, entryLine;
    uint32_t mbA, mbB, clockFlags;
    uint32_t turnA, turnLast, turnLooks, turnTaken, turnStood;     /* sv_turn9.h */
    uint32_t dma[4], ndma[4];       /* the repeating transfers stopped for the visit: their control words, 0 = not stopped */
    uint32_t cp15Game[17];
} HsvState;

/* KprHeader.other, 0 in a game: uint32_t (uint32_t step, HsvState *) */
enum {
    OTHER_MOMENT,       /* TURN_* (sv_turn9.h): is it such a program, and may it pause now */
    OTHER_OUT,          /* its picture to where Home finds it */
    OTHER_HIDDEN,       /* and back, what the screen does not show; 0: there is nothing to do for this program */
    OTHER_LATER,        /* does the second processor go on in the next frame */
    OTHER_SHOWN,        /* back, behind the beam */
    OTHER_LAST,         /* the last two rows */
    OTHER_BACK,         /* the units as the program has them */
    /* and for every program of homebrew, from its map (S->cp15Game): */
    OTHER_PLACE,        /* where its map lets the timing routines run (k9_main.c itcmPlace), 0: nowhere */
    OTHER_LEND,         /* the region that the watch of its line effects may have for a picture (sv_watch.c), + LEND_WIDE; 0: none */
    OTHER_STILL,        /* its line effects once more, now that it stands, if its interrupt had no time for the notes (lines9.c) */
    /* and for a game in an emulator (home_brewsave.h): */
    OTHER_SAVE,         /* its save to the card, before anything of its memory moves */
    /* and for one whose file is on the card already (home_keeper.h KprFiled): */
    OTHER_FILED,        /* those pages back, as far as Home has used them; 0: done */
    /* and again for every one: */
    OTHER_SAY,          /* the card is not as it was (k9_main.c cardSame): there is no Home, and this says so */
    OTHER_DUMB,         /* the same, but it does not answer: nobody can say whether it was changed */
    OTHER_DEAD          /* it did not take the program's pages, or not give Home: the same, with the program's memory back in its place */
};
#endif
