#ifndef LOADER_SCRATCH_H
#define LOADER_SCRATCH_H
#include <stdint.h>

/* arm7_main finishes decrypt_arm9 before copying the cheat engine. Neither
 * hook path calls the decrypt helpers again. Keep both phases in loader VRAM;
 * the original 0x026E0000 staging area is cleared/reused before the DSi hook. */
#ifdef LOADERTYPE0
typedef union LoaderCryptoCheatScratch {
    uint32_t cardHash[0x412];
    char cheatEngine[0x400];
} LoaderCryptoCheatScratch;
extern LoaderCryptoCheatScratch loaderCryptoCheatScratch;
#define card_hash (loaderCryptoCheatScratch.cardHash)
#define cheatEngineBuffer (loaderCryptoCheatScratch.cheatEngine)
_Static_assert(sizeof(LoaderCryptoCheatScratch) == 0x1048, "loader scratch size");
#else
extern uint32_t card_hash[0x412];
extern char cheatEngineBuffer[0x400];
#endif
#endif
