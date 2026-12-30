#pragma once
// The box a program brings along. Its maker puts a folder "gamebox" among the program's own files (the NitroFS of the .nds):
//   gamebox/front.png   back.png   512 x 460        gamebox/spine.png   64 x 460, read from the top down
//   gamebox/label.png   416 x 416, the sticker on the game card
//   gamebox/manual.bin  its manual, one booklet in one file (Booklet, below)
//   gamebox/box.bin     front, back and spine once more, finished (Finished, below): only to be read, so the box stands as soon as any game's
//   gamebox/en/...      the same names again, in English, for a program whose own box is in another language
// Any of them may be missing. Other sizes are taken too, up to 1024 dots a side; another shape is shown whole, with margins.
// Here: finding them, and bringing a picture to the size of a case's face line by line. No allocation, no libnds, for the desk checks.
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace NavOwnBox {
enum Part : uint8_t { Front, Back, Spine, Label, Manual, Box, Parts };
constexpr const char *Names[Parts] = {"front.png", "back.png", "spine.png", "label.png", "manual.bin", "box.bin"};
constexpr const char *Folder = "gamebox", *EnglishFolder = "en";
constexpr uint32_t LargestFile = 1024 * 1024;   // a picture above that is as if it were not there
constexpr uint32_t LargestManual = 128 * 1024 * 1024;   // the most pages there can be, each as large as they come
struct Where { uint32_t at = 0, size = 0; explicit operator bool() const { return size != 0; } };
struct Found {
	Where own[Parts], english[Parts];
	bool any() const { for (int i = 0; i < Parts; ++i) if (own[i] || english[i]) return true; return false; }
	// The box is one piece: its three sides come from one language. A box has a front at least; a back or a spine without one is no box.
	const Where *sides(bool inEnglish) const { return english[Front] && (inEnglish || !own[Front]) ? english : own[Front] ? own : nullptr; }
	// The label and the manual each go by themselves: in English, or as they are where there is no English one.
	const Where &one(Part part, bool inEnglish) const { const Where &a = (inEnglish ? english : own)[part]; return a ? a : (inEnglish ? own : english)[part]; }
};

// A manual in one file, gamebox/manual.bin, made on the maker's computer. Every place counts from its own beginning, so it can lie anywhere in a larger file.
//   0 "TWMB"  4 version 1  5 zero  6 pages, 1 to 254 (16 bits)  8 its length  12 where its covers lie  16 zeros up to 32
//  32 where each page begins, and where the last one ends: 32 bits each, pages + 1
//  the covers as they lie in the case, front, then back: 128 x 128 dots each, 16 bits a dot, 0x8000 | blue << 10 | green << 5 | red
//  the pages, one behind the other: each is a page file as source/manualPack.h describes it, with zeros for its game code
struct Booklet {
	static constexpr int Head = 32, MostPages = 254, Covers = 128 * 128 * 2 * 2;
	int pages = 0; uint32_t covers = 0, size = 0;
	static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
	bool head(const uint8_t *h, uint32_t length) {
		pages = 0; size = length;
		const int n = h[6] | h[7] << 8; const uint32_t table = Head + (n + 1) * 4;
		if (memcmp(h, "TWMB\1", 5) || n < 1 || n > MostPages || u32(h + 8) != length) return false;
		covers = u32(h + 12);
		if (covers < table || covers > length || length - covers < uint32_t(Covers)) return false;
		pages = n; return true;
	}
	static uint32_t entry(int page) { return Head + page * 4; }   // of the table: this page's beginning, the next four bytes its end
	Where page(const uint8_t *two) const {
		const uint32_t from = u32(two), to = u32(two + 4);
		return from >= uint32_t(Head) + (pages + 1) * 4 && from < to && to <= size ? Where{from, to - from} : Where{};
	}
};

// Reads `size` bytes at `at` of the program's file. False: they are not there.
using Read = bool (*)(void *of, uint32_t at, void *to, uint32_t size);

// The box made on the maker's computer out of the three pictures beside it, as Fit below makes them. It counts only as long as those are the ones it was made from.
//   0 "TWBX"  4 version 1  5 the sides that have a picture: 1 front, 2 back, 4 spine  6 zeros
//   8 of front, back, spine: the length of its file, and the four bytes sixteen before that file's end (the check sum of its last piece); zeros for a side without a picture
// 512 the front, 128 x 128 dots, the back as large, the spine, 16 x 128: 16 bits a dot, as the covers of a booklet
struct Finished {
	static constexpr uint32_t Head = 32, Pixels = 512, Bytes = (2 * 128 + 16) * 128 * 2, Size = Pixels + Bytes;
	// `sides`: the pictures of the same folder. -> the sides that have one; 0: it is not theirs.
	static int of(Read read, void *file, const Where &box, const Where *sides) {
		uint8_t h[Head];
		if (box.size != Size || !read(file, box.at, h, Head) || memcmp(h, "TWBX\1", 5) || h[5] > 7) return 0;
		for (int i = 0; i < 3; ++i) {
			uint8_t sum[4] = {}; const Where &s = sides[i];
			if (s && (s.size < 16 || !read(file, s.at + s.size - 16, sum, 4))) return 0;
			if (Booklet::u32(h + 8 + i * 8) != s.size || memcmp(h + 12 + i * 8, sum, 4) || bool(h[5] & 1 << i) != bool(s)) return 0;
		}
		return h[5];
	}
};

// The file table of a .nds. Every number in it is checked against the file's length: a broken or hostile one finds nothing.
class Program {
public:
	Program(Read r, void *o, uint32_t length) : read(r), of(o), all(length) {}
	bool open() {
		uint32_t h[4];
		if (all < 0x200 || !read(of, 0x40, h, 16)) return false;
		names = h[0]; namesSize = h[1]; files = h[2]; filesSize = h[3];
		return names >= 0x200 && files >= 0x200 && namesSize >= 8 && filesSize >= 8 && within(names, namesSize) && within(files, filesSize);
	}
	Found look() {
		Found found;
		int folder = 0, english = 0;
		const char *const want[] = {Folder};
		if (!list(0, want, 1, nullptr, &folder) || !folder) return found;
		const char *const en[] = {EnglishFolder};
		if (!list(folder, en, 1, found.own, &english) || !english) return found;
		list(english, nullptr, 0, found.english, nullptr);
		return found;
	}
private:
	Read read; void *of; uint32_t all, names = 0, namesSize = 0, files = 0, filesSize = 0;
	uint8_t kept[512]; uint32_t keptAt = 0; int keptSize = 0;
	bool within(uint32_t at, uint32_t size) const { return at <= all && size <= all - at; }
	int byte(uint32_t at) {   // of the names; -1: past their end
		if (at >= namesSize) return -1;
		if (at < keptAt || at >= keptAt + keptSize) {
			keptAt = at; keptSize = std::min<uint32_t>(sizeof(kept), namesSize - at);
			if (!read(of, names + at, kept, keptSize)) { keptSize = 0; return -1; }
		}
		return kept[at - keptAt];
	}
	static bool same(const char *a, const char *b) {   // capitals do not matter: makers' computers differ about them
		for (; *a && *b; ++a, ++b) if ((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != *b) return false;
		return *a == *b;
	}
	// One folder's list: the files of `Names` go to `parts`, the id of a folder called wanted[0] to `folder`.
	bool list(int id, const char *const *wanted, int count, Where *parts, int *folder) {
		uint8_t head[8];
		for (int i = 0; i < 8; ++i) { const int c = byte(id * 8 + i); if (c < 0) return false; head[i] = c; }
		uint32_t at = head[0] | head[1] << 8 | head[2] << 16 | (uint32_t)head[3] << 24;
		uint32_t file = head[4] | head[5] << 8;
		for (;;) {
			const int kind = byte(at++);
			if (kind < 0 || kind == 0x80) return false;
			if (!kind) return true;
			const int length = kind & 127;
			char name[128];
			for (int i = 0; i < length; ++i) { const int c = byte(at++); if (c < 0) return false; name[i] = c; }
			name[length] = 0;
			if (kind & 128) {
				const int low = byte(at++), high = byte(at++);
				if (high < 0) return false;
				for (int i = 0; i < count; ++i) if (same(name, wanted[i])) *folder = (high << 8 | low) & 0xFFF;
				continue;
			}
			if (parts) for (int i = 0; i < Parts; ++i) if (same(name, Names[i])) parts[i] = whereIs(file, i == Manual ? LargestManual : LargestFile);
			++file;
		}
	}
	Where whereIs(uint32_t file, uint32_t most) {
		uint32_t span[2];
		if (file * 8 + 8 > filesSize || !read(of, files + file * 8, span, 8) || span[1] <= span[0]) return {};
		const uint32_t size = span[1] - span[0];
		return size <= most && within(span[0], size) ? Where{span[0], size} : Where{};
	}
};

// A picture brought to `wide` x `tall` texels, each the mean of the dots it covers. shapeW : shapeH is the shape those texels have on the
// case (a face's 128 x 128 are seen as 128 x 115); a picture of another shape is shown whole, with margins in the colour of its own rim.
// Lines go in from the top down; texels come out as line() completes them.
class Fit {
public:
	static constexpr int Widest = 128;
	bool begin(int w, int h, int wide, int tall, int shapeW, int shapeH, uint16_t *pixels, int across = 0) {
		if (w < 1 || h < 1 || w > 1024 || h > 1024 || wide > Widest) return false;
		width = w; height = h; W = wide; H = tall; out = pixels; stride = across ? across : wide;
		inW = W; inH = H;
		// Up to a thirtieth beside the shape is filled: nobody sees it, and a hair of margin would be seen.
		const int a = w * shapeH, b = h * shapeW;
		if (a > b + b / 30) inH = std::max(1, (H * b + a / 2) / a); else if (b > a + a / 30) inW = std::max(1, (W * a + b / 2) / b);
		left = (W - inW) / 2; top = (H - inH) / 2;
		dots = width % inW ? 0 : width / inW; each = (65536u * 256u + width / 2) / width; turned = 0xFFFFFFFFu / (height * 16);
		y = made = 0; memset(sum, 0, sizeof(sum)); memset(rim, 0, sizeof(rim)); rims = 0;
		return true;
	}
	// Red, green, blue for each dot.
	void line(const uint8_t *rgb) {
		edge([rgb](int u) { const uint8_t *c = rgb + u * 3; return uint32_t(c[0] | c[1] << 10 | c[2] << 20); });
		if (!dots) { across(rgb); down(); return; }
		const int k = dots; texels([&rgb, k](uint32_t *c) { uint32_t r = 0, g = 0, b = 0; for (const uint8_t *const to = rgb + k * 3; rgb < to; rgb += 3) { r += rgb[0]; g += rgb[1]; b += rgb[2]; } c[0] = r; c[1] = g; c[2] = b; });
	}
	// One number for each dot, and what colours they are, 10 bits each (NavPng::Reader::packed). Only where a texel covers whole dots: even().
	bool even() const { return dots; }
	void line(const uint8_t *numbers, const uint32_t *colours) {
		edge([=](int u) { return colours[numbers[u]]; });
		const int k = dots; texels([&numbers, colours, k](uint32_t *c) {
			uint32_t r = 0, g = 0, b = 0;
			for (int left = k; left > 0;) { uint32_t four = 0; for (int i = left < 4 ? left : 4; i--; --left) four += colours[*numbers++]; r += four & 1023; g += four >> 10 & 1023; b += four >> 20; }
			c[0] = r; c[1] = g; c[2] = b;
		});
	}
	// After the last line: the margins.
	bool end() {
		if (made != inH) return false;
		if (!margins()) return true;
		const uint32_t n = std::max<uint32_t>(1, rims);
		for (int v = 0; v < H; ++v) for (int u = 0; u < W; ++u)
			if (v < top || v >= top + inH || u < left || u >= left + inW) out[v * stride + u] = texel(rim[0] * 16 / n, rim[1] * 16 / n, rim[2] * 16 / n, u, v);
		return true;
	}
	bool margins() const { return inW < W || inH < H; }
	uint16_t around() const { const uint32_t n = std::max<uint32_t>(1, rims); return 0x8000 | rim[0] / n >> 3 | rim[1] / n >> 3 << 5 | rim[2] / n >> 3 << 10; }   // its rim's mean colour
private:
	int width, height, W, H, inW, inH, left, top, stride, y, made; uint16_t *out;
	uint32_t sum[Widest * 3], row[Widest * 3], rim[3], rims; int dots; uint32_t each, turned;   // dots: how many a texel covers, 0: not whole ones; each: a dot's share, in 1/16777216
	// Measured in 1/height of a texel down and 1/width across: whole numbers, so nothing is lost and no texel comes twice.
	void across(const uint8_t *rgb) {   // row: the mean across, times 256
		memset(row, 0, sizeof(uint32_t) * inW * 3);
		int ends = width; uint32_t *to = row;
		for (int u = 0; u < width; ++u, rgb += 3) {
			int from = u * inW; const int last = from + inW;
			while (from < last) {
				const int n = std::min(last, ends) - from;
				to[0] += rgb[0] * n; to[1] += rgb[1] * n; to[2] += rgb[2] * n;
				from += n;
				if (from == ends) { ends += width; to += 3; }
			}
		}
		for (int i = 0; i < inW * 3; ++i) row[i] = row[i] * each >> 16;   // (255 whole shares fit into 32 bits)
	}
	// The same where a texel covers whole dots: next() adds up one texel's. Most lines lie within one row of texels, and go to its sum at once.
	template <class Next> void texels(Next next) {
		const uint32_t share = each * inW; const bool within = (y + 1) * inH < (made + 1) * height;
		uint32_t c[3], *to = within ? sum : row;
		for (int u = inW; u--; to += 3) {
			next(c);
			if (within) { to[0] += (c[0] * share >> 16) * inH; to[1] += (c[1] * share >> 16) * inH; to[2] += (c[2] * share >> 16) * inH; }
			else { to[0] = c[0] * share >> 16; to[1] = c[1] * share >> 16; to[2] = c[2] * share >> 16; }
		}
		if (within) ++y; else down();
	}
	void down() {
		int from = y * inH; const int to = from + inH;
		while (from < to) {
			const int ends = (made + 1) * height, n = std::min(to, ends) - from;
			for (int i = 0; i < inW * 3; ++i) sum[i] += row[i] * n;
			from += n;
			if (from == ends) { put(); ++made; memset(sum, 0, sizeof(uint32_t) * inW * 3); }
		}
		++y;
	}
	uint32_t mean(uint32_t s) const { const uint32_t n = height * 16; uint32_t q = uint64_t(s) * turned >> 32; while (s - q * n >= n) ++q; return q; }   // s / n: the console has no quick division
	void put() {
		uint16_t *to = out + (top + made) * stride + left;
		for (int u = 0; u < inW; ++u) { const uint32_t *s = sum + u * 3; to[u] = texel(mean(s[0]), mean(s[1]), mean(s[2]), u, top + made); }
	}
	template <class At> void edge(At at) {
		if (!y || y == height - 1) for (int u = 0; u < width; u += std::max(1, width / 64)) add(at(u));
		else { add(at(0)); add(at(width - 1)); }
	}
	void add(uint32_t c) { rim[0] += c & 1023; rim[1] += c >> 10 & 1023; rim[2] += c >> 20; ++rims; }
public:
	// 0 to 255 times 16 -> 15 bits, the rest spread over four by four texels.
	static uint16_t texel(uint32_t r, uint32_t g, uint32_t b, int u, int v) {
		static constexpr uint8_t Spread[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
		const uint32_t n = Spread[(v & 3) * 4 + (u & 3)] * 255 + 127;
		const auto q = [n](uint32_t c) { return std::min<uint32_t>(31, (c * 31 + n) / (255 * 16)); };
		return 0x8000 | q(r) | q(g) << 5 | q(b) << 10;
	}
};

// A picture as large as it is, or half as large, each dot then the mean of four: for looking at it closely.
class Whole {
public:
	static int side(int dots, bool half) { return half ? std::max(1, dots >> 1) : dots; }
	void begin(int w, int h, bool half_, uint16_t *pixels) { width = w; half = half_; W = side(w, half); H = side(h, half); out = pixels; y = 0; memset(sum, 0, sizeof(sum)); }
	void line(const uint8_t *rgb) {
		if (!half) { uint16_t *to = out + y * W; for (int x = 0; x < W; ++x, rgb += 3) to[x] = Fit::texel(rgb[0] * 16, rgb[1] * 16, rgb[2] * 16, x, y); ++y; return; }
		const int v = y++ >> 1;
		for (int x = 0; x < W * 3; x += 3, rgb += 6) for (int k = 0; k < 3; ++k) sum[x + k] += (rgb[k] + rgb[k + (width > 1 ? 3 : 0)]) * 4;
		if (!(y & 1)) {   // (an odd last line stays out)
			uint16_t *to = out + v * W; for (int x = 0; x < W; ++x) to[x] = Fit::texel(sum[x * 3], sum[x * 3 + 1], sum[x * 3 + 2], x, v);
			memset(sum, 0, sizeof(sum));
		}
	}
private:
	int width, W, H, y; bool half; uint16_t *out; uint16_t sum[512 * 3];
};
}
