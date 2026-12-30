#pragma once
// LONG RUNS OF MEMORY, EIGHT WORDS A WRITE. Each store that misses the cache opens the main memory anew (9 bus cycles of
// 33 MHz and 2 a word); words written by one instruction go one after another (2 each). Measured on the console: eight
// words a turn 22.8 MB/s, the library's copy 11.2. The same bytes as memset and memcpy.
#include <cstdint>
#include <cstring>
#include "gameCaseRaster.h"
#include "objectUnderSwitch.h"

namespace StageRuns {
typedef uint32_t __attribute__((may_alias)) Word;
#if defined(__arm__)
GAME_CASE_ARM __attribute__((noinline)) inline void set(Word *to, uint32_t value, int words) {
    asm volatile(".syntax unified\n mov r4, %2\n mov r5, %2\n mov r6, %2\n mov r7, %2\n subs %1, %1, #8\n blt 2f\n mov r8, %2\n mov r9, %2\n mov r10, %2\n mov r12, %2\n"
                 "1: stmia %0!, {r4-r10, r12}\n subs %1, %1, #8\n bge 1b\n"
                 "2: tst %1, #4\n it ne\n stmiane %0!, {r4-r7}\n tst %1, #2\n it ne\n stmiane %0!, {r4, r5}\n tst %1, #1\n it ne\n strne r4, [%0]\n"
                 : "+r"(to), "+r"(words), "+r"(value) : : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "cc", "memory");
}
GAME_CASE_ARM __attribute__((noinline)) inline void copy(Word *to, const Word *from, int words) {
    asm volatile(".syntax unified\n subs %2, %2, #8\n blt 2f\n"
                 "1: ldmia %1!, {r4-r10, r12}\n stmia %0!, {r4-r10, r12}\n subs %2, %2, #8\n bge 1b\n"
                 "2: tst %2, #4\n it ne\n ldmiane %1!, {r4-r7}\n it ne\n stmiane %0!, {r4-r7}\n tst %2, #2\n it ne\n ldmiane %1!, {r4, r5}\n it ne\n stmiane %0!, {r4, r5}\n"
                 " tst %2, #1\n it ne\n ldrne r4, [%1]\n it ne\n strne r4, [%0]\n"
                 : "+r"(to), "+r"(from), "+r"(words) : : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "cc", "memory");
}
GAME_CASE_ARM inline __attribute__((always_inline)) void four(Word *to, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    register uint32_t w0 asm("r4") = a, w1 asm("r5") = b, w2 asm("r6") = c, w3 asm("r7") = d;
    asm volatile("stmia %0, {r4-r7}" : : "r"(to), "r"(w0), "r"(w1), "r"(w2), "r"(w3) : "memory");
}
#else
inline void set(Word *to, uint32_t value, int words) { while (words-- > 0) *to++ = value; }
inline void copy(Word *to, const Word *from, int words) { while (words-- > 0) *to++ = *from++; }
inline void four(Word *to, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { to[0] = a; to[1] = b; to[2] = c; to[3] = d; }
#endif
// `n` bytes of one value.
GAME_CASE_ARM inline void bytes(uint8_t *to, uint8_t value, int n) {
    while (n > 0 && (uintptr_t(to) & 3)) { *to++ = value; --n; }
    if (n >= 4) { set(reinterpret_cast<Word *>(to), value * 0x01010101u, n >> 2); to += n & ~3; }
    for (n &= 3; n > 0; --n) *to++ = value;
}
}
