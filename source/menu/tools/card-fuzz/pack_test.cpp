// The theme as the menu keeps it for Home (nds-bootstrap/home/warm.bin; graphics/themePack.h), plain and packed: whatever stands in the
// file, a texture either comes out as it went in or not at all. The file: how it is read, three bytes for nothing, the pack.
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// cut: romsel_dsimenutheme/arm9/source/gamePreview.cpp lz4BlockDecode gamePreviewLz4Frame
#include "card.h"
#include <memory>
#include <nds.h>
#include "graphics/themePack.h"
static void *tonccpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
#include "cut/lz4BlockDecode.inc"
const unsigned headerBytes = 4 + 48 + 96;
using namespace ThemePack;
static const uint64_t Key = 77;
struct Tex { std::vector<uint16_t> palette, texture; };
static std::vector<Tex> textures() {
	std::vector<Tex> t;
	for (const int words : {40, 900, 9000, 0, 12000}) {
		Tex x; for (int i = 0; i < 16; ++i) x.palette.push_back(i * 2114); for (int i = 0; i < words; ++i) x.texture.push_back(words > 9000 ? i * 40503 >> 3 : (i / 50) * 257);
		t.push_back(x);
	}
	return t;
}
void seeds(const Add &add) {
	Recorder r; int n = 0;
	for (const Tex &x : textures()) { TexState s; s.type = n; s.texLength = x.texture.size(); s.texWidth = 32; s.texHeight = 16; s.palette = x.palette.data(); s.paletteWords = x.palette.size(); s.texture = x.texture.data(); s.textureWords = x.texture.size(); r.add(n++ % 4, s); }
	for (int packed = 0; packed < 2; ++packed) {
		Card::folder("sd:/warm.bin"); FILE *f = fopen("sd:/warm.bin", "wb"); Card::must(packed ? r.writePacked(f, Key) : r.write(f, Key), "the seed"); fclose(f);
		for (int how : {0, 1, 2}) add(std::string{char(how), 0, 0, 0} + Card::slurp("sd:/warm.bin"));
	}
	unlink("sd:/warm.bin");
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const uint32_t n = size - 4;
	std::unique_ptr<uint32_t[]> whole(new uint32_t[n / 4 + 1]); uint8_t *const at = (uint8_t *)whole.get(); memcpy(at, data + 4, n);
	if (data[0] & 1 && n >= sizeof(PackedHeader) && PackedSource::is(at, n)) {        // its sum put right: what the numbers say is believed
		PackedHeader h; memcpy(&h, at, sizeof h); const uint32_t table = h.pieces * sizeof(Piece);
		if (h.pieces <= kMaxPieces && sizeof h + table <= n) { h.fileBytes = n; h.sum = 0; Sum s, b; s.bytes(&h, sizeof h); s.bytes(at + sizeof h, table); b.bytes(at + sizeof h + table, n - sizeof h - table); h.sum = s.value() ^ (b.value() << 1 | b.value() >> 63); memcpy(at, &h, sizeof h); }
	}
	if (data[0] & 2 && n >= sizeof(Header) && !PackedSource::is(at, n)) {
		Header h; memcpy(&h, at, sizeof h);
		if (h.count <= kMaxEntries && sizeof h + h.count * sizeof(Entry) <= n) { std::vector<Entry> t(h.count); if (h.count) memcpy(t.data(), at + sizeof h, h.count * sizeof(Entry)); h.content = tableHash(t); memcpy(at, &h, sizeof h); }
	}
	Card::put("sd:/warm.bin", at, n);
	FILE *const f = fopen("sd:/warm.bin", "rb"); Header h; uint32_t packed = 0;
	const bool good = peek(f, h, &packed); FileSource file(f); PackedSource source(at, n, gamePreviewLz4Frame); Reader r;
	if (good && (packed ? source.open() && r.open(source, Key) : r.open(file, Key))) {
		const auto was = textures();
		for (int i = 0; i < 12; ++i) if (const Entry *e = r.next(i % 5)) {
			if (e->paletteWords + e->textureWords > 1u << 20) continue;                     // a request the console refuses
			std::unique_ptr<uint16_t[]> p(new uint16_t[e->paletteWords]), t(new uint16_t[e->textureWords]);
			if (!r.read(*e, p.get(), t.get())) continue;
			Card::touch(t.get(), e->textureWords * 2);
			if (data[0] % 4 == 0 && e->type < was.size()) Card::must(e->textureWords == was[e->type].texture.size() && (!e->textureWords || !memcmp(t.get(), was[e->type].texture.data(), e->textureWords * 2)), "another texture than the one that was put in");
		}
	}
	fclose(f); unlink("sd:/warm.bin");
}
