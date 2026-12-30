#pragma once
#include <nds/disc_io.h>
#ifdef __cplusplus
extern "C" {
#endif
bool cardMount(const char *name, const DISC_INTERFACE *card);   // fatMountSimple() for "sd" and "fat", and a card that cannot be read is said so (cardMount.c)
bool cardLost(void);   // one of them could not be read since
bool cardRoom(const char *path, uint32_t bytes);   // false: the library has counted, and that much is not free on the card of this path
#ifdef __cplusplus
}
#endif
