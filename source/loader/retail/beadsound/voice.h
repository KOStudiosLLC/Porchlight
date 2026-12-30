#pragma once
/* The bead scene's sound in one piece: the player for the ARM7 (beadsound.c), its file (V1.snd) and what the two processors tell
 * each other. It lies at VOICE_AT from the first note to the white: the menu puts it there as it leaves, and the boot helper, the
 * first program and the second leave the place alone. A scene that only begins in the first program is given its sound there.
 * Whoever draws the beads (waitscene/source/wait.c, and Home before the game) writes one word a picture; whoever has the ARM7
 * meanwhile calls the player: the boot helper between its pieces of work, the first program and the second at the vertical blank,
 * ce7's service loop in between. The menu has a copy of this file and of beadsound.h, as of waitscene.h.
 * The switch is WAIT_VOICE in waitscene.h. */
#include "beadsound.h"
#define VOICE_AT    0x02478000u         /* the end of the supervisor's reserve: nothing is there in DS mode until the game's card store gets that far, long after the last note */
#define VOICE_ROOM  0x8000u
#define VOICE_MAGIC 0x31494F56u         /* "VOI1" */
#define VOICE_LIVE  0x4556494Cu         /* "LIVE" */
typedef struct {
    uint32_t magic, bytes, step, file;  /* bytes: all of it; step: the player's entry, from the start of this (Thumb); file: where the file lies */
    uint32_t sum;                       /* put in by whoever brings it: over all that never changes: from VOICE_FIXED to the end */
    volatile uint32_t live, gone, rang;  /* live: VOICE_LIVE, put in last, until the first program's ARM7 has taken it up; gone: that one has let go of it (magic is 0) and the place is free;
                                         * rang: the last picture in which the menu's launch sound was still on, by the scene's time (a line of WaitTold) */
    volatile uint32_t word, all, from;  /* a cache line of the ARM9's: BS_WORD, the beads, and the scene's time at the first word */
    uint32_t pad9[5];
    BeadSound state;                    /* the ARM7's */
    uint8_t pad7[28 - sizeof(BeadSound)];
    volatile uint32_t *home;            /* during Home's visit before the game: where Home writes its words (in the card mailbox, for it may write nowhere else that the ARM7 reads); else 0 */
} Voice;
#define VOICE_FIXED sizeof(Voice)
static inline uint32_t voiceSum(const void *voice)
{
    const uint32_t *w = (const uint32_t *)voice, *const end = w + ((const Voice *)voice)->bytes / 4; uint32_t s = 0;
    for (w += VOICE_FIXED / 4; w < end; ++w) s = (s << 1 | s >> 31) + *w;
    return s;
}
#define VOICE_HUSH  BS_WORD(0, 0, BS_SAY_HUSH, 1)              /* an error screen comes, or the scene is taken off */
static inline void voiceStep(uint32_t voice) { ((void (*)(uint32_t))(voice + ((const Voice *)voice)->step))(voice); }
