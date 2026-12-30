// The game started last, as settings.ini names it (title lastGame.h), and the names its save files get (stringtool.cpp).
// sources: universal/source/common/stringtool.cpp
// include: title/arm9/source universal/include
// flags: -Dvasiprintf=vasprintf
#include "card.h"
#include "memory.h"
#include "lastGame.h"
#include "common/stringtool.h"
const unsigned headerBytes = 4;
void seeds(const Add &add) {
	for (const char *n : {"sd:/roms/game.nds", "sd:/roms/game", "sd:/roms.old/game", "sd:/", "", ".", "sd:/roms/.nds", "sd:/roms/", "sd:/dir.nds", "game.", "sd:/none.nds"}) add(n);
	add("sd:/roms/" + std::string(300, 'x') + ".nds");
}
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/roms/game.nds", "x"); Card::put("sd:/roms/game", "x"); Card::folder("sd:/dir.nds/x");
	std::string path(reinterpret_cast<const char *>(data), size);
	const bool there = gameThere(path);
	Card::must(!there || path.find("game.nds") != std::string::npos, "a folder, or a name without an ending, is taken for a game");
	Card::must(there || path != "sd:/roms/game.nds", "the last game is there and is not found");
	if (!namesGame(path)) return;                       // the start program goes no further with it
	std::string name = path.substr(path.find_last_of('/') + 1);
	const std::string ending = name.substr(name.rfind('.')), save = replaceAll(name, ending, ".sav");
	Card::must(save != name || ending == ".sav" , "a save file would have the game's own name");
}
