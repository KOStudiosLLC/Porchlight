#pragma once
// When the menu cannot go on: a memory request that must succeed was refused, or
// the program ended itself (abort). One place for both, navNoMemory.cpp.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Memory requests refused since the menu started (any malloc, new, realloc...),
// for the crash record: how many, the newest one's size and when it was refused.
// Returns the count; 0 leaves the other two alone.
uint32_t navRefusedMemory(uint32_t *bytes, uint32_t *atMs);

// Called by the resting row: keeps a piece of memory back from everyone who can do without (malloc, nothrow new). A request
// that cannot be refused gets it before the menu gives up; the next rest takes it again. (Home has the same: hgSpareMemory.)
void navSpareMemory(void);

#ifdef __cplusplus
}
#endif
