#pragma once
// The console's own sine for the scenes that are laid out in turns of 32768 (navEnding.h, navPull.h). One type for all who draw them: so each drawing is in the program once.
#include <nds.h>
struct NavTrig { int sin(int a) const { return sinLerp(a); } int cos(int a) const { return cosLerp(a); } };
