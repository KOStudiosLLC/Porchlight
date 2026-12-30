#ifndef START_DIRECT_H
#define START_DIRECT_H
/* From power to the menu without the title program.
 *
 * At a cold start Unlaunch opens boot.nds, that opens main.srldr (the title program), and that opens the menu. The title
 * program costs some five seconds, and on most starts it changes nothing. boot.nds may open the menu itself when it can
 * see that this is such a start. ANY doubt, any file that cannot be read, any key held: main.srldr, by the same call as
 * ever. Every other way into the menu names main.srldr or the menu itself and never comes through here; a reset without a
 * name does (Unlaunch opens boot.nds again, with all of memory as it was), and the photo viewer when it ends.
 *
 * This file only decides. It reads no register, no memory of the console and no file, so that
 * tools/host-tests/start_direct_test.cpp can ask it everything in a second.
 * Who asks: booter/arm9/source/startDirect.cpp (sees and starts), startMark.cpp in the menu (has arrived).
 * Which themes and settings lead to this menu, and whether a file is this menu: home_close.h, the same rules as Home's Close. */
#include <stdint.h>
#include <string.h>
#include "home_close.h"

/* ---- The mark: did the last direct start reach the menu?
 * A file, because a console that hangs is held off and memory is gone then. The kit brings it; the starter and the menu
 * write its one sector in place and never make it, lengthen it or repair it. No mark, or one that is not whole: title.
 * The card library writes eight sectors at a time, wherever they begin. The mark stands in the middle of its file, so that
 * all of them are the file's own: the sectors of a game beside it are not written again at every start. */
#define START_MARK_FILE  "sd:/_nds/TWiLightMenu/extras/start.bin"
#define START_MARK_BYTES 512u
#define START_MARK_AT    4096   /* in a file of twice that */
#define START_GIVE_UP    3      /* direct starts in a row that did not arrive: the title program from then on, until a kit brings a new mark */

enum {                          /* bytes 8-11: version, state, failed, why; 12-15 their complements; 16-17 the last start's scene, 18-19 its complement;
                                   28-31 the colours of the menu's own ground, 32-35 their complements; 20-21 its theme, 22-23 what the scene waits for with it (startPictureLearnt(); boot.nds only hands it on), 24-27 their complements */
    START_FRESH = 1,            /* a new kit: the title program once, if the card or the console lacks anything it makes at a first start */
    START_ARRIVED,              /* the menu took keys */
    START_TRYING,               /* the starter has opened the menu itself; the menu makes ARRIVED of it */
    START_SLOW                  /* the next start found TRYING and went through the title program */
};
typedef struct { uint8_t state, failed, why; int32_t scene; uint16_t theme, length, ground[2]; } StartMark; /* ground: upper, lower, bit 15 set; 0 not known */       /* why: what the last start answered, to be read on a computer; scene: which one it showed, below 0: not known; theme, length: a sum of the theme's name, and the refreshes
                                   from langInit() to the first page with it. Length 0: not known */

static inline int startMarkRead(const uint8_t b[START_MARK_BYTES], StartMark *m) {
    unsigned i;
    if (memcmp(b, "TWLSTART", 8) != 0 || b[8] != 1) return 0;
    for (i = 8; i < 12; ++i) if ((b[i] ^ b[i + 4]) != 0xFF) return 0;
    if (b[9] < START_FRESH || b[9] > START_SLOW) return 0;
    m->state = b[9];
    m->failed = b[10];
    m->why = b[11];
    m->scene = (b[16] ^ b[18]) == 0xFF && (b[17] ^ b[19]) == 0xFF ? b[16] | b[17] << 8 : -1;
    m->theme = m->length = m->ground[0] = m->ground[1] = 0;
    for (i = 28; i < 32 && (b[i] ^ b[i + 4]) == 0xFF; ++i) {}
    if (i == 32) for (i = 0; i < 2; ++i) m->ground[i] = (uint16_t)(b[28 + 2 * i] | b[29 + 2 * i] << 8);
    for (i = 20; i < 24; ++i) if ((b[i] ^ b[i + 4]) != 0xFF) return 1;
    m->theme = (uint16_t)(b[20] | b[21] << 8);
    m->length = (uint16_t)(b[22] | b[23] << 8);
    return 1;
}
static inline void startMarkPut(uint8_t b[START_MARK_BYTES], const StartMark *m) {
    unsigned i;
    memset(b, 0, START_MARK_BYTES);
    memcpy(b, "TWLSTART", 8);
    b[8] = 1;
    b[9] = m->state;
    b[10] = m->failed;
    b[11] = m->why;
    for (i = 8; i < 12; ++i) b[i + 4] = (uint8_t)~b[i];
    b[20] = (uint8_t)m->theme;
    b[21] = (uint8_t)(m->theme >> 8);
    b[22] = (uint8_t)m->length;
    b[23] = (uint8_t)(m->length >> 8);
    for (i = 20; i < 24; ++i) b[i + 4] = (uint8_t)~b[i];
    for (i = 0; i < 4; ++i) b[28 + i] = (uint8_t)(m->ground[i / 2] >> 8 * (i % 2));
    for (i = 28; i < 32; ++i) b[i + 4] = (uint8_t)~b[i];
    if (m->scene < 0) return;
    b[16] = (uint8_t)m->scene;
    b[17] = (uint8_t)(m->scene >> 8);
    for (i = 16; i < 18; ++i) b[i + 2] = (uint8_t)~b[i];
}
static inline int startMarkSame(const StartMark *a, const StartMark *b) {
    return a->state == b->state && a->failed == b->failed && a->why == b->why;
}
/* The menu takes keys. The count goes only when it was opened directly. False: nothing to write. */
static inline int startMarkArrive(StartMark *m) {
    if (m->state == START_ARRIVED) return 0;
    if (m->state == START_TRYING) m->failed = 0;
    m->state = START_ARRIVED;
    return 1;
}

/* ---- What the last starts saw, newest first: the sector behind the mark, written together with it. For a person with the
 * card in a computer; no program goes by it, and a sector that is not whole begins anew. */
typedef struct {
    uint32_t word, reset;       /* 0x02000000 and 0x02000004 as they were found */
    uint32_t scfg9, scfg7;      /* SCFG_EXT of both processors */
    uint16_t keys;              /* held at the decision; 0x1000: the lid, 0x4000: the pen */
    uint8_t slot, slotLater;    /* SCFG_MC at the beginning and at the decision */
    uint8_t console;            /* bits 0-4: which of the title program's five bytes of the console's settings are not zero; bit 5: DSi mode */
    uint8_t why, scene, number; /* the answer; whether the scene was shown; one more each time */
} StartSeen;
#define START_SEEN_KEPT  8
#define START_SEEN_ONE   (2 * sizeof(StartSeen))        /* and its complement */

static inline void startSeenPut(uint8_t b[START_MARK_BYTES], StartSeen s) {
    static const char head[8] = "TWLSAW\1";
    uint8_t *first = b + sizeof head;
    unsigned i;
    if (memcmp(b, head, sizeof head) != 0) { memset(b, 0, START_MARK_BYTES); memcpy(b, head, sizeof head); }
    s.number = (uint8_t)(first[sizeof s - 1] + 1);
    memmove(first + START_SEEN_ONE, first, (START_SEEN_KEPT - 1) * START_SEEN_ONE);
    memcpy(first, &s, sizeof s);
    for (i = 0; i < sizeof s; ++i) first[sizeof s + i] = (uint8_t)~first[i];
}

/* What was on the screens at the first instruction of boot.nds (startBlack.s), of the last two starts, behind those eight. A screen
 * is white while its engine is off (0 in bits 16-17 of the display word), and at 0x401F of its brightness. */
typedef struct {
    uint32_t display[2];        /* of both engines */
    uint16_t bright[2], power, line, first[2];      /* first: the first colours */
    uint8_t number, rest[3];    /* of the start, as in StartSeen */
} StartScreens;
#define START_SCREENS_AT (8 + START_SEEN_KEPT * START_SEEN_ONE)
static inline void startScreensPut(uint8_t b[START_MARK_BYTES], StartScreens s) {    /* after startSeenPut */
    uint8_t *first = b + START_SCREENS_AT;
    unsigned i;
    s.number = b[8 + sizeof(StartSeen) - 1];
    memcpy(first + 2 * sizeof s, first, 2 * sizeof s);
    memcpy(first, &s, sizeof s);
    for (i = 0; i < sizeof s; ++i) first[sizeof s + i] = (uint8_t)~first[i];
}

/* ---- Why not. 0: directly. The numbers stand in the mark: new ones go to the end. */
#define START_WHYS(X) \
    X(DIRECT,      "directly") \
    X(NO_MARK,     "no mark file, or not a whole one") \
    X(FRESH,       "first start with this kit") \
    X(NOT_ARRIVED, "the last direct start did not reach the menu") \
    X(SLOW,        "the start after such a one did not reach the menu either") \
    X(GAVE_UP,     "three direct starts in a row did not reach the menu") \
    X(WARM,        "'RSET' in memory") /* until 24 Dec 2026: it is only a leftover, never a request to boot.nds (startDirect.cpp) */ \
    X(LOCKED,      "not in DSi mode, or not started by Unlaunch") \
    X(HELD,        "B or SELECT is held") \
    X(LID,         "the lid switch and the sleep setting do not agree") \
    X(CARD,        "a card in the slot, and cards there are to be opened") \
    X(CONSOLE,     "the console's settings are not in memory") \
    X(NO_SETTINGS, "settings.ini missing or not readable") \
    X(BAD_SETTINGS, "a line of settings.ini missing, twice or cut short") \
    X(OTHER,       "the settings want another program first") \
    X(LAST_GAME,   "the last game starts by itself") \
    X(FLASHCARD,   "the last game was on a flashcard") \
    X(SAVE_BACK,   "a DSiWare save has to go back to its folder") \
    X(BROWSER,     "after the Internet browser") \
    X(MODEL,       "not an ordinary DSi") \
    X(REGION,      "the console's region is not known yet") \
    X(NO_LOADER,   "nds-bootstrap.ini missing") \
    X(NO_BIOS,     "the copies of the console's system files are missing") \
    X(GAME_AGAIN,  "a game asked to be started again") \
    X(NOT_MENU,    "dsimenu.srldr is not this menu") \
    X(NOT_WRITTEN, "the mark could not be written") \
    X(INTRO,       "the title program shows the DSi splash: its pictures were not found")
enum {
#define X(name, text) START_WHY_##name,
    START_WHYS(X)
#undef X
    START_WHY_COUNT
};
static inline const char *startWhyText(unsigned why) {
    static const char *const text[] = {
#define X(name, text) text,
        START_WHYS(X)
#undef X
    };
    return why < START_WHY_COUNT ? text[why] : "?";
}

/* ---- What the starter sees, in the order in which it looks: the mark, then memory and registers, then files. */
typedef struct {
    int markThere;              /* the mark file is there, of its length, the mark in it whole */
    StartMark mark;
} StartSeesMark;
typedef struct {
    int dsiMode;
    uint32_t arm7Scfg;          /* the ARM7's SCFG_EXT: 0 when what started us has locked it */
    uint32_t buttons;           /* held now */
    const uint8_t *console;     /* 0x02000400, where Unlaunch puts the console's settings; 0x49 bytes are looked at */
} StartSeesConsole;
typedef struct {
    const char *settings;       /* settings.ini */
    int32_t settingsBytes;      /* below 0: missing, not readable, too long */
    int hiya;                   /* sd:/hiya.dsi: then the title program leaves the region unknown */
    int loaderIni;              /* sd:/_nds/nds-bootstrap.ini */
    int biosCopies;             /* of both processors */
    int gameAgain;              /* softResetParams.bin is there and its first word is not FFFFFFFF */
    int cardIn;                 /* something in slot 1 */
    int lidClosed;              /* as the switch says */
    int saveAway;               /* startSaveAway() */
    const uint8_t *menu;        /* the first 0x200 bytes of dsimenu.srldr */
    uint32_t menuBytes;         /* its length; 0: missing or not readable */
} StartSeesFiles;

static inline int startByMark(const StartSeesMark *s) {
    if (!s->markThere) return START_WHY_NO_MARK;
    if (s->mark.state == START_TRYING) return START_WHY_NOT_ARRIVED;
    if (s->mark.failed >= START_GIVE_UP) return START_WHY_GAVE_UP;
    if (s->mark.state == START_FRESH) return START_WHY_FRESH;
    if (s->mark.state != START_ARRIVED) return START_WHY_SLOW;
    return START_WHY_DIRECT;
}

/* The title program looks at B (the last game), SELECT (the settings) and A+B+X+Y. X makes it forget that a game asked to be
 * started again, and that request speaks for the title program by itself (gameAgain). Every other button may be held. */
#define START_KEYS (1u << 1 | 1u << 2)

static inline int startByConsole(const StartSeesConsole *s) {
    const uint8_t *c = s->console;
    if (!s->dsiMode || !s->arm7Scfg) return START_WHY_LOCKED;
    if (s->buttons & START_KEYS) return START_WHY_HELD;
    if (!c[0] || c[1] || c[2] || c[4] || !c[0x48]) return START_WHY_CONSOLE;    /* the title program's own five bytes (useTwlCfg) */
    return START_WHY_DIRECT;
}

/* One line of settings.ini: where what it says begins and ends. True only if the name stands there exactly once, in its part, on a
 * whole line. Stricter than the programs that use the file: what they would guess at is a doubt here. */
static inline int startLineIn(const char *text, int32_t bytes, const char *section, const char *name, int32_t *begins, int32_t *ends) {
    const int32_t part = (int32_t)strlen(section);
    const int32_t length = (int32_t)strlen(name);
    int32_t at = 0;
    int found = 0, ours = 0;
    while (at < bytes) {
        int32_t from = at, end, p;
        while (at < bytes && text[at] != '\r' && text[at] != '\n') ++at;
        end = at++;
        while (from < end && (text[from] == ' ' || text[from] == '\t')) ++from;
        if (from < end && text[from] == '[') {
            ours = end - from >= part && memcmp(text + from, section, (size_t)part) == 0;
            continue;
        }
        if (end - from < length || memcmp(text + from, name, (size_t)length) != 0) continue;
        p = from + length;
        while (p < end && (text[p] == ' ' || text[p] == '\t')) ++p;
        if (p >= end) return 0;                                                 /* the name alone */
        if (text[p] != '=') continue;                                           /* a longer name */
        if (++found > 1 || !ours || end >= bytes) return 0;                     /* end of the file, not of the line: cut short */
        ++p;
        while (p < end && (text[p] == ' ' || text[p] == '\t')) ++p;
        while (end > p && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
        *begins = p;
        *ends = end;
    }
    return found == 1;
}

/* A plain number. */
static inline int startSettingIn(const char *text, int32_t bytes, const char *section, const char *name, int *value) {
    int32_t p, end;
    int minus, digits = 0, n = 0;
    if (!startLineIn(text, bytes, section, name, &p, &end)) return 0;
    minus = p < end && text[p] == '-';
    for (p += minus; p < end && text[p] >= '0' && text[p] <= '9' && digits < 9; ++p, ++digits) n = n * 10 + (text[p] - '0');
    if (!digits || p < end) return 0;
    *value = minus ? -n : n;
    return 1;
}

static inline int startSetting(const char *text, int32_t bytes, const char *name, int *value) {
    return startSettingIn(text, bytes, "[SRLOADER]", name, value);
}

/* ---- What the player wants to see at power-on: the Nintendo DSi splash as TWiLight has it, Porchlight, both one after the
 * other, or neither. */
typedef struct {
    int dsi;                    /* DSI_SPLASH: 0 none, 1 without and 2 with the health and safety page, 3 the player's own pictures */
    int eggs, autoSkip, opposite, colour;       /* with the values TWiLight takes for a line that is missing */
    int language, region;       /* of games: -1 the console's */
    int porch;                  /* PORCHLIGHT_SPLASH: 0 or 1. Without it nobody has chosen yet, and Porchlight plays alone (twlmenusettings.cpp) */
    int macro;                  /* one screen only, with a splash of its own */
    int music;                  /* DSI_MUSIC: 0 none, and then the string and the moth are silent as in the menu */
} StartIntros;
static inline StartIntros startIntros(const char *text, int32_t bytes) {
    StartIntros i = {0, 1, 0, 0, 1, -1, -1, 1, 0, 1};
    int look;
    if (!startSetting(text, bytes, "DSI_SPLASH", &i.dsi)) i.dsi = 0;            /* startByFiles() has refused such a file */
    if (!startSetting(text, bytes, "DSI_SPLASH_EASTER_EGGS", &i.eggs)) i.eggs = 1;
    if (!startSetting(text, bytes, "DSI_SPLASH_AUTO_SKIP", &i.autoSkip)) i.autoSkip = 0;
    if (!startSetting(text, bytes, "OPPOSITE_SPLASH", &i.opposite)) i.opposite = 0;
    if (!startSetting(text, bytes, "THEME", &look) || !look || !startSetting(text, bytes, "NINTENDO_LOGO_COLOR", &i.colour)) i.colour = 1;   /* only the other looks go by it */
    if (!startSettingIn(text, bytes, "[NDS-BOOTSTRAP]", "LANGUAGE", &i.language)) i.language = -1;
    if (!startSettingIn(text, bytes, "[NDS-BOOTSTRAP]", "REGION", &i.region)) i.region = -1;
    if (!startSetting(text, bytes, "PORCHLIGHT_SPLASH", &i.porch) || (i.porch & ~1)) { i.porch = 1; i.dsi = 0; }
    if (!startSetting(text, bytes, "MACRO_MODE", &i.macro)) i.macro = 0;
    if (!startSetting(text, bytes, "DSI_MUSIC", &i.music)) i.music = 1;
    return i;
}

/* The values are those of universal/include/common/twlmenusettings.h; start_direct_test.py compares them. */
enum { START_LAUNCH_DSIWARE = 3, START_DSIWARE_UNLAUNCH = 0, START_SAVES_WITH_GAMES = 1, START_REGION_UNKNOWN = -1, START_LAUNCHER_UNKNOWN = -1 };

/* The last game was a DSiWare, saves have a folder of their own, and one lies beside the program: its start with Unlaunch has put it there, and
 * the title program brings it home (savesComeHome). Whether that start was with Unlaunch is said by the game's own settings first; the files
 * themselves say it for certain. A path that cannot be read, or whose ending is not plain, is a doubt. there: is it on the card? */
#define START_PATH_MAX 512
static inline int startSaveAway(const char *text, int32_t bytes, int (*there)(const char *path)) {
    char path[START_PATH_MAX + 8];
    int launch, saves;
    int32_t p, end, dot, i, k;
    if (!text || bytes <= 0) return 0;                                          /* refused by itself */
    if (!startSetting(text, bytes, "LAUNCH_TYPE", &launch) || launch != START_LAUNCH_DSIWARE) return 0;
    if (!startSetting(text, bytes, "SAVE_LOCATION", &saves) || saves == START_SAVES_WITH_GAMES) return 0;
    if (!startLineIn(text, bytes, "[SRLOADER]", "ROM_PATH", &p, &end) || end - p > START_PATH_MAX || end - p < 5 || memcmp(text + p, "sd:/", 4) != 0) return 1;
    for (dot = end - 1; dot > p && text[dot] != '.' && text[dot] != '/'; --dot) {}
    if (text[dot] != '.' || dot == end - 1 || text[dot - 1] == '/') return 1;
    for (i = dot - 1; i >= p && text[i] != '/'; --i) if (i + end - dot <= dot && memcmp(text + i, text + dot, (size_t)(end - dot)) == 0) return 1;  /* the ending twice: the menu replaces both */
    memcpy(path, text + p, (size_t)(dot - p));
    for (k = 0; k < 2; ++k) {
        memcpy(path + (dot - p), k ? ".prv" : ".pub", 5);
        if (there(path)) return 1;
    }
    return 0;
}

static inline int startByFiles(const StartSeesFiles *s) {
    HomeCloseSettings c;
    int lastGame, flashcard, launch, dsiware, saves, browser, model, region, launcher, sleep, splash, access = 0;
    if (!s->settings || s->settingsBytes < 0) return START_WHY_NO_SETTINGS;
#define ASK(name, into) if (!startSetting(s->settings, s->settingsBytes, name, &(into))) return START_WHY_BAD_SETTINGS
    ASK("THEME", c.theme);
    ASK("SHOW_MAIN_MENU", c.mainMenu);
    ASK("AUTORUNSLOT1", c.cartridge);
    ASK("LIMITED_MODE", c.limited);
    ASK("LANGUAGE_SET", c.languageSet);
    ASK("REGION_SET", c.regionSet);
    ASK("AUTORUNGAME", lastGame);
    ASK("PREVIOUS_USED_DEVICE", flashcard);
    ASK("LAUNCH_TYPE", launch);
    ASK("DSIWARE_BOOTER", dsiware);
    ASK("SAVE_LOCATION", saves);
    ASK("INTERNET_BROWSER_LAUNCHED", browser);
    ASK("CONSOLE_MODEL", model);
    ASK("SYS_REGION", region);
    ASK("LAUNCHER_APP", launcher);
    ASK("SLEEP_MODE", sleep);
    ASK("DSI_SPLASH", splash);                                                  /* only that it is there: startIntros() */
    if (s->cardIn) ASK("SECONDARY_ACCESS", access);
#undef ASK
    if (!homeCloseSettingsAllow(&c)) return START_WHY_OTHER;
    if (!s->lidClosed == !sleep) return START_WHY_LID;                          /* the title program asks about the lid then: its switch may be broken */
    if (access) return START_WHY_CARD;                                          /* it looks whether that is a flashcard, and opens it; else it only switches the slot off, as the menu does */
    if (lastGame) return START_WHY_LAST_GAME;
    if (flashcard) return START_WHY_FLASHCARD;
    if (model) return START_WHY_MODEL;
    if (launch == START_LAUNCH_DSIWARE && saves != START_SAVES_WITH_GAMES && (dsiware == START_DSIWARE_UNLAUNCH || s->saveAway)) return START_WHY_SAVE_BACK;
    if (browser) return START_WHY_BROWSER;
    if ((region == START_REGION_UNKNOWN || launcher == START_LAUNCHER_UNKNOWN) && !s->hiya) return START_WHY_REGION;
    if (!s->loaderIni) return START_WHY_NO_LOADER;
    if (!s->biosCopies) return START_WHY_NO_BIOS;
    if (s->gameAgain) return START_WHY_GAME_AGAIN;
    if (!s->menu || !homeCloseMenuAllows(s->menu, s->menuBytes)) return START_WHY_NOT_MENU;
    return START_WHY_DIRECT;
}

/* Something is missing that the title program makes (a new card). May the porch go on through it? Only if nothing there wants the screens or
 * another way than on into the menu: no question, no logo, no game that starts by itself. Lines that a new card's settings do not have yet
 * count as the title program counts them (twlmenusettings.cpp). It lets go of the screens by itself if it needs them all the same. */
static inline int startSettingOr(const StartSeesFiles *s, const char *name, int without) {
    int value;
    return startSetting(s->settings, s->settingsBytes, name, &value) ? value : without;
}
static inline int startPorchThrough(const StartSeesFiles *s) {
    HomeCloseSettings c;
    StartIntros i;
    if (!s->settings || s->settingsBytes <= 0) return 0;                        /* it asks for the language */
    c.theme = startSettingOr(s, "THEME", 0);
    c.mainMenu = startSettingOr(s, "SHOW_MAIN_MENU", 0);
    c.cartridge = startSettingOr(s, "AUTORUNSLOT1", 0);
    c.limited = startSettingOr(s, "LIMITED_MODE", 0);
    c.languageSet = startSettingOr(s, "LANGUAGE_SET", 0);
    c.regionSet = startSettingOr(s, "REGION_SET", 0);
    if (!homeCloseSettingsAllow(&c)) return 0;
    i = startIntros(s->settings, s->settingsBytes);
    if (!i.porch || i.dsi || i.macro || startSettingOr(s, "SHOWLOGO", 1)) return 0;
    if (!s->lidClosed == !startSettingOr(s, "SLEEP_MODE", 1)) return 0;         /* the question about the lid */
    if (s->cardIn && startSettingOr(s, "SECONDARY_ACCESS", 0)) return 0;
    if (startSettingOr(s, "AUTORUNGAME", 0) || startSettingOr(s, "PREVIOUS_USED_DEVICE", 0) || s->gameAgain) return 0;
    if (startSettingOr(s, "LAUNCH_TYPE", 0) == START_LAUNCH_DSIWARE && startSettingOr(s, "SAVE_LOCATION", 0) != START_SAVES_WITH_GAMES) return 0;    /* a save may have to go back */
    return s->menu && homeCloseMenuAllows(s->menu, s->menuBytes);
}

/* dsimenu.srldr is there but cut short (a copy that broke off): a part its header names lies past the end. The title program
 * would open it all the same and stay white. A header that is not right itself says nothing: 0, as ever. */
static inline int startMenuCut(const uint8_t *header, uint32_t headerBytes, uint32_t fileBytes) {
    static const uint16_t part[4] = { 0x20, 0x30, 0x1C0, 0x1D0 };  /* as homeCloseMenuAllows: offset, ..., size */
    uint32_t crc = 0xFFFF;
    unsigned i, bit;
    if (headerBytes < HOME_CLOSE_HEADER_BYTES) return 1;
    for (i = 0; i < 0x15E; ++i) for (crc ^= header[i], bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (crc & 1 ? 0xA001u : 0);
    if (crc != (uint32_t)(header[0x15E] | (header[0x15F] << 8))) return 0;
    for (i = 0; i < (header[0x12] & 2 ? 4u : 2u); ++i) {
        const uint32_t at = homeCloseWord(header + part[i]), size = homeCloseWord(header + part[i] + 12);
        if (size && (at > fileBytes || size > fileBytes - at)) return 1;
    }
    return 0;
}

/* Only for a new kit: a line of nds-bootstrap.ini that an older card may lack, and that the title program sets once if it can (setDSiDonorRom). */
static inline int startDonorMissing(const char *loader, int32_t bytes) {
    int32_t p, end;
    return !startLineIn(loader, bytes, "[NDS-BOOTSTRAP]", "DONORTWLONLY0_NDS_PATH", &p, &end) || p == end;
}

/* The mark's word and what the console and the files say, together. A new kit wants the title program only for what that does once on a card
 * (region, copies of the system files, settings): where nothing of it is missing, a new kit starts like any other day. Something missing:
 * FRESH and not its name, for the menu goes by it (startMarkHandsBack). */
static inline int startWhyBoth(int mark, int rest) {
    if (mark == START_WHY_FRESH) return rest ? START_WHY_FRESH : START_WHY_DIRECT;
    return mark ? mark : rest;
}

/* What the mark must say once the answer is known. */
static inline StartMark startMarkAfter(StartMark m, int why) {
    if (m.state == START_TRYING) {                                              /* whatever else speaks against it: that one did not arrive */
        if (m.failed < 255) ++m.failed;
        m.state = START_SLOW;
    }
    if (why == START_WHY_DIRECT) m.state = START_TRYING;
    m.why = (uint8_t)why;
    return m;
}

/* The porch goes on through the title program once a kit, on its first start. A kit brings why 0 and boot.nds writes FRESH before it goes that
 * way: found there, that start did not arrive, and this one goes as ever, out of black. */
static inline int startThroughOnce(const StartMark *m) {
    return m->state == START_FRESH && m->why != START_WHY_FRESH;
}

/* The menu may hand the first start with a kit back to boot.nds (startMark.cpp): the mark is still fresh, and boot.nds has
 * written into it that it went to the title program for that. A kit brings why 0, so a card that takes a write and does not keep it
 * never gets here; it would go round for ever. */
static inline int startMarkHandsBack(const StartMark *m) {
    return m->state == START_FRESH && m->why == START_WHY_FRESH;
}

#endif
