#pragma once
// Not every machine that runs the checks has one (homeRoom.h asks for it).
#include <cstdlib>
static inline void *memalign(size_t, size_t bytes) { return malloc(bytes); }
