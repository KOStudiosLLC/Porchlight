#ifndef HOME_MARKS_H
#define HOME_MARKS_H
/*
 * Stage 1b's marks and counters in the visit record (home_trace.h: 128 words
 * a visit, written to the card by the second processor). One map for the
 * supervisor, the second processor's service, a hardware guest (Home or the
 * stand-in) and the reader (tools/stage1b_marks.py), so that a kit that fails
 * says where it stood and a kit that works says how long each step took.
 *
 * Words 16-29: the guest's fourteen counter words (HomeGuestHwReport.counters,
 * copied by the supervisor). Words 32-44: the supervisor's hand-over words
 * (sv_main.c, 'HWA1': flags and the report's bits, lines out and back, the
 * measured scroll pairs in 35 and 36, what was kept). Words 48-63: the marks
 * of this file. Words 0-15, 77-79 and 86 on are in use already (sv_main.c,
 * sv_music.h, homeGuestService.c).
 *
 * Home writes its own words over words 16 to 126 of the record when it leaves
 * (hgVisit). In a hardware session the supervisor's words win: it writes
 * 16-29, 32-45 and these sixteen again after the guest has stopped, so
 * whatever the guest put there itself is not in the record.
 */
#include <stdint.h>

/* ---- the guest's fourteen counter words ----------------------------------- */
#define HGM_GUEST_AT        16u
/* Every hardware guest fills these four the same way; the other ten are its own. */
#define HGM_G_STEP          0u   /* the last step it reached, written through to memory at every step (1 = entered;
                                    its own numbering after that; its last number = it returned) */
#define HGM_G_MAGIC         1u   /* who it is: 'HWST' the stand-in, 'HOME' the Home */
#define HGM_G_MEASURE       12u  /* "capture taken, values measured": bits 0-3 why layer 1 was not measured
                                    (0 = measured), bits 4-7 layer 2, bits 8-31 the failed reading. The values
                                    themselves are HomeGuestHwReport.scroll[] (record words 35 and 36) */
#define HGM_G_HIDDEN        13u  /* "no hidden word written": stores its write watch counted to words it may never
                                    write, second engine | main engine << 16. HGM_NOT_COUNTED: it has no watch.
                                    A Home that sleeps on the lid uses the word for that instead (top four bits
                                    0xA): bits 0-7 sleeps, 8-23 frames shut (sum, capped), 24-27 busy answers */
#define HGM_G_LID_LAYOUT    0xAu
#define HGM_NOT_COUNTED     0xFFFFFFFFu
#define HGM_MAGIC_STANDIN   0x54535748u
#define HGM_MAGIC_DEAF1     0x31445748u  /* 'HWD1': the stand-in built HWSTANDIN_DEAF=1 (never returns, interrupts on) */
#define HGM_MAGIC_DEAF2     0x32445748u  /* 'HWD2': HWSTANDIN_DEAF=2 (never returns, interrupts off) */
#define HGM_MAGIC_HOME      0x454D4F48u

/* ---- the loader's sixteen words ------------------------------------------- */
#define HGM_AT              48u
enum {
    HGM_MAGIC,          /* HGM_MARKS_MAGIC: this record carries stage 1b's marks */
    HGM_STEPS,          /* bits 0-7 the last tap step reached (1-9: T1-T9 of the design), 8-15 the last return step
                           (1-6: R1-R6; a record is sealed after R2, so 2 is what a good visit's own record says),
                           16-23 and 28-31 HGM_F_*, 24-27 the last return step of the VISIT BEFORE (HGM_PREV_STEP_SHIFT) */
    HGM_TAP_LINES,      /* five words: screen lines from the tap's request (T2) to the END of T1..T9, sixteen bits each,
                           T1 in the low half of the first word; 0xFFFF = that long or longer; the tenth half: the
                           line counter's value at the request. T1 to T7 from the loader's stopwatch; T8 and T9 are
                           T7 plus whole frames (263 lines each) counted by the second processor's service loop. With a photo:
                           T4 the photo is taken and stands, T5 (2.7, photo on top) the second engine's screen is white
                           and its block free, T6 the photo stands as the guest's sprites, T7 all memory has changed hands */
    HGM_RETURN_LINES = HGM_TAP_LINES + 5,
                        /* three words: lines from the guest's return to the end of R1..R6, in whole frames (263 lines
                           each) by the second processor's service loop: it misses a frame when one round lasts longer
                           than a frame (a card write), so these are "at least" */
    HGM_PLAY_READS = HGM_RETURN_LINES + 3,
                        /* the game's card reads since the visit before (or since it started): cache misses in play */
    HGM_PLAY_LONGEST,   /* the longest of them in screen lines (63.6 us each), from the second processor taking the
                           request to its answer; exact up to a frame, at least a frame beyond */
    HGM_PLAY_FRAMES,    /* frames of play they were counted over */
    HGM_PREV_RETURN,    /* three words: the return lines of the visit before this one (same game, same start), R1..R6:
                           R3 to R6 happen after a visit's record is sealed and reach the card with the next visit */
    HGM_COUNT = HGM_PREV_RETURN + 3
};
#define HGM_MARKS_MAGIC     0x42314B4Du /* 'MK1B' */
#define HGM_F_BEGUN_ON_CARD (1u << 16)  /* this record was first written at T4 ("visit begun"), before the screens went
                                           black: a record that still says so is a visit that never returned */
#define HGM_F_BEGUN_ASKED   (1u << 17)  /* the final record of a visit whose "visit begun" write was asked for (the
                                           supervisor swaps bit 16 for this one when it seals the record) */
#define HGM_F_BEGUN_SEEN    (1u << 20)  /* ... and the second processor answered it: the begun record was on the card, read back */
#define HGM_F_FORCED        (1u << 18)  /* the return was forced (the guest did not come back by itself) */
#define HGM_F_KEPT          (1u << 21)  /* 2.6: this visit went on in a guest kept in memory (keep->goOn was called) */
#define HGM_F_ASIDE         (1u << 22)  /* 2.6: the guest returned HGA_EXIT_ASIDE and was kept for the next visit */
#define HGM_F_PHOTO         (1u << 23)  /* 2.6: the guest was called with the game's picture standing as its sprites */
#define HGM_F_PLAY_COUNTS   (1u << 19)  /* the three play words are filled (HOME_PLAY_COUNTS=1) */
#define HGM_PREV_STEP_SHIFT 24u
#define HGM_F_MENDED        (1u << 28)  /* the game had written into the guest's waiting image: mended for this visit (home_guard.h) */
#define HGM_F_HIDDEN        (1u << 30)  /* 2.7: the hidden visit (HGA_BOOT_PREPARE): nobody asked for it, nothing was shown */
#define HGM_F_TAPPED        (1u << 31)  /* 2.7: ... and a POWER tap came during it: the visit after this one answers it */
#define HGM_F_DAMAGED       (1u << 29)  /* ... and it could not be mended: the guest was not called (HGA_EXIT_DAMAGED) */

typedef char hgm_fits_[(HGM_COUNT == 16 && HGM_AT + HGM_COUNT <= 77u && HGM_AT >= 45u && HGM_GUEST_AT + 14u <= 32u) ? 1 : -1];

/* A step's end, for whoever runs the steps: `first` is HGM_TAP_LINES or
 * HGM_RETURN_LINES, `step` counts from 1, `lines` since the tap's request or
 * since the guest's return. `rec` is the record as the writer addresses it. */
static inline void hgmStep(volatile uint32_t *rec, unsigned first, unsigned step, uint32_t lines)
{
    volatile uint32_t *w = &rec[HGM_AT + first + ((step - 1u) >> 1)];
    const unsigned shift = ((step - 1u) & 1u) * 16u;
    if (lines > 0xFFFFu) lines = 0xFFFFu;
    *w = (*w & ~(0xFFFFu << shift)) | lines << shift;
    volatile uint32_t *s = &rec[HGM_AT + HGM_STEPS];
    if (first == HGM_TAP_LINES) *s = (*s & ~0xFFu) | step;
    else *s = (*s & ~0xFF00u) | step << 8;
    rec[HGM_AT + HGM_MAGIC] = HGM_MARKS_MAGIC;
}
#endif
