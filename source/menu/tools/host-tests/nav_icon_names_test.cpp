#include "navIconNames.h"
#include <cassert>
#include <cstdio>
#include <string>
int main() {
	NavIconNames n;
	assert(n.mayHave("Game.nds"));                    // nothing read: nothing claimed
	n.begin();
	assert(!n.mayHave("Game.nds") && n.count() == 0); // read and empty
	n.add("Action RPGs.png"); n.add("New Tool.nds.bin"); n.add("New Tool.nds.bin"); n.add("notes.txt");
	assert(n.count() == 3);
	assert(n.mayHave("New Tool.nds") && n.mayHave("Action RPGs"));
	assert(n.mayHave("NEW tool.NDS") && n.mayHave("action rpgs"));   // the card ignores capitals
	for (int i = 0; i < 400; i++) assert(!n.mayHave("Game " + std::to_string(i) + " (USA).nds"));   // the rest stay served
	assert(!n.mayHave("notes") && !n.mayHave("New Tool") && n.mayHave(".hidden") && n.mayHave(""));
	assert(!n.mayHave("Pokémon.nds"));
	n.add("POKÉMON.nds.png");
	assert(n.mayHave("Pokémon.nds") && !n.mayHave("Pokemon.nds"));   // capitals beyond A-Z: ask the card
	n.add("game 7 (usa).nds.png");                    // written while the menu runs
	assert(n.mayHave("Game 7 (USA).nds") && !n.mayHave("Game 8 (USA).nds"));
	n.forget(); n.add("x.png"); assert(n.mayHave("Game 8 (USA).nds"));
	n.begin(); for (size_t i = 0; i <= NavIconNames::Most; i++) n.add(std::to_string(i) + ".png");
	assert(n.mayHave("Game 8 (USA).nds"));            // too many: nothing claimed
	std::puts("PASS icon names: one new picture concerns one entry");
}
