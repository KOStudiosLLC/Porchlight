#pragma once
// A PNG read line by line: 60 KB in all, however large the picture is. (lodepng, which the covers use, wants the file, all of it unpacked and the
// finished picture at once: 1.7 MB for a cover of 512 x 460.) Any depth and colour type, 8 bits a colour at the end, what is see-through on white;
// not interlaced. Its file is compiled as ARM code throughout (-marm): with single functions marked so the compiler (16.1) breaks down. No allocation, no libnds: the desk checks and the check program's own test read with the same code.
#include <cstdint>
#include <cstring>

namespace NavPng {
constexpr int Most = 1024;   // dots a side

// Unpacks deflate as it is asked for bytes. Input comes through `more`: fills the buffer, returns how many bytes there are (0: no more).
struct Inflate {
	using More = int (*)(void *of, uint8_t *to, int most);
	static constexpr int Window = 32768, InputBytes = 4096, Bits = 10;
	struct Code { uint16_t fast[1 << Bits]; uint16_t count[16]; uint16_t symbol[288]; };   // fast: symbol << 4 | length; 0: longer than Bits
	uint8_t window[Window], input[InputBytes];
	Code letters, places;
	More more = nullptr; void *of = nullptr;
	uint32_t hold = 0; int held = 0, at = 0, there = 0, w = 0, left = 0, back = 0;
	enum { Head, Stored, Packed, Over, Bad } state = Head;
	int beyond = 0;                      // zeros handed out after the last byte: a whole file never needs more than a few
	static constexpr int Blocks = 256;   // so many may begin in one read() at the most: a block may be empty, and each costs its tables
	int blocks = 0;                      // still allowed; every read() earns some, by its bytes: programs that pack a picture begin one in 128 bytes at the very most, or two a line
	bool last = false, dry = false;

	void begin(More m, void *o) { more = m; of = o; hold = 0; held = at = there = w = left = back = 0; beyond = 0; blocks = Blocks; state = Head; last = dry = false; }
	int byte() {
		if (at == there) { there = more(of, input, InputBytes); at = 0; if (there <= 0) { there = 0; dry = true; ++beyond; return 0; } }
		return input[at++];
	}
	void need(int n) { while (held < n) { hold |= uint32_t(byte()) << held; held += 8; } }
	int bits(int n) { need(n); const int v = hold & ((1u << n) - 1); hold >>= n; held -= n; return v; }
	static bool build(Code &c, const uint8_t *lengths, int n) {
		memset(&c, 0, sizeof(c)); uint16_t first[16], next[16]; int over = 1;
		for (int i = 0; i < n; ++i) ++c.count[lengths[i]];
		c.count[0] = 0; first[1] = 0; next[1] = 0;
		for (int l = 1; l < 16; ++l) { over = over * 2 - c.count[l]; if (over < 0) return false; if (l < 15) { first[l + 1] = first[l] + c.count[l]; next[l + 1] = (next[l] + c.count[l]) << 1; } }
		for (int i = 0; i < n; ++i) if (const int l = lengths[i]) {
			c.symbol[first[l]++] = i;
			unsigned code = next[l]++;
			if (l > Bits) continue;
			unsigned turned = 0; for (int b = 0; b < l; ++b) turned |= (code >> b & 1) << (l - 1 - b);
			for (unsigned k = turned; k < 1u << Bits; k += 1u << l) c.fast[k] = i << 4 | l;
		}
		return true;
	}
	int slow(const Code &c) {   // bit by bit, for the few long codes
		int code = 0, first = 0, index = 0;
		for (int l = 1; l < 16; ++l) { code |= bits(1); const int n = c.count[l]; if (code - n < first) return c.symbol[index + code - first]; index += n; first = (first + n) << 1; code <<= 1; }
		return -1;
	}
	int symbol(const Code &c) { need(15); const int f = c.fast[hold & ((1 << Bits) - 1)]; if (!f) return slow(c); hold >>= f & 15; held -= f & 15; return f >> 4; }
	bool head() {
		if (last) { state = Over; return true; }
		last = bits(1); const int kind = bits(2);
		if (kind == 0) { bits(held & 7); left = bits(16); const int again = bits(16); if ((left ^ again) != 0xFFFF) return false; state = Stored; return true; }
		if (kind == 3) return false;
		uint8_t l[320];
		if (kind == 1) { for (int i = 0; i < 288; ++i) l[i] = i < 144 || i >= 280 ? 8 : i < 256 ? 9 : 7; if (!build(letters, l, 288)) return false; memset(l, 5, 30); build(places, l, 30); }
		else {
			const int n = bits(5) + 257, d = bits(5) + 1, c = bits(4) + 4; static const uint8_t Order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
			if (n > 286 || d > 30) return false;
			uint8_t s[19] = {}; for (int i = 0; i < c; ++i) s[Order[i]] = bits(3);
			if (!build(letters, s, 19)) return false;
			for (int i = 0; i < n + d;) {
				const int v = symbol(letters); if (v < 0 || v > 18) return false;
				if (v < 16) { l[i++] = v; continue; }
				int with = 0, times;
				if (v == 16) { if (!i) return false; with = l[i - 1]; times = 3 + bits(2); } else times = v == 17 ? 3 + bits(3) : 11 + bits(7);
				if (i + times > n + d) return false;
				while (times--) l[i++] = with;
			}
			if (!l[256] || !build(letters, l, n) || !build(places, l + n, d)) return false;
		}
		left = 0; state = Packed; return true;
	}
	// The next n bytes, at most as many as the window holds; false: the file is broken or ends too soon.
	bool read(uint8_t *out, int n);
	// k more of what came `back` bytes before; that may be part of itself: "a" one byte back is a row of them.
	void again(int k) {
		while (k > 0) {
			const int from = (w - back) & (Window - 1), room = Window - (from > w ? from : w); int run = k < room ? k : room;
			const uint8_t *a = window + from; uint8_t *b = window + w; const bool ahead = from >= w;
			k -= run; w = (w + run) & (Window - 1);
			if (run < 12) while (run--) *b++ = *a++;
			else if (ahead) memmove(b, a, run);
			else if (back == 1) memset(b, *a, run);
			else for (int whole = back; run > 0;) { const int n = run < whole ? run : whole; memcpy(b, a, n); b += n; run -= n; whole += n; }
		}
	}
	bool dryOut() const { return beyond > 4; }
};
inline bool Inflate::read(uint8_t *out, int n) {
	static const uint16_t LengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
	static const uint8_t LengthMore[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
	static const uint16_t PlaceBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
	// Everything goes into the window alone, and out of it at the end in one go: the console's memory takes a byte as long as a word.
	const int start = w, all = n;
	blocks += 2 + (n >> 6); if (blocks > Blocks) blocks = Blocks;
	while (n > 0) {
		if (state == Head) { if (--blocks < 0 || !head()) state = Bad; continue; }
		if (state == Over || state == Bad) return false;
		if (left) {   // stored bytes, or the rest of a match
			int k = left < n ? left : n; left -= k; n -= k;
			if (state == Packed) again(k);
			else { while (k--) { window[w] = bits(8); w = (w + 1) & (Window - 1); } if (dryOut()) state = Bad; }
			continue;
		}
		if (state == Stored) { state = Head; continue; }
		uint32_t h = hold; int have = held, to = w; bool stop = false; const uint8_t *in = input + at, *const end = input + there;
		while (n > 0) {   // letters in a row, without leaving the loop
			while (have < 15) {
				if (in == end) break;
				h |= uint32_t(*in++) << have; have += 8;
			}
			if (have < 15) break;
			const int f = letters.fast[h & ((1 << Bits) - 1)];
			if (f && f < 256 << 4) { h >>= f & 15; have -= f & 15; window[to] = f >> 4; to = (to + 1) & (Window - 1); --n; continue; }
			stop = true; break;
		}
		hold = h; held = have; w = to; at = in - input;
		if (!stop) { if (n > 0) { need(15); if (dryOut()) state = Bad; } continue; }   // (the next piece of the file)
		const int s = symbol(letters);
		if (s < 0) { state = Bad; continue; }
		if (s < 256) { window[w] = s; w = (w + 1) & (Window - 1); --n; continue; }
		if (s == 256) { state = Head; continue; }
		if (s > 285) { state = Bad; continue; }
		left = LengthBase[s - 257] + bits(LengthMore[s - 257]);
		const int p = symbol(places); if (p < 0 || p > 29) { state = Bad; continue; }
		const int extra = p < 4 ? 0 : (p >> 1) - 1; back = PlaceBase[p] + bits(extra);
		if (back > Window) state = Bad;
	}
	const int first = all < Window - start ? all : Window - start;
	memcpy(out, window + start, first); memcpy(out + first, window, all - first);
	return true;
}

struct Reader {
	Inflate z;
	alignas(4) uint8_t lines[2][Most * 8 + 8];   // this line and the one above
	uint32_t packed[256];             // the palette on white, 10 bits a colour: four of them can be added up in one word
	int (*file)(void *of, uint8_t *to, int most) = nullptr; void *of = nullptr;
	int width = 0, height = 0, depth = 0, kind = 0, y = 0, now = 0, bytes = 0, step = 0;
	uint32_t chunk = 0; bool ended = false;

	bool take(uint8_t *to, int n) { while (n > 0) { const int k = file(of, to, n); if (k <= 0) return false; to += k; n -= k; } return true; }
	static uint32_t big(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
	bool skip(uint32_t n) { uint8_t b[64]; while (n) { const int k = n < 64 ? n : 64; if (!take(b, k)) return false; n -= k; } return true; }
	static int pull(void *me, uint8_t *to, int most) { return static_cast<Reader *>(me)->data(to, most); }
	int data(uint8_t *to, int most) {   // the picture's packed bytes, across its pieces
		uint8_t h[12];
		while (!chunk) {
			if (ended || !take(h, 12)) return 0;   // the check sum of the piece before, then the next one's head
			if (memcmp(h + 8, "IDAT", 4)) { ended = true; return 0; }
			chunk = big(h + 4);
		}
		const int k = file(of, to, chunk < uint32_t(most) ? int(chunk) : most); if (k > 0) chunk -= k;
		return k;
	}
	// False: not a PNG, too large, interlaced, or broken before the picture begins.
	bool begin(int (*f)(void *, uint8_t *, int), void *o) {
		file = f; of = o; y = now = 0; chunk = 0; ended = false; width = height = 0;
		// Byte by byte: as words, as the compiler takes memcmp(), two of them look like places in the GBA slot, and Home's image check refuses those.
		static const uint8_t Sign[16] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
		uint8_t h[33]; if (!take(h, 33)) return false;
		for (int i = 0; i < 16; ++i) if (h[i] != Sign[i]) return false;
		const uint32_t ww = big(h + 16), hh = big(h + 20); depth = h[24]; kind = h[25];
		if (!ww || !hh || ww > uint32_t(Most) || hh > uint32_t(Most) || h[26] || h[27] || h[28]) return false;
		const int parts = kind == 0 || kind == 3 ? 1 : kind == 2 ? 3 : kind == 4 ? 2 : kind == 6 ? 4 : 0;
		if (!parts || !(depth == 8 || (depth == 16 && kind != 3) || ((depth == 1 || depth == 2 || depth == 4) && parts == 1))) return false;
		uint8_t *const palette = lines[0], *const seen = lines[1];   // until the first line is read
		memset(palette, 0, 768); memset(seen, 255, 256); bool colours = false;
		for (;;) {
			if (!take(h, 8)) return false;
			uint32_t n = big(h);
			if (!memcmp(h + 4, "IDAT", 4)) { chunk = n; break; }
			if (!memcmp(h + 4, "PLTE", 4)) { if (n > 768 || n % 3 || !take(palette, n)) return false; colours = true; }
			else if (!memcmp(h + 4, "tRNS", 4) && kind == 3) { if (n > 256 || !take(seen, n)) return false; }
			else if (!memcmp(h + 4, "IEND", 4) || !skip(n)) return false;
			if (!skip(4)) return false;
		}
		if (kind == 3 && !colours) return false;
		if (kind == 3) for (int i = 0; i < 256; ++i) { const uint8_t *c = palette + i * 3; packed[i] = over(c[0], seen[i]) | over(c[1], seen[i]) << 10 | over(c[2], seen[i]) << 20; }
		width = ww; height = hh; bytes = (width * parts * depth + 7) >> 3; step = parts * depth >> 3; if (!step) step = 1;
		memset(lines, 0, sizeof(lines)); z.begin(pull, this);
		uint8_t two[2]; if (data(two, 1) != 1 || data(two + 1, 1) != 1 || (two[0] & 15) != 8 || (two[1] & 32) || (two[0] << 8 | two[1]) % 31) return false;
		return true;
	}
	static int over(int c, int k) { return k == 255 ? c : 255 + (((c - 255) * k * 257 + 32768) >> 16); }   // on white
	// The next line as the file has it: `bytes` of them; null: broken here. It holds until the line after it.
	const uint8_t *raw();
	// The next line as red, green, blue: in `room`, or where it lies already; null: broken here.
	const uint8_t *next(uint8_t *room);
	bool line(uint8_t *rgb) { const uint8_t *const p = next(rgb); if (p && p != rgb) memcpy(rgb, p, width * 3); return p; }
	bool dots() const { return kind == 3 && depth == 8; }   // raw() is one number of a colour for each dot (packed)
};
inline const uint8_t *Reader::raw() {
	if (y >= height) return nullptr;
	uint8_t how; uint8_t *const a = lines[now], *const b = lines[now ^ 1];
	if (!z.read(&how, 1) || how > 4 || !z.read(a, bytes)) return nullptr;
	const int n = bytes, s = step;
	if (how == 1) for (int i = s; i < n; ++i) a[i] += a[i - s];
	else if (how == 2) for (int i = 0; i < n; i += 4) {   // four at a time (the lines have room for more than theirs)
		uint32_t v, u; memcpy(&v, __builtin_assume_aligned(a + i, 4), 4); memcpy(&u, __builtin_assume_aligned(b + i, 4), 4);
		v = ((v & 0x7F7F7F7F) + (u & 0x7F7F7F7F)) ^ ((v ^ u) & 0x80808080); memcpy(__builtin_assume_aligned(a + i, 4), &v, 4);
	}
	else if (how == 3) { for (int i = 0; i < s; ++i) a[i] += b[i] >> 1; for (int i = s; i < n; ++i) a[i] += (a[i - s] + b[i]) >> 1; }
	else if (how == 4) {
		for (int i = 0; i < s; ++i) a[i] += b[i];
		for (int i = s; i < n; ++i) { const int l = a[i - s], u = b[i], c = b[i - s]; int p = u - c, q = l - c, r = p + q; if (p < 0) p = -p; if (q < 0) q = -q; if (r < 0) r = -r; a[i] += p <= q && p <= r ? l : q <= r ? u : c; }
	}
	++y; now ^= 1;
	return a;
}
inline const uint8_t *Reader::next(uint8_t *rgb) {
	const uint8_t *const a = raw(), *const room = rgb;
	if (!a || (kind == 2 && depth == 8)) return a;
	const int wide = depth == 16 ? 2 : 1, s = step;
	for (int x = 0; x < width; ++x, rgb += 3) {
		if (kind == 3 || (kind == 0 && depth <= 8)) {
			int v = depth == 8 ? a[x] : a[x * depth >> 3] >> (8 - depth - (x * depth & 7)) & ((1 << depth) - 1);
			if (kind == 0) { if (depth < 8) v = v * 255 / ((1 << depth) - 1); rgb[0] = rgb[1] = rgb[2] = v; continue; }
			const uint32_t c = packed[v]; rgb[0] = c; rgb[1] = c >> 10; rgb[2] = c >> 20;
			continue;
		}
		const uint8_t *p = a + x * s;
		if (kind == 0) rgb[0] = rgb[1] = rgb[2] = p[0];
		else if (kind == 4) rgb[0] = rgb[1] = rgb[2] = over(p[0], p[wide]);
		else { const int k = kind == 6 ? p[3 * wide] : 255; for (int i = 0; i < 3; ++i) rgb[i] = over(p[i * wide], k); }
	}
	return room;
}
}
