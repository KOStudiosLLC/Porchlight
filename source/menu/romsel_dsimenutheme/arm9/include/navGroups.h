#pragma once
// gameinfo/groups.bin: in which of the fifteen folders of "Genre" a game stands, by the name the game gives itself. Made by
// tools/groups/groups.py from the public list of names (Wikidata) and our own sorting; no game and no card is needed for it, and it
// says nothing about anybody's card. A person's own file may also hold game codes; they go first.
//
//    0   "TWGROUP1"
//    8   u32 codes, u32 names, u32 series, u32 check sum of all that follows (FNV-1a)
//   24   u32 keys: the codes, the names, the series, each part sorted
//        u8  groups 0..14, in the same order
// A name's key is NavFacts::titleKey(). A series ("nintendogs", "ace attorney", "sudoku") is one to four words that decide where
// the whole name is not known; its key is that of the words behind the sign '~'. All numbers little-endian.
#include "navFacts.h"
#include "navGameIdentity.h"
#include "navGameTitle.h"
#include <cstring>
#include <string>
#include <vector>

namespace NavGroups {
constexpr int Other = 15;
constexpr uint32_t MostKeys = 32768, Titles = 6, TitleBytes = 256;
constexpr uint32_t BannerTitles = 0x240;          // from the banner's beginning: Japanese, English, French, German, Italian, Spanish

inline uint32_t codeKey(const char *id) { return NavFacts::idKey(id) & 0xFFFFFF00u; }   // every region of a game has the first three letters
inline uint32_t seriesKey(const std::vector<std::string> &words, size_t from, size_t count) {
	uint32_t h = 2166136261u;
	const auto add = [&h](char c) { h = (h ^ (unsigned char)c) * 16777619u; };
	add('~');
	for (size_t i = 0; i < count; ++i) { if (i) add(' '); for (const char c : words[from + i]) add(c); }
	return h;
}

class Table {
	std::string bytes;
	uint32_t part[4] = {}, is = 0;                // where the codes, names and series begin, and their end
	uint32_t word(uint32_t at) const { const auto *b = (const unsigned char *)bytes.data() + at; return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
	int find(int kind, uint32_t key) const {
		uint32_t lo = part[kind], hi = part[kind + 1];
		while (key && lo < hi) {
			const uint32_t mid = (lo + hi) / 2, k = word(24 + mid * 4);
			if (k == key) return (unsigned char)bytes[24 + part[3] * 4 + mid];
			if (k < key) lo = mid + 1; else hi = mid;
		}
		return -1;
	}
public:
	// false: no such file, or a damaged one; then nothing is known and every game is asked by hand.
	bool take(std::string &&file) {
		clear();
		bytes = std::move(file);
		if (bytes.size() < 24 || bytes.compare(0, 8, "TWGROUP1") != 0) return clear(), false;
		uint32_t all = 0, h = 2166136261u;
		for (int i = 0; i < 3; ++i) { const uint32_t n = word(8 + i * 4); if (n > MostKeys) return clear(), false; part[i + 1] = all += n; }
		if (bytes.size() != 24 + all * 5) return clear(), false;
		for (size_t i = 24; i < bytes.size(); ++i) h = (h ^ (unsigned char)bytes[i]) * 16777619u;
		if (h != word(20)) return clear(), false;
		for (size_t i = 24 + all * 4; i < bytes.size(); ++i) if ((unsigned char)bytes[i] >= Other) return clear(), false;
		is = h;
		return true;
	}
	void clear() { std::string().swap(bytes); part[0] = part[1] = part[2] = part[3] = is = 0; }
	uint32_t sum() const { return is; }           // another one: the games are to be asked again
	int code(const char *id) const { return NavGameIdentity::idUsable(id) ? find(0, codeKey(id)) : -1; }
	int name(const std::string &title) const { return find(1, NavFacts::titleKey(title)); }
	int series(const std::string &title) const {  // the longest, of those the first
		const auto words = NavGameIdentity::words(title);
		for (size_t n = std::min<size_t>(4, words.size()); n; --n)
			for (size_t i = 0; i + n <= words.size(); ++i) if (const int g = find(2, seriesKey(words, i, n)); g >= 0) return g;
		return -1;
	}
};

// "5486_-_Batman_The_Brave_(USA).nds" -> "Batman The Brave", "Legend of Zelda, The - Spirit Tracks (E).nds" -> "The Legend of Zelda - Spirit Tracks"
inline std::string fileTitle(const std::string &file) {
	std::string s = NavGameIdentity::plainName(file);
	for (char &c : s) if (c == '_') c = ' ';
	while (!s.empty() && s.back() == ' ') s.pop_back();
	size_t d = 0;
	while (d < s.size() && s[d] >= '0' && s[d] <= '9') ++d;
	if (d == 4 && s.compare(d, 3, " - ") == 0) s.erase(0, d + 3);
	const size_t the = s.find(", The");
	if (the != std::string::npos && (the + 5 == s.size() || s.compare(the + 5, 2, " -") == 0)) s = "The " + s.erase(the, 5);
	return s;
}
// "1330 Rune Factory": a release number in front, unless the whole name is a game's ("1001 Touch Games")
inline std::string unnumbered(const std::string &s) {
	size_t d = 0;
	while (d < s.size() && s[d] >= '0' && s[d] <= '9') ++d;
	return d == 4 && d + 1 < s.size() && s[d] == ' ' ? s.substr(d + 1) : std::string();
}

// `titles`: six times 128 characters as they lie in the banner, or null. 0..14; Other: nobody knows.
inline int of(const Table &table, const char *id, const char16_t *titles, const std::string &file) {
	int g = table.code(id);
	std::string said[Titles];
	static constexpr uint8_t order[Titles] = {1, 0, 2, 3, 4, 5};
	if (titles) for (const uint8_t l : order) if (g < 0 && !(said[l] = NavGameTitle::body(titles + l * 128)).empty()) g = table.name(said[l]);
	const std::string called = fileTitle(file);
	if (g < 0) g = table.name(called);
	if (g < 0) g = table.name(unnumbered(called));
	if (titles) for (const uint8_t l : order) if (g < 0) g = table.series(said[l]);
	if (g < 0) g = table.series(called);
	return g < 0 ? Other : g;
}
}
