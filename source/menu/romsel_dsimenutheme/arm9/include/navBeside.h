#pragma once
// Files the maker or owner of a game puts beside it for the menu, under the game's own name:
//   StarCatcher.nds
//   StarCatcher.menu.ini    [GAME] TITLE, PUBLISHER (or AUTHOR), YEAR, GENRE, DESCRIPTION: any of them, UTF-8
//   StarCatcher.menu.png    a cover, 128x115
//   StarCatcher.menu.pv     a preview
// They come before everything the menu keeps elsewhere, and they move, are renamed and are deleted with the game.
// ".menu." keeps them apart from a program's own settings and from stray pictures.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace NavBeside {
enum : uint8_t { Details = 1, Cover = 2, Preview = 4, Ask = 15 };   // Ask: nobody has looked, so the card is asked
constexpr struct { uint8_t kind; const char *ending; } Kinds[] = {{Details, ".menu.ini"}, {Cover, ".menu.png"}, {Preview, ".menu.pv"}};

inline std::string plain(std::string_view text) {
	std::string out(text);
	for (char &c : out) if (c >= 'A' && c <= 'Z') c += 32;   // the card ignores capitals
	return out;
}
inline std::string_view stem(std::string_view game) { return game.substr(0, game.rfind('.')); }
// "roms/StarCatcher.nds" -> "roms/StarCatcher.menu.ini"
inline std::string file(std::string_view game, uint8_t kind) {
	for (const auto &k : Kinds) if (k.kind == kind) return std::string(stem(game)) + k.ending;
	return {};
}

// What one reading of a folder came across, so that no game costs a question of its own.
class Seen {
public:
	bool note(std::string_view name) {
		if (name.empty() || name[0] == '.') return false;
		for (const auto &k : Kinds) {
			const std::string_view e = k.ending;
			if (name.size() <= e.size() || plain(name.substr(name.size() - e.size())) != e) continue;
			const std::string s = plain(name.substr(0, name.size() - e.size()));
			for (auto &g : games) if (g.stem == s) { g.kinds |= k.kind; return true; }
			games.push_back({s, k.kind});
			return true;
		}
		return false;
	}
	uint8_t of(std::string_view game) const {
		if (games.empty()) return 0;
		const std::string s = plain(stem(game));
		for (const auto &g : games) if (g.stem == s) return g.kinds;
		return 0;
	}
private:
	struct Game { std::string stem; uint8_t kinds; };
	std::vector<Game> games;
};
}
