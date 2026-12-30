// The reader of groups.bin on a computer.  c++ -std=c++20 -I romsel_dsimenutheme/arm9/include tools/groups/test.cpp -o test
//   test groups.bin                 names, files and series everybody knows; damaged files
//   test groups.bin - < LINES       "code<TAB>title<TAB>file name" -> the folder's number, a line each
#include "navGroups.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
static std::vector<char16_t> banner(const std::string &t) {          // the English title, as it lies in the banner
	std::vector<char16_t> b(6 * 128); size_t n = 128, end = t.empty() ? n : 256;
	for (size_t i = 0; i < t.size() && n + 12 < end;) {
		const unsigned char c = t[i]; const int l = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; uint32_t u = l == 1 ? c : c & (0xFF >> (l + 1));
		for (int k = 1; k < l && i + k < t.size(); ++k) u = u << 6 | (t[i + k] & 0x3F);
		b[n++] = u; i += l;
	}
	if (!t.empty()) for (const char c : std::string("\nMaker")) b[n++] = c;
	return b;
}
int main(int count, char **v) {
	std::ifstream f(v[1], std::ios::binary); const std::string file((std::istreambuf_iterator<char>(f)), {});
	NavGroups::Table t; if (!t.take(std::string(file))) return puts("not a groups file"), 1;
	const auto ask = [&t](const std::string &id, const std::string &title, const std::string &name) { const auto b = banner(title); return NavGroups::of(t, id.c_str(), b.data(), name); };
	if (count > 2) {
		std::string l; while (std::getline(std::cin, l)) { const size_t a = l.find('\t'), b = l.find('\t', a + 1); printf("%d\n", ask(l.substr(0, a), l.substr(a + 1, b - a - 1), l.substr(b + 1))); }
		return 0;
	}
	int bad = 0; const auto is = [&](const char *title, const char *name, int want) { const int g = ask("####", title, name); if (g != want) ++bad, printf("%s | %s: %d, not %d\n", title, name, g, want); };
	is("Nintendogs\nLab & Friends", "a.nds", 4); is("Pokémon\nPlatinum Version", "a.nds", 12); is("Mario Kart DS", "a.nds", 8); is("", "1330 Rune Factory - A Fantasy Harvest Moon.nds", 4);
	is("", "5486_-_Batman_The_Brave_and_the_Bold_(USA).nds", 6); is("", "Legend of Zelda, The - Spirit Tracks (Europe).nds", 14); is("", "Phoenix Wright - Ace Attorney (USA).nds", 11); is("", "Advance Wars - Dual Strike (USA).nds", 13);
	is("", "Etrian Odyssey (USA).nds", 5); is("", "Chrono Trigger (USA).nds", 7); is("", "Kingdom Hearts - 358-2 Days (USA).nds", 1); is("", "Super Sudoku Extra Nine.nds", 3); is("", "Zqxv Blorp.nds", 15); is("", ".nds", 15);
	for (size_t i = 0; i < file.size(); i += i < 64 ? 1 : 997) { std::string x = file; x[i] ^= 0x41; NavGroups::Table u; if (u.take(std::move(x))) ++bad, printf("damage at %zu not seen\n", i); }
	for (const size_t n : {size_t(0), size_t(7), size_t(23), size_t(24), file.size() - 1}) { NavGroups::Table u; if (u.take(file.substr(0, n))) ++bad, printf("cut at %zu not seen\n", n); }
	NavGroups::Table none; is("", "x", 15); if (none.name("Mario Kart DS") != -1 || none.series("mario") != -1 || none.code("AMCE") != -1) ++bad, puts("an empty table answers");
	printf("%s\n", bad ? "FAILED" : "groups: all good"); return bad != 0;
}
