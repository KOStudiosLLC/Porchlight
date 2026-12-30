#pragma once
/* The sound of the bead scene: one file (V1.snd: samples and a table) and this small player for the ARM7.
 * Another voice is another file; no code changes. Everything hangs on the share of beads that have landed, nothing on time or chance.
 * The file must lie on a word boundary in main memory the whole time a sound from it is heard. All numbers little endian. */
#include <stdint.h>
#define BS_MAGIC   0x31534F42u          /* "BOS1" */
#define BS_MARKS   12
#define BS_EVENTS  96
#define BS_SAMPLES 6
#define BS_FIRST   4                    /* it takes free channels from here to 15, never a busy one, and only ever stops its own: the menu's launch sound may still ring on any */
#define BS_UNKNOWN 255u
typedef struct { uint16_t timer; uint8_t volume, sample; } BsEvent;                 /* sample: low four bits which, high four the divider */
typedef struct { uint32_t at; uint16_t words, format; } BsSample;                   /* at: bytes from the file's start; format as in the channel's control, 2: IMA ADPCM with its header word */
typedef struct { uint8_t share, pace, first, count[3], end, light; } BsMark;         /* share of 256; pictures from beat to beat; its events, beat after beat; how loud the end is, of 255, if the build got this far; and if of this stage only the last two beats were heard, without the low note */
typedef struct {
    uint32_t magic, bytes;
    uint8_t  marks, again, air, pours;  /* from mark `again` on the figure comes again, up to `air` pictures after the last landing */
    uint8_t  pourAt[3], pourFirst;
    uint8_t  endFirst[2], endCount[2];  /* the end's notes, all from one sample and one of the build's: 0 the full end, 1 the small one */
    uint8_t  quick, brief, pace, grace; /* the last bead lies before scene picture 2 x `quick`: the small end. By the scene's time and not by notes: those depend on the icon, on what the ARM7 misses and on when the sound joins. A start too short for a figure: two beats of mark `brief`, `pace` pictures apart, lead to the end. The white comes `grace` pictures later than the word says at least */
    uint8_t  fall, hold, steep, spare, after[4];    /* how fast the end falls by itself, sixteenths of a decibel a picture; pictures until it may fall faster; as fast as it may fall; at which picture each note of the full end is struck */
    BsSample sample[BS_SAMPLES];
    BsMark   mark[BS_MARKS];
    BsEvent  event[BS_EVENTS];
} BsFile;
/* 28 bytes, all 0 at the scene's start. It lies beside the file: three programs play one scene (the loader's first, its second, Home's hidden visit). */
typedef struct { uint8_t done, slot, low, beats, beat : 2, poured : 2, lead : 2, ending; uint16_t next, landed, landedAt, endAt, t, word, all, extra, loud, mine, chans; } BeadSound;
/* THE WORD. Whoever draws the beads (the ARM9: the scene, or Home) writes one word a picture; the ARM7 looks at it whenever it can. */
#define BS_WORD(landed, left, cue, count) ((uint32_t)(landed) | (uint32_t)(left) << 10 | (uint32_t)(cue) << 18 | (uint32_t)(count) << 22)
/* landed: beads that lie, to 1023. left: pictures until the last one lies, BS_UNKNOWN before it is in the air; once all lie: pictures until the white, the fewest it can be, BS_UNKNOWN if nothing is known. count: one more each picture, 10 bits, never 0 as a whole word.
 * cue: what has come last, and it stays there: a picture that the ARM7 misses loses nothing. */
enum { BS_NONE, BS_SAY_HUSH = 4 };
int  bsWord(BeadSound *s, const BsFile *f, uint32_t word, unsigned all);            /* any number of times a picture. 0 once it is silent after BS_SAY_HUSH */
void bsPicture(BeadSound *s, const BsFile *f, unsigned t, unsigned landed, unsigned all, unsigned left);   /* once a picture. t: the scene's time; left: pictures until the last bead lands, BS_UNKNOWN before it is in the air */
int  bsOthers(const BeadSound *s);               /* does a sound of somebody else still ring that was played once: the theme's voice of the start */
int  bsHush(BeadSound *s);                      /* once a picture until it says 0: before Home gets ready, before an error screen, and when a start is taken back */
/* THE PLACE in main memory: what belongs to the sound, together, the same for all three programs. file behind it, on a word boundary. */
#define BS_PLACE   0x43504F42u          /* "BOPC", written last */
typedef struct { uint32_t magic; volatile uint32_t *word; uint32_t seen, all; const BsFile *file; BeadSound state; } BsPlace;
void bsServe(BsPlace *p);               /* the visit's loop calls this once a pass (romReq.pad: [0] this, [1] the place). Almost always it only looks whether the word is a new one.
                                         * Give and take back as HOME-SOUND.md says: never taken back while a pass may still be running it */
