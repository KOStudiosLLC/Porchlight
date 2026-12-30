// A question and a message on the lower screen, as pages of wide tiles (tilePages.h). Built in with WIDE_TILES=1.
// Both give back a page for TileGo::open(), TileGo::instead() or TilePages::open(). Without memory they give back nothing, and those three take that for "no
// memory": nothing has changed then, and today's dialog can ask instead. `title`, `back`, `name` and `icon` can still be set on what comes back.
#pragma once
#include "tilePages.h"
#include <functional>

// Two tiles. The harmless one, `keep`, stands in the frame when the page comes; it and B do the same, they go back. `deed` is the other one: its A calls
// `then`, and what that gives back is done as if this page's own press() had said it (leave(number), instead(page), open(page), back()). No key is held for
// it: going down and pressing is the second thought. The second line is the reason, on both tiles.
std::unique_ptr<TileSheet> tileAsk(std::u16string question, std::u16string reason, std::u16string keep, std::u16string deed, std::function<TileGo()> then);

// No tile: what has happened, why, and B goes back. With `wayOut` one tile, and its A calls `then`; without `then` it goes back as well.
// Where there is nothing to go back to (the card is out), empty `back`: the bar then has no word for B, and B does nothing.
std::unique_ptr<TileSheet> tileSay(std::u16string what, std::u16string why, std::u16string wayOut = {}, std::function<TileGo()> then = {});

// "Delete %s?" with a name in it, shortened by whole letters and "..." until the sentence has room in the title box in the thin letters. 188 dots are beside
// a little picture, 226 without one. A sentence without %s stays as it is.
std::u16string tileNamed(std::u16string_view sentence, std::u16string_view name, int room = 188);

namespace TileHost {                                          // from the program, in the language that is on
std::u16string wordOk();                                      // the bar at A, on every tile of these pages: the tile itself says what happens
std::u16string wordBack();                                    // the bar at B
}
