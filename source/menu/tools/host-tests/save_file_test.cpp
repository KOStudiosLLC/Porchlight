// saveFile.h on a card that lies and a card without room. fopen, stat and fwrite of this program answer as the console's
// library does: a full card takes part of a write and sets no error.
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
static int badStat, badOpen, ioError; static long room = -1;
static int shStat(const char *p, struct stat *s) { if (badStat > 0) { --badStat; errno = EIO; return -1; } return stat(p, s); }
static FILE *shOpen(const char *p, const char *m) { if (badOpen > 0) { --badOpen; errno = EIO; return nullptr; } return fopen(p, m); }
struct Stat { struct stat s; };
#define stat(a, b) shStat(a, b)
#define fopen shOpen
#include "common/saveFile.h"
#undef stat
#undef fopen
using namespace SaveFile;
static size_t cardWrite(const void *b, size_t n, FILE *f) {
	if (room < 0) return fwrite(b, 1, n, f);
	const size_t k = std::min<size_t>(n, room); room -= k; fwrite(b, 1, k, f); errno = k < n && ioError ? EIO : 0; return k;
}
static void fill(FILE *f, uint32_t from, uint32_t size) { char z[4096] = {}; fseek(f, from, SEEK_SET); while (from < size) { const size_t n = std::min<size_t>(sizeof z, size - from); if (cardWrite(z, n, f) != n) { if (ioError) errno = EIO; return; } from += n; } }
static std::string slurp(const char *p) { std::string s; if (FILE *f = fopen(p, "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); } return s; }
static void put(const char *p, const std::string &s) { FILE *f = fopen(p, "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static int bad; static void is(bool ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main() {
	std::string old; for (int i = 0; i < 8192; ++i) old += char(i * 7 + 1);
	const std::string beside = old + old;
	const char *G = "game.sav", *B = "beside.sav"; put(B, beside);
	auto reset = [&] { badStat = badOpen = ioError = 0; room = -1; remove(G); };
	reset(); is(make(G, look(G), 65536, fill) == Made::Whole && slurp(G) == std::string(65536, '\0'), "a new save: whole, zeros");
	reset(); put(G, old); is(make(G, look(G), 65536, fill) == Made::Whole && slurp(G) == old + std::string(65536 - 8192, '\0'), "a save lengthened: old bytes, then zeros");
	reset(); put(G, old); is(make(G, look(G), 8192, fill) == Made::Whole && slurp(G) == old, "a save of its size: not touched");
	reset(); put(G, old); is(make(G, look(G), 512, fill) == Made::Whole && slurp(G) == old, "a longer one: not touched");
	reset(); put(G, ""); is(make(G, look(G), 8192, fill) == Made::Whole && slurp(G).size() == 8192, "an empty one is made");
	for (long r : {0L, 1L, 4096L, 65535L}) {
		reset(); room = r; is(make(G, look(G), 65536, fill) == Made::Full && access(G, F_OK) != 0, "no room for a new one: said, and no file");
		reset(); put(G, old); room = r; if (r < 65536 - 8192) is(make(G, look(G), 65536, fill) == Made::Full && slurp(G) == old, "no room to lengthen: said, byte for byte the old one");
	}
	reset(); put(G, old); room = 100; ioError = 1; is(make(G, look(G), 65536, fill) == Made::Unreadable && slurp(G) == old, "a card fault in the writing is not called full");
	for (int n = 1; n <= 4; ++n) { reset(); put(G, old); badStat = n; const Look l = look(G); badStat = 0; is(!l.empty() && (l.is == Look::Unreadable || l.size == 8192), "bad answers: never an empty save"); is(l.is != Look::Unreadable || (make(G, l, 65536, fill) == Made::Unreadable && slurp(G) == old), "   and nothing is written"); }
	reset(); put(G, old); badOpen = 1; is(make(G, look(G), 65536, fill) != Made::Whole && slurp(G) == old, "one failed open: the save is still there");
	reset(); badOpen = 1; is(make(G, look(G), 65536, fill) != Made::Whole && access(G, F_OK) != 0, "one failed open, no save yet: not said to be whole");
	reset(); put(G, old); for (const char *p : {"game.sav.old", "game.sav.old2"}) remove(p); put("game.sav.old", "older");
	is(putAside(G) == "game.sav.old2" && slurp("game.sav.old") == "older" && slurp("game.sav.old2") == old && access(G, F_OK) != 0, "put aside: never over an .old that is there");
	is(slurp(B) == beside, "the save beside it: the same all the time");
	printf("%s\n", bad ? "RESULT: FAIL" : "RESULT: PASS"); return bad != 0;
}
