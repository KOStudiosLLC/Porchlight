// theme_pack_test.py's harness: themePack.h (the prepared theme's format,
// recorder and reader) against temporary files. Prints FAIL lines and exits 1
// on any failure.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "themePack.h"
#include "lz.h"

using namespace ThemePack;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 20) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

struct Tex {
	std::string a, b, c;
	TexState s;
	std::vector<uint16_t> pal, tex;
};

static uint32_t rnd(uint32_t n) { return n ? (uint32_t)(rand() % n) : 0u; }

static Tex makeTex(int k)
{
	Tex t;
	t.a = "sd:/_nds/TWiLightMenu/dsimenu/themes/T/grf/f" + std::to_string(rnd(40));
	t.b = rnd(2) ? "nitro:/graphics/f" + std::to_string(rnd(40)) : "";
	t.c = rnd(4) ? "" : "nitro:/x" + std::to_string(k % 3);
	t.s.type = rnd(40) | (rnd(2) ? (1u << 31) : 0u) | (rnd(3) ? (1u << 30) : 0u);
	t.s.paletteLength = rnd(3) ? 16 : 0;
	t.s.texWidth = 8u << rnd(6);
	t.s.texHeight = 8u << rnd(6);
	if (!rnd(8)) { t.s.texWidth = 256; t.s.texHeight = 192; }   // a background: a big texture on its own page
	t.s.texLength = t.s.texWidth * t.s.texHeight / (rnd(2) ? 4 : 1);
	t.s.texCmpLength = rnd(3) ? 0 : rnd(5000);
	const uint32_t pw = rnd(5) ? t.s.paletteLength : 0;   // sometimes no palette
	const uint32_t tw = rnd(6) ? t.s.texLength : 0;       // sometimes no texture
	t.pal.resize(pw);
	t.tex.resize(tw);
	for (auto &v : t.pal) v = (uint16_t)rand();
	for (auto &v : t.tex) v = (uint16_t)rand();
	if (rnd(3)) for (size_t i = 1; i < t.tex.size(); ++i) if (rnd(16)) t.tex[i] = t.tex[i - (rnd(4) && i >= 64 ? 64 : 1)];   // like a picture: rows and runs come again
	t.s.palette = pw ? t.pal.data() : nullptr;
	t.s.paletteWords = pw;
	t.s.texture = tw ? t.tex.data() : nullptr;
	t.s.textureWords = tw;
	return t;
}

static std::vector<uint8_t> fileBytes(const char *path)
{
	std::vector<uint8_t> v;
	FILE *f = fopen(path, "rb");
	if (!f) return v;
	fseek(f, 0, SEEK_END);
	v.resize((size_t)ftell(f));
	fseek(f, 0, SEEK_SET);
	if (!v.empty() && fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
	fclose(f);
	return v;
}

static void putBytes(const char *path, const std::vector<uint8_t> &v)
{
	FILE *f = fopen(path, "wb");
	if (!v.empty()) fwrite(v.data(), 1, v.size(), f);
	fclose(f);
}

// Opens the pack at path with key; reads every texture in order through next();
// returns how many came back exactly, -1 when open() refused.
static bool g_memory = false;   // read through a MemorySource (Home's arena copy) instead of the file

static bool g_packed = false;   // the packed file, whole in memory (Home: the arena's copy or one read off the card)
static bool writeIt(const Recorder &rec, FILE *f, uint64_t key) { return g_packed ? rec.writePacked(f, key) : rec.write(f, key); }

static int readAll(const char *path, uint64_t key, const std::vector<Tex> &texs, int *badReads)
{
	FILE *f = fopen(path, "rb");
	if (!f) return -2;
	std::vector<uint8_t> bytes;
	FileSource fsrc(f);
	if (g_memory || g_packed) {
		bytes.resize(fsrc.size());
		if (!bytes.empty()) fsrc.read(0, bytes.data(), (uint32_t)bytes.size());
	}
	MemorySource msrc(bytes.data(), (uint32_t)bytes.size());
	PackedSource psrc(bytes.data(), (uint32_t)bytes.size(), lz4BlockDecode);
	if (g_packed && !psrc.open()) { fclose(f); return -1; }
	Source &src = g_packed ? (Source &)psrc : g_memory ? (Source &)msrc : (Source &)fsrc;
	Reader rd;
	if (!rd.open(src, key)) { fclose(f); return -1; }
	int good = 0;
	*badReads = 0;
	for (const Tex &t : texs) {
		const Entry *e = rd.next(pathHash(t.a, t.b, t.c));
		if (!e) continue;
		std::vector<uint16_t> pal(e->paletteWords), tex(e->textureWords);
		if (!rd.read(*e, pal.data(), tex.data())) { ++*badReads; continue; }
		const bool same = e->type == t.s.type && e->texLength == t.s.texLength && e->texCmpLength == t.s.texCmpLength &&
			(e->texSize & 0xFFFF) == t.s.texWidth && (e->texSize >> 16) == t.s.texHeight && pal == t.pal && tex == t.tex;
		if (same) ++good;
	}
	// Every entry is handed out once: asking again for a path already taken as
	// often as it was recorded finds nothing (that texture is decoded instead).
	for (const Tex &t : texs) {
		if (rd.next(pathHash(t.a, t.b, t.c)) != nullptr) {
			printf("FAIL: an entry handed out twice (%s)\n", t.a.c_str());
			fails++;
			break;
		}
	}
	fclose(f);
	return good;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : ".";
	g_memory = argc > 2 && !strcmp(argv[2], "memory");
	g_packed = argc > 2 && !strcmp(argv[2], "packed");
	const std::string path = std::string(dir) + "/pack.bin";
	srand(20260925);
	long packs = 0, textures = 0, corruptions = 0;
	for (int round = 0; round < 300; ++round) {
		const int n = (int)rnd(60) + (round == 0 ? 0 : 1);
		std::vector<Tex> texs;
		for (int i = 0; i < n; ++i) texs.push_back(makeTex(i));
		if (n > 3 && rnd(2)) texs.push_back(texs[rnd(n)]), texs.back().tex.assign(texs.back().tex.size(), 7);   // a path loaded twice
		for (auto &t : texs) { t.s.palette = t.pal.empty() ? nullptr : t.pal.data(); t.s.texture = t.tex.empty() ? nullptr : t.tex.data(); }
		Recorder rec;
		for (const Tex &t : texs) rec.add(pathHash(t.a, t.b, t.c), t.s);
		const uint64_t key = ((uint64_t)rand() << 32) | (uint32_t)rand();
		FILE *f = fopen(path.c_str(), "wb");
		CHECK(writeIt(rec, f, key), "write failed");
		fclose(f);
		++packs;
		textures += (long)texs.size();

		// 0. The layout: a big texture starts on a page, nothing overlaps, the
		// file is exactly as long as the layout.
		if (g_packed) {   // unpacked it is the plain file, byte for byte, in whatever steps it is read; a peek says what the plain one's header does
			const std::string plain = path + ".plain";
			FILE *o = fopen(plain.c_str(), "wb");
			rec.write(o, key);
			fclose(o);
			const std::vector<uint8_t> want = fileBytes(plain.c_str()), have = fileBytes(path.c_str());
			PackedSource p(have.data(), (uint32_t)have.size(), lz4BlockDecode);
			std::vector<uint8_t> got(want.size());
			CHECK(p.open() && p.size() == want.size(), "round %d: not the plain file's length", round);
			std::vector<std::pair<uint32_t, uint32_t>> big;   // these come out whole or not at all
			for (const Entry &e : rec.table()) if (e.textureWords * 2u >= kBigBytes) big.push_back({e.textureOffset, e.textureWords * 2u});
			size_t nth = 0;
			for (uint32_t at = 0; at < got.size();) {
				const bool whole = nth < big.size() && at == big[nth].first;
				const uint32_t room = (nth < big.size() ? big[nth].first : (uint32_t)got.size()) - at;
				const uint32_t k = whole ? big[nth].second : std::min<uint32_t>(room, 1 + rnd(rnd(3) ? 3000 : 150000));
				if (whole && k > kPieceBytes) CHECK(!p.read(at, got.data() + at, k - 1), "round %d: a part of a big one", round);
				CHECK(p.read(at, got.data() + at, k), "round %d: read %u at %u", round, k, at);
				at += k;
				nth += whole;
			}
			CHECK(got == want, "round %d: unpacked it is not the plain file", round);
			std::vector<uint8_t> back(std::min<size_t>(want.size(), 100));
			CHECK(p.read(0, back.data(), (uint32_t)back.size()) && !memcmp(back.data(), want.data(), back.size()), "round %d: going back to the start", round);
			CHECK(!p.read((uint32_t)want.size(), back.data(), 1), "round %d: read past the end", round);
			Header a, b;
			uint32_t pa = 0, pb = 1;
			FILE *x = fopen(path.c_str(), "rb"), *y = fopen(plain.c_str(), "rb");
			CHECK(peek(x, a, &pa) && peek(y, b, &pb) && pa == have.size() && pb == 0 && a.key == b.key && a.content == b.content && a.count == b.count,
			      "round %d: the two forms do not say the same", round);
			fclose(x);
			fclose(y);
		} else {
			uint32_t end = 0;
			std::vector<Entry> placed = rec.table(&end);
			uint32_t prev = sizeof(Header) + (uint32_t)(placed.size() * sizeof(Entry));
			for (const Entry &e : placed) {
				CHECK(e.paletteOffset >= prev && e.textureOffset >= e.paletteOffset + e.paletteWords * 2u, "round %d: overlap", round);
				if (e.textureWords * 2u >= kBigBytes)
					CHECK(e.textureOffset % kPageBytes == 0, "round %d: a big texture at %u, not on a page", round, e.textureOffset);
				prev = e.textureOffset + e.textureWords * 2u;
			}
			CHECK(fileBytes(path.c_str()).size() == end, "round %d: file is %zu bytes, layout says %u", round,
			      fileBytes(path.c_str()).size(), end);
		}
		// 1. Every texture comes back exactly, in order (a path twice: its two in order).
		int bad = 0;
		const int good = readAll(path.c_str(), key, texs, &bad);
		CHECK(good == (int)texs.size() && bad == 0, "round %d: %d of %zu back, %d bad reads", round, good, texs.size(), bad);

		// 2. Another key: refused whole.
		CHECK(readAll(path.c_str(), key ^ 1, texs, &bad) == -1, "round %d: a pack with another key was used", round);

		// 3. The header tells a same recording from a different one.
		Header h;
		FILE *g = fopen(path.c_str(), "rb");
		uint32_t form = 0;
		CHECK(peek(g, h, &form) && !form == !g_packed && h.content == rec.content() && h.count == rec.count(), "round %d: header", round);
		fclose(g);
		if (!texs.empty()) {
			Recorder other;
			const size_t k = rnd((uint32_t)texs.size());
			for (size_t i = 0; i < texs.size(); ++i) {
				TexState s = texs[i].s;
				std::vector<uint16_t> tex(texs[i].tex);
				if (i == k) {
					if (!tex.empty()) tex[rnd((uint32_t)tex.size())] ^= 0x100; else s.texWidth ^= 1;
				}
				s.texture = tex.empty() ? nullptr : tex.data();
				other.add(pathHash(texs[i].a, texs[i].b, texs[i].c), s);
			}
			CHECK(other.content() != rec.content(), "round %d: a changed texture kept the same content hash", round);
		}

		// 4. Damage: one byte anywhere. In the header or the table: refused whole
		// (or, in the header's reserved bytes, harmless); in an entry's bytes: that
		// entry's read fails, the others still come back.
		const std::vector<uint8_t> orig = fileBytes(path.c_str());
		for (int d = 0; d < 6 && !orig.empty(); ++d) {
			std::vector<uint8_t> v = orig;
			const size_t at = rnd((uint32_t)v.size());
			v[at] ^= (uint8_t)(1u << rnd(8));
			putBytes(path.c_str(), v);
			++corruptions;
			const int r = readAll(path.c_str(), key, texs, &bad);
			const size_t tableEnd = sizeof(Header) + texs.size() * sizeof(Entry);
			// which entry's bytes (if any) hold this byte
			std::vector<Entry> placed = rec.table();
			int owner = -1;
			for (size_t i = 0; i < placed.size(); ++i) {
				const Entry &e = placed[i];
				if ((at >= e.paletteOffset && at < e.paletteOffset + e.paletteWords * 2u) ||
				    (at >= e.textureOffset && at < e.textureOffset + e.textureWords * 2u))
					owner = (int)i;
			}
			if (g_packed) {
				CHECK(r == -1, "round %d: a damaged packed file was used (byte %zu)", round, at);
			} else if (at >= 36 && at < 48) {
				CHECK(r == (int)texs.size(), "round %d: reserved header byte %zu changed a read", round, at);
			} else if (at < tableEnd) {
				CHECK(r == -1, "round %d: damaged header/table byte %zu not refused (%d)", round, at, r);
			} else if (owner < 0) {
				CHECK(r == (int)texs.size() && bad == 0, "round %d: a padding byte %zu changed a read", round, at);
			} else {
				CHECK(r == (int)texs.size() - 1 && bad == 1, "round %d: damaged payload byte %zu: %d good, %d bad", round, at, r, bad);
			}
		}
		// 5. Cut short, or grown: refused whole.
		if (orig.size() > 1) {
			std::vector<uint8_t> v(orig.begin(), orig.end() - 1 - rnd((uint32_t)std::min<size_t>(orig.size() - 1, 100)));
			putBytes(path.c_str(), v);
			CHECK(readAll(path.c_str(), key, texs, &bad) == -1, "round %d: a cut pack was used", round);
			v = orig;
			v.push_back(0);
			putBytes(path.c_str(), v);
			CHECK(readAll(path.c_str(), key, texs, &bad) == -1, "round %d: a grown pack was used", round);
		}
		// 6. A texture the pack does not hold: next() gives nothing.
		{
			FILE *f2 = fopen(path.c_str(), "wb");
			rec.write(f2, key);
			fclose(f2);
			FILE *f3 = fopen(path.c_str(), "rb");
			FileSource src(f3);
			Reader rd;
			CHECK(rd.open(src, key), "round %d: reopen", round);
			CHECK(rd.next(pathHash("sd:/not/in/it", "", "")) == nullptr, "round %d: an entry for a path never recorded", round);
			fclose(f3);
		}
	}
	// 7. Too many entries or too large a texture: the recorder says so (the pack is not written).
	{
		Recorder rec;
		Tex t = makeTex(0);
		for (uint32_t i = 0; i <= kMaxEntries; ++i) rec.add(i, t.s);
		CHECK(rec.overflow(), "no overflow at %u entries", kMaxEntries + 1);
	}
	// 8. Which writes drop the pack (the file hooks hand lower-cased paths).
	{
		struct { const char *path; bool drops; } cases[] = {
			{"sd:/_nds/TWiLightMenu/dsimenu/themes/Cinnamoroll/background/top.png", true},
			{"sd:/_nds/twilightmenu/dsimenu/themes/cinnamoroll/grf/box.bmp", true},
			{"fat:/_nds/TWiLightMenu/3dsmenu/themes/x/theme.ini", true},
			{"sd:/_nds/colorLut/currentSetting.txt", true},
			{"sd:/_nds/colorlut/dark.lut", true},
			{nullptr, true},
			{"sd:/_nds/TWiLightMenu/cache/music/a.raw", false},
			{"sd:/_nds/nds-bootstrap/home/warm.bin", false},
			{"sd:/roms/nds/themes/x.nds", false},
			{"sd:/_nds/TWiLightMenu/settings.ini", false},
			{"sd:/_nds/TWiLightMenu/extras/fonts/Default/small.nftr", false},
		};
		for (const auto &c : cases)
			CHECK(pathAffectsPack(c.path) == c.drops, "a write to %s %s the pack", c.path ? c.path : "(unknown)",
			      c.drops ? "must drop" : "must not drop");
	}
	printf("theme pack (%s): %ld packs, %ld textures, %ld damaged copies, %d failures\n", g_packed ? "packed" : g_memory ? "memory" : "file",
	       packs, textures, corruptions, fails);
	return fails ? 1 : 0;
}
