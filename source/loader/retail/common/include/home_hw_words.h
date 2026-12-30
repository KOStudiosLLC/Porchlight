/* home_hw_words.h - what a visit keeps of the game's display words (sv_main.c hwCollect, hwLeave; the hop's own way back, homehop/source/hop9.c). */
#ifndef HOME_HW_WORDS_H
#define HOME_HW_WORDS_H
#include "home_supervisor.h"
#include "home_marks.h"
#define HW_F_MEASURED   (1u << 0)     /* the guest gave the game's scroll values: written back */
#define HW_F_UNKNOWN    (1u << 1)     /* the guest wrote the scroll words without them: left 0, not exact */
#define HW_F_BLACK      (1u << 2)     /* the guest left both screens black, as asked */
#define HW_F_CAPTURE    (1u << 3)     /* the game's capture was still running when its words were kept */
#define HW_F_ENGINE_B   (1u << 4)     /* the second engine was switched off by the game (on for the guest) */
#define HW_F_REPORT_BAD (1u << 5)     /* the guest's report address was outside its own memory */
#define HW_F_SV_SCROLL  (1u << 6)     /* 2.6: the scroll values are the supervisor's own reading (behind the photo) */
typedef struct HsvHwWords {
    uint32_t magic;
    uint32_t flags;                   /* HW_F_*, this visit */
    uint32_t dispcnt[2];
    uint16_t bgcnt[2][4];
    uint16_t winin[2], winout[2], bldcnt[2], bldalpha[2];
    uint32_t dispcap;
    uint16_t powcnt1, subBackdrop;    /* subBackdrop: the second engine's backdrop colour while that screen shows the plain colour */
    uint8_t  vramcnt[12];             /* A-I; three spare */
    HsvRearm rearm[HSV_REARM_MAX + 1];
    uint32_t dmaStopped, dmaOther;    /* repeating transfers stopped; bit n: channel n was on and is none of them (left alone) */
    uint32_t linesOut, linesBack, linesBackPrev;   /* the copies, in lines (263 a frame) */
    uint32_t dispcntGuest[2];         /* as the guest left them */
    uint16_t scroll[HGA_HW_MAIN_WO_COUNT];
    uint32_t counters[14];            /* the guest's own, taken when it stopped */
    uint32_t said;                    /* its report's bits (HGA_HW_REPORT_*) */
    uint32_t kept;                    /* HW_KEPT while the two counts below are this game's */
    uint32_t visits, notExact;
    uint32_t lines7, frames7;         /* the stopwatch and the second processor's frame count at the end of T7 */
    uint32_t framesBack;              /* that frame count when the guest stopped */
    uint32_t retStep;                 /* the last return step reached (1-6), this visit */
    uint16_t retLines[6];             /* lines from the guest's stop to the end of R1..R6 */
    uint16_t pad2[2];
    uint32_t marks[HGM_COUNT];        /* the record's sixteen mark words from the fade to the guest's stop */
} HsvHwWords;
#define HW_KEPT 0x314B5748u           /* 'HWK1' */
HSV_STATIC_ASSERT(sizeof(HsvHwWords) <= HSV_HW_END - HSV_HW_WORDS, "the kept words fit their 1 KiB");
#define HWW ((HsvHwWords *)HSV_HW_WORDS)
#endif
