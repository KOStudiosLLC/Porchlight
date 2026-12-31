#ifndef HOME_HOP_H
#define HOME_HOP_H
/* HOME_HOP=1, a TRIAL (lanes/SWITCH/BUILD-LOADER.md): a game held for Home is written to the card whole and taken from there again, raw, nothing packed.
 * The hop itself is a file (HOP_CODE_FILE); without it nothing is done. A TEST build (HOP_SCRIPT=1) also looks for a script in raw sector HOP_WHERE, between the
 * partition table and the first partition: what a Home would ask for, visit by visit. No other build reads or writes there.
 *
 * ONE PLACE FOR EACH GAME THAT RUNS OR WAITS (lanes/SWITCH/ONCE.md). The loader's first program gives it at the game's start (arm9 homePlace.c) and the
 * game keeps it until another start takes it. In it: the game's memory (HOP_SPOT_PATH) and, as files of its own, all that the loader's part keeps on the
 * card for a game: its programs for a reset (HOP_PAGE_PATH), what a restart hands on (HOP_RESET_PATH), patched overlays (HOP_OVER_PATH). So nobody
 * else ever writes there, and the place that says RUNS names the game that is played. */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#ifndef HOP_ASSERT
#ifdef __cplusplus
#define HOP_ASSERT static_assert
#else
#define HOP_ASSERT _Static_assert
#endif
#endif
#define HOP_WHERE        2u
#define HOP_WHERE_MAGIC  0x31504F48u          /* HOP1 */
#define HOP_HEAD_MAGIC   0x35504F48u          /* HOP5 */
#define HOP_MODE_LEAVE   2u                   /* a Switch: written, then the Switch goes on */
#define HOP_MODE_SWAP    4u                   /* this game goes to its place and the one at HopBox.place comes, at one go */
#define HOP_MODE_HOME    5u                   /* a visit begins with this, and Home says what is to be done (homeGuestAbi.h HGA_SD_HOP_*) */
#define HOP_PLACE_SECTORS 13568u              /* 6.6 MB: sectors 0 to 7 below, then the memory, then HOP_PICTURES */
/* 512 KB for pictures of the game as it was left, Home's: 16-bit dots with the top bit set, a picture row by row. First what PRINT brings, 248 sectors:
 * +0 the upper picture at half size, 128 x 96 (48); +48 its colour's way (7: 3,072 bytes and two 16-bit numbers, quickSwapColour.h); +55 which are there
 * (its first word: bit 0 the upper one, bit 1 the lower one, bit 2 the game's main engine is on the upper screen: that one the loader writes; bit 3 it tells
 * nobody which game it is, one colour or nearly: the cover instead); +56 the upper picture, 256 x 192 (192). Then +248 the lower one (192), +440 its colour's way (7) */
#define HOP_PICTURES     12544u
#define HOP_PRINT_SECTORS 248u
#define HOP_SMALL_SECTORS 56u                  /* what comes before its whole pictures */
#define HOP_WHOLE_SECTORS 192u                 /* one of its two whole pictures: the upper one is the end of them, the lower one lies right behind */
#define HOP_SPOTS        7u                   /* as many as the card has of them; one is always kept free for the game that starts. So of the open games, the running one counted, there are one fewer */
#define HOP_DIGIT        5u                   /* the number stands so many letters before the end */
#define HOP_FOLDER       "sd:/_nds/nds-bootstrap/home/"
#define HOP_CODE_FILE    HOP_FOLDER "homehop.bin"    /* the hop itself (HOP_CODE_AT), in one piece. Without it the menu makes no places */
#define HOP_SPOT_PATH    HOP_FOLDER "wait1.bin"      /* 1 to 7, each in one piece: made by the menu. Without them all is as ever and nothing waits */
#define HOP_PAGE_PATH    HOP_FOLDER "page1.bin"      /* these three are made by the loader when a start needs them */
#define HOP_RESET_PATH   HOP_FOLDER "rset1.bin"
#define HOP_OVER_PATH    HOP_FOLDER "over1.bin"

/* All of this lies in memory lent to Home, which is nobody's when Home has ended and before the card store is filled again. */
#define HOP_BOX_AT       0x02477000u          /* HopBox, one page: with the code behind it the only piece in use while Home itself still runs */
#define HOP_AHEAD_AT     HOP_BOX_AT           /* ... so the card store lets go of HOP_AHEAD_AT to HOP_AHEAD_END at every visit's start (sv_main.c slotSvWritten); */
#define HOP_AHEAD_END    0x02480000u          /*     Home cannot write there, it is the supervisor's own reserve */
#define HOP_SPARE_AT     0x02410000u          /* one page between the game's part and the next: the hop's own all through the visit (hoprule.h rulePart), so it is not the card store's either */
#define HOP_REC_AT       0x02411000u          /* HopRecord, one page: what the chips and the processors held */
#define HOP_A7_AT        0x02412000u          /* the second processor's own memory, HOP_A7_BYTES */
#define HOP_A7_FROM      0x037C0000u          /* cheats from 037DC000 on, card engine, the records of the files */
#define HOP_A7_FIRST     0x00040000u
#define HOP_A7_BYTES     0x00058000u          /* HOP_A7_FROM 256 KiB, 03800000 64 KiB, 03000000 32 KiB */
#define HOP_TCM_AT       (HOP_A7_AT + HOP_A7_BYTES)     /* 0x0246A000: the first processor's two fast memories, 32 + 16 KiB */
#define HOP_TCM_BYTES    0x0000C000u
#define HOP_WRAM_AT      HOP_A7_AT            /* a piece of the memory only the first processor sees, on its way: after HOP_A7_AT is written, before it is read */
#define HOP_WRAM_STEP    0x10000u
#define HOP_WRAM_FROM    0x03700000u          /* the DSi's own memory, 512 KiB: the loader keeps the game's list of files there (loadNitroFileInfoIntoRAM), and with a colour table the card engine */
#define HOP_WRAM_BYTES   0x80000u
#define HOP_SOUND_KEEP     HOP_A7_AT                    /* two capture buffers while they run to their place: by then nobody needs what lay there */
#define HOP_SOUND_KEEP_END (HOP_A7_AT + 0x20000u)
#define HOP_GX_AT        0x02476000u                   /* the 3D unit's hidden words (homehop/source/hopgx.h) */
#define HOP_GX_BYTES     0x1000u
#define HOP_CODE_AT      0x02478000u                   /* the hop itself (homehop/), read from the card when one is asked for */
#define HOP_CODE_BYTES   0x8000u
#define HOP_CODE_MAGIC   0x43504F48u                   /* HOPC */
/* go: 0: nothing to give back: the game that is here goes on, or its Switch follows; 1: this game's chips are given back by come, and it goes on; 2: a game has come from the card */
struct HsvCe9Link;                            /* home_supervisor.h */
typedef struct HopCode { uint32_t magic, bytes; uint32_t (*go)(uint32_t mode, uint32_t dtcm, const uint32_t *kept); uint32_t (*come)(uint32_t dtcm, uint32_t *bright, const struct HsvCe9Link *ce9, uint32_t (*dma)[4], uint32_t *kept); void (*main7)(void); void (*back)(void); uint32_t (*wants)(uint32_t code); uint32_t (*leave)(volatile void *present, uint32_t *ie); } HopCode;   /* back: written at a Switch, and then the Switch did not take place */

/* HOME'S LAST PICTURES STAND until the game's own take their place, if Home leaves them like this when it ends: both as 256 x 192 dots of 16 bits, bit 15
 * set, row by row; the main engine in display mode 2 with block B; the second engine with this word, HOP_STAND_BG3 in its layer 3's, not turned, scroll
 * 0, and block C as its layer memory (84h) with no other block there; both brightness words 0; the main engine on the screen on which the game has it
 * (04000304 bit 15). Else, and with a game that captures its own pictures (3D on both screens in turn) or has used all four channels: down to dark
 * over the last pieces, and up again. */
#define HOP_STAND_SUB   0x00010805u
#define HOP_STAND_BG3   0x4084u
/* The same at a start from the menu (waitscene.h WAIT_STILL): the second engine's lies in blocks H and I, in 256 colours. Behind all else, which tells it from the beads' paper. */
#define HOP_STILL_SUB   0x00010805u
#define HOP_STILL_BG3   0x4083u
typedef struct HopStep { uint32_t mode, sector, place; } HopStep;
typedef struct HopWhere { uint32_t magic, sector, mode, place, code, fault, early, at; HopStep plan[40]; } HopWhere;
/* mode: HOP_MODE_HOME. code: the sector the hop itself begins at. fault: 1 writing fails, 2 marking, 3 reading (in the middle), 4 writing at a Switch.
 * early: written by the hop: the last visit whose game could not wait: HOP_NO_*, the word nobody knows << 8, at + 1 << 16.
 * plan: what a Home would ask for at each visit, once the running game's 4 MB are out: mode 1: HGA_SD_HOP_KEEP, 2: HGA_SD_HOP_GO, 3: HGA_SD_HOP_DROP, sector: the place's number */

/* HOW THE GAME WAS HANDED ON when it was started, in the last eight sectors of its place (arm9 homeNote.cpp): what the loader's first program found out for
 * the second one, and every file that says so. A start that finds all of it as it was hands on the same again, and reads the parts that are the same for
 * every game out of one file (HOP_KEPT_PATH), instead of making all of it anew. Anything else than before: the ordinary way. */
#define HOP_START        13560u
#define HOP_START_MAGIC  0x31535048u          /* HPS1 */
#define HOP_KEPT_PATH    HOP_FOLDER "start.bin"
#define HOP_KEPT_PIECES  4u
#define HOP_LOADER_BYTES 0x34000u              /* the second program unpacked, loadi0 */
typedef struct HopKept { uint32_t magic, sum, software[2]; struct { uint32_t to, bytes, sector, sum; } piece[HOP_KEPT_PIECES]; uint32_t rest[108]; } HopKept;      /* the first sector; sum: of the four */
typedef struct HopStartFile { uint16_t at, path; uint32_t cluster, bytes; } HopStartFile;      /* at: its word in the header; path: in text (HOP_START_GAME, _SAVE: the two the start was given); cluster 0: there was none */
#define HOP_START_FILES  27u
#define HOP_START_GAME   0xFFFFu
#define HOP_START_SAVE   0xFFFEu
#define HOP_START_BYTES  2304u
typedef struct HopStart { uint32_t magic, sum, software[2], ini[2], kept, scfg, headerBytes, files, rest[2]; HopStartFile file[HOP_START_FILES]; char text[1024]; uint8_t back[256]; uint8_t header[HOP_START_BYTES];
    uint8_t pad[4096 - 48 - 12 * HOP_START_FILES - 1024 - 256 - HOP_START_BYTES]; } HopStart;
HOP_ASSERT(sizeof(HopKept) == 512 && sizeof(HopStart) == 4096 && HOP_START + 8u == HOP_PLACE_SECTORS, "a sector; eight at the end of the place");

/* THE RULE FOR SAVES (lanes/SWITCH/SAVES.md). A waiting game holds in its memory what its save file was when it left. It comes back only if the
 * file is still the same one, in the same place, with the same bytes; and only once. Nothing ever comes out of a place that does not say WAITS, and
 * that is written last: until then the place says RUNS, as from the game's start on; and again before the first piece of it is read. */
#define HOP_EMPTY  0u
#define HOP_WAITS  1u
#define HOP_RUNS   2u                         /* the game that is played, or was when the console went off */
typedef struct HopFile { uint32_t cluster, bytes, chain[2], sum[2]; } HopFile;      /* chain: a stamp of the clusters it lies in; sum: of its bytes (the save only) */
typedef struct HopEntry { uint32_t cluster, bytes, when[2]; } HopEntry;             /* what stands at a path: its first cluster, its length, when it was written and made */
typedef struct HopOther { uint32_t cluster, bytes, chain[2]; } HopOther;            /* another file the loader's part writes to for this game; cluster 0: none */
enum { HOP_F_PAGE = 0, HOP_F_RESET, HOP_F_OVER, HOP_F_CACHE, HOP_F_DUMP, HOP_F_SHOTS, HOP_F_COUNT };
/* software: the loader's file and Home's as they were at the start (length and time). root: a stamp of the path that start was given: the menu knows by it
 * whether the game that RUNS came by hops from the one it started last. asked: so often a start went to the menu instead because of this place (homePlace.c). refused: HOP_NO_*: it was to come and could not; it still says WAITS until the menu has told whoever plays (homeWaits.cpp). turn: counts starts and hops; if ever two places say RUNS, the higher one does. seal: over the table and the paths (sectors 1 to 6) and `done`. */
typedef struct HopHead { uint32_t magic, turn, done, state, volume, code, software[2], root[2], seal[2]; HopFile save, rom; HopEntry saveAt, romAt; HopOther other[HOP_F_COUNT]; uint32_t asked, refused, tries, left, lit, ends[2], endsTurn, since, sinceHow, rest[62]; } HopHead;      /* lit: Home's last pictures can stand until its own come (HOP_STAND_SUB). tries: starts that were to go on there since it waits. left: when, seconds since 2000; 0: not known, and no picture of it */
#define HOP_PATH_BYTES 256u
/* ONE TOO MANY: the game chosen to close (KEEP with its number) goes on waiting until the new one has really run. ends: the stamp of the path the new one is
 * started with; endsTurn: that start's count, once there is one. It is over when Home opens in the new game for the first time, or at the next power-on if the
 * new game has left its SIGN (below). Every other start, and the menu when it opens, takes the note away: then it waits as before.
 * since, sinceHow: pictures since the game's last own save write, and HOP_KEY_*: when it was left. */
#define HOP_SIGN_AT      0x5FFC00u            /* in the new game's own page file, where nothing else is for a DS game: magic, that start's count, has it run */
#define HOP_SIGN_MAGIC   0x4E415248u          /* HRAN */
#define HOP_SIGN_AFTER   1800u                /* pictures; before that only a save of its own says so (cardengine.c hopRan) */
#define HOP_KEY_EVER     1u                   /* a key or the pen was down since the start: a save write before that is not the player's */
#define HOP_KEY_SINCE    2u                   /* and since the last save write */
#define HOP_KEY_SAVED    4u                   /* it has saved since the start */
#define HOP_KEEP_BACK    0x80u                /* KEEP with this and the same number: taken back */
#define HOP_GO_SHUT      0x80u                /* GO with this and the number: the running game was closed. It does not wait: nothing more of it is written, and its place is empty when it has left */
typedef struct HopRow { char game[256]; uint32_t state, left, turn, number, picture, refused, since, sinceHow, rest[8]; } HopRow;      /* a place in a list (HGA_SD_HOP_LIST, the menu's homePlacesList): turn: the later, the higher; number: 1 to 7; picture: its first sector on the card, 0: none */
HOP_ASSERT(sizeof(HopRow) == 320, "as homeGuestAbi.h says");
typedef struct HopPaths { char game[HOP_PATH_BYTES], save[HOP_PATH_BYTES]; } HopPaths;      /* sector HOP_AT_PATHS: the two it was started with (HomeGuestGameInfo) */
#define HOP_OTHER_PATH_BYTES 80u
typedef struct HopOthers { char path[HOP_F_COUNT][HOP_OTHER_PATH_BYTES]; char rest[32]; } HopOthers;      /* sector HOP_AT_OTHERS */
HOP_ASSERT(sizeof(HopPaths) == 512 && sizeof(HopOthers) == 512, "one sector each");
#define HOP_AT_TABLE   1u                     /* four sectors */
#define HOP_AT_PATHS   5u
#define HOP_AT_OTHERS  6u
#define HOP_AT_MEMORY  8u
#define HOP_AT_STEPS   7u                     /* how far the last leaving came (hop7.c steps): eight words. Nobody reads it but us, off the card */
#define HOP_STEP9_AT   (HOP_BOX_AT + 0x5F0u)  /* the first processor's: its step in hopGxTake, 04000600 and 04000604 there, pictures */
static inline void hopRoot(uint32_t root[2], const char *path)     /* the menu's, the loader's and the hop's */
{
    uint32_t a = 2166136261u, b = 0x9E3779B9u;
    for (unsigned i = 0; i < HOP_PATH_BYTES && path[i]; ++i) { uint32_t c = (uint8_t)path[i]; if (c - 'A' < 26u) c += 32u; a = (a ^ c) * 16777619u; b = ((b << 7 | b >> 25) ^ c) * 0x85EBCA77u; }
    root[0] = a; root[1] = b;
}
/* ce7 says which files the game runs on (link page) */
#define HOP_FILES_AT     0x620u
#define HOP_CODE_WORD    0x02AE8648u          /* HopFiles.code (sv_hop7.s) */
typedef struct HopFiles { uint32_t saveCluster, saveBytes, romCluster, romBytes,
    anew,                                     /* void (*)(void): ce7's own way to start the console anew */
    own,                                      /* its words with the first clusters of the files it writes to: HOP_OWN_* */
    header,                                   /* the game's header in memory */
    power,                                    /* int (*)(int reg, int command): the power chip */
    budget,                                   /* uint32_t *: how often a transfer of the card driver may look before it gives up, 0: for ever */
    straight,                                 /* the bootloader: nothing of the game itself is in memory: it comes out of its place, or the console starts anew */
    code,                                     /* the bootloader: the first sector of HOP_CODE_FILE, 0: nothing waits */
    go;                                       /* the bootloader: the game that is about to start waits in a place: it goes on there, in the visit before its first instruction (or the hidden one).
                                               * 2 more: the start's picture shows the house (waitscene/sign.h), Home is wanted */
    uint32_t since, keys;                              /* pictures played since its last own save write; HOP_KEY_* */
    uint32_t held;                                     /* void (*)(uint32_t come): switches the console off if POWER is held (ce7 hopAsksOff) */
} HopFiles;
/* HOME AFTER THE GAME. A game that comes out of its place without its own start (`straight`) needs of Home only what the supervisor goes by: the header and
 * HomeGuestKeep, each in a block whose sum is right (home_guard.h). The bootloader sees to those, and where Home would be called lies "the game goes on". The
 * image itself ce7 fetches while the game plays, a piece in a picture, and makes its guard (homeGuestService.c homeLate). Until it is whole no visit begins,
 * and a press waits. It is the file the waiting game was left with, or that one would not come (its stamp), so it has been summed before.
 * It lies behind the guard, where nobody has anything and no hop reads or writes. at == end: nothing is missing. */
#define HOP_LATE_AT      0x02A12E00u
#define HOP_LATE_PIECE   0x2000u                /* two blocks of the guard */
#define HOP_LATE_SMALL   0x1000u                /* of Home's pieces: the game may be at its own start */
#define HOP_LATE_QUIET   20u                    /* they come when it has read nothing for so many pictures, not in between while it loads */
#define HOP_LATE_LONG    1200u                  /* ... and one that never stops reading gets one in sixteen pictures from then on */
#define HOP_LATE_LINES   120u                   /* once somebody waits for it: as many as are there by this line after the blank began, 7.6 ms. The game's second processor takes no
                                                 * interrupt meanwhile, and its library leaves an alarm out that comes round twice in that time. A stream's alarm counts the halves of its loop:
                                                 * with one left out the game works on the wrong half for good, through every swap (Mario Kart DS after eight pieces in a picture; a half of
                                                 * its loop is 15.6 ms, in Fire Emblem and Princess Peach 7.8) */
#define HOP_LATE_RUN     0x8000u                /* so much of the file lies in one piece at least, or Home is read whole before the game */
typedef struct HopLate { uint32_t at, end, sum, first[64], pieceAt, pieceEnd, piece[8]; } HopLate;   /* bytes there; the image's; the running sum; where each HOP_LATE_RUN of the file begins (sectors); the same of Home's pieces (homeGuestAbi.h 2a2), which come behind it at every start, when the game does not read: nobody waits for them */
enum { HOP_OWN_CACHE = 0, HOP_OWN_RESET, HOP_OWN_DUMP, HOP_OWN_SHOTS, HOP_OWN_PAGE };
#define HOP_OVER_RECORD  0x037EFFD0u          /* locations.h OVL_FILE_LOCATION: its first word is the overlay file's first cluster, 0: the game has none */

enum { HOP_OP_NONE = 0, HOP_OP_PUT = 2, HOP_OP_WRAM = 3, HOP_OP_GET = 4 /* hop9_cpu.s */, HOP_OP_AHEAD = 6 /* sv_hop7.s */, HOP_OP_BACK = 8 };
/* WRITTEN AHEAD: the game's 4 MB and its picture memory, which the visit has put aside, stand still from the tap on, so they go to its place while the player still
 * looks at Home, a piece in a turn of ce7's loop, each whole within its turn: nothing is left open when Home, the lid or POWER wants the card. After Home asked
 * for something itself it waits. The same pieces come under Home, in the same order, once the choice is made: pieces 0 to 255, then 260 to 300 (HOP_PARTS). */
#define HOP_AHEAD_MAIN   256u                 /* the 4 MB */
#define HOP_AHEAD_SKIP   4u                   /* 02400000 to 0240FFFF: the visit's own, not at rest */
#define HOP_AHEAD_COUNT  297u
#define HOP_AHEAD_PIECES(n) ((n) < HOP_AHEAD_MAIN ? (n) : (n) + HOP_AHEAD_SKIP)                                         /* the nth: which piece */
#define HOP_AHEAD_FROM(k)   (0x02000000u + (k) * HOP_PIECE + ((k) < HOP_AHEAD_MAIN ? 0u : 0x02A13000u - 0x02410000u))    /* piece k: where it lies */
#define HOP_AHEAD_HAS(k, n) (((k) < HOP_AHEAD_MAIN ? (k) : (k) - HOP_AHEAD_MAIN < HOP_AHEAD_SKIP ? ~0u : (k) - HOP_AHEAD_SKIP) < (n))      /* is piece k among the first n? */
#define HOP_AHEAD_BYTES  (HOP_AHEAD_COUNT * HOP_PIECE)
#define HOP_AHEAD_PIECE  0x4000u              /* 16 KB: 4.2 ms at 3.8 MB/s */
#define HOP_AHEAD_QUIET  32u                  /* turns of the loop (about 0.15 ms each) after a request of Home's */
enum { HOP_NO_CARD = 1, HOP_NO_HEAD, HOP_NO_STATE, HOP_NO_VOLUME, HOP_NO_FAT, HOP_NO_SAVE_PLACE, HOP_NO_SAVE_BYTES, HOP_NO_ROM, HOP_NO_BUILD, HOP_NO_NOW, HOP_NO_GAME /* the running game can not wait at all */,
    HOP_NO_ROOM /* five wait already: one has to go first */, HOP_NO_PLACE /* no place, or not its own */, HOP_NO_OTHER /* another of its files is not where it was */, HOP_NO_WHOLE /* its table is not the one that was written */,
    HOP_NO_CHIP /* the running game can not wait THIS TIME, in this visit: it was stopped while it told the 3D chip something, or a word of its second engine is not known. (Home: today's Switch and its question, with one sentence more; whoever says no goes back into the game and may try again) */ };   /* box->error: why a game does not come */
enum { HOP_ST_IDLE = 0, HOP_ST_BUSY, HOP_ST_DONE, HOP_ST_MEMORY /* all but the second processor's own is back */, HOP_ST_FAILED };
#define HOP_MAY_GO 3u
#define HOP_KEPT_WORDS 14u                    /* HomeGuestAside, and two ranges (sv_main.c asideCopy, keptWin) */
typedef struct HopBox {
    volatile uint32_t op;                     /* first processor */
    volatile uint32_t state, error;           /* second processor */
    volatile uint32_t mode, sector, place;    /* from HopWhere */
    volatile uint32_t putLines, getLines;     /* how long, in lines */
    volatile uint32_t sums[2][8];             /* of what was written and of what was read */
    volatile uint32_t step;
    volatile uint32_t gx;                     /* the first processor has put down the 3D chip's words: that part may be written */
    volatile uint32_t wram, wramDone;         /* second: step n of HOP_WRAM_FROM, n + 1 (bit 8: from HOP_WRAM_AT back into it); first: done, the same word. Each step once in a visit; never cleared but with the box */
    /* THE CHOICE IS MADE WHILE HOME STANDS: from then on the waiting game's 4 MB come into the running one's place, which is on the card by then, and Home
     * goes on drawing. Taken back (HOP_KEEP_BACK) they go again, the last one first, and the running one's come from its place: until `done` is 0 again the game must not go on. (A trial: HopWhere.early asks for it as soon as the 4 MB are out.) */
    volatile uint32_t may;                    /* first processor: 1: no save of the running game is under way; 2: its 3D chip is not at rest; HOP_MAY_GO: nobody plays yet, the game that was started comes out of its own place */
    volatile uint32_t cannot;                 /* second: 0: the running game can wait; else why not */
    volatile uint32_t going, done, no;        /* second: chosen and right; pieces that have come, of HOP_DONE; why not (HOP_NO_*) */
    volatile uint32_t said;                   /* HOP_MAY_GO, second: looked: going, or why not in `no` */
    volatile uint32_t beginLines;             /* how long the look at the running game's files took */
    volatile uint32_t fall;                   /* second: how dark Home's last picture is to be by now, 0 to 16: it goes down while the last of the other game is read (hop9_cpu.s) */
    volatile uint32_t ahead, aheadLongest, aheadPieces, aheadGaveWay;     /* bytes written ahead; the longest piece in lines; pieces; turns given to Home */
    volatile uint32_t lit, comesLit;          /* HopHead.lit of the game that leaves (first), of the one looked at last (second): 0, or hop9.c channelFor, and bit 15 of 04000304: its main engine is on the upper screen */
    volatile uint32_t keeps, kept[HOP_KEPT_WORDS];     /* first: HOME STAYS over the hop (homeGuestAbi.h, HGA_SD_HOP_GO): its record and where it lives, out of the leaving game's supervisor into the coming one's */
    volatile uint32_t shut;                   /* second: HOP_GO_SHUT */
    volatile uint32_t store[5];               /* first: the card store as the visit found it: its three tables, how many slots are the game's, how long one is (HsvCe9Link); [3] 0: nothing is to be taken from it */
    volatile uint32_t asked;                  /* first, HOP_MAY_GO: POWER was pressed while the game was on its way (HopFiles.go, or in this visit): Home comes when it is there */
} HopBox;

#define HOP_CPU_WORDS 33u
typedef struct HopRecord {
    uint32_t cpu9[HOP_CPU_WORDS + 7];         /* r4-r11 sp lr cpsr (11), then FIQ r8-r14 spsr (8), IRQ/SVC/ABT/UND sp lr spsr (12), SYS sp lr (2) */
    uint32_t cpu7[HOP_CPU_WORDS + 7];
    /* first processor's chips */
    uint32_t dma9[4][3], fill9[4];
    uint32_t dispcnt3d, powcnt1;
    uint32_t ext9, wramcnt;                   /* 04004008: how fast picture memory is, a setting of each game; 04000247: whose the shared 32 KiB are */
    uint16_t dispstat9, keycnt9, exmem9, ipcsync9, ipcfifo9, auxspi9;
    uint32_t romctrl9;
    uint32_t ie9, ime9, if9;
    uint32_t in9, queue9[16];                 /* words waiting FOR the first processor */
    /* second processor's */
    uint32_t dma7[4][3];
    uint16_t dispstat7, keycnt7, ipcsync7, ipcfifo7, rcnt7, spicnt7, exmem7, powcnt7;
    uint32_t ie7, ime7, if7, ie72, if72, haltcnt;
    uint32_t in7, queue7[16];
    uint32_t soundcnt, soundbias, capcnt, capdad[2], sndex;     /* sndex: 04004700: 32 or 48 kHz is a setting of each game */
    uint32_t power[3];                        /* the power chip's words 0, 2, 3: lights, microphone, its strength */
    uint32_t channel[16];
} HopRecord;
HOP_ASSERT(HOP_AT_MEMORY + 12472u <= HOP_PICTURES && HOP_TCM_AT + HOP_TCM_BYTES <= HOP_GX_AT, "the memory fits before the pictures, the buffers before the 3D words");
HOP_ASSERT(offsetof(HopBox, fall) == 140u, "hop9_cpu.s");
HOP_ASSERT(sizeof(HopWhere) == 512 && sizeof(HopHead) == 512 && sizeof(HopRecord) <= 0x1000 && sizeof(HopBox) <= 0x800, "hop records");

/* ce7 says where its card driver is (link page, behind HsvA7Private) */
#define HOP_DRIVER_AT    0x1F0u
#define HOP_DRIVER_MAGIC 0x37504F48u          /* HOP7 */
typedef struct HopDriver { uint32_t magic; int (*read)(uint32_t, uint32_t, uint8_t *); int (*write)(uint32_t, uint32_t, const uint8_t *); void *device; } HopDriver;
#define HOP_SD_BUDGET    0x800000u            /* some seconds: a sound card needs at most a quarter of one */

/* What the sound chip cannot be asked for: each channel's last start, noted by ce7 at the one place in the game's sound library that writes
 * it (bootloaderi patch_arm7.c patchSoundStart). It lies in the link page, where
 * nobody has anything (0x460-0x7FF), so it goes out and comes back with its game. */
#define HOP_SOUND_AT     0x500u
typedef struct HopNote { uint32_t address; uint16_t loop, period; uint32_t length, time; } HopNote;    /* words, words; half sound clocks a sample; lines */
typedef struct HopSound { HopNote note[16]; uint32_t blanks, held; } HopSound;   /* the chip's time in lines: blanks * 263 + the line - held; while it stands: blanks * 263 - held */
#ifdef HSV_INSTALL_OFFSET                       /* (home_supervisor.h came first) nobody's words in the link page: 0x1F0 to HSV_INSTALL_OFFSET, 0x460 to 0x800 */
HOP_ASSERT(HOP_DRIVER_AT + sizeof(HopDriver) <= HSV_INSTALL_OFFSET && HOP_SOUND_AT + sizeof(HopSound) <= HOP_FILES_AT && HOP_FILES_AT + sizeof(HopFiles) <= 0x800u, "each of the three in its own room");
#endif
#define HOP_LINE(v)      (((v) + 71u) % 263u)                                   /* lines since the blank began */
#define HOP_LINE_CYCLES  1065u                                                  /* of the sound's clock (16.76 MHz) */

typedef struct HopPart { uint32_t from, bytes; } HopPart;
/* in the order they are written; the last three through their buffers */
#define HOP_PARTS { \
    { 0x02000000u, 0x00410000u } /* the game's, and what a visit keeps behind it */, { 0x02A13000u, 0x000BD000u } /* aside, scratch: to the supervisor */, \
    { 0x02AE0000u, 0x00020000u } /* what a visit keeps in the image, link page, the supervisor's data */, { 0x027C0000u, 0x00040000u }, { 0x02FFC000u, 0x00004000u }, \
    { HOP_REC_AT, 0x1000u }, { HOP_GX_AT, HOP_GX_BYTES }, { HOP_A7_AT, HOP_A7_BYTES }, { HOP_TCM_AT, HOP_TCM_BYTES } }
#define HOP_PART_COUNT 9u
#define HOP_GX_PART    6u                     /* HOP_GX_AT's */
/* ... and behind them HOP_WRAM_FROM, which the first processor hands over in steps.
 * A piece that holds one word over and over is not written and not read, only noted (HOP_AT_TABLE): two in five of a game's, in the
 * middle (98 memories). Pieces of 16 KB, counted through the parts, a part's last one may be short: bits, then the words. */
#define HOP_PIECE        0x4000u
#define HOP_WRAM_PIECE   360u                 /* the first of those behind the parts */
#define HOP_PIECES       (HOP_WRAM_PIECE + HOP_WRAM_BYTES / HOP_PIECE)
#define HOP_TABLE_WORDS  512u
#define HOP_SECTORS      12472u               /* all of it */
#define HOP_DONE         HOP_AHEAD_COUNT
/* THE GAME'S HIGH MEMORY. A game made for the DSi, too, keeps its second processor's threads and more at 02FE0000 in DS mode. In such a game Home gets
 * nothing from there on (sv_window.h), in every other one it does and writes there: a game that waited then came back with threads that were none, and stood still at once
 * (Mario vs. Donkey Kong: Mini-Land Mayhem! left, Transformers: Decepticons started, and back, 26 Dec 2026). It lies behind the pictures, and only of a game in which
 * Home did not get it (its link page says so, HsvLinkLent). */
#define HOP_HIGH_FROM    0x02FE0000u
#define HOP_HIGH_BYTES   0x0001C000u          /* up to HGA_LENT_HI_END; from there on it is one of HOP_PARTS */
#define HOP_HIGH         13000u               /* the pictures end at HOP_PICTURES + 440 */
HOP_ASSERT(HOP_PICTURES + 440u <= HOP_HIGH && HOP_HIGH + (HOP_HIGH_BYTES >> 9) <= HOP_START, "between the pictures and how it was handed on");
#define HOP_TABLE_VALUES 16u
/* READ AHEAD: while the choice stands on a waiting game and all of the running one is written, its pieces come into memory that holds nothing but data of the
 * running game's cartridge, which a hop throws away anyhow: first what is the visit's own (HOP_STORE_OWN), then slots of the card store, the coldest first, each
 * taken out of the store's tables before it is written. So a game that goes on instead finds nothing wrong, it only reads some of its data again. Behind the
 * table's values: a byte for each piece, where it lies: HOP_STORE_AT + so many times 16 KB; 0: on the card. On the card itself these bytes are 0. */
#define HOP_TABLE_MAP    408u
#define HOP_STORE_AT     0x02400000u
#define HOP_STORE_OWN    5u                   /* 02414000 to 02473FFF: buffers of the hop itself, once Home has ended (HOP_REC_AT and on): for pieces that have come by then */
#define HOP_STORE_OWN_END 29u
#define HOP_STORE_LAST   0xF0u                /* 027C0000: from there on another part comes */
HOP_ASSERT(HOP_TABLE_MAP >= HOP_TABLE_VALUES + HOP_PIECES && 4u * HOP_TABLE_MAP + HOP_PIECES <= 4u * HOP_TABLE_WORDS && HOP_STORE_AT + HOP_STORE_OWN_END * HOP_PIECE <= HOP_BOX_AT && HOP_STORE_AT + HOP_STORE_OWN * HOP_PIECE > HOP_SPARE_AT, "the map fits, and what it names");
#endif
