#pragma once
// The library actions' build switches (lane L). Each is 1 unless the build
// says otherwise (-DNAV_DELETE=0), so a release build can leave a feature out
// by name. Off means absent, never half there.
//
//   NAV_DELETE   the "Delete..." row of the hide/delete prompt and the screen
//                behind it. 0: the prompt offers Hide (or Show) only; nothing
//                in the menu can remove a game file.
#ifndef NAV_DELETE
#define NAV_DELETE 1
#endif
