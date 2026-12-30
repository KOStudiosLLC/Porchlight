// What the readers under test take from libnds: the number types, a few harmless calls, and unpacking as the BIOS does it.
#pragma once
#include <nds/ndstypes.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { u8 theme; u8 language; u8 birthMonth, birthDay; s16 name[10]; u16 nameLen; s16 message[26]; u16 messageLen; } PersonalDataShim;
extern PersonalDataShim *PersonalData;
static inline void nocashMessage(const char *s) { (void)s; }
static inline void DC_FlushRange(const void *p, u32 n) { (void)p; (void)n; }
static inline void DC_FlushAll(void) {}
static inline void DC_InvalidateRange(const void *p, u32 n) { (void)p; (void)n; }
typedef enum { LZ77, LZ77Vram, HUFF, RLE, RLEVram } DecompressType;
void decompress(const void *data, void *dst, DecompressType type);   // writes as many bytes as the data's own first word says
static inline void swiWaitForVBlank(void) {}
#define GBAROM ((u16 *)0x08000000)      // nothing is in that slot
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048 };
#define BUS_OWNER_ARM9 1
static inline void sysSetCartOwner(int who) { (void)who; }
static inline void dmaCopy(const void *s, void *d, u32 n) { __builtin_memcpy(d, s, n); }
static inline void dmaCopyWords(u8 c, const void *s, void *d, u32 n) { (void)c; __builtin_memcpy(d, s, n); }
// Both screens as a picture of 256 x 192 dots and their 256 colours, each a block of just this size (0 the upper one).
u16 *cardScreen(int which); u16 *cardPalette(int which);
#define BG_GFX cardScreen(0)
#define BG_GFX_SUB cardScreen(1)
#define BG_PALETTE cardPalette(0)
#define BG_PALETTE_SUB cardPalette(1)
#ifdef __cplusplus
}
#endif
