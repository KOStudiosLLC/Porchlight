// The menu's own, for the start program too: one copy, one set of checks. The older console library does not say __NDS__, by which
// the menu's header knows that there is a card: it is told here.
#include <fat.h>
#ifndef FAT_setAttr
#define FAT_setAttr FAT_setAttr
#endif
#include "../../../universal/include/common/firmFile.h"
