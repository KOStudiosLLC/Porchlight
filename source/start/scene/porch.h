// The start: a porch at night. The lamp's chain is pulled, the light comes on, the moth flies to the moon and we follow.
// Whole numbers only, no library. It owns both engines until porchDone; memory: see porch.c. Call porchStep in the vertical blank.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>
#ifdef PORCH_NDS
#include <nds/ndstypes.h>
#else
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef int32_t s32;
#endif
typedef struct { s16 x, y, vx, vy; u8 at, life, far, pad; } Mote;      // places in 1/16, ways in 1/256; at: refreshes after the click
#define WAY_LEN 104
#define MOTES 24
typedef struct {                        // everything that differs from start to start
	u8 temper, seat, dream, when, breath, breathAt, wake[4], glintAt[3], glint[3];
	u16 draught[3];
	u8 count, behind, motes, pad;       // places of the way; from which one it is behind the lamp
	s16 x[WAY_LEN], y[WAY_LEN];         // 1/64
	u8 z[WAY_LEN];                      // 0 near .. 4 far
	Mote mote[MOTES];
} Start;
void porchStart(Start *s, u16 number);  // one number makes a whole start
void porchBegin(const Start *s, u16 groundUpper, u16 groundLower);      // memory, first picture's registers; 0x7FFF: it ends in white
void porchBeginAt(const Start *s, int at, u16 groundUpper, u16 groundLower);      // the same with the camera where it is at that refresh; from 467 on it stands
int porchWaits(int how, int at);        // something takes its time, from refresh `at` on: 1 more life above, 2 a breath in the dark word, 0 neither, it goes back by itself. Says which refresh comes next
void porchLight(int columns, int at);   // so much of the word lit, four columns a refresh from refresh `at` on: PORCH_ALL, PORCH_FETCHED
#ifdef PORCH_UPPER_ONLY
void porchUpperOnly(int on);            // 1, before porchBeginAt: from then on nothing of the first engine, its memory, colours, sprites or channel 0 is written; the upper picture lives. 0, once, in a blank, longer than one: the lower half is laid, and the next porchStep shows it as it is by then
#endif
void porchLine(const u32 *dots, int until);      // a line on the railing: four sprites of 64 x 64 side by side, their dots in colour 7; it goes at refresh `until`. 0: none. PORCH_PAGE: it stays, with more of it beneath the railing in colour 8, on shade
enum { PORCH_ALL = 200, PORCH_FETCHED = 188, PORCH_STAYS = 1 << 30, PORCH_PAGE };
void porchGoOn(const Start *s, int at, u16 groundUpper, u16 groundLower);  // the same in another program: the pictures stand, refresh `at` comes next
int porchAt(void);                      // the refresh that comes next
void porchFly(void);                    // the camera may set out for the moon (it does 91 refreshes after the click at the earliest, and is there 36 later)
void porchGround(u16 upper, u16 lower); // the colours it ends in, known late
void porchPull(int in);                 // the chain is pulled in so many refreshes; the light is on four later
void porchPen(int down, int x, int y);   // once a refresh, before porchNext: the pen on the lower screen
int porchSounds(int *back);              // what the hand has made sound in the picture porchNext has just made: the click, the chain running back; how loud, 1..127
int porchChirp(void);                   // the moth has answered: 0 nothing, 1..4 which height, 5 in its sleep
void porchNow(void);                    // porchPull(1), and nobody is waited for
int porchTaken(void);                   // a hand has pulled, or the moth is on its way to: the scene's own pull is not heard any more
void porchShow(void);
void porchNext(void);
void porchStep(void);                   // at every vertical blank: shows the picture that is ready, then makes the next
typedef struct { u32 regs[2][28], lineTo, linesAt; int at; Start start; } PorchHand;
struct PorchTouch_;
extern const int porchBytes; void porchMemory(void *m);     // PORCH_GOES_ON: main memory it is lent, before porchGoOn
void porchKeep(PorchHand *h);           // for the next program: what is on the screens, and which refresh it goes on with
void porchTouchKeep(struct PorchTouch_ *t); // with porchKeep: what the pen has done to the string and the moth
void porchCame(const struct PorchTouch_ *t); // there, just before porchGoOn
void porchStand(const PorchHand *h);    // there, once the display's registers have been cleared: the same picture again
int porchOver(void);                    // everything is the ground's colour
int porchLit(void);                     // PORCH_GOES_ON: refreshes since the light came on, however the chain was pulled; negative until then
int porchFlown(void);                   // PORCH_GOES_ON: the same for the camera
#ifdef __cplusplus
}
#endif
