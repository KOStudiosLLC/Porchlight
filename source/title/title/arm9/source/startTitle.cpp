// boot.nds's own two files: how the menu is opened out of the running scene, and who waits in the ARM9 meanwhile. With START_TITLE.
#include "../../../booter/arm9/source/startDirect.cpp"

// Asked twice, one answer
bool startMenuIsCut(void) { return menuFile() == MENU_CUT && menuFile() == MENU_CUT; }
