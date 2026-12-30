#pragma once
// WHAT IS DELETED GOES TO PIECES: what stands above and its tile below, in the same refresh, and the row closes behind it. "Undo" is the
// same way back: the pieces come together and are the thing again. It always means deleted: nothing else in the menu uses it.
// The browse loop (fileBrowse.cpp) says when; the drawing is navBurstDraw.h's. In Home it is drawn out of the page of the work on files
// (coldFiles.h), which is held for as long as it lasts: no case is drawn meanwhile.
#include "navBurstSwitch.h"
namespace NavFileOps { struct Plan; }
#if NAV_BURST
bool navBurstShows(const NavFileOps::Plan &plan);    // this change is told by the thing itself: no words for it
void navBurstTake(const NavFileOps::Plan *done, int slot);   // it is done, and the row still shows it as before: is it to be seen, the picture is taken and the stage waits
void navBurstGo(int slot);                          // ... and here is the new row: it sets off with it. slot: where a game that comes back lies in it
bool navBurstAbove();                               // what stands above waits to burst: nobody sends it away
bool navBurstGoes(int slot);                       // the last one is gone and the row is left: it bursts where it lies, and no other comes. false: nothing to be seen
void navBurstLeft();                               // the next row is there
bool navBurstTick();                                // each pass, before the case: true, the upper screen's stage is its own
void navBurstVBlank();
bool navBurstRuns();
bool navBurstOnStage();                             // its picture is on the upper screen: it takes it away itself
bool navBurstSaid();                                // the change just made was told this way: no sparkle after it
void navBurstEnd();                                 // off, at once
void navBurstHurry();                               // a key came: what comes together is whole at once, what flies apart flies on
#else
inline bool navBurstShows(const NavFileOps::Plan &) { return false; }
static inline void navBurstTake(const NavFileOps::Plan *, int) {}
static inline void navBurstGo(int) {}
static inline bool navBurstAbove() { return false; }
static inline bool navBurstGoes(int) { return false; }
static inline void navBurstLeft() {}
static inline bool navBurstTick() { return false; }
static inline void navBurstVBlank() {}
static inline bool navBurstRuns() { return false; }
static inline bool navBurstOnStage() { return false; }
static inline bool navBurstSaid() { return false; }
static inline void navBurstEnd() {}
static inline void navBurstHurry() {}
#endif
