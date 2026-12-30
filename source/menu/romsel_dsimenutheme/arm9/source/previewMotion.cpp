#include "previewMotion.h"

#if defined(__arm__)
// These 3KB of main-thread scratch fit in unused ITCM. Keep the audio/IRQ
// stack in DTCM intact and leave the small data cache for source/dest pixels.
namespace PreviewMotion {
#ifdef HOME_GUEST
// The guest links .itcm into its sealed code image. The filter writes
// these tables on every dissolve, so keep both in private writable RAM.
alignas(32) Axis columns[256];
alignas(32) uint32_t filtered[2][256];
#else
alignas(32) Axis columns[256] __attribute__((section(".itcm"))) = {};
alignas(32) uint32_t filtered[2][256] __attribute__((section(".itcm"))) = {};
#endif
}
#endif
