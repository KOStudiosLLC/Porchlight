// settingsHud.cpp - the Settings app's HUD adapter (settingsHud.h). The adapter
// itself is shared with Settings as a page of Home: settings/settingsHud.inc.
#include <nds.h>
#include "settingsHud.h"
#include "common/hudCore.h"
#include "common/hudPillArt.h"
#include "common/hudPillPlace.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "myDSiMode.h"

extern bool lcdSwapped;         // graphics.cpp: the macro-mode swap has happened
extern int screenBrightness;    // graphics.cpp: 31 lit .. 0 black (the fade's own count)

#include "settings/settingsHud.inc"
