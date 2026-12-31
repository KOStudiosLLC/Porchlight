#ifndef HOME_CLOSE_H
#define HOME_CLOSE_H
/* The mark a confirmed Close leaves for the menu across the console's reset.
 *
 * Producer: returnToLoader() (cardenginei/arm7), for HGA_EXIT_CLOSE only and
 * after it has zeroed the reboot area. Two words where a Switch has its record
 * (home_switch.h, HOME_SWITCH_HANDOFF); a Close has no record, so the two never
 * stand together. The launcher's first stage passes them through.
 *
 * Consumer: the menu. It reads the mark as "the console has run without a break
 * since this menu last looked", and clears it. No other start may carry it: every
 * other way out of a game zeroes the area or never wrote it, a retail game's
 * start zeroes it (bootloaderi, resetMemory_ARM7), and the loader's own start
 * clears a mark that some other program left unread. */
#include <stdint.h>

#define HOME_CLOSE_OFFSET 0x100u        /* from 0x02000000, the reboot area */
#define HOME_CLOSE_MARK   0x534C4348u   /* 'HCLS', then its complement */

static inline void homeCloseMarkSet(void *rebootArea) {
    volatile uint32_t *w = (volatile uint32_t *)((uint8_t *)rebootArea + HOME_CLOSE_OFFSET);
    w[0] = HOME_CLOSE_MARK;
    w[1] = ~HOME_CLOSE_MARK;
}
static inline int homeCloseMarkThere(const void *rebootArea) {
    const volatile uint32_t *w = (const volatile uint32_t *)((const uint8_t *)rebootArea + HOME_CLOSE_OFFSET);
    return w[0] == HOME_CLOSE_MARK && w[1] == ~HOME_CLOSE_MARK;
}

/* What both screens show from Home's end to the menu: the plain colour nearest to the menu's own ground, upper and lower,
 * each with bit 15, in the word behind the mark. Home names it in its exit record (HomeGuestExit.launch, where a Switch has
 * its request: the mark and this word); the supervisor puts it here, behind the ARM7's mark. 0: none, the way is white. */
static inline int homeClosePaper(const void *mark, uint16_t two[2]) {
    const volatile uint32_t *w = (const volatile uint32_t *)mark;
    const uint32_t c = w[2];
    if (w[0] != HOME_CLOSE_MARK || w[1] != ~HOME_CLOSE_MARK || (c & 0x80008000u) != 0x80008000u) return 0;
    two[0] = (uint16_t)(c & 0x7FFFu);
    two[1] = (uint16_t)(c >> 16 & 0x7FFFu);
    return 1;
}
static inline void homeClosePaperSet(void *mark, const uint16_t two[2]) {
    ((volatile uint32_t *)mark)[2] = 0x80008000u | two[0] | (uint32_t)two[1] << 16;
}
/* boot.nds leaves the menu's own ground here too, at power-on. That is no Close: files may have changed on a computer since. The
 * fourth word says so; every way out of a game zeroes the area first, so it never stands behind a real Close. */
#define HOME_CLOSE_POWER_ON 0x52574F50u /* 'POWR' */
static inline void homeCloseIsPowerOn(void *mark) { ((volatile uint32_t *)mark)[3] = HOME_CLOSE_POWER_ON; }
/* The title program leaves its black here in the same way (title/arm9/source/main.cpp, menuFromBlack). No game was closed then either,
 * and it is not said that the console was just switched on: the first start with a new kit comes this way. */
#define HOME_CLOSE_FROM_TITLE 0x4C544954u /* 'TITL' */
/* The two other ways out of a game that take the whole console go the same way, each with the mark and two colours. L+R+DOWN+B
 * is a Close without Home: the menu's own ground, which the menu writes into nds-bootstrap.ini at a start (HOME_BACK_KEY),
 * and only if its settings allow this way (homeCloseSettingsAllow), so that a DSi-only title needs no look at them. A
 * game that starts again (its own reset, if the loader knows no other way, or L+R+START+SELECT) has the reboot word's
 * "auto-start ROM" (bit 3) and the colours of its scene (retail/waitscene/paper.h); the menu starts its last game again
 * without showing itself. The loader's first program prepares the four words behind the return path, where the card engines
 * find them: mark, complement, the scene's colours, the ground's. A colour word of 0 is not known: a restart then goes
 * through main.srldr as ever, and the way back is white. */
#define HOME_RESTART_OFFSET  0xF0u          /* from the return path */
#define HOME_RESTART_BIT     (1u << 3)
#define HOME_RESTART_KNOWN   0x54535248u    /* 'HRST', the second word of a menu that knows this, from its entry on */
#define HOME_BACK_KEY        "MENU_GROUND"  /* upper + lower * 65536, as in a colour word but without the bits 15; -1: none */
/* Written at the same moment, and left alone by a start that never showed the menu as well: 0x8000 | the plain colour under Home's strokes in this
 * theme (homeGuestAbi.h section 6f), for a program that gets Home from the card at every visit and has no page along that says it. 0: not known. */
#define HOME_PLAIN_KEY       "HOME_PLAIN"
/* And the colours of the level pill in this theme (home_hud.h HudLook), its three words as 24 digits. In the game they lie at HOME_LEVELS_AT, while
 * HOME_LEVELS_AT[-2], [-1] are the pill's mark and a version that knows them: Home, whose theme may have changed since that start, puts its own there. */
#define HOME_LEVELS_KEY      "MENU_LEVELS"
#define HOME_LEVELS_AT       ((volatile uint32_t *)0x02AC4848u)
#define HOME_LEVELS_MARK     0x4C495048u    /* 'HPIL' */
#define HOME_LEVELS_VERSION  6u
static inline void homeWayWords(uint32_t four[4], const uint16_t *scene, long ground) {
    four[0] = HOME_CLOSE_MARK;
    four[1] = ~HOME_CLOSE_MARK;
    four[2] = 0;
    if (scene) homeClosePaperSet(four, scene);
    four[3] = ground < 0 ? 0 : 0x80008000u | (uint32_t)ground;
}
static inline void homeCloseMarkClear(void *rebootArea) {
    volatile uint32_t *w = (volatile uint32_t *)((uint8_t *)rebootArea + HOME_CLOSE_OFFSET);
    if (homeCloseMarkThere(rebootArea)) w[0] = w[3] = 0;
}

/* A Close or a Switch from Home may start the menu program itself instead of the launcher's first
 * stage, main.srldr: Unlaunch opens whatever file the return path names
 * (unlaunchSetFilename, cardenginei/arm7). The loader decides it at the game's
 * start, while it has the card's file system (homeLaunch.cpp), and keeps the
 * menu's path in the unused second half of the return path's 256 bytes. No path
 * there: both go the ordinary way, as every other way out always does. The menu
 * is also the one that reads a Switch's record; main.srldr only passes it on.
 *
 * What main.srldr does at every start and the menu does not: choose the program
 * for the chosen theme, the main menu or the cartridge; ask for language and
 * region; start a flashcard; the limited mode. Any of these keeps the old way.
 * It also puts right what Unlaunch leaves behind at every start: the WiFi light's register
 * (0x30 of the power chip) at 0x10, whatever WIFI_LED says - a DSi-mode game is told from it
 * whether WiFi is on - and a card in slot 1 powered. A menu whose header has version 1 or
 * more does that itself (homeCloseMenuAllows). */
#define HOME_CLOSE_RETURN_PATH "sdmc:/_nds/TWiLightMenu/main.srldr"
#define HOME_CLOSE_MENU_FILE   "/_nds/TWiLightMenu/dsimenu.srldr"
#define HOME_CLOSE_MENU_OFFSET 0x80u        /* from the return path */
#define HOME_CLOSE_SDMC        0x636D6473u  /* "sdmc" */
#define HOME_CLOSE_HEADER_BYTES 0x200u

typedef struct {
    int theme, mainMenu, cartridge, limited;  /* THEME, SHOW_MAIN_MENU, AUTORUNSLOT1, LIMITED_MODE */
    int languageSet, regionSet;               /* LANGUAGE_SET, REGION_SET */
} HomeCloseSettings;

/* main.srldr opens dsimenu.srldr for the DSi, 3DS, Saturn and Homebrew Launcher themes. */
static inline int homeCloseSettingsAllow(const HomeCloseSettings *s) {
    return (s->theme == 0 || s->theme == 1 || s->theme == 4 || s->theme == 5) &&
        (s->theme == 0 || (!s->mainMenu && !s->limited)) &&   /* Porchlight goes by neither (twlmenusettings.cpp) */
        !s->cartridge && s->languageSet && s->regionSet;
}

static inline uint32_t homeCloseWord(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* The menu's own file, whole, and built to be started this way: its header's
 * version is 1 or more. Unlaunch hands a program its path as "sdmc:/" and short
 * names; a menu that does not know that form (version 0) stops with a message, and
 * leaves the WiFi light and slot 1 as Unlaunch had them. */
static inline int homeCloseMenuAllows(const uint8_t *header, uint32_t fileBytes) {
    static const char title[12] = "TWLMENUPP";
    static const uint16_t part[4] = { 0x20, 0x30, 0x1C0, 0x1D0 };  /* ARM9, ARM7 and their DSi parts: offset, ..., size */
    uint32_t crc = 0xFFFF;
    unsigned i, bit;
    if (fileBytes < HOME_CLOSE_HEADER_BYTES) return 0;
    for (i = 0; i < 12; ++i) if (header[i] != (uint8_t)title[i]) return 0;
    if (homeCloseWord(header + 0x0C) != 0x414C5253u /* SRLA */ || !(header[0x12] & 2) || header[0x1E] == 0) return 0;
    for (i = 0; i < 4; ++i) {
        const uint32_t at = homeCloseWord(header + part[i]), size = homeCloseWord(header + part[i] + 12);
        if (!at || !size || at > fileBytes || size > fileBytes - at) return 0;
    }
    for (i = 0; i < 0x15E; ++i) for (crc ^= header[i], bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (crc & 1 ? 0xA001u : 0);
    return crc == (uint32_t)(header[0x15E] | (header[0x15F] << 8));
}

#endif
