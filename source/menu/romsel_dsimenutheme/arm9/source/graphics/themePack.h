#pragma once
#ifndef __TWILIGHTMENU_THEMEPACK__
#define __TWILIGHTMENU_THEMEPACK__

// The prepared theme: every texture the theme load decodes, as it stood right
// after its constructor, in one file (sd:/_nds/nds-bootstrap/home/warm.bin,
// Home's warm set: the loader copies it into the arena at game boot, ABI 2.3).
//
// Why: decoding the theme is most of the menu's start-up - the four 256x192
// background PNGs alone take about 8 frames each on the ARM9 (lodepng inflate,
// unfilter and convert), the small PNGs and BMPs another 12 frames of file
// opens and decodes (Home's start-up profile, EMULATOR, home-stage3 STATUS).
// Home reads the decoded result instead, in one pass through one file.
//
// Why it is never stale (the rule, not a list of cases):
//  1. Only the normal menu writes it, and only from what it has just decoded
//     from the theme's own files at its start-up: it hashes the constructors'
//     results and rewrites the pack when the hash (or the key) differs from
//     the pack's. A start-up that finds everything the pack was made from
//     unchanged (themePackIo.cpp, the note) reads the pack instead. So the pack
//     is always what the running menu shows, never older.
//  2. Home (the guest) runs only while a game the menu launched is paused, so
//     between the menu's start-up and Home nothing but the menu has written the
//     card; the menu's own writes under a theme folder or the colour tables
//     delete the pack (navFsHooks.cpp), so Home then decodes as before.
//  3. The key covers what changes a texture's pixels without changing its
//     paths: the format version, the theme style and the colour table's
//     contents. The paths themselves pick the entry (the constructor's three).
//  4. Each entry carries a hash of its own bytes, checked after every read; a
//     short or damaged file, a wrong key or a missing entry means that texture
//     (or all of them) is decoded from its files as before.
//
// Host-testable: no libnds, no settings, no card (tools/host-tests
// theme_pack_test.py drives it against temporary files).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <memory>
#include <vector>

namespace ThemePack {

constexpr uint32_t kMagic = 0x314B5054u;   // "TPK1"
constexpr uint32_t kVersion = 2u;
constexpr uint32_t kMaxEntries = 512u;
constexpr uint32_t kMaxWords = 1u << 22;   // 8 MiB per texture: anything larger is not a theme texture
// A texture of at least kBigBytes starts on a kPageBytes boundary of the file:
// read into a 32-byte aligned buffer, the card's reads then go straight into
// it, 64 KiB a request, instead of 4 KiB cache pages copied over (EMULATOR,
// gate x15p: 134 requests and a copy for the first pack).
constexpr uint32_t kPageBytes = 4096u;
inline const uint8_t kZeros[kPageBytes] = {};   // what lies between two of them; here, not in each(), which would have it once a caller
constexpr uint32_t kBigBytes = 16384u;

struct Header {
	uint32_t magic, version, count, tableBytes;
	uint64_t key, content;                     // content: the hash of the entry table (each entry hashes its bytes)
	uint32_t payloadBytes, stamp, reserved[2]; // payloadBytes: the file's length past the table; stamp: the files it was made from (themePackIo.cpp)
};
struct Entry {
	uint64_t path, hash;                       // the constructor's paths; this entry's bytes (palette, then texture)
	uint32_t paletteOffset, textureOffset;     // from the file's start (layout() places them)
	uint32_t paletteWords, textureWords;       // u16 counts
	uint32_t type, texLength, texCmpLength;
	uint32_t texSize;                          // texWidth | texHeight << 16
};
static_assert(sizeof(Header) == 48, "ThemePack::Header layout");
static_assert(sizeof(Entry) == 48, "ThemePack::Entry layout");

// A texture's state right after its constructor (the fields Texture keeps).
struct TexState {
	uint32_t type = 0, paletteLength = 0, texLength = 0, texCmpLength = 0, texWidth = 0, texHeight = 0;
	const uint16_t *palette = nullptr;
	uint32_t paletteWords = 0;
	const uint16_t *texture = nullptr;
	uint32_t textureWords = 0;
};

// Paths: 64-bit FNV-1a over their bytes (a few hundred bytes a load).
constexpr uint64_t kSeed = 0xCBF29CE484222325ull;
inline uint64_t fnv(uint64_t h, const void *data, size_t n)
{
	const uint8_t *p = (const uint8_t *)data;
	for (; n; --n, ++p)
		h = (h ^ *p) * 0x100000001B3ull;
	return h;
}
inline uint64_t pathHash(const std::string &a, const std::string &b, const std::string &c)
{
	uint64_t h = fnv(kSeed, a.data(), a.size());
	h = fnv(h, "\x01", 1);
	h = fnv(h, b.data(), b.size());
	h = fnv(h, "\x02", 1);
	return fnv(h, c.data(), c.size());
}

// Bytes: a Fletcher-style pair of 32-bit sums over words (a += w, b += a):
// any changed word changes a, any moved one b; three instructions a word on
// the ARM9 (the 64-bit FNV above cost Home 4 frames on half a MiB).
struct Sum {
	uint32_t a = 1, b = 0;
	void word(uint32_t w) { a += w; b += a; }
#ifdef __arm__
	__attribute__((noinline, target("arm"), optimize("O2")))       // (Home sums 700 KB with it while it starts)
#endif
	void bytes(const void *data, size_t n)
	{
		const uint8_t *p = (const uint8_t *)data;
		for (; n && ((uintptr_t)p & 3); --n, ++p)
			word(*p);
		typedef uint32_t __attribute__((may_alias)) u32a;
		const u32a *w = (const u32a *)p;
		uint32_t x = a, y = b;
		for (; n >= 32; n -= 32, w += 8) {
			y += x += w[0]; y += x += w[1]; y += x += w[2]; y += x += w[3];
			y += x += w[4]; y += x += w[5]; y += x += w[6]; y += x += w[7];
		}
		a = x, b = y;
		for (; n >= 4; n -= 4, ++w)
			word(*w);
		p = (const uint8_t *)w;
		for (; n; --n, ++p)
			word(*p);
	}
	uint64_t value() const { return ((uint64_t)b << 32) | a; }
};

inline uint64_t entryHash(const Entry &e, const uint16_t *palette, const uint16_t *texture)
{
	Sum s;
	s.word(e.type);
	s.word(e.texLength);
	s.word(e.texCmpLength);
	s.word(e.texSize);
	s.word(e.paletteWords);
	s.word(e.textureWords);
	if (e.paletteWords)
		s.bytes(palette, e.paletteWords * 2u);
	if (e.textureWords)
		s.bytes(texture, e.textureWords * 2u);
	return s.value();
}

// Every byte of the table (each entry carries its bytes' own hash).
inline uint64_t tableHash(const std::vector<Entry> &table)
{
	Sum s;
	s.word((uint32_t)table.size());
	if (!table.empty())
		s.bytes(table.data(), table.size() * sizeof(Entry));
	return s.value();
}

// Where every entry's bytes go (the writer's and the reader's one rule):
// after the header and the table, in order, each palette at the next 4-byte
// boundary, each texture too, a big one at the next page. Returns the file's
// length.
inline uint32_t layout(std::vector<Entry> &table)
{
	uint32_t at = (uint32_t)(sizeof(Header) + table.size() * sizeof(Entry));
	for (Entry &e : table) {
		at = (at + 3u) & ~3u;
		e.paletteOffset = at;
		at += e.paletteWords * 2u;
		const uint32_t bytes = e.textureWords * 2u;
		at = (at + 3u) & ~3u;
		if (bytes >= kBigBytes)
			at = (at + kPageBytes - 1u) & ~(kPageBytes - 1u);
		e.textureOffset = at;
		at += bytes;
	}
	return at;
}

// The normal menu's side: the constructors' results, in construction order.
class Recorder {
public:
	void add(uint64_t path, const TexState &s)
	{
		if (recs_.size() >= kMaxEntries || s.paletteWords > 256u || s.textureWords > kMaxWords ||
		    s.texWidth > 0xFFFFu || s.texHeight > 0xFFFFu) {
			overflow_ = true;
			return;
		}
		Rec r;
		memset(&r.e, 0, sizeof r.e);
		r.e.path = path;
		r.e.type = s.type;
		r.e.texLength = s.texLength;
		r.e.texCmpLength = s.texCmpLength;
		r.e.texSize = s.texWidth | (s.texHeight << 16);
		r.e.paletteWords = s.palette ? s.paletteWords : 0u;
		r.e.textureWords = s.texture ? s.textureWords : 0u;
		if (!r.palette.take(s.palette, r.e.paletteWords) || !r.texture.take(s.texture, r.e.textureWords)) {
			overflow_ = true;                     // no memory: then there is no pack, and nothing else is the matter
			return;
		}
		r.e.hash = entryHash(r.e, r.palette.data(), r.texture.data());
		recs_.push_back(std::move(r));
	}
	bool overflow() const { return overflow_; }
	size_t count() const { return recs_.size(); }
	uint32_t bytes() const                       // what it holds beside the table
	{
		uint32_t n = 0;
		for (const Rec &r : recs_) n += (uint32_t)(r.palette.size() + r.texture.size()) * 2u;
		return n;
	}

	// The table as it will be written (offsets placed) and its hash.
	std::vector<Entry> table(uint32_t *fileBytes = nullptr) const
	{
		std::vector<Entry> t;
		for (const Rec &r : recs_)
			t.push_back(r.e);
		const uint32_t end = layout(t);
		if (fileBytes)
			*fileBytes = end;
		return t;
	}
	uint64_t content() const { return tableHash(table()); }

	// Writes the whole pack; false on any short write.
	bool write(FILE *f, uint64_t key, uint32_t stamp = 0) const
	{
		return each(key, stamp, [f](const void *data, uint32_t bytes) { return fwrite(data, 1, bytes, f) == bytes; });
	}
	// The same bytes, packed (below); false also when there is no memory for that.
	bool writePacked(FILE *f, uint64_t key, uint32_t stamp = 0) const;

	void clear() { recs_.clear(); overflow_ = false; }

private:
	// The whole pack's bytes from its start to its end, piece by piece, to put(data, bytes).
	template <class Put> bool each(uint64_t key, uint32_t stamp, Put out) const
	{
		uint32_t fileBytes = 0;
		const std::vector<Entry> t = table(&fileBytes);
		Header h;
		memset(&h, 0, sizeof h);
		h.magic = kMagic;
		h.version = kVersion;
		h.count = (uint32_t)t.size();
		h.tableBytes = (uint32_t)(t.size() * sizeof(Entry));
		h.key = key;
		h.stamp = stamp;
		h.content = tableHash(t);
		h.payloadBytes = fileBytes - (uint32_t)(sizeof(Header) + h.tableBytes);
		if (!out(&h, sizeof h) || (!t.empty() && !out(t.data(), h.tableBytes)))
			return false;
		uint32_t at = (uint32_t)(sizeof(Header) + h.tableBytes);
		auto put = [&](uint32_t offset, const void *data, uint32_t bytes) {
			if (offset < at || offset - at > kPageBytes)
				return false;
			if (offset > at && !out(kZeros, offset - at))
				return false;
			at = offset;
			if (bytes && !out(data, bytes))
				return false;
			at += bytes;
			return true;
		};
		for (size_t i = 0; i < t.size(); ++i) {
			if (!put(t[i].paletteOffset, recs_[i].palette.data(), t[i].paletteWords * 2u) ||
			    !put(t[i].textureOffset, recs_[i].texture.data(), t[i].textureWords * 2u))
				return false;
		}
		return at == fileBytes;
	}
	struct Words {
		std::unique_ptr<uint16_t[]> p;
		uint32_t n = 0;
		bool take(const uint16_t *from, uint32_t count)
		{
			if (!count) return true;
			p.reset(new (std::nothrow) uint16_t[count]);
			if (!p) return false;
			memcpy(p.get(), from, count * 2u);
			n = count;
			return true;
		}
		const uint16_t *data() const { return p.get(); }
		uint32_t size() const { return n; }
	};
	struct Rec { Entry e; Words palette, texture; };
	std::vector<Rec> recs_;
	bool overflow_ = false;
};

// Whether a write to this path can change what the pack holds (themePack.h
// rule 2): a file under any theme folder (/_nds/TWiLightMenu/<style>menu/themes/)
// or the colour tables (/_nds/colorLut/). Case does not matter (FAT; the
// listing cache hands its hooks lower-cased paths); the device prefix
// ("sd:", "fat:") is ignored.
inline bool pathAffectsPack(const char *path)
{
	if (!path)
		return true;                              // a path nobody could resolve: it may be one of them
	const char *p = strchr(path, ':');
	p = p ? p + 1 : path;
	auto startsWith = [](const char *s, const char *prefix) {
		for (; *prefix; ++s, ++prefix)
			if (!*s || (*s | 0x20) != (*prefix | 0x20))
				return false;
		return true;
	};
	if (startsWith(p, "/_nds/colorlut/"))
		return true;
	if (!startsWith(p, "/_nds/twilightmenu/"))
		return false;
	for (const char *q = p + 19; *q; ++q)          // "<style>menu/themes/" anywhere below it
		if (startsWith(q, "menu/themes/"))
			return true;
	return false;
}

// Where a pack's bytes come from: its file on the card, or (Home, ABI 2.3)
// the copy the loader put in the arena at game boot.
struct Source {
	virtual ~Source() {}
	virtual bool read(uint32_t offset, void *dst, uint32_t bytes) = 0;
	virtual uint32_t size() const = 0;
};
struct FileSource : Source {
	FILE *f = nullptr;
	uint32_t bytes = 0;
	explicit FileSource(FILE *file) : f(file)
	{
		if (f && fseek(f, 0, SEEK_END) == 0) {
			const long n = ftell(f);
			bytes = n > 0 ? (uint32_t)n : 0u;
		}
	}
	bool read(uint32_t offset, void *dst, uint32_t n) override
	{
		return f && fseek(f, (long)offset, SEEK_SET) == 0 && (n == 0 || fread(dst, 1, n, f) == n);
	}
	uint32_t size() const override { return bytes; }
};
struct MemorySource : Source {
	const uint8_t *p = nullptr;
	uint32_t bytes = 0;
	MemorySource(const void *data, uint32_t n) : p((const uint8_t *)data), bytes(n) {}
	bool read(uint32_t offset, void *dst, uint32_t n) override
	{
		if (offset > bytes || n > bytes - offset)
			return false;
		if (n)
			memcpy(dst, p + offset, n);
		return true;
	}
	uint32_t size() const override { return bytes; }
};

// Only the header, to learn whether the pack is this one.
inline bool readHeader(Source &src, Header &h)
{
	if (!src.read(0, &h, sizeof h))
		return false;
	return h.magic == kMagic && h.version == kVersion && h.count <= kMaxEntries &&
		h.tableBytes == h.count * sizeof(Entry);
}
inline bool readHeader(FILE *f, Header &h)
{
	FileSource src(f);
	return readHeader(src, h);
}

// Home's side: the pack's entries, taken in the order they are asked for.
class Reader {
public:
	// Reads and checks the header and the table (its hash, and every offset
	// exactly where layout() puts it, the pack exactly that long). False: do
	// not use the pack at all.
	bool open(Source &src, uint64_t key)
	{
		src_ = nullptr;
		table_.clear();
		used_.clear();
		cursor_ = 0;
		if (!readHeader(src, h_) || h_.key != key)
			return false;
		table_.resize(h_.count);
		if (h_.count && !src.read(sizeof(Header), table_.data(), h_.count * sizeof(Entry)))
			return false;
		if (tableHash(table_) != h_.content)
			return false;
		for (const Entry &e : table_)
			if (e.paletteWords > 256u || e.textureWords > kMaxWords)
				return false;
		std::vector<Entry> placed = table_;
		const uint32_t end = layout(placed);
		for (size_t i = 0; i < placed.size(); ++i)
			if (placed[i].paletteOffset != table_[i].paletteOffset || placed[i].textureOffset != table_[i].textureOffset)
				return false;
		if (end != src.size() || end - (uint32_t)(sizeof(Header) + h_.tableBytes) != h_.payloadBytes)
			return false;
		used_.assign(h_.count, 0);
		src_ = &src;
		return true;
	}
	bool isOpen() const { return src_ != nullptr; }

	// The next unused entry made from these paths (a path loaded twice gives
	// its entries in order), or null.
	const Entry *next(uint64_t path)
	{
		if (!src_)
			return nullptr;
		for (size_t i = cursor_; i < table_.size(); ++i)
			if (!used_[i] && table_[i].path == path) {
				used_[i] = 1;
				cursor_ = i + 1 < table_.size() ? i + 1 : 0;
				return &table_[i];
			}
		for (size_t i = 0; i < cursor_ && i < table_.size(); ++i)
			if (!used_[i] && table_[i].path == path) {
				used_[i] = 1;
				cursor_ = i + 1;
				return &table_[i];
			}
		return nullptr;
	}

	// Reads the entry's bytes into the caller's buffers (paletteWords and
	// textureWords u16s) and checks them.
	bool read(const Entry &e, uint16_t *palette, uint16_t *texture)
	{
		if (!src_)
			return false;
		if (e.paletteWords && !src_->read(e.paletteOffset, palette, e.paletteWords * 2u))
			return false;
		if (e.textureWords && !src_->read(e.textureOffset, texture, e.textureWords * 2u))
			return false;
		return entryHash(e, palette, texture) == e.hash;
	}
	void close() { src_ = nullptr; }
	const Header &header() const { return h_; }

private:
	Source *src_ = nullptr;
	Header h_{};
	std::vector<Entry> table_;
	std::vector<uint8_t> used_;
	size_t cursor_ = 0;
};

// ---- the same file, packed ----------------------------------------------------------------------------------------
// The loader has room for 654 KiB behind Home's image; a theme's pack is more, so Home had to read all of it from the
// card at every start. Packed (LZ4 blocks, which the menu's previews use already) it is a quarter: there is room again,
// and from the card it takes a quarter of the time. What it holds is the pack above, byte for byte: everything that
// checks that stays as it is.
//   PackedHeader, Piece[pieces], the pieces, each at the next 4-byte boundary.
// A big texture is a piece of its own and comes out straight into its buffer. The sum covers the file as it lies on
// the card and is checked before anything is unpacked: a game can have written into the loader's copy.
constexpr uint32_t kPackedMagic = 0x315A5054u;   // "TPZ1"
constexpr uint32_t kPieceBytes = 32768u;         // what lies between the big textures: at most so much at once
constexpr uint32_t kMaxPieces = 2u * kMaxEntries + 64u;
// One place is remembered for each row, and where nothing comes again the steps grow: a new theme waits for this before its
// first picture. With eight places the files were an eighth smaller, for about four times the work (reckoned, 18 themes).
constexpr uint32_t kSeenRows = 4096u, kSeenWays = 1u;

struct PackedHeader {
	uint32_t magic, fileBytes, rawBytes, pieces;
	uint32_t count, stamp;                       // count, stamp, key, content: the pack's own (Header)
	uint64_t key, content;
	uint64_t sum;                                // of the whole file, this word as 0
};
struct Piece {
	uint32_t raw, packed;                        // bytes; the same: it lies there as it is
};
static_assert(sizeof(PackedHeader) == 48 && sizeof(Piece) == 8, "ThemePack packed layout");
typedef bool (*Unpack)(const uint8_t *src, uint32_t srcBytes, uint8_t *dst, uint32_t dstBytes);   // exactly dstBytes, or false; never beyond

inline std::vector<Piece> piecesOf(const std::vector<Entry> &placed, uint32_t end)
{
	std::vector<Piece> p;
	uint32_t at = 0;
	auto upTo = [&](uint32_t to) {
		for (; at < to; at += p.back().raw)
			p.push_back({to - at < kPieceBytes ? to - at : kPieceBytes, 0});
	};
	for (const Entry &e : placed)
		if (e.textureWords * 2u >= kBigBytes) {
			upTo(e.textureOffset);
			p.push_back({e.textureWords * 2u, 0});
			at += e.textureWords * 2u;
		}
	upTo(end);
	return p;
}

// One LZ4 block; 0: it would not be smaller than room. seen: kSeenRows * kSeenWays words.
inline uint32_t lzPack(const uint8_t *src, uint32_t n, uint8_t *dst, uint32_t room, uint32_t *seen)
{
	uint32_t at = 0, from = 0, to = 0, dry = 0;
	auto word = [src](uint32_t i) { uint32_t w; memcpy(&w, src + i, 4); return w; };
	auto more = [&](uint32_t v) { for (; v >= 255u; v -= 255u) dst[to++] = 255; dst[to++] = (uint8_t)v; };
	auto put = [&](uint32_t match, uint32_t back) {
		const uint32_t plain = at - from, m = match ? match - 4u : 0u;
		if (to + plain + plain / 255u + m / 255u + 5u > room)
			return false;
		dst[to++] = (uint8_t)((plain < 15u ? plain : 15u) << 4 | (m < 15u ? m : 15u));
		if (plain >= 15u) more(plain - 15u);
		memcpy(dst + to, src + from, plain);
		to += plain;
		if (match) {
			dst[to++] = (uint8_t)back;
			dst[to++] = (uint8_t)(back >> 8);
			if (m >= 15u) more(m - 15u);
		}
		return true;
	};
	memset(seen, 0, kSeenRows * kSeenWays * sizeof *seen);
	while (at + 12u < n) {                           // the format's rule: the last match begins 12 bytes before the end, the last 5 are plain
		const uint32_t w = word(at);
		uint32_t *const row = seen + (w * 2654435761u >> 20) * kSeenWays, best = 0, back = 0;
		for (uint32_t k = 0; k < kSeenWays && row[k]; ++k) {
			const uint32_t was = row[k] - 1u;
			if (at - was > 65535u || word(was) != w)
				continue;
			uint32_t len = 4;
			while (at + len < n - 5u && src[was + len] == src[at + len])
				++len;
			if (len > best)
				best = len, back = at - was;
		}
		for (uint32_t k = kSeenWays - 1u; k; --k)
			row[k] = row[k - 1];
		row[0] = at + 1u;
		if (!best) {
			at += 1u + (dry++ >> 5);
			continue;
		}
		dry = 0;
		if (!put(best, back))
			return 0;
		at += best;
		from = at;
	}
	at = n;
	return put(0, 0) && to < n ? to : 0;
}

inline bool Recorder::writePacked(FILE *f, uint64_t key, uint32_t stamp) const
{
	uint32_t end = 0;
	const std::vector<Entry> t = table(&end);
	std::vector<Piece> pieces = piecesOf(t, end);
	uint32_t most = kPieceBytes;
	for (const Piece &p : pieces)
		most = p.raw > most ? p.raw : most;
	if (pieces.size() > kMaxPieces)
		return false;
	uint32_t *const seen = new (std::nothrow) uint32_t[kSeenRows * kSeenWays];
	uint8_t *const part = new (std::nothrow) uint8_t[kPieceBytes], *const packed = new (std::nothrow) uint8_t[most + 4u];
	PackedHeader h;
	memset(&h, 0, sizeof h);
	const uint32_t tableBytes = (uint32_t)(pieces.size() * sizeof(Piece));
	uint32_t at = (uint32_t)sizeof h + tableBytes, now = 0, have = 0;
	Sum body;                                        // over the pieces; the header and the table come after them, known last
	bool ok = seen && part && packed && fwrite(&h, sizeof h, 1, f) == 1 && (!tableBytes || fwrite(pieces.data(), tableBytes, 1, f) == 1);
	auto done = [&](const uint8_t *raw) {
		Piece &p = pieces[now++];
		p.packed = lzPack(raw, p.raw, packed, p.raw, seen);
		if (!p.packed)
			memcpy(packed, raw, p.packed = p.raw);
		uint32_t n = p.packed;
		while (n & 3u)
			packed[n++] = 0;
		at += n;
		body.bytes(packed, n);                       // whole words from a word's address, as the reader adds them
		have = 0;
		return fwrite(packed, 1, n, f) == n;
	};
	ok = ok && each(key, stamp, [&](const void *data, uint32_t bytes) {
		const uint8_t *d = (const uint8_t *)data;
		while (bytes) {
			if (now >= pieces.size())
				return false;
			const uint32_t want = pieces[now].raw - have, n = bytes < want ? bytes : want;
			if (!have && n == want) {                // a whole piece as it lies
				if (!done(d))
					return false;
			} else {
				if (have + n > kPieceBytes)
					return false;
				memcpy(part + have, d, n);
				have += n;
				if (n == want && !done(part))
					return false;
			}
			d += n;
			bytes -= n;
		}
		return true;
	}) && now == pieces.size();
	h.magic = kPackedMagic;
	h.fileBytes = at;
	h.rawBytes = end;
	h.pieces = (uint32_t)pieces.size();
	h.count = (uint32_t)t.size();
	h.stamp = stamp;
	h.key = key;
	h.content = tableHash(t);
	Sum s;
	s.bytes(&h, sizeof h);
	s.bytes(pieces.data(), tableBytes);
	h.sum = s.value() ^ (body.value() << 1 | body.value() >> 63);
	ok = ok && fseek(f, 0, SEEK_SET) == 0 && fwrite(&h, sizeof h, 1, f) == 1 && (!tableBytes || fwrite(pieces.data(), tableBytes, 1, f) == 1);
	delete[] seen;
	delete[] part;
	delete[] packed;
	return ok;
}

// The pack out of a packed file that lies in memory whole (4-byte aligned).
class PackedSource : public Source {
public:
	PackedSource(const void *data, uint32_t bytes, Unpack unpack) : p_((const uint8_t *)data), bytes_(bytes), unpack_(unpack) {}
	~PackedSource() { delete[] part_; }
	PackedSource(const PackedSource &) = delete;
	PackedSource &operator=(const PackedSource &) = delete;
	static bool is(const void *data, uint32_t bytes) { uint32_t m = 0; if (bytes >= sizeof(PackedHeader)) memcpy(&m, data, 4); return m == kPackedMagic; }
	bool open()
	{
		if (!is(p_, bytes_) || ((uintptr_t)p_ & 3))
			return false;
		memcpy(&h_, p_, sizeof h_);
		if (h_.fileBytes != bytes_ || h_.pieces > kMaxPieces || sizeof h_ + h_.pieces * sizeof(Piece) > bytes_)
			return false;
		const uint32_t tableBytes = h_.pieces * (uint32_t)sizeof(Piece), start = (uint32_t)sizeof h_ + tableBytes;
		PackedHeader h = h_;
		h.sum = 0;
		Sum s, body;
		s.bytes(&h, sizeof h);
		s.bytes(p_ + sizeof h_, tableBytes);
		body.bytes(p_ + start, bytes_ - start);
		if (h_.sum != (s.value() ^ (body.value() << 1 | body.value() >> 63)))
			return false;
		table_ = (const Piece *)(p_ + sizeof h_);
		uint32_t at = start, raw = 0;
		for (uint32_t i = 0; i < h_.pieces; ++i) {
			const uint32_t room = bytes_ - at, n = (table_[i].packed + 3u) & ~3u;
			if (!table_[i].raw || table_[i].packed > table_[i].raw || n > room || table_[i].raw > h_.rawBytes - raw)
				return false;
			at += n;
			raw += table_[i].raw;
		}
		if (at != bytes_ || raw != h_.rawBytes)
			return false;
		start_ = start;
		rewind();
		return (part_ = new (std::nothrow) uint8_t[kPieceBytes]) != nullptr;
	}
	bool read(uint32_t offset, void *dst, uint32_t n) override
	{
		uint8_t *to = (uint8_t *)dst;
		if (!part_ || offset > h_.rawBytes || n > h_.rawBytes - offset)
			return false;
		if (offset < raw_)
			rewind();
		while (n) {
			while (offset - raw_ >= table_[now_].raw) {
				raw_ += table_[now_].raw;
				at_ += (table_[now_].packed + 3u) & ~3u;
				++now_;
			}
			const uint32_t in = offset - raw_, left = table_[now_].raw - in, m = n < left ? n : left;
			if (m == table_[now_].raw) {
				if (!out(to))
					return false;
			} else {
				if (held_ != now_ + 1u) {
					held_ = 0;
					if (table_[now_].raw > kPieceBytes || !out(part_))
						return false;
					held_ = now_ + 1u;
				}
				memcpy(to, part_ + in, m);
			}
			offset += m;
			to += m;
			n -= m;
		}
		return true;
	}
	uint32_t size() const override { return h_.rawBytes; }

private:
	void rewind() { now_ = raw_ = 0; at_ = start_; }
	bool out(uint8_t *to) const
	{
		const Piece &p = table_[now_];
		if (p.packed == p.raw) {
			memcpy(to, p_ + at_, p.raw);
			return true;
		}
		return unpack_(p_ + at_, p.packed, to, p.raw);
	}
	const uint8_t *p_;
	uint32_t bytes_;
	Unpack unpack_;
	PackedHeader h_{};
	const Piece *table_ = nullptr;
	uint8_t *part_ = nullptr;                    // the piece that several small ones come out of
	uint32_t start_ = 0, now_ = 0, raw_ = 0, at_ = 0, held_ = 0;   // the piece at hand: which, where in the pack, where in the file; which one part_ holds, + 1
};

// What a file on the card holds, packed or not, without reading more than its first 48 bytes: key, content and count of h.
inline bool peek(FILE *f, Header &h, uint32_t *packedBytes)
{
	FileSource src(f);
	PackedHeader z;
	*packedBytes = 0;
	if (!src.read(0, &z, sizeof z))
		return false;
	if (z.magic != kPackedMagic)
		return readHeader(src, h);
	if (z.fileBytes != src.size() || z.count > kMaxEntries)
		return false;
	memset(&h, 0, sizeof h);
	h.count = z.count;
	h.stamp = z.stamp;
	h.key = z.key;
	h.content = z.content;
	*packedBytes = z.fileBytes;
	return true;
}

} // namespace ThemePack

#endif
