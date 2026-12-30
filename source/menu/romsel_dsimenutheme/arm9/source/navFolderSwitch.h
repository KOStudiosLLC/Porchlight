#pragma once
// THE FOLDER ON THE TOP SCREEN: ONE SWITCH. NAV_FOLDER_POP 1: navFolderPop.h, and the one of before (navObjectMotion.h, Kind::Folder)
// is not in the program at all. 0: the one of before, unchanged; the desk's tests have that one.
#ifndef NAV_FOLDER_POP
#if !defined(ARM9)
#define NAV_FOLDER_POP 0
#else
#define NAV_FOLDER_POP 1
#endif
#endif
// Its working memory: 1: the small form, for Home, which has a held game beside it.
#ifndef NAV_FOLDER_SMALL
#ifdef HOME_GUEST
#define NAV_FOLDER_SMALL 1
#else
#define NAV_FOLDER_SMALL 0
#endif
#endif
// From one folder to the next: 1: the next one is tossed on, and to the left it goes out again (folderToss.h). 0: it drops away and the next one comes up from below.
#ifndef NAV_FOLDER_TOSS
#define NAV_FOLDER_TOSS NAV_FOLDER_POP
#endif
