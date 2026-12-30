/* home_brewsave.h - the battery save of a game in an emulator of the DS kind that gets its game as a disk in memory (Mega Drive, Super Nintendo).
 *
 * Such an emulator writes its save file to that disk, late or never, and the disk is gone when it ends. So the file on the card is the loader's
 * (arm9/source/brewSave.cpp makes it, only for a game with save memory); the boot code puts it on the disk, where the emulator finds it as ever, and
 * finds in the emulator itself where it loads it and where its save memory lies (hbPatch.c hbSave). Behind that load the memory must be what the
 * file on the card holds, or nothing is ever written; when Home opens (Close, Switch and Power go through there) it is compared with that and written
 * to the card if it changed (bootloaderi3/resident/save9.c). While the game runs it goes there by itself, a second or two after the game has stopped
 * changing it (self9.c), and POWER held to switch off waits until it is there (brew7.c).
 *
 * Home waits while the emulator loads, empties or moves its save memory. When it starts the game anew it loads the file of its disk, which is older than
 * the memory: that gets back what it held before, as in a cartridge.
 *
 * The old save survives a write that is cut off: the new one goes beside it first, with a note that says it is whole; then into the file; then the note
 * goes. The loader finishes what a valid note says before the next start of such an emulator. Both lie in a small file that nothing else uses. */
#ifndef HOME_BREWSAVE_H
#define HOME_BREWSAVE_H
#include <stdint.h>
#include "home_keeper.h"

#define BSV_FILE    "/_nds/nds-bootstrap/brewSave.bin"  /* KPR_F_BESIDE; its sectors: */
#define BSV_NOTE    0u                              /* the note; */
#define BSV_FORM    1u                              /* what the loader knows of it already; */
#define BSV_DATA    2u                              /* the new save; so far the hold writes */
#define BSV_MAX     0x10000u                        /* (a Mega Drive game's; a Super Nintendo one's is half of it at most) */
#define BSV_SECTORS (BSV_DATA + BSV_MAX / 512u)
#define BSV_SEEN    BSV_SECTORS                     /* BsvSeen, the latest first: the loader's */
#define BSV_SEENS   1024u
#define BSV_MAGIC   0x45564153u                     /* 'SAVE' */

typedef struct BsvNote {                            /* one sector */
    uint32_t magic, bytes, sum;                     /* sum: bsvSum of the new save */
    uint32_t check;                                 /* bsvSum of this note with 0 here */
    uint32_t time;                                  /* the file's, when the program started: if it is another one now, somebody else wrote it since, */
    uint32_t begun;                                 /* or the loader itself, which began to finish it then and was cut off; 0: it did not */
    uint32_t make;                                  /* the loader's own: the file is to be made, or gets longer, or other contents */
    char path[484];
} BsvNote;

/* What has lain beside the games at their starts (the latest first). Only contents that no game has had yet take the place of a save of ours by themselves
 * (brewSave.cpp): not the same once more, however it came there and whatever the game is called now, and not what lies beside a game that is not in the
 * list though it has a save of ours. That one was moved or renamed, or was forgotten (the list is full, was lost, or a write of it was cut off), and it is
 * the old save then, as good as always. No date decides: the console's clock may be anything. Nor where a file lies: another one may lie there by now. */
typedef struct BsvSeen {
    uint32_t path, sum;                             /* sums: of our save's path, 0: nothing here; of the contents of the one beside the game, as read, 0: there was none */
} BsvSeen;

enum { BSV_ASK_BESIDE = 1, BSV_ASK_EMPTY, BSV_ASK_NONE };     /* brewSaveAsk: one lies beside the game that is not taken by itself; one that can not be; this game's progress can not be kept */
enum { BSV_NONE = 0, BSV_SNES, BSV_MD };
typedef struct BrewSave {
    /* the boot code's */
    uint32_t kind;
    uint32_t hook[4];                               /* BSV_AT_*: addresses in the emulator that go through our code (brew.s brewAround9) */
    uint32_t base;                                  /* SNES: a table of variables: [12] the save memory, [20] its last byte's number. MD: the word that points to one */
    uint32_t window, buffer;                        /* MD: the save memory lies in the game's window (window + its address there) or, while that shows the game, here */
    uint32_t bytes;                                 /* the card's file, KPR_F_SAVE; 0: there is none, or it is not surely known where it lies */
    uint32_t first;                                 /* bsvSum of what it held at the start */
    uint32_t keep;                                  /* a place of that size on the disk in memory, where the emulator sees no file */
    /* the resident part's */
    uint32_t loaded, at;
    uint32_t failed;                                /* the last visit could not do all of it: the next one writes, whatever the file has */
    uint32_t quick;                                 /* brewQuick of what the card holds, as it lies in memory: only for how long a visit waits */
    uint32_t busy;                                  /* the save memory is not whole now */
    uint32_t kept;                                  /* keep holds what it held before the game was started anew */
    uint32_t noted;                                 /* a write failed behind the note: the only surely whole save is the one beside the file */
    uint32_t lost;                                  /* its save memory is not to be found, or not what was loaded: nothing of it is kept, and the player does not know yet */
    uint32_t writes, errors;                        /* for the tests */
    uint32_t copy;                                  /* (the boot code's) one more place of that size there: the new save on its way to the card (self9.c); 0: none */
} BrewSave;

/* While the game runs: a few sectors of KPR_F_SAVE or KPR_F_BESIDE for the second processor, which moves them in small pieces, one or two at each vertical
 * blank (brew7.c). One cache line each. seq is written last; the same number in `seq` of the answer: done. op 0: whatever was asked is not wanted any more. */
typedef struct BrewJob { uint32_t seq, op, file, at, count, address, pad[2]; } BrewJob;
typedef struct BrewDone {
    uint32_t seq, status;                           /* status 0: all of it is on the card */
    uint32_t off;                                   /* POWER is held: the visit that comes now writes what is new, and the console goes off */
    uint32_t pictures;                              /* counted here: the first processor's own interrupt may stand for a whole blank and be seen many times */
    uint32_t pad[4];
} BrewDone;

enum { BSV_AT_LOAD, BSV_AT_START, BSV_AT_SWAP, BSV_AT_WRITE };      /* where it loads the file; where it starts a game, before that; MD: where it exchanges window and
                                                       buffer, and where it writes the file itself (it turns the bytes in place for that, and back) */
#define BSV_AROUND 12u                              /* words of each piece of brewAround9: the emulator's instruction that stood at the place, */
#define BSV_AROUND_WAS 5u
#define BSV_AROUND_GO  7u                           /* and the address behind it */

/* As the file has it: the Mega Drive emulator keeps each two bytes the other way round in memory (turned). Any one word that differs shows. */
static inline uint32_t bsvSum(const volatile uint32_t *at, uint32_t bytes, uint32_t sum, uint32_t turned)
{
    for (uint32_t i = 0; i < bytes / 4u; ++i) {
        uint32_t w = at[i];
        if (turned) w = (w & 0x00FF00FFu) << 8 | (w >> 8 & 0x00FF00FFu);
        sum = (sum ^ w) * 0x01000193u;
        sum ^= sum >> 15;                           /* (or two words that differ in the top bit only would undo each other) */
    }
    return sum;
}
#define BSV_SEED 0x811C9DC5u
#endif
