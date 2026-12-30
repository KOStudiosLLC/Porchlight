#pragma once
// Stage 0c frame-time probe hooks (see frameProbe.cpp). Only in the probe build.
#ifdef STAGE0_FRAMEPROBE
#include <nds/ndstypes.h>
#ifdef __cplusplus
extern "C" {
#endif
// Scripted pad bits (REG_KEYINPUT layout, 1 = pressed) to OR into raw reads.
u32 stage0ProbeRawKeys(void);
#ifdef __cplusplus
}
#endif
#define STAGE0_RAW_KEYS(raw) ((raw) | stage0ProbeRawKeys())
#else
#define STAGE0_RAW_KEYS(raw) (raw)
#endif
