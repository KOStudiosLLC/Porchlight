/* home_hud.h: a press of the volume button (or SELECT and volume) while a game runs, from ce7 to the ARM9 (HOME_HUD).
 *
 * ce7 learns of the press from the power chip's cause register, as it does of a POWER tap, and calls hsvHud7 (homehud/source/
 * hud7.c: ce7 itself has no room). That reads the levels, in the next pictures again if none has moved yet, writes the press here and sets HsvLinkA7.phase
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
#define HSV_HUD_VERSION 6u             /* 6: HSV_HUD_LOOK is the pill's colours; 4: hud.c knows HSV_STILL (the hop asks for it: a game may wait that an older loader started) */
typedef struct HsvHudImage {
    uint32_t magic, version;
    uint32_t bytes;                    /* of the pill */
    uint32_t bssStart, bssEnd;         /* cleared by the loader */
    uint32_t hud, hud7;                /* HsvImageHeader.hud, .hud7 */
    uint32_t check;                    /* makes the sum of the file's words 0 (the supervisor's too) */
    uint32_t watch, watchAbort, top;   /* HsvImageHeader.watch, .watchAbort, .top (sv_watch.h: part of this file, for the room) */
    uint32_t fileBytes;                /* of the whole file: HSV_HUD_BYTES for the pill, then the supervisor's image, whose place follows (HSV_BASE) */
} HsvHudImage;
/* The pill's colours, the theme's: worked out by the menu, which writes them into nds-bootstrap.ini at a start (home_close.h HOME_LEVELS_KEY), so that the pill
 * looks over a game as it does in the menu and in Home. Once the image is in, the loader puts them where its three words of size were, which nobody reads after that. */
#define HSV_HUD_LOOK    (HSV_HUD_BASE + 8u)
typedef struct HudLook { uint16_t body, rim, trough, ink, fill, high; } HudLook;
#define HUD_LOOK_PLAIN  { 0x5AB47379u, 0x21086716u, 0x42102108u }     /* where no menu has said any: grey ink on a light body */

#define HSV_A7_HUD     0x80000000u     /* HsvLinkA7.phase, with bits of IF; none of the values in home_supervisor.h */
#ifdef KPR_PART
#define HSV_STUB_BYTES 0x28u           /* (homekeeper/source9/k9_start.s) */
#else
#define HSV_STUB_BYTES 0x60u           /* homeVector's code (card_engine_header.s checks it): hud.c finds its call by it, sv_watch.c the two words after it */
#endif
#define HSV_HUD_OFFSET 0xD00u          /* in the link page, one cache line, written by the ARM7 */
#define HSV_HUD_VOLUME 1u
#define HSV_HUD_LIGHT  2u
typedef struct HsvHud {
    uint32_t seq;                      /* +1 for each press, written last */
    uint8_t  kind;                     /* HSV_HUD_*: which level the press was for */
    int8_t   dir;                      /* +1 up, -1 down; at an end of the scale too */
    uint8_t  volume, light;            /* the levels after it: 0-31, 0-4 (at the game's start: as the loader found them) */
    uint8_t  volumeWas, lightWas;      /* and before it */
    uint8_t  wait, press;              /* hsvHud7's own: since how many pictures a press waits for the level to move, + 1; what is known of it */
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

/* What the press was: the level that moved; if none did, the end the button was pushed against. (One copy of it: the image is full.) */
static __attribute__((noinline, unused)) void hsvHudPress(volatile HsvHud *m, unsigned volume, unsigned light, unsigned select)
{
    unsigned kind = HSV_HUD_VOLUME; int dir;
    const unsigned volumeWas = m->volume, lightWas = m->light;
    m->volumeWas = (uint8_t)volumeWas; m->lightWas = (uint8_t)lightWas;
    if (light != lightWas) { kind = HSV_HUD_LIGHT; dir = light > lightWas ? 1 : -1; }
    else if (volume != volumeWas) dir = volume > volumeWas ? 1 : -1;
    else if (select) { kind = HSV_HUD_LIGHT; dir = light >= 2u ? 1 : -1; }
    else dir = volume >= 16u ? 1 : -1;
    m->kind = (uint8_t)kind; m->dir = (int8_t)dir; m->volume = (uint8_t)volume; m->light = (uint8_t)light;
    m->seq = m->seq + 1;
}

/* The chip says that the button was pressed; whether the level has moved by then is not written down anywhere, and a press
 * against the end of the scale moves none. So when none has moved both are read again, a picture at a time, and what moves
 * is shown the moment it does. Only after LATE_END readings was it the end that the button was pushed against (LATE_MOST
 * where the level has room both ways). A chip that was late once may be so again while the button stays down: after such a
 * move it is watched as long again, and nothing said if no more comes. A press sets wait to 1 and press to 0 or
 * HSV_HUD_SELECT; from then on this is called once a picture, as long as wait is not 0. True: seq is one up. */
#define HSV_HUD_LATE_END  6u
#define HSV_HUD_LATE_MOST 30u
#define HSV_HUD_SELECT    1u
#define HSV_HUD_SHOWN     2u
static inline bool hsvHudLook(volatile HsvHud *m, int (*pmRead)(uint8_t))
{
    bool news = false;
    /* A read holds the game's ARM7 up for 0.16 ms, its sound too: the second only if the press was not for the volume. */
    unsigned wait = m->wait, volume = (unsigned)pmRead(0x40), light = m->light, press = m->press;
    const unsigned good = volume <= 31u;
    if (!good) volume = m->volume;
    if (volume == m->volume) light = (unsigned)pmRead(0x41);
    if (light > 4u || !good) { light = m->light; press |= HSV_HUD_SHOWN; }       /* no answer: nothing is said of an end */
    if (volume != m->volume || light != m->light) {
        wait = wait > 1u || (press & HSV_HUD_SHOWN);
        m->press = (uint8_t)(press | HSV_HUD_SHOWN);
        news = true;
    } else {
        const bool end = press & HSV_HUD_SELECT ? !(light & 3u) : volume - 1u >= 30u;
        if (++wait > (end ? HSV_HUD_LATE_END : HSV_HUD_LATE_MOST)) { wait = 0; news = !(press & HSV_HUD_SHOWN); }
    }
    if (news) hsvHudPress(m, volume, light, press & HSV_HUD_SELECT);
    m->wait = (uint8_t)wait;
    if (!wait) m->press = 0;                   /* (hsvHudLight counts in it from here) */
    return news;
}

/* With SELECT down the button is the brightness's, and a chip may say nothing of that: then no press of it was ever shown in a game, while Home, which
 * reads the level all the time, had it. So the level itself is asked for as long as SELECT is down and a moment longer; where the chip does say it there is
 * nothing left to find. For the pictures in which no press waits (wait is 0): press counts that moment then. True: seq is one up. */
static inline bool hsvHudLight(volatile HsvHud *m, int (*pmRead)(uint8_t), bool select)
{
    const unsigned left = select ? HSV_HUD_LATE_END + 1u : m->press;
    if (!left) return false;
    m->press = (uint8_t)(left - 1u);
    const unsigned light = (unsigned)pmRead(0x41);
    if (light > 4u || light == m->light) return false;
    hsvHudPress(m, m->volume, light, HSV_HUD_SELECT);
    return true;
}
#endif
