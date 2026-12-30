// A hardware guest (stage 1b, HOME_GUEST_HW): the one library screen function the menu names that a visit
// must never reach. The painted guest has this in guestVideoStubs.cpp with its stand-ins for the sprite and
// layer code; a hardware guest uses the library's own sprite code on the real hardware and no layer code.
#if defined(HOME_GUEST_HW) && !defined(HOME_GUEST_HELLO)
#include <nds.h>
#include "homeGuestRuntime.h"

extern "C" {
// The menu opens a text console only for a start-up it cannot continue (no card, its own files missing).
// In Home that screen is not the menu's to take: leave Home, and the game resumes (the report says where).
PrintConsole *consoleDemoInit(void)
{
	hgGuestUnreachable(0xC0);
}
} // extern "C"
#endif
