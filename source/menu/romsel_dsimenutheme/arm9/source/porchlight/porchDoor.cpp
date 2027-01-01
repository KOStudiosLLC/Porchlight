// porchDoor.cpp - see porchDoor.h
#include <nds.h>
#include "porchUpdates.h"
#define PORCH_DOOR 1
#include "porchDoor.h"
static bool there(void) { static signed char is = -1; if (is < 0) is = isDSiMode() && *(const volatile unsigned *)&porchHere == kPorchHere; return is; }
extern "C" {
void porchUpdatesPass(int touched) { if (there()) porchTwlPass(touched); }
void porchUpdatesSpare(void) { if (there()) porchTwlSpare(); }
void porchUpdatesStart(void) { if (there()) porchTwlStart(); }
int porchUpdatesAsks(void) { return there() ? porchTwlAsks() : 0; }
void porchUpdatesQuestion(void) { if (there()) porchTwlQuestion(); }
int porchUpdatesRests(void) { return there() ? porchTwlRests() : 0; }
int porchUpdatesLidDue(void) { return there() ? porchTwlLidDue() : 0; }
const char *porchUpdatesLid(int pictures) { return there() ? porchTwlLid(pictures) : nullptr; }
int porchUpdatesOnTrial(void) { return there() ? porchTwlOnTrial() : 0; }
int porchUpdatesGoesIn(int asks) { return there() ? porchTwlGoesIn(asks) : 0; }
int porchUpdatesOther(int asks) { return there() ? porchTwlOther(asks) : asks; }
}
