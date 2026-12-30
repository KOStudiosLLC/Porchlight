#pragma once
// A folder's new name: the keyboard (writePage.h) as a page over another one. In the menu only: in Home the card can only be read.
// parent: the folder it lies in, with its drive; folder: its present name, as the card spells it. The names beside it and in it are read here, once.
// keep(name): the renaming. Nothing: it has the name, and this page closes to the one below. Else the reason, which stands under the name until something else is written.
// It is called from the main loop, once for each START, never with the present name, one that is taken or one the menu keeps for itself. nullptr: no memory.
#ifdef WIDE_TILES
#include "tilePages.h"
#include <functional>
#include <memory>
#include <string>
std::unique_ptr<TileSheet> writeFolderPage(const std::string &parent, const std::string &folder, std::function<std::u16string(const std::string &name)> keep);
#endif
