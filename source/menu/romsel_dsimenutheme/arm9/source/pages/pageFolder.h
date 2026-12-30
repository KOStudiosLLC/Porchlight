#pragma once
// A folder's page: Open, Rename, Hide or Show, and last the folder itself goes, never a game with it. A line is there only where it can be done.
// In the menu only: Home cannot write to the card.
#ifdef WIDE_TILES
#include "tilePages.h"
#include <string>
struct FolderSays {
	std::u16string name, holds;       // holds: "3 games and 1 folder"; empty: nothing is in it
	bool rename = false, hide = false, hidden = false, remove = false;      // hidden: the line says Show
};
namespace FolderPage {
enum Left { Remove = 1, Hide, Open, Rename };    // TilePages::out(); the first two as the question of X answers (pageRemove)
// ---- from the program
void says(FolderSays &);              // each time the page comes; the first time it may read the card
std::unique_ptr<TileSheet> question(); // before the folder goes: B does not bring it back. Its deed leaves with Remove
std::unique_ptr<TileSheet> rename();  // where the new name is written; none: the page leaves with Rename
}
std::unique_ptr<TileSheet> folderPage();
#endif
