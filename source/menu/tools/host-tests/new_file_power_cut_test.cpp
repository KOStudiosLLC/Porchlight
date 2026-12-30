// A new file, or one that gets longer, and the power goes at any sector (fat_cut.h: the real FatFs, every card a cut can leave).
// The card may then list it at its full size on clusters its table calls free: the next new file is laid over it, and whoever
// writes into one of the two spoils the other. So after every cut: the next start makes the file again if it is not there,
// another new file is made, the game writes its whole save; and every file must hold exactly what was written into it.
#include <memory>
#include <new>
#include "fat_cut.h"
#include "common/inifile.h"
#include "fat_cut_on.h"
#include HEADER
#include INIFILE
#include "fat_cut_off.h"
static const std::string A = "/saves/An older game.sav", G = "/saves/Mario Kart DS.sav", N = "/saves/The next game.sav", P = "/patch.bin";
static std::string bytes(size_t n, int seed) { std::string s; for (size_t i = 0; i < n; ++i) s += (char)((i * 2654435761u + seed * 97) >> 11); return s; }
static void zeros(FILE *f, uint32_t from, uint32_t size) { static const char z[4096] = {}; fseek(f, from, SEEK_SET); while (from < size) { const uint32_t n = size - from < sizeof z ? size - from : sizeof z; if (fwrite(z, 1, n, f) != n) return; from += n; } }
static SaveFile::Made make(const std::string &p, uint32_t size) { const std::string at = "sd:" + p; return SaveFile::make(at.c_str(), SaveFile::look(at.c_str()), size, zeros); }
// Whoever keeps a file writes into it where it stands, as the game and the loader do.
static bool writeInto(const std::string &p, const std::string &s) { FF_FIL f; UINT n = 0; return f_open(&f, p.c_str(), FA_READ | FA_WRITE) == FR_OK && f_size(&f) == s.size() && f_write(&f, s.data(), s.size(), &n) == FR_OK && n == s.size() && f_close(&f) == FR_OK; }

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IOLBF, 0);
	const bool quick = argc > 1; std::mt19937 rng(20261225);
	static BYTE work[FF_MAX_SS * 64]; const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, 4096};
	if (f_mkfs("", &opt, work, sizeof work) != FR_OK) { printf("FAIL: mkfs\n"); return 1; }
	mount(); f_mkdir("/saves");
	const std::string older = bytes(65536, 9), next = bytes(65536, 3), first = bytes(8192, 5);
	put(A, older); settle(); const Card empty = under;
	struct Case { const char *name; bool grown; uint32_t size; int before; };
	// 400,000 bytes before it: its chain in the table runs over the end of one sector (128 clusters).
	const uint32_t big = argc > 2 ? 16384 : 65536;   // under the memory checker
	for (const Case &c : {Case{"a new save", false, big, 0}, Case{"a new save over two sectors of the table", false, big, 400000}, Case{"a save that gets longer", true, big, 0}}) {
		under = empty; card.clear(); mount();
		if (c.before) put("/before.bin", std::string(c.before, 'b'));
		if (c.grown) put(G, first);
		settle(); mount(); events.clear();
		const SaveFile::Made m = make(G, c.size); const std::vector<Event> ev = events;
		const std::string blank = (c.grown ? first : std::string()) + std::string(c.size - (c.grown ? first.size() : 0), '\0'), played = bytes(c.size, 7);
		check(m == SaveFile::Made::Whole && slurp(G) == blank, std::string(c.name) + ": made");
		unsigned long cards = 0, shared = 0, lost = 0, notMade = 0; std::string say;
		cuts(Card(), ev, rng, quick ? 2 : 12, [&](const Card &cut, size_t at) {
			++cards; card = cut; mount(); const char *x = nullptr;
			if (c.grown && slurp(G).compare(0, first.size(), first) != 0) { ++lost; x = "what was played before is gone"; }
			else {
				const bool made = make(G, c.size) == SaveFile::Made::Whole, whole = made && slurp(G).size() == c.size;
				mount(); const bool n = make(N, next.size()) == SaveFile::Made::Whole && writeInto(N, next);
				mount(); const bool g = writeInto(G, played);
				mount(); if (!n || slurp(N) != next || slurp(A) != older) { ++shared; x = "the next game's save is spoiled"; }
				else if (!whole || !g || slurp(G) != played) { ++notMade; x = "listed whole, and it is not"; }
			}
			if (x && say.empty()) say = " - cut at " + std::to_string(at) + " of " + std::to_string(ev.size()) + ": " + x;
		});
		check(!shared && !lost && !notMade, std::string(c.name) + ": " + std::to_string(cards) + " cards after a cut: " + std::to_string(shared) + " with another save spoiled, " + std::to_string(lost) + " with the old save harmed, " + std::to_string(notMade) + " with a save that is only listed as whole" + say);
	}
	// The same for an .ini: a new one, and one (with the copy beside it) that grows by a cluster.
	for (const bool grown : {false, true}) {
		under = empty; card.clear(); mount(); f_mkdir("/_nds"); f_mkdir("/_nds/TWiLightMenu");
		auto save = [&](int lines, const char *what) { iniCopySeen[0] = iniCopySeen[1] = false; CIniFile i("sd:/one.ini"); for (int k = 0; k < lines; ++k) i.SetString("PART", "KEY_" + std::to_string(k), what + std::string(40, 'x')); return i.SaveIniFile("sd:/one.ini"); };
		if (grown) save(60, "a");
		settle(); mount(); events.clear();
		const bool made = save(grown ? 130 : 60, "b"); const std::vector<Event> ev = events; const std::string will = slurp("/one.ini"), name = grown ? "an .ini that grows by a cluster" : "a new .ini";
		check(made && will.size() > (grown ? 4096 : 1024), name + ": saved");
		unsigned long cards = 0, bad = 0; std::string say;
		cuts(Card(), ev, rng, quick ? 6 : 60, [&](const Card &cut, size_t at) {
			++cards; card = cut; mount();
			const bool n = make(N, next.size()) == SaveFile::Made::Whole && writeInto(N, next);
			mount(); const bool g = save(grown ? 130 : 60, "c"); const std::string now = slurp("/one.ini"); mount();
			if (!n || !g || now.size() < will.size() || slurp("/one.ini") != now || slurp(N) != next || slurp(A) != older) { ++bad; if (say.empty()) say = " - cut at " + std::to_string(at) + " of " + std::to_string(ev.size()); }
		});
		check(!bad, name + ": " + std::to_string(cards) + " cards after a cut: " + std::to_string(bad) + " with it or the next game's save spoiled" + say);
	}
	printf("%s\n", failures ? "RESULT: FAIL" : "RESULT: PASS"); return failures != 0;
}
