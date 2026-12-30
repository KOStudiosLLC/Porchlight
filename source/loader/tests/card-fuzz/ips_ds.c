// The DS mode's own copy of the patch code (retail/bootloader), under names of its own beside the DSi's
#define applyIpsPatch applyIpsPatchDS
#define ipsHasOverlayPatch ipsHasOverlayPatchDS
#include "../../retail/bootloader/source/arm7/ips.c"
