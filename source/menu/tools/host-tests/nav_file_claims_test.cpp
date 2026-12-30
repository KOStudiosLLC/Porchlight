// Which game a file goes with (navFileOps.h Claims, built once per folder) against the rule itself (belongsTo(), asked for
// every pair of game and file): the same games for every name, over made-up folders full of near misses.
#include "navFileOps.h"
#include <cstdio>
#include <random>
#include <set>
using namespace NavFileOps;

int main() {
	Context ctx;
	ctx.gameExtensions = {".nds", ".dsi", ".gba", ".sav.nds"};
	std::mt19937 rng(20261223);
	auto pick = [&](const std::vector<std::string> &from) { return from[rng() % from.size()]; };
	const std::vector<std::string> bits = {"Mario", "mario", "MARIO", "Kart", " ", ".", "..", ".nds", ".NDS", ".Nds", ".sav", "nds",
		"\xC3\xA9", "\xC3\x89", "\xE3\x83\x9E", "\xC3", "\xFF", ".menu", "1", "a", "A", "\xC4\xB1", "I"};
	const std::vector<std::string> ends = {".nds", ".NDS", ".dsi", ".gba", ".Nds"};
	const std::vector<std::string> kinds = {".sav", ".sav1", ".SAV9", ".pub", ".pu3", ".prv", ".pr9", ".bnr", ".bn1", ".img", ".img7",
		".menu.ini", ".MENU.png", ".menu.pv", ".srm", ".nds.sav", ".NDS.ips", ".nds", "", ".sav10", ".png"};
	long asked = 0, hits = 0;
	for (int round = 0; round < 60; ++round) {
		Folder folder;
		folder.path = "sd:/roms";
		std::vector<std::string> stems;
		std::set<std::string> seen;
		for (int i = 0; i < 12; ++i) {
			std::string stem;
			for (int n = 1 + rng() % 4; n > 0; --n) stem += pick(bits);
			stems.push_back(stem);
			const std::string game = stem + pick(ends);
			if (seen.insert(foldName(game)).second) folder.lists[0].push_back({game, false, false});
		}
		const Claims claims(ctx, folder);
		for (int i = 0; i < 300; ++i) {
			std::string name = pick(stems);
			if (rng() % 4 == 0) name = menuSaveName(name + pick(ends), pick(kinds));   // the menu's own rule: every ending in the name
			else name += pick(kinds);
			if (name.empty() || name.compare(0, 2, "._") == 0) continue;
			for (int sub = 0; sub < 3; ++sub) {
				std::set<std::string> rule, built;
				for (const DirEntry &g : folder.entries())
					if (isGame(ctx, g.name) && belongsTo(g.name, subOf(sub), name)) rule.insert(g.name);
				for (size_t k : claims.claimants(sub, name)) built.insert(claims.game(k));
				++asked;
				hits += !rule.empty();
				if (rule != built) {
					printf("FAIL claims: '%s' in '%s': %zu games by the rule, %zu by the table\n", name.c_str(), subOf(sub), rule.size(), built.size());
					return 1;
				}
			}
		}
	}
	if (hits < asked / 10) { printf("FAIL claims: only %ld of %ld names belonged to a game\n", hits, asked); return 1; }
	printf("PASS claims: %ld names, %ld with a game, table and rule agree\n", asked, hits);
	return 0;
}
