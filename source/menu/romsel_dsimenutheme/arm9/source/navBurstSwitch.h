#pragma once
// Whether what is deleted bursts here (navBurst.h): in the menu, and in Home once it writes to the card itself.
#if defined(HOME_GUEST) && !HOME_WRITES
#define NAV_BURST 0
#else
#define NAV_BURST 1
#endif
