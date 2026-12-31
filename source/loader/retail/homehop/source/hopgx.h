/* The hidden words of the 3D chip, for a game that waits while another one runs (lane Z4, hop between games).
 * hopGxTake: reads them out of the chip. The matrices come from the two result windows; every other word shows itself in a small test
 * picture that the chip draws with the game's own words and that is captured (the 3D picture alone, whatever the screen shows).
 * hopGxGive: writes them back, with an empty scene. No address and no title of a game in here.
 * Lost by nature: the finished scene and a half-built one (the game draws anew: 81 of 81 saved moments right again by refresh 4). Not read: materials,
 * light directions, the texture setting and the polygon word (Give sets the usual one). No game of 54 used the first three again beyond the list it was
 * building; the polygon word one, and it holds the usual (108 moments, 25 Dec 2026, emulator). A game stopped in the middle of a sent list: see "half".
 * Not read either: the one place of the texture matrix's own stack (used in 1 of 363 moments). Fog: its alpha as 0 or 31.
 * A polygon the game has begun is made whole before anything is shown, and begun again by Give: the chip locks up if a picture changes in between (GBATEK).
 * The main screen's BG0HOFS must be 0 meanwhile. dotZ: exact for 0 and 7FFF, else its power of two and HOPGX_DOT.
 * The caller gives two blocks of picture memory of 128 KB (A to D) and has saved what lay in them. */
#ifndef HOPGX_H
#define HOPGX_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {                                /* (small things first: shorter code) */
    uint32_t stat, disp3d, lost;                /* 04000600, 04000060; lost: bits HOPGX_* that could not be read */
    uint32_t clear, fogColor;                   /* clear: colour, fog bit, alpha, number: as 04000350 */
    uint32_t list;                              /* what takes the numbers still to come when the game goes on */
    uint16_t color, alphaRef, clearZ, dotZ, fogOffset;
    uint8_t mode, open, view[4];                /* view: x1, y1, x2, y2 as the command takes them. open: the kind of the last begin (bits 0-1), its corners that had come (2-4) */
    uint8_t half, part;                         /* half: so many numbers of a sent list were still to come; part: one number of a corner had come */
    uint16_t spare;                             /* edge, toon and fog on whole words */
    uint16_t light[4];                          /* colours of the four lights (0 may be a 1) */
    uint16_t win[4];                            /* the main screen's windows as 04000040 to 46 take them; 0: the game had it off */
    uint16_t edge[8], toon[32]; uint8_t fog[32];
    int32_t tex[8], proj[16], projSt[16], pos[16], vec[9];      /* tex: the two columns that count, row by row */
    int32_t slot[31][25];                       /* position 16, direction 9 */
} HopGx;
enum { HOPGX_CLEAR = 1, HOPGX_VIEW = 2, HOPGX_DEPTH = 4, HOPGX_FOG = 8, HOPGX_DOT = 16, HOPGX_ALPHA = 32, HOPGX_MATRIX = 64, HOPGX_NUMBER = 128, HOPGX_HALF = 256, HOPGX_OPEN = 512, HOPGX_REAR = 1024, HOPGX_STUCK = 2048 };     /* NUMBER: no edge colour set, so the clear word's number cannot show: 63 was taken. HALF: some numbers of a command had come and are lost, or more than 12 were missing, or they do not fit in four commands. A direction test of the game's own (72h) in the list makes the count wrong, unseen: no game known.
                                                 * OPEN: no polygon could be seen to be ended, so the kind of the last begin is not known (a game without 3D). The same answer comes for a begun polygon that shows
                                                 * neither side, and if that lacks corners the chip locks up: cannot be told apart; 0 of the 182 moments in which a game had sent corners (of 363). REAR: the picture behind the scene is on, its place is not read. STUCK: the chip did not rest */
bool hopGxTake(HopGx *h, unsigned cap, unsigned texb);          /* blocks 0-3: the capture's, the test texture's; waits for pictures. False: not now (the chip is busy or its list nearly full), nothing was touched: let the game go on and ask again at a later refresh */
void hopGxGive(const HopGx *h);                 /* waits for two blanks. The game's power word (04000304, bits 2 and 3) must be back BEFORE it: the first scene after the chip was switched on is never shown */
extern unsigned hopGxFrames;                    /* pictures the last take needed */
#endif
