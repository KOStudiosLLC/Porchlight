// The tiles a page key lands on, right and left, read while the row rests: then a page turn finds them in memory and reads nothing.
// One step on the card at a time and only when nobody else wants it (the caller's word); a tile that is not there yet is read at the
// turn as ever. The page one leaves gives its own first tiles, so the way back is ready at once.
// The same for the folder the row rests on: the tiles A will show of it, before those beside the page.
// A record belongs to one file: its place, name, size and date must be the ones it was read for.
#pragma once
#include <string>
#include <vector>
struct DirEntry;
namespace NavPageAhead {
bool step(const std::vector<DirEntry> &row);                            // true: the card was used
bool take(const std::vector<DirEntry> &row, int index, int slot);       // fills the slot; false: read it
void leave(const std::vector<DirEntry> &row, int nextPage);             // before the page changes
void within(const std::string &folder, const std::vector<DirEntry> &its, int at, int first, int count);   // the row rests on `folder`, whose row will stand on `at` and show these
void rests();                                                           // the row stands on no folder: that memory is given back
void drop();                                                            // another listing
void noteChange(const char *path);                                      // navFsHooks.cpp: written, moved, renamed or deleted; null: nobody knows what
}
