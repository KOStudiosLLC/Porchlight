#pragma once
#include <nds.h>
#ifdef __cplusplus
extern "C" {
#endif
extern bool cardDSi;                    // a test may make it a DS
#define REG_SCFG_EXT (cardDSi ? 1u : 0u)
static inline bool isDSiMode(void) { return cardDSi; }
#ifdef __cplusplus
}
#endif
