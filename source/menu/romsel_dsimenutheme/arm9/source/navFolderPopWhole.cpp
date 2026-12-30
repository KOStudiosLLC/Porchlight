// The menu's whole folder once more, for Home after a Close (navFolderPopGate.cpp): the very source, with the menu's switches. All of this
// object, its variables too, is one page (arm9/cold_pages_guest.ld) in the closed game's memory (homeGuest/homeClosed.h).
#include "navFolderSwitch.h"
#if NAV_FOLDER_POP && NAV_FOLDER_SMALL && defined(HOME_GUEST_HW)
#undef NAV_FOLDER_SMALL
#define NAV_FOLDER_SMALL 0
#undef NAV_FOLDER_TOSS
#define NAV_FOLDER_TOSS 1
#define NavFolderPop NavFolderPopWhole
#include "homeGuest/homeClosed.h"
// Made where it stands. "new (at) Room()" had the compiler make all 352 KB on the 32 KB stack first (guest_stacks.py found it).
#define FOLDER_ROOM() ([] { Room *const at = HomeClosed::Folder::get<Room>(); if (at) { memset(static_cast<void *>(at), 0, sizeof(Room)); new (at) Room; } return at; }())
#include "navFolderPop.cpp"
#endif
