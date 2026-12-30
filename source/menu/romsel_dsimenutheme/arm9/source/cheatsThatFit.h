#ifndef CHEATS_THAT_FIT_H
#define CHEATS_THAT_FIT_H
#include <cstddef>
#include <cstdint>

// The loader takes a game's chosen codes only as a whole: when the file is one byte larger than its room it leaves ALL of them out
// and says nothing (nds-bootstrap: bootloaderi hook_arm7.c cheatSizeLimit; its DS half, bootloader hook_arm7.c: 0x1C00).
// In the same room it puts its own patch against the game's copy protection, where that has the form of a cheat (34 games in its
// apfix.pck, 32 to 208 bytes: Kirby Super Star Ultra is one). Without room for it the game would start without codes AND without that
// patch: so 256 bytes stay free.
inline uint32_t cheatRoom(bool dsiWare, bool dsHalf) { return (dsHalf ? 0x1C00 : dsiWare ? 0x2800 : 0x4000) - 0x100; }

// The bytes of the file the chosen codes make, with the word that closes it
template <class Codes> uint32_t chosenCheatBytes(const Codes &codes, uint32_t selected) {
	uint32_t words = 1;
	for (const auto &code : codes) if (code._flags & selected) words += code._words;
	return words * 4;
}

// Codes chosen before the menu looked at the room: what no longer fits is not chosen any more, in the list's order. -> how many
template <class Codes> unsigned keepCheatsThatFit(Codes &codes, uint32_t selected, uint32_t room) {
	uint32_t words = 1;
	unsigned left = 0;
	for (auto &code : codes) {
		if (!(code._flags & selected)) continue;
		if ((words + code._words) * 4 <= room) words += code._words;
		else { code._flags &= ~selected; ++left; }
	}
	return left;
}
#endif
