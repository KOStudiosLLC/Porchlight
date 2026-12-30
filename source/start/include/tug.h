// The lamp's string in the player's hand: chain, knob and lamp by what the pen does. Whole numbers only, no library, no chance in it.
// Nothing here knows the display: porch.c draws what tugSeen says. As long as nobody touches it, it says nothing and the scene runs its own course.
#pragma once
#include "porch.h"
#define TUG_BEADS 27                 // 6 dots apart, the first carries the knob; what is not out yet waits in the lamp
#define TUG_TURNS 13                 // the knob's drawings, 8 degrees apart, the middle one hangs straight
typedef struct { s32 x, y; } Place;     // 1/256 dots; y runs on through the hinge, 236 is the lower screen's first line
typedef struct {                        // all there is to know: boot.nds hands it to the menu as it stands
	Place at[TUG_BEADS], go[TUG_BEADS];       // where the beads are, and how they move in a refresh
	Place pen[3], hold;             // the pen's last places; from the pen to the knob's cap while it is held
	s32 out, outGo, outWas[3], quick;       // how much chain is out beyond its rest; how quickly it was pulled, dots a refresh
	s32 sag, sagGo, side, sideGo;   // the lamp gives
	s16 seenX[TUG_BEADS], seenY[TUG_BEADS];   // as drawn: x in quarters, y in dots
	u8 awake, held, down, up;       // it has been touched; in the hand; refreshes the pen is down, and off
	u8 turn, armed, clicks, ghost;  // the knob's drawing; the switch can click; how often it did; a pull nobody made
	u8 slipped, still, heldFor, pad;
} Tug;
typedef struct { s16 x[TUG_BEADS], y[TUG_BEADS]; u8 count, turn, held; s8 sag, side; u8 click, back; } TugSeen;     // x in quarters. click, back: this refresh it clicks, snaps back: how loud, 1..127
void tugBegin(Tug *s);
void tugPen(Tug *s, int down, int x, int y);              // once a refresh, before the step: the pen on the lower screen
void tugPull(Tug *s);                                     // nobody pulled, and the time has come: it is pulled, as ever
int tugStep(Tug *s, int idle, TugSeen *seen);          // idle: how far the air has the knob aside, 1/256 dots. 0: untouched, nothing to draw
