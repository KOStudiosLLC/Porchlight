#include "navFacts.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace NavFacts;
static std::vector<uint8_t> file;
static unsigned reads, bytes;
static bool from(uint32_t at, uint8_t *to, uint32_t n) { ++reads; bytes += n; if (at + (uint64_t)n > file.size()) return false; if (n) memcpy(to, &file[at], n); return true; }
static bool ask(uint32_t key, bool title, Record &r) { return find(from, file.size(), key, title, r); }
int main(int argc, char **argv) {
	assert(argc == 2); FILE *f = fopen(argv[1], "rb"); assert(f);
	uint8_t b[4096]; for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) file.insert(file.end(), b, b + n);
	fclose(f);
	Record r;
	char id[5] = {};
	for (int i = 0; i < 700; ++i) {                        // every one, across blocks and across two reads of the first keys
		snprintf(id, sizeof(id), "A%03d", i);
		reads = bytes = 0;
		assert(ask(idKey(id), false, r) && r.field[Title] == "Game " + std::to_string(i) && r.field[Year] == "2006" && r.field[Source] == (i % 2 ? "Wikipedia" : ""));
		assert(reads <= 5 && bytes < 4000);
		assert(ask(titleKey("GAME: " + std::to_string(i) + "!"), true, r) && r.field[Description] == "Text é " + std::to_string(i));
	}
	assert(ask(titleKey("スーパー プリンセスピーチ"), true, r) && r.field[Title] == "Peach" && titleKey("スーパー　プリンセスピーチ") == titleKey("スーパープリンセスピーチ"));
	assert(!ask(idKey("A700"), false, r) && !ask(idKey("0000"), false, r) && !ask(idKey("ZZZZ"), false, r) && !ask(titleKey("Game 700"), true, r));
	assert(titleKey("Mario & Luigi: Partners in Time") == titleKey("MARIO AND LUIGI - PARTNERS IN TIME") && !titleKey("") && !titleKey("!?"));
	// Cut short anywhere, or with any byte of head, tables or lengths wrong: an answer or none, never a read outside.
	const auto whole = file;
	for (size_t n = 0; n < whole.size(); n += 97) { file.assign(whole.begin(), whole.begin() + n); assert(!ask(idKey("A123"), false, r)); }
	for (size_t i = 0; i < whole.size(); i += i < 200 ? 1 : 41) { file = whole; file[i] ^= 0xFF; for (int k = 0; k < 700; k += i < 12000 ? 1 : 50) { snprintf(id, sizeof(id), "A%03d", k); ask(idKey(id), false, r); } ask(titleKey("Game 5"), true, r); }
	std::puts("PASS facts: found by ID and by title, a damaged file answers nothing");
}
