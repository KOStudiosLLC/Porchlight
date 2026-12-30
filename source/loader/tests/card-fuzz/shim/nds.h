// What the readers under test take from libnds: the number types, a few harmless calls, and unpacking as the BIOS does it.
#pragma once
#ifdef WHOLE_NDS   // a target that takes the console's true headers (run.py: $LIBNDS)
#include_next <nds.h>
#else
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
static inline void dmaCopy(const void *s, void *d, u32 n) { __builtin_memcpy(d, s, n); }
static inline void dmaCopyWords(u8 c, const void *s, void *d, u32 n) { (void)c; __builtin_memcpy(d, s, n); }
#ifdef __cplusplus
}
#endif
#endif
