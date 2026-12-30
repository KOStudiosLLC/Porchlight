#ifndef HOME_TITLE_H
#define HOME_TITLE_H
/* The console's own menu, started from the card's copy of the system (NDS_PATH = sysmenu:), and the programs started in it.
 *
 * That menu runs in the hold (home_keeper.h) like any other DSi-only title. It starts a program by loading it over everything, the hold too, and
 * such a program would have no Home. So the hold sees the start coming and restarts the console into the loader itself, with the title in the
 * reboot area; the loader finds its program in the menu's own folder on the card and starts it like any other, or takes the real card in the slot.
 * A program that ends by itself goes back to that menu: the loader opens it again when it finds no title there.
 *
 * Not so a program without a signature, no program of the system but homebrew, mostly a starter behind a game's icon that calls the loader for its
 * game: the console restarts into its file itself. Those who put such files there give them the number 0.
 *
 * Producer: the hold's second-processor part (homekeeper/source7), which has emptied the reboot area. Consumer: the loader (arm9/source/main.cpp),
 * which clears it. It lies where a Switch has its record and a Close its mark (home_switch.h, home_close.h); never two of them together.
 *
 * The way: behind the return path the loader leaves the path of our menu (home_close.h). With that there, the return path itself is free: for the
 * console's own menu and what is started there it is the loader's. The four words tell the two apart: their mark is HOME_TITLE_MAGIC for a program
 * started there, and only Home's Close and Switch still go to our menu. */
#include <stdint.h>

#define HOME_TITLE_NAME   "sysmenu:"
#define HOME_TITLE_OFFSET 0x100u            /* from 0x02000000 */
#define HOME_TITLE_MAGIC  0x4C544954u       /* 'TITL' */
#define HOME_TITLE_BIT    (1u << 6)         /* in the reboot word: this way is meant */
#define HOME_TITLE_MENU   0x00030017u       /* the upper half of that menu's title */

#define HOME_TITLE_CARD   0x00030000u       /* the same of a program on a real card; here for a card without a title too */

/* Is there the header of a program at this place? (The check of its logo, the same in all.) */
static inline int homeTitleThere(uint32_t header) { return *(const volatile uint16_t *)(header + 0x15C) == 0xCF56u; }

/* 1: a program without a signature. The reboot area says nothing then; its path is homeTitlePath's. */
static inline int homeTitleSet(void *rebootArea, const volatile uint32_t *header) {
    volatile uint32_t *const w = (volatile uint32_t *)((uint8_t *)rebootArea + HOME_TITLE_OFFSET);
    uint32_t lo = header[0x230 / 4], hi = header[0x234 / 4];
    if (hi >> 16 != HOME_TITLE_CARD >> 16 || hi == HOME_TITLE_CARD) {
        lo = header[0x0C / 4];
        hi = HOME_TITLE_CARD;
    } else if (header[0xF80 / 4] + 1u <= 1u) {
        *(volatile uint32_t *)rebootArea = 0;
        ((volatile uint32_t *)rebootArea)[1] = 0;
        return 1;
    }
    *(volatile uint32_t *)rebootArea |= HOME_TITLE_BIT;
    w[0] = HOME_TITLE_MAGIC;
    w[1] = lo;
    w[2] = hi;
    w[3] = ~(HOME_TITLE_MAGIC ^ lo ^ hi);
    return 0;
}
static inline void homeTitlePath(uint16_t *to, const volatile uint32_t *header) {
    static const char form[] = "sdmc:/title/hhhhhhhh/llllllll/content/00000000.app";
    uint32_t part[2] = { header[0x234 / 4], header[0x230 / 4] };
    for (uint32_t i = 0; i < sizeof form; i++) {
        uint32_t c = (uint8_t)form[i];
        if (i >= 12 && i < 29 && c != '/') {
            uint32_t *const p = &part[i > 20];
            c = (*p >> 28) + (*p >> 28 < 10u ? '0' : 'a' - 10);
            *p <<= 4;
        }
        to[i] = (uint16_t)c;
    }
}
/* 1: title[] is what to start (lower half, upper half). Nothing of it is left behind. */
static inline int homeTitleTake(void *rebootArea, uint32_t title[2]) {
    volatile uint32_t *const word = (volatile uint32_t *)rebootArea, *const w = (volatile uint32_t *)((uint8_t *)rebootArea + HOME_TITLE_OFFSET);
    if (w[0] != HOME_TITLE_MAGIC) return 0;
    title[0] = w[1];
    title[1] = w[2];
    const int meant = (word[0] & HOME_TITLE_BIT) && w[3] == ~(HOME_TITLE_MAGIC ^ title[0] ^ title[1]);
    w[0] = 0;
    word[0] &= ~HOME_TITLE_BIT;
    return meant;
}

#endif
