#pragma once
// Whole pictures from memory to memory: the same bytes as tonccpy(), which goes a word at a time and took 8.5 ms for one of
// 96 KB (console's pace); eight words at a time. Not for video memory by bytes, and not for a few dots: tonccpy() stays there.
#include "common/tonccpy.h"
#ifdef __arm__
#include <calico/arm/common.h>
#endif
static inline void wholeCopy(void *to, const void *from, unsigned bytes) {
#ifdef __arm__
	if (to && from && !(((unsigned)to | (unsigned)from | bytes) & 3)) { armCopyMem32(to, from, bytes); return; }
#endif
	tonccpy(to, from, bytes);
}
