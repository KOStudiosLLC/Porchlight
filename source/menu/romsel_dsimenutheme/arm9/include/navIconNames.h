#pragma once
// The names in icons/, four bytes each: enough to know, without asking the card for every game, that a game or folder
// has no picture of its own there. One new picture then costs one entry of the catalogue, not all of them.
// It may say "perhaps" for a name that is not there (that costs the two questions the menu always asked); it never
// says "no" for one that is.
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

class NavIconNames {
public:
	static constexpr size_t Most = 1024;   // 4 KB; with more of them nothing is claimed

	void begin() { sums.clear(); foreign = false; known = true; }
	void forget() { sums.clear(); known = false; }
	size_t count() const { return sums.size(); }

	void add(std::string_view file) {
		if (!known) return;
		if (sums.size() >= Most) { forget(); return; }
		foreign = foreign || !plain(file);
		const uint32_t s = sum(file, Start);
		const auto at = std::lower_bound(sums.begin(), sums.end(), s);
		if (at == sums.end() || *at != s) sums.insert(at, s);
	}

	// icons/<name>.bin or icons/<name>.png?
	bool mayHave(std::string_view name) const {
		if (!known || name.empty() || name[0] == '.') return true;
		if (foreign && !plain(name)) return true;   // the card's own idea of capitals beyond A-Z is not repeated here
		const uint32_t s = sum(name, Start);
		return has(sum(".bin", s)) || has(sum(".png", s));
	}

private:
	static constexpr uint32_t Start = 2166136261u;
	std::vector<uint32_t> sums;   // sorted
	bool foreign = false, known = false;

	static bool plain(std::string_view t) { return std::all_of(t.begin(), t.end(), [](char c) { return (unsigned char)c < 0x80; }); }
	static uint32_t sum(std::string_view t, uint32_t h) {
		for (char c : t) h = (h ^ (unsigned char)(c >= 'A' && c <= 'Z' ? c + 32 : c)) * 16777619u;   // the card ignores capitals
		return h;
	}
	bool has(uint32_t s) const { return std::binary_search(sums.begin(), sums.end(), s); }
};
