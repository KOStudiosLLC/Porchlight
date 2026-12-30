#pragma once
// The tile of a game that Home starts without a clip: it gives under the key, leaves the row and flies up between the screens, as in
// the menu (graphics/launchTile.h). What it is on the upper screen is the scene's (navEnding.h, tile). The refresh interrupt moves it.
void homeTilePress();          // A: it gives, and stays so until it leaves
bool homeTileLeaves(bool dark, int at);   // refresh `at` of the start: it leaves with the next one; false: not yet, the row has not been drawn since the press
void homeTileComes();          // called back: the last part of the way back
bool homeTileLies();           // it is on the row
void homeTileOver();           // nothing of it stays
