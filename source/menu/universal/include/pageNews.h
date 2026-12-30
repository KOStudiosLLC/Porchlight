// "What's new" and "Version history" on the lower screen, for the menu, Settings and the updates program (tilePages.h). Built in with WIDE_TILES=1.
// Both read the card here, once, and give back nothing when there is nothing to show: then the line that would open them is not there. So ask when the page
// with that line comes, not in its line(); what came back goes to TileGo::open() or TilePages::open().
#pragma once
#include "tilePages.h"
#include <string>

// file: whatsnew.bin (porchNews.h). runs: the version of this DSi, "0.2". offered: the one that can be had, "0.3": everything newer than runs, the newest first;
// empty: nothing is offered, so what is new in the version that runs, and in those before it as far as the text goes.
std::unique_ptr<TileSheet> sheetNews(std::string file, std::string runs, std::string offered);
// file: versions.bin. Every version, one line each, the newest first; A opens what was new in it. 32 bytes a version while it is open.
std::unique_ptr<TileSheet> sheetHistory(std::string file, std::string runs);
