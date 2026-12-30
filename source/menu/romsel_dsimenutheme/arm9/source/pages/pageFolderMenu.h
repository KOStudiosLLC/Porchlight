#pragma once
// Y on a folder in the row: its page (pageFolder.h).
#ifdef WIDE_TILES
#include "navFileOpsMenu.h"
#include "pageFolder.h"
#include <string>
// path: with its drive. What the player wants (FolderPage::Left), 0: nothing. Rename with a plan in `renamed`: it only has to be queued; without one the name is still to be asked.
int folderTiles(const std::string &path, std::unique_ptr<NavFileOps::Outcome> &renamed);
void folderTilesAhead(const std::string &name);     // the row rests on this folder of the one one stands in: what its page will say is read before anybody presses, a small step a call
void folderTilesForget();                           // something on the card changes, or the row stands on something else
#endif
