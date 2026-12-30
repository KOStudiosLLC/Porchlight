#pragma once
// Host stub (tools/host-tests/case_power_tap): no second layer here, so a box leaves by the raster, as in Home: Home's half of the real header.
#include "nds.h"
#include "caseSwitch.h"
#ifdef HOME_GUEST
#include "../source/graphics/topBox.h"
#else
#define HOME_GUEST 1
#include "../source/graphics/topBox.h"
#undef HOME_GUEST
static inline bool topBoxShape(TopBoxShape &) { return false; }   // no layer, no outline
#endif
