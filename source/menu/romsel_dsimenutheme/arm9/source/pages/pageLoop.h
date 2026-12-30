#pragma once
// The loop in which pages lie over the resting row: the clip and its sound go on above.
#ifdef WIDE_TILES
#include "tilePages.h"
#include <functional>
// first() makes the page. When all have closed, after() is asked with TilePages::out(): true opens it again, on its line. over(): once a refresh, true: they close now.
// Gives back that number; 0: by B, or there was no memory.
int tilesOverRow(const std::function<std::unique_ptr<TileSheet>()> &first, const std::function<bool(int)> &after, bool (*over)() = nullptr);
// Above, while a page lies on the row: the game's clip and sound go on. Was the key pressed before the row had rested, they come now, or where there is no clip the game's case. Once a refresh.
void rowAbove();
void rowAboveInHand();       // the same for a question about the game that was lifted: its case stays, and no clip takes its place while the answer is thought over
void rowAboveAgain();        // something else had the upper screen (the large cover, the manual, the options): the clip begins again as after a rest
struct RowRests { explicit RowRests(std::function<void(bool again)> look); ~RowRests(); };     // the row's own look for the clip, for as long as there is a row
#endif
