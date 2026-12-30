// Home guest variant (Stage 1): entry points of modules a guest does not link
// (romsel_dsimenutheme/arm9/Makefile, the guest OFILES filter), in their
// "nothing here" state. Each module only drives something the paused game or
// the supervisor owns while Home is open (STUDY-A-MENU-AS-HOME.md;
// universal/home_guest/README.md).
#if defined(HOME_GUEST)
#include <nds.h>
#include <string>
#include "my_gurumeditation.h"
#include "common/my_rumble.h"
#include "common/resetCompat.h"
#include "DSpicoLauncher.h"

// my_gurumeditation.c: installing the menu's exception screen means libnds'
// setExceptionHandler() writing 0x02FFFD9C, a word of the paused session. A
// guest's faults belong to the supervisor.
void myExceptionHandler() {}

// my_rumble.c: the GBA slot is the paused game's. No rumble pak, ever.
extern "C" bool my_isRumbleInserted(void) { return false; }
extern "C" void my_setRumble(bool) {}

// reset_compat.c / DSpicoLauncher.cpp: launch paths. Home launches through the
// supervisor, so reaching one leaves Home (the paused game resumes untouched).
extern "C" void resetARM7(unsigned int) { HG_GUEST_UNREACHABLE(); }
int picoLaunchRom(std::string, std::string) { HG_GUEST_UNREACHABLE(); }
#endif
