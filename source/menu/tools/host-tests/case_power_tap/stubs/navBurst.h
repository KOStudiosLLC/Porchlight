#pragma once
// Host stub (tools/host-tests/case_power_tap): nothing is deleted here, so nothing bursts: Home's half of the real header.
#ifdef HOME_GUEST
#include "../source/navBurst.h"
#else
#define HOME_GUEST 1
#include "../source/navBurst.h"
#undef HOME_GUEST
#endif
