#include "navBeside.h"
#include "navFileOps.h"
#include <cassert>
#include <cstdio>
using namespace NavBeside;
int main() {
	assert(file("sd:/roms/nds/StarCatcher.nds", Details) == "sd:/roms/nds/StarCatcher.menu.ini");
	assert(file("A. B (v1.2).nds", Cover) == "A. B (v1.2).menu.png" && file("x.nds", Preview) == "x.menu.pv" && file("x.nds", 0).empty());

	Seen none; none.note("StarCatcher.nds"); none.note("StarCatcher.ini"); none.note("StarCatcher.png");
	assert(!none.of("StarCatcher.nds"));                       // a program's own settings, a stray picture
	Seen s;
	for (const char *f : {"StarCatcher.menu.ini", "STARCATCHER.MENU.PNG", "Other.menu.pv", "ポケット.menu.ini", "All.menu.ini", "All.menu.png", "All.menu.pv"}) assert(s.note(f));
	assert(!s.note("._StarCatcher.menu.pv") && !s.note(".menu.ini") && !s.note("StarCatcher.nds"));
	assert(s.of("StarCatcher.nds") == (Details | Cover) && s.of("starcatcher.NDS") == (Details | Cover));
	assert(s.of("Other.nds") == Preview && s.of("ポケット.nds") == Details && !s.of("Star.nds") && !s.of("StarCatcher 2.nds"));
	assert(s.of("All.nds") == 7 && Ask != 7 && (Ask & Details) && (Ask & Cover) && (Ask & Preview));   // "all three" is not "nobody looked"

	// Moved, renamed and deleted with the game (NavFileOps' one rule for a game's own files).
	const std::string game = "StarCatcher.nds";
	for (const auto &k : Kinds) {
		assert(NavFileOps::belongsTo(game, "", file(game, k.kind)) && !NavFileOps::belongsTo("StarCatcher 2.nds", "", file(game, k.kind)));
		assert(NavFileOps::Planner::renamedPart(file(game, k.kind), game, "Stars v1.1.nds") == file("Stars v1.1.nds", k.kind));
	}
	assert(!NavFileOps::belongsTo(game, "saves", "StarCatcher.menu.ini"));
	std::puts("PASS files beside a game: found, told apart, and they go where it goes");
}
