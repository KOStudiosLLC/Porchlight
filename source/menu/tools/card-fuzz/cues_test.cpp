// Home's sounds out of a theme's own bank (homeGuest/menuHome.cpp, loadCuesStep): read into the memory of a game that waits. Every
// sound that is taken lies whole in what was read. The file: how large a piece is (0: at once), three for nothing; the bank.
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// cut: romsel_dsimenutheme/arm9/source/homeGuest/menuHome.cpp loadCuesStep
#include "card.h"
#include <algorithm>
#include <sys/stat.h>
#include <nds.h>
#include "navAdpcm.h"
#include "navThings.h"
#include "navStepLoud.h"
static int folderClickLoud = NavStepLoud::Least;
struct Cue { const u8 *pcm; u32 length, step; u8 format; };
static Cue cues[21 + NavThings::HomeCount];
static unsigned REG_IME;
static void *audioPort;
constexpr u32 CuePiece = 32768;
struct CueLoad { FILE *file; u32 head[3+NavThings::Count], size; unsigned i, end; u8 *block; u32 from, bytes, got; } cueLoad;
static std::vector<void *> blocks;               // Home keeps them to its end
static void *block(size_t n) { void *p = malloc(n + 32); if (p) blocks.push_back(p); return p; }
static void unblock(void *p) { blocks.erase(std::remove(blocks.begin(), blocks.end(), p), blocks.end()); free(p); }
#define aligned_alloc(a, n) block(n)
#pragma push_macro("free")
#undef free
#define free(p) unblock(p)
#include "cut/loadCuesStep.inc"
#pragma pop_macro("free")
const unsigned headerBytes = 4 + 40 + 7 * 24;
static std::string bank(int held, int samples, unsigned format, int odd = 0) {
	Card::Bytes b; b.u32(held).u32(0).u32(0);
	const int one = 24 + samples * 4;
	for (int i = 0; i < held; ++i) b.u32(12 + 4 * held + i * one + (i > 4 ? odd : 0));
	for (int i = 0; i < held; ++i) b.fill(i == 5 ? odd : 0).u32(16 + samples * 4).u32(0).u32(0).u32(samples).u32(500 << 16 | format).u32(0).pattern(samples * 4);
	return b;
}
void seeds(const Add &add) { for (int piece : {0, 1}) for (unsigned format : {0, 1, 2}) add(std::string{char(piece), 0, 0, 0} + bank(7, 900 + format * 5000, format)); add(std::string{1, 0, 0, 0} + bank(7, 90, 0, 1)); }
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	Card::put("sd:/bank.bin", data + 4, size - 4);
	audioPort = data[0] & 1 ? cues : nullptr;
	std::fill(std::begin(cues), std::end(cues), Cue());
	int steps = 0;
	while (!loadCuesStep("sd:/bank.bin", 0)) Card::must(++steps < 400, "Home reads its sounds for ever");
	for (int i = 0; i < 7; ++i) if (const Cue &c = cues[i]; c.pcm) {
		Card::must(!(uintptr_t(c.pcm) & 3), "a sound that begins between two samples");
		Card::touch(c.pcm, c.format == 2 ? c.length / 2 : c.format ? c.length * 2 : c.length);
	}
	for (void *p : blocks) free(p);
	blocks.clear(); unlink("sd:/bank.bin");
}
