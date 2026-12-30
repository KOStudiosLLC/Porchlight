#pragma once
// Test-only faults for the library actions (lane L). 0 in every build that
// ships: the compiler then removes each use. A test build sets one number
// here (or with -DNAV_TEST_FAULT=n) to reach, in the emulator, a state that
// needs a broken card or a missing file on a real console:
//   1  Settings cannot start (the launch reports error 1 without trying)
//   2  a file change ends "unfinished" after its last step
//   3  the card refuses a new name for a folder or a game: the change is undone
//   5  the card-format warning shows before a launch whatever the card
//   6  the request of 74,800 bytes through `new` is refused (opening Mario
//      Kart DS's cheat list): the out-of-memory screen (navNoMemory.cpp)
//   7  as 6, after the heap has been filled to its last byte
//   8  as 6, but the program ends itself there (abort): "Home has stopped."
//   9  requests are refused as sd:/_nds/refuse.txt says, one rule a line:
//      LEAST MOST FROM COUNT - requests of LEAST to MOST bytes, from that
//      refresh on, so many of them (navNoMemory.cpp; read at the first rest)
//  10  the card refuses every edit of Settings over a held game (homePageSettings.cpp)
//  11  over a held game the card refuses every write once the first piece of a file change has moved, until Home starts anew
//  12  as 11, and what is half done cannot be put right then either
#ifndef NAV_TEST_FAULT
#define NAV_TEST_FAULT 0
#endif
