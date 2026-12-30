#ifndef HOME_THEN_H
#define HOME_THEN_H
/* What a Home that closed its game asks the whole menu to do: "this row of SELECT", "X on this tile". Home has no
 * writing and no other program of its own, so it goes the way of a Switch (home_switch.h) and the menu does it at once.
 *
 * In the record's path, behind its end and before the paper's four bytes: 'T', what, its complement, the view, and the
 * tile's mark (homeThenMark): the menu finds the tile by it, so a name too long for the path sends its folder only. Of all this
 * the loader reads only the row (HOME_THEN_SETTINGS, HOME_THEN_MANUAL: it may let the console open that program itself). A tile that is a folder has "/.nds" behind its name, for the loader takes only a path that ends so. */
#include "home_switch.h"

#define HOME_THEN_AT      (HOME_SWITCH_PAPER_AT - 8u)
#define HOME_THEN_FOLDER  "/.nds"
#define HOME_THEN_X           1u    /* X on the tile: lift it, or take it out of "Recently played" */
#define HOME_THEN_NEW_FOLDER  2u
#define HOME_THEN_PREFERENCES 3u
#define HOME_THEN_DEFAULT     4u    /* SELECT+X: the default folder */
#define HOME_THEN_START       5u    /* A on the tile: a kind of file, or a name, that a Switch cannot carry */
#define HOME_THEN_PLACE       6u    /* nothing: a page of the menu that Home had opened has closed, and the row stands on the tile */
#define HOME_THEN_SORT_BACK   7u    /* left on SELECT's line "Sort"; A and right are its row */
#define HOME_THEN_RENAME      8u    /* the folder the row stands on */
#define HOME_THEN_OPTIONS     9u    /* the tile's own options, for what only the whole menu writes: donor game, internet browser */
#define HOME_THEN_CHEATS      10u   /* and their cheats */
#define HOME_THEN_SYSTEM_SETTINGS 11u /* the console's own settings */
#define HOME_THEN_ONLY_COME   12u   /* nothing: a change to the files is to be put right, which its start does (navFileOpsRecover) */
#define HOME_THEN_UPDATES     13u   /* the updates program, chosen on Settings' last page */
#define HOME_THEN_ROW         16u   /* and on: a row of SELECT (navSelectMenuItems.h, Op) */
#define HOME_THEN_SETTINGS    17u
#define HOME_THEN_MANUAL      20u
/* Where the console's restart opens those two itself (HGA_BOOT_PAGES), the paper's four bytes are the page's colour, and before
 * all the rest lies the menu's own ground, upper and lower, each with bit 15: out to that the page closes. */
#define HOME_THEN_GROUND_AT   (HOME_THEN_AT - 4u)

/* Of the name in its folder; of the whole path where a row has games of many folders ("Recently played"). */
static inline uint32_t homeThenMark(const char *tile) {
    uint32_t h = 2166136261u;
    for (; *tile; ++tile) h = (h ^ (uint8_t)*tile) * 16777619u;
    return h;
}
static inline int homeThenSet(HomeSwitchRequest *r, unsigned what, int recent, uint32_t mark) {
    uint8_t *p = (uint8_t *)r->path + HOME_THEN_AT;
    if (r->pathBytes >= HOME_THEN_AT) return 0;
    p[0] = 'T'; p[1] = (uint8_t)what; p[2] = (uint8_t)~what; p[3] = (uint8_t)(recent != 0);
    for (unsigned i = 0; i < 4u; ++i) p[4 + i] = (uint8_t)(mark >> (8u * i));
    return 1;
}
static inline void homeThenGroundSet(HomeSwitchRequest *r, const uint16_t two[2]) {
    uint8_t *p = (uint8_t *)r->path + HOME_THEN_GROUND_AT;
    if (r->pathBytes >= HOME_THEN_GROUND_AT) return;
    p[0] = (uint8_t)two[0]; p[1] = (uint8_t)(two[0] >> 8 | 0x80u);
    p[2] = (uint8_t)two[1]; p[3] = (uint8_t)(two[1] >> 8 | 0x80u);
}
static inline int homeThenGround(const HomeSwitchRequest *r, uint16_t two[2]) {   /* with their bits 15 */
    const uint8_t *p = (const uint8_t *)r->path + HOME_THEN_GROUND_AT;
    if (r->pathBytes >= HOME_THEN_GROUND_AT || !(p[1] & p[3] & 0x80u)) return 0;
    two[0] = (uint16_t)(p[0] | p[1] << 8);
    two[1] = (uint16_t)(p[2] | p[3] << 8);
    return 1;
}
/* 0: an ordinary Switch, which starts its game. */
static inline unsigned homeThen(const HomeSwitchRequest *r, int *recent, uint32_t *mark) {
    const uint8_t *p = (const uint8_t *)r->path + HOME_THEN_AT;
    if (r->pathBytes >= HOME_THEN_AT || p[0] != 'T' || (uint8_t)(p[1] ^ p[2]) != 0xFFu) return 0;
    if (recent) *recent = p[3];
    if (mark) *mark = p[4] | (uint32_t)p[5] << 8 | (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
    return p[1];
}
#endif
