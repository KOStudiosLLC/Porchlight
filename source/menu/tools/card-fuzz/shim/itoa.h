// newlib's own, which a PC does not have; only the sixteens are asked for.
#pragma once
#include <stdio.h>
static inline char *itoa(int value, char *to, int) { sprintf(to, "%x", (unsigned)value); return to; }
