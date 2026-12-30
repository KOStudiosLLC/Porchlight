/*
 * The sound route's test program (homeGuestAbi.h, ABI 2.4; HOME_SOUND_TEST=1).
 * It stands in Home's place for one purpose: after a Power tap in a DS-mode
 * game it plays the music stored behind it (about ten seconds, 16-bit mono at
 * the ring's rate, fades already in the data) through the second sound
 * processor and gives the game back. Nothing else of Home runs.
 *
 *  - the feeder runs in the vertical-blank interrupt, as Home's will: it reads
 *    the ring position, keeps the written position 1,536 samples ahead of it,
 *    starts again 256 ahead after an underrun, and writes at most 512 samples
 *    a call (the feeder of Sound Probe 4, which ran on the console);
 *  - the screen shows ten boxes, one filling each second: green while the
 *    music is being fed, red when the supervisor gave no writer or the image
 *    carries no music (three seconds, then the game goes on);
 *  - its counts go into words 16 to 43 of the visit record
 *    (tools/home_sound_test.py reads them).
 * It writes only its lent memory, the interrupt registers it owns and the
 * visit record.
 */
#include <stdbool.h>
#include <stdint.h>
#include "homeGuestAbi.h"

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

#define FRAME   ((uint16_t *)(HGA_LENT_HI_BASE))
#define RECORD  ((volatile uint32_t *)(HGA_SV_RESERVE_BASE + 0xa00u))  /* home_trace.h: HGT_REPORT */
#define RECORD_ALLOWED (1u << 9)                                       /* home_trace.h: HGT_FLAG */

#define MUSIC_MAGIC 0x4D444E53u   /* 'SNDM' */
typedef struct Music { uint32_t magic, samples, rate, reserved; int16_t pcm[]; } Music;
extern const uint32_t soundtestMusicAt;

enum { RESULT_PLAYED = 0, RESULT_NO_WRITER = 1, RESULT_NO_MUSIC = 2, RESULT_STALLED = 3, RESULT_TIME = 4 };
enum { OFF = 0, FEEDING = 1, DRAINING = 2 };

typedef struct State {
    volatile uint32_t frames;       /* vertical blanks since the start */
    volatile uint32_t on;           /* OFF, FEEDING, DRAINING */
    HomeGuestAudio write;
    const int16_t *pcm;
    uint32_t total, pos;            /* samples in the music, samples fed so far */
    uint32_t wr, cur;               /* written position and last ring position, 0..8191 */
    uint32_t failed, restarts, stalls, played, maxStep, minAhead, stillFrames, begun;
    uint32_t first, secFrames, secPlayed, secs, sec[12];
} State;
#define ST ((State *)(HGA_LENT_HI_BASE + HGA_FRAME_BYTES))
HGA_STATIC_ASSERT(HGA_FRAME_BYTES + sizeof(State) <= 0x30000u, "the header's lentHiBytes");

uint32_t soundtestMain(const HomeGuestBoot *boot);
void soundtestVblank(void);

void soundtestVblank(void)
{
    State *s = ST;
    s->frames = s->frames + 1;
    if (s->on == OFF) return;
    const uint32_t cur = s->write(0, 0, 0);
    if (cur > 8191u) { s->stalls++; return; }
    if (!s->begun) {                               /* the first frame: start 256 samples ahead of where the ring is now */
        s->begun = 1;
        s->first = s->cur = cur;
        s->wr = (cur + 256u) & 8191u;
    }
    const uint32_t step = (cur - s->cur) & 8191u;
    s->cur = cur;
    s->played += step;
    if (step > s->maxStep) s->maxStep = step;
    if (!step) s->stillFrames++;
    if (++s->secFrames == 60u) {                   /* one second of frames: what the ring played in it */
        if (s->secs < 12u) s->sec[s->secs] = s->played - s->secPlayed;
        s->secs++;
        s->secFrames = 0;
        s->secPlayed = s->played;
    }
    if (s->on != FEEDING) return;
    uint32_t ahead = (s->wr - cur) & 8191u;
    if (ahead > 6000u) { s->wr = (cur + 256u) & 8191u; ahead = 256u; s->restarts++; }
    if (s->pos && ahead < s->minAhead) s->minAhead = ahead;    /* from the second feeding frame on */
    while (ahead < 1536u && s->pos < s->total) {
        uint32_t n = 1536u - ahead;
        if (n > 512u) n = 512u;
        if (n > s->total - s->pos) n = s->total - s->pos;
        if (s->write(s->wr, s->pcm + s->pos, n) != 0) { s->failed++; break; }
        s->wr = (s->wr + n) & 8191u;
        ahead += n;
        s->pos += n;
    }
}

/* ten boxes; the first `filled` in `colour`, the rest dim */
static void draw(uint32_t filled, uint16_t colour)
{
    for (int i = 0; i < 256 * 192; ++i) FRAME[i] = 0x1063;
    for (uint32_t b = 0; b < 10u; ++b) {
        const uint16_t c = b < filled ? colour : 0x294A;
        const int x0 = 10 + (int)b * 24;
        for (int y = 86; y < 106; ++y)
            for (int x = x0; x < x0 + 20; ++x) FRAME[y * 256 + x] = c;
    }
}

uint32_t soundtestMain(const HomeGuestBoot *boot)
{
    State *s = ST;
    for (uint32_t i = 0; i < sizeof(State) / 4u; ++i) ((uint32_t *)s)[i] = 0;
    s->minAhead = 8191u;

    uint32_t result = RESULT_PLAYED;
    const HomeGuestHeader *h = (const HomeGuestHeader *)HGA_GUEST_BASE;
    const Music *m = (const Music *)(HGA_GUEST_BASE + soundtestMusicAt);
    const bool music = soundtestMusicAt + sizeof(Music) <= h->imageBytes && m->magic == MUSIC_MAGIC && m->samples &&
        m->samples <= (h->imageBytes - soundtestMusicAt - sizeof(Music)) / 2u;
    if (!music) result = RESULT_NO_MUSIC;
    else if (!(boot->flags & HGA_BOOT_MUSIC) || !boot->reserved[4]) result = RESULT_NO_WRITER;
    else {
        s->write = (HomeGuestAudio)boot->reserved[4];
        s->pcm = m->pcm;
        s->total = m->samples;
        if (s->write(0, 0, 0) > 8191u) result = RESULT_STALLED;
        else s->on = FEEDING;               /* the feeder takes its start position in its first frame */
    }
    const uint16_t colour = result == RESULT_PLAYED ? 0x03E0 : 0x001F;   /* green, or red */
    const HomeGuestPresent present = (HomeGuestPresent)boot->present;
    uint32_t shown = result == RESULT_PLAYED ? 0u : 10u;
    draw(shown, colour);
    present(FRAME);

    /* vertical-blank interrupts on, through the supervisor's tail dispatcher */
    REG16(0x04000004) |= 8;                 /* DISPSTAT: VBlank IRQ enable */
    REG32(0x04000210) = HGA_IRQ_VBLANK;     /* IE */
    REG32(0x04000208) = 1;                  /* IME */
    __asm__ volatile ("msr cpsr_c, #0x5F" ::: "memory");

    uint32_t drainFrom = 0;
    for (;;) {
        const uint32_t f = s->frames;
        if (result != RESULT_PLAYED) { if (f >= 180u) break; continue; }
        if (f / 60u != shown && f / 60u <= 10u) { shown = f / 60u; draw(shown, colour); present(FRAME); }
        if (s->on == FEEDING && s->pos >= s->total) { s->on = DRAINING; drainFrom = f; }
        if (s->on == DRAINING && f - drainFrom >= 8u) break;      /* the last 1,536 samples are out after 3 frames */
        if (s->stalls > 30u) { result = RESULT_STALLED; break; }
        if (f >= 900u) { result = RESULT_TIME; break; }            /* fifteen seconds: never keep the game longer */
    }

    /* the exit state the ABI asks for */
    __asm__ volatile ("msr cpsr_c, #0xDF" ::: "memory");
    REG32(0x04000208) = 0;
    REG32(0x04000210) = 0;
    REG16(0x04000004) &= (uint16_t)~8u;
    s->on = OFF;

    if (boot->flags & RECORD_ALLOWED) {
        volatile uint32_t *r = RECORD;
        r[16] = 0x54444E53u;                /* 'SNDT' */
        r[17] = result;
        r[18] = s->frames;
        r[19] = s->pos;                     /* samples written into the ring */
        r[20] = s->failed;                  /* writes the port refused */
        r[21] = s->restarts;                /* underruns: the feeder started again */
        r[22] = s->played;                  /* samples the ring played, by its own position */
        r[23] = s->stalls;                  /* frames in which the position could not be read */
        r[24] = s->maxStep;                 /* most samples played in one frame */
        r[25] = s->minAhead;                /* least written-ahead distance found at a frame's start */
        r[26] = s->stillFrames;             /* frames in which the position did not move */
        r[27] = s->total;
        r[28] = s->first;
        r[29] = s->cur;
        for (uint32_t i = 0; i < 12u; ++i) r[30u + i] = s->sec[i];
        r[42] = boot->flags;
        r[43] = music ? m->rate : 0u;
    }
    ((HomeGuestBoot *)boot)->report.framesShown = shown;
    return HGA_EXIT_RESUME;
}
