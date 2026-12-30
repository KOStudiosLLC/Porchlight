// THE LAUNCH VOICE OUT OF HOME, ON THE SOUND HARDWARE ITSELF. Home's own sounds end with Home; the voice begins at the click and rings on while the next
// program is loaded, as from the menu. After a Close the held game's sixteen channels are nobody's: Home's routine on the ARM7 (hgPen7.c calls this
// one each round) wakes the mixer that was held, empties it and starts the two sounds of the click. The first processor writes the order, the ARM7 takes it.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t control, source, timer, words; } HgChannel7;     // as the channel has them; control 0: none
typedef struct { uint32_t what; HgChannel7 voice, click; uint32_t sum, unused[6]; } HgVoice7;
#define HG_VOICE7_GOES 0x37435648u      // both sound, and nothing else does
#define HG_VOICE7_ENDS 0x37444E45u      // Home stays after all: its own sounds again
#define HG_VOICE7_RING 0xD0400000u      // on, 4 bits, once, both ears (what a sample of another format has instead: bits 29 and 30)
extern HgVoice7 hgVoice7Order;          // the cache's lines are written back by whoever fills it
void hgVoice7(void);
static inline uint32_t hgVoice7Sum(const volatile HgVoice7 *o)              // the memory holds anything before the first order
{
	const volatile uint32_t *w = (const volatile uint32_t *)o;
	uint32_t s = 0x9E3779B9u;
	for (int i = 0; i < 9; i++) s = (s >> 5 | s << 27) + w[i];
	return s;
}
#ifdef __cplusplus
}
#endif
