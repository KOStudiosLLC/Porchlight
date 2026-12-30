// Runs one target: the good files, each cut at many lengths, each number at the front with awkward values, the files that once
// were a fault, then random changes for so many seconds. With libFuzzer (-DLIBFUZZER) the random changes follow the code reached.
#include "card.h"
#include <chrono>
#include <csignal>
#include <dirent.h>
#include <algorithm>
#include <random>
#if defined(__APPLE__)
#include <malloc/malloc.h>
#define SIZE_OF(p) malloc_size(p)
#else
#include <malloc.h>
#define SIZE_OF(p) malloc_usable_size(p)
#endif
extern "C" void __sanitizer_print_stack_trace(void);
extern "C" void __sanitizer_set_death_callback(void (*)(void));

namespace {
size_t g_held; bool g_inside, g_aside;          // only what the reader itself asks for is counted and refused
const uint8_t *g_data; size_t g_size;
double g_slowest; size_t g_slowestSize;
char g_out[4096];                      // where the file that was a fault goes
void keep() {
	if (!g_out[0] || !g_data) return;
	if (FILE *f = ::fopen(g_out, "wb")) { fwrite(g_data, 1, g_size, f); fclose(f); fprintf(stderr, "FAULT FILE %s (%zu bytes)\n", g_out, g_size); }
	g_out[0] = 0;
}
void late(int) { fprintf(stderr, "FAULT: more than %d seconds for one file (a hang)\n", 5); keep(); __sanitizer_print_stack_trace(); abort(); }
}
namespace Card {
void fault(const char *what) { fprintf(stderr, "FAULT: %s\n", what); keep(); abort(); }
void *plain(size_t bytes) {
	if (g_inside && !g_aside && (bytes > Largest || g_held + bytes > Whole)) return nullptr;
	void *p = std::malloc(bytes ? bytes : 1);
	if (p && g_inside && !g_aside) g_held += SIZE_OF(p);
	return p;
}
void *again(void *old, size_t bytes) {
	if (g_inside && !g_aside && (bytes > Largest || g_held + bytes > Whole)) return nullptr;
	const size_t before = old ? SIZE_OF(old) : 0;
	void *p = std::realloc(old, bytes ? bytes : 1);
	if (p && g_inside && !g_aside) g_held = g_held - std::min(g_held, before) + SIZE_OF(p);
	return p;
}
void *room(size_t bytes) {
	void *p = plain(bytes);
	if (!p) { fprintf(stderr, "FAULT: new asked for %zu bytes, %zu in use: the menu stops there\n", bytes, g_held); keep(); abort(); }
	return p;
}
void give(void *p) { if (p) { if (!g_aside) g_held -= std::min(g_held, size_t(SIZE_OF(p))); std::free(p); } }
size_t held() { return g_held; }
bool aside(bool on) { const bool was = g_aside; g_aside = on; return was; }
}
void *operator new(size_t n) { return Card::room(n); }
void *operator new[](size_t n) { return Card::room(n); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return Card::plain(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return Card::plain(n); }
void operator delete(void *p) noexcept { Card::give(p); }
void operator delete[](void *p) noexcept { Card::give(p); }
void operator delete(void *p, size_t) noexcept { Card::give(p); }
void operator delete[](void *p, size_t) noexcept { Card::give(p); }
extern "C" void *cardMalloc(size_t n) { return Card::plain(n); }
extern "C" void *cardCalloc(size_t n, size_t each) { void *p = each && n > SIZE_MAX / each ? nullptr : Card::plain(n * each); if (p) memset(p, 0, n * each); return p; }
extern "C" void *cardRealloc(void *p, size_t n) { return Card::again(p, n); }
extern "C" FILE *cardOpen(const char *path, const char *mode) { return Card::open(path, mode); }
extern "C" void cardFree(void *p) { Card::give(p); }
static void inside(const uint8_t *data, size_t size) { g_held = 0; g_inside = true; one(data, size); g_inside = false; }

static void run(const std::string &bytes) {
	// its own block, so that a target reading behind the data is caught too
	uint8_t *copy = static_cast<uint8_t *>(std::malloc(bytes.size() + 1));
	memcpy(copy, bytes.data(), bytes.size());
	g_data = copy; g_size = bytes.size();
	alarm(5);
	const auto from = std::chrono::steady_clock::now();
	inside(copy, bytes.size());
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
	if (took > g_slowest) { g_slowest = took; g_slowestSize = bytes.size(); }
	alarm(0);
	g_data = nullptr;
	std::free(copy);
}

#ifdef LIBFUZZER
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) { inside(data, size); return 0; }
#else
static std::vector<std::string> filesIn(const char *path) {
	std::vector<std::string> names;
	if (DIR *d = opendir(path)) {
		while (dirent *e = readdir(d)) if (e->d_name[0] != '.') names.push_back(std::string(path) + "/" + e->d_name);
		closedir(d);
	}
	std::sort(names.begin(), names.end());
	return names;
}

// target SECONDS OUT [FAULTS] | target --seeds FOLDER | target --file FILE
int main(int argc, char **argv) {
	if (argc == 3 && !strcmp(argv[1], "--seeds")) {
		int n = 0;
		seeds([&](const std::string &s) { Card::put(std::string(argv[2]) + "/seed-" + std::to_string(n++), s); });
		return 0;
	}
	__sanitizer_set_death_callback(keep);
	signal(SIGALRM, late);
	if (argc == 3 && !strcmp(argv[1], "--file")) { run(Card::slurp(argv[2])); puts("PASS"); return 0; }
	if (argc < 3) return 2;
	const double seconds = atof(argv[1]);
	snprintf(g_out, sizeof g_out, "%s", argv[2]);
	std::vector<std::string> pool;
	seeds([&](const std::string &s) { pool.push_back(s); });
	unsigned long count = 0;
	auto go = [&](const std::string &s) { run(s); ++count; };
	go("");
	for (const auto &s : pool) go(s);
	const size_t good = pool.size();
	if (argc > 3) for (const auto &name : filesIn(argv[3])) { pool.push_back(Card::slurp(name)); go(pool.back()); }
	static const uint32_t awkward[] = {0, 1, 2, 3, 15, 16, 17, 255, 256, 257, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFF0u, 0xFFFFFFFFu};
	// Each number at the front with each awkward value; where that is more than some 25,000 files, every n-th of them, each good
	// file from another place on, so that all numbers and values have their turn.
	size_t numbers = 0;
	for (size_t i = 0; i < good; ++i) numbers += std::min<size_t>(headerBytes, pool[i].size()) * 18 * 7 / 4;
	const size_t every = numbers / 25000 + 1;
	size_t turn = 0;
	for (size_t i = 0; i < good; ++i) {
		const std::string s = pool[i];
		const size_t step = std::max<size_t>(1, s.size() / 150);
		for (size_t n = 0; n < s.size(); n += n < 64 ? 1 : step) go(s.substr(0, n));
		for (size_t at = 0; at < std::min<size_t>(headerBytes, s.size()); ++at)
			for (uint32_t v : awkward) for (int width : {1, 2, 4}) {
				if (at + width > s.size() || at % width || turn++ % every) continue;
				std::string t = s; memcpy(&t[at], &v, width); go(t);
			}
	}
	std::mt19937 rng(20261225);
	const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
	while (std::chrono::steady_clock::now() < end) for (int k = 0; k < 64; ++k) {
		std::string s = pool[rng() % pool.size()];
		for (int n = 1 + rng() % 6; n > 0; --n) {
			const size_t at = s.empty() ? 0 : (rng() % 3 ? rng() % s.size() : rng() % std::min<size_t>(s.size(), headerBytes + 1));
			switch (rng() % 7) {
			case 0: if (!s.empty()) s[at] = char(rng()); break;
			case 1: if (!s.empty()) s[at] ^= char(1u << rng() % 8); break;
			case 2: if (s.size() >= 4) { const uint32_t v = awkward[rng() % 18]; memcpy(&s[std::min(at, s.size() - 4)], &v, 4); } break;
			case 3: s.resize(at); break;
			case 4: s.insert(at, std::string(1 + rng() % 40, char(rng()))); break;
			case 5: s.erase(at, 1 + rng() % 40); break;
			case 6: { const std::string &o = pool[rng() % pool.size()]; if (!o.empty()) { const size_t from = rng() % o.size(); s.insert(at, o.substr(from, 1 + rng() % 64)); } } break;
			}
		}
		if (s.size() > (1u << 20)) s.resize(1u << 20);
		go(s);
	}
	printf("PASS %lu files, the slowest %d ms (%zu bytes)\n", count, int(g_slowest * 1000), g_slowestSize);
	return 0;
}
#endif
