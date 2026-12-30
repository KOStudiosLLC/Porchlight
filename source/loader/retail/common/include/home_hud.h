/* home_hud.h: a press of the volume button (or SELECT and volume) while a game runs, from ce7 to the ARM9 (HOME_HUD).
 *
 * ce7 learns of the press from the power chip's cause register, as it does of a POWER tap, and calls hsvHud7 (homehud/source/
 * hud7.c: ce7 itself has no room). That reads the level, writes the press here and sets HsvLinkA7.phase
 * to HSV_A7_REQUEST with no request pending: the stub at the ARM9's BIOS interrupt pointer (ce9, homeVector) then calls
 * hsvHud (hud.c) at the next interrupt of the game's. That sets the phase to HSV_A7_HUD and the interrupts it waits for (bits
 * of IF): with any other the stub goes straight on to the game, which pays one register read for it. When the pill has gone
 * the ARM9 sets the phase back. With no press nothing of this runs: the stub is the four instructions there were. */
#ifndef HOME_HUD_H
#define HOME_HUD_H
#include <stdbool.h>
#include <stdint.h>

/* The pill is a file of its own in the loader's (NitroFS homehud.bin, tools/home-hud/seal.py). bootloaderi reads it when it
 * installs Home, to the end of the scratch area, and puts the two entries into HsvImageHeader; while there is no
 * file, or a bad one, both are a plain return and a press does nothing. */
#define HSV_HUD_BASE    0x02AC4840u    /* behind the visit ring (home_trace.h HGT_STORE) .. HSV_BASE; homehud.ld, tools/home-hud/seal.py */
#define HSV_HUD_BYTES   0xB7C0u        /* code and constants */
#define HSV_HUD_BSS     0x02AFE000u    /* what it writes: the end of the supervisor's own memory, HSV_HUD_BSS .. HGA_ARENA_END */
#define HSV_HUD_BSS_BYTES 0x2000u
#define HSV_HUD_MAGIC   0x4C495048u    /* 'HPIL' */
#define HSV_HUD_VERSION 5u             /* 4: hud.c knows HSV_STILL (the hop asks for it: a game may wait that an older loader started) */
typedef struct HsvHudImage {
    uint32_t magic, version;
    uint32_t bytes;                    /* of the pill */
    uint32_t bssStart, bssEnd;         /* cleared by the loader */
    uint32_t hud, hud7;                /* HsvImageHeader.hud, .hud7 */
    uint32_t check;                    /* makes the sum of the file's words 0 (the supervisor's too) */
    uint32_t watch, watchAbort, top;   /* HsvImageHeader.watch, .watchAbort, .top (sv_watch.h: part of this file, for the room) */
    uint32_t fileBytes;                /* of the whole file: HSV_HUD_BYTES for the pill, then the supervisor's image, whose place follows (HSV_BASE) */
} HsvHudImage;

#define HSV_A7_HUD     0x80000000u     /* HsvLinkA7.phase, with bits of IF; none of the values in home_supervisor.h */
#ifdef KPR_PART
#define HSV_STUB_BYTES 0x28u           /* (homekeeper/source9/k9_start.s) */
#else
#define HSV_STUB_BYTES 0x44u           /* homeVector's code (card_engine_header.s checks it): hud.c finds its call by it, sv_watch.c the two words after it */
#endif
#define HSV_HUD_OFFSET 0xD00u          /* in the link page, one cache line, written by the ARM7 */
#define HSV_HUD_VOLUME 1u
#define HSV_HUD_LIGHT  2u
typedef struct HsvHud {
    uint32_t seq;                      /* +1 for each press, written last */
    uint8_t  kind;                     /* HSV_HUD_*: which level the press was for */
    int8_t   dir;                      /* +1 up, -1 down; at an end of the scale too */
    uint8_t  volume, light;            /* the levels after it: 0-31, 0-4 (at the game's start: as the loader found them) */
    uint8_t  volumeWas, lightWas, pad8[2];   /* and before it */
    uint32_t sessions;                 /* ce7's own: the visits of Home when the levels were last known */
    uint32_t pictures;                 /* +1 in each blank the game's ARM7 takes (homeGuestArm7), never on a line of the picture */
    /* The game's sound around a visit (homeGuestService.c, soundFrame) */
    uint8_t  soundStep;                /* how far; 0: the game's own volume */
    uint8_t  soundFull, soundWas;      /* the volume the game wants, the one written last */
    uint8_t  soundDown;                /* at the last tap: 0 = the chip had not said that the button goes down, else pictures since it did, + 1 */
    /* A game that has come from the card (home_hop.h) has no 3D scene until it has drawn one: it goes on in the dark, and its pictures come up while it
     * plays (hud.c rise). rise: 0, or the word ce7 puts into HsvLinkA7.phase at the visit's end; riseTo: the brightness words the game has. */
    uint32_t rise;
    uint16_t riseTo[2];
} HsvHud;
/* Or both of Home's last pictures stand and nothing gets dark (home_hop.h HOP_STAND_SUB): riseTo[1] is HSV_HOLD, riseTo[0] says how. The second screen is
 * the game's own when it goes on; the main one shows a picture out of main memory, sent by a channel of the first processor's that the game has never
 * used, until the game's 3D scene is there again (hud.c holds). */
#define HSV_HOLD        0xFFFFu
#define HSV_HOLD_HOW(channel, pictures) ((uint16_t)((channel) | (pictures) << 8))
/* Or without a channel, under a 3D scene: the picture stays in a block of picture memory (A, B or D) that the game has for its 3D surfaces or not at all, and
 * that block gets its own content back last, behind the beam, while the game is held for one picture: the next one is the game's. riseTo[0] is then
 * HSV_STILL and where HsvStill lies, with the code that does it right behind (homehop/source/hop9.c stillGo): the hop's own memory is the card store's by then. */
#define HSV_STILL       0x8000u
#define HSV_STILL_HOW(at)  ((uint16_t)(HSV_STILL | ((at) - 0x02A00000u) >> 5))
#define HSV_STILL_AT(how)  (0x02A00000u + (((how) & 0x7FFFu) << 5))
typedef struct HsvStill {
    uint32_t (*go)(struct HsvStill *s, uint32_t n, uint32_t ends);     /* in every row, in the nth picture; 1: it is over */
    uint32_t from, copy, block;        /* the block's own first 96 KB; what the picture was, to tell what the game has written there meanwhile; where it stands */
    uint32_t mode;                     /* bits 16 to 19 of the display word: the game's */
    uint8_t  q, cnt, least, taken;     /* which block, the game's word for it, how many pictures at least; how often the game has set one of the two words meanwhile (for the tools) */
    uint32_t irq;                      /* 4: noted; was the row's interrupt on, 1 in the display's word, 2 in the processor's */
    uint32_t pad;
} HsvStill;
#define HSV_HOLD_CNT    0xA6400004u    /* four words at a time to the main engine's display port, as it asks for them */

/* The power button, for the game's sound (homeGuestService.c, soundFrame): the way down, and the release that asks for Home or is not taken. */
#define HSV_SOUND_DOWN  255u
#define HSV_SOUND_ASKED 18u            /* ten pictures for the request to be taken, then up again */
#define HSV_SOUND_RISE  8u
static inline void hsvSoundPress(volatile HsvHud *m, bool open, unsigned cause)   /* open: a release now would be taken */
{
    const unsigned s = m->soundStep;
    if (cause & 1u) {
        if (open) { m->soundDown = (uint8_t)(0u - s); m->soundStep = HSV_SOUND_ASKED; }
        else if (s > HSV_SOUND_RISE) m->soundStep = HSV_SOUND_RISE;
    } else if ((cause & 8u) && open && !s) m->soundStep = HSV_SOUND_DOWN;
}

/* What the press was: the level that moved; if none did, the end the button was pushed against. */
static inline void hsvHudPress(volatile HsvHud *m, unsigned volume, unsigned light, unsigned select)
{
    unsigned kind = HSV_HUD_VOLUME; int dir;
    m->volumeWas = m->volume; m->lightWas = m->light;
    if (light != m->light) { kind = HSV_HUD_LIGHT; dir = light > m->light ? 1 : -1; }
    else if (volume != m->volume) dir = volume > m->volume ? 1 : -1;
    else if (select) { kind = HSV_HUD_LIGHT; dir = light >= 2u ? 1 : -1; }
    else dir = volume >= 16u ? 1 : -1;
    m->kind = (uint8_t)kind; m->dir = (int8_t)dir; m->volume = (uint8_t)volume; m->light = (uint8_t)light;
}
#endif
