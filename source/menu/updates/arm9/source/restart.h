#pragma once
// The one order the updates program's ARM9 gives its ARM7 (arm7/source/main.c): restart the console, whatever the radio does.
#include <calico/nds/pxi.h>
#define UPDATES_RESTART_CHANNEL PxiChannel_User0
#define UPDATES_RESTART         0x52
