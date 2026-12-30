#pragma once
#include <nds/ndstypes.h>
// What a game shows on its box, its card and its manual may be there twice: as it was made, and in English. The files: NavGameIdentity::keptPath; a program that
// brings its own box: ownBox.h. There is one wish for the whole library, English until somebody changes it, and a game may have one of its own; it goes by the
// game's ID, so all files of one game share it. Where there is only one version, that one is shown whatever is wished. Kept in nav-library.ini (navLibrary.cpp).
namespace NavArtwork {
bool original(const char *id, u16 header);   // wanted for this game: as it was made? `id`: four letters, null for a program without; `header`: the sum in its header
bool original(int slot);
bool originals();                            // for the whole library
void choose(bool originals);
void choose(int slot, bool original);        // the same as for the library: it goes with the library again
unsigned turns();                            // how often something was chosen: who keeps names of boxes compares it
bool changed();                              // since it was last asked: the picture on show may be the other one now
bool both(int slot);                         // are there two versions of anything of it? Asks the card
}
