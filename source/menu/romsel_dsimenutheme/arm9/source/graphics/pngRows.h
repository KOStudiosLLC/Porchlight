#pragma once
// A PNG that lies in memory, row by row: 34 KB of room for any size of picture, where lodepng wants the picture twice over beside
// the result (0.4 MB for a wallpaper). For the thread that prepares a theme beside the running menu (themeMake.cpp), so: no
// allocation, no file, no libnds. Not interlaced ones, and nothing beyond 1024 dots across: run() says false and the caller
// leaves that picture to lodepng. The colours are lodepng's (8 bits a channel), dot for dot: tools/host-tests/png_rows_test.py.
#include <cstdint>
#include <cstring>

class PngRows {
public:
	struct Dot { uint8_t r, g, b, a; };
	uint32_t width = 0, height = 0;
	// Reads what the picture is. False: not a PNG this can do.
	bool open(const uint8_t *data, uint32_t bytes)
	{
		static const uint8_t magic[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
		if (bytes < 45 || memcmp(data, magic, 8) || word(data + 8) != 13 || memcmp(data + 12, "IHDR", 4)) return false;
		width = word(data + 16); height = word(data + 20);
		depth_ = data[24]; type_ = data[25];
		if (!width || !height || width > 1024 || height > 1024 || data[26] || data[27] || data[28]) return false;
		static const uint8_t channels[7] = {1, 0, 3, 1, 2, 0, 4};
		if (type_ > 6 || !channels[type_] || (depth_ != 8 && (depth_ == 16 ? type_ == 3 : type_ != 0 && type_ != 3)) ||
		    (depth_ != 1 && depth_ != 2 && depth_ != 4 && depth_ != 8 && depth_ != 16)) return false;
		bits_ = channels[type_] * depth_;
		rowBytes_ = (width * bits_ + 7) / 8;
		if (rowBytes_ > sizeof row_[0]) return false;
		left_ = (bits_ + 7) / 8;
		p_ = data; end_ = data + bytes; next_ = data + 33;
		colours_ = 0; haveKey_ = false;
		for (Dot &d : palette_) d = {0, 0, 0, 255};
		return true;
	}
	// The whole picture, `row(y, dots)` once a row from the top. False: damaged, or not as open() promised.
	template <class Row> bool run(Row row)
	{
		in_ = inEnd_ = nullptr;
		if (!chunk()) return false;
		if (type_ == 3 && !colours_) return false;
		hold_ = held_ = 0; dry_ = 0; bad_ = false; at_ = 0; y_ = 0; cur_ = 0; rowEnd_ = rowBytes_ + 1;
		memset(row_, 0, sizeof row_);
		const uint32_t head = bits(16);              // zlib's two bytes
		if ((head & 15) != 8 || (head >> 13 & 1) || ((head & 255) * 256 + (head >> 8)) % 31) return false;
		for (bool last = false; !last && !bad_ && y_ < height;) {
			last = bits(1);
			const uint32_t kind = bits(2);
			if (kind == 0) {
				bits(held_ & 7);
				uint32_t n = bits(16);
				if ((bits(16) ^ n) != 0xFFFF) return false;
				while (n-- && !bad_) { window_[at_++ & (Window - 1)] = bits(8); if (at_ == rowEnd_) rowDone(row); }
			} else if (kind == 3 || !codes(kind == 1)) return false;
			else {
				for (;;) {
					const uint32_t s = symbol(lit_);
					if (bad_) return false;
					if (s < 256) { window_[at_++ & (Window - 1)] = s; if (at_ == rowEnd_) rowDone(row); continue; }
					if (s == 256) break;
					if (s > 285) return false;
					static const uint16_t base[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
					static const uint8_t more[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
					uint32_t n = base[s - 257] + bits(more[s - 257]);
					const uint32_t d = symbol(dist_);
					if (d > 29) return false;
					static const uint16_t back[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
					const uint32_t far = back[d] + bits(d < 4 ? 0 : d / 2 - 1);
					if (bad_ || far > at_) return false;
					while (n) {                          // in stretches that end no row and leave the window on neither side
						const uint32_t to = at_ & (Window - 1), from = (at_ - far) & (Window - 1);
						uint32_t m = n;
						if (m > rowEnd_ - at_) m = rowEnd_ - at_;
						if (m > Window - to) m = Window - to;
						if (m > Window - from) m = Window - from;
						const uint8_t *q = window_ + from;
						uint8_t *w = window_ + to;
						n -= m; at_ += m;
						do *w++ = *q++; while (--m);
						if (at_ == rowEnd_) rowDone(row);
					}
				}
			}
		}
		return !bad_ && y_ == height;
	}

private:
	static constexpr uint32_t Window = 32768;
	struct Codes { uint16_t count[16], symbol[288]; uint16_t fast[512]; };   // fast: the first nine bits at once, symbol << 4 | length
	static uint32_t word(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

	bool chunk()                                     // on to the next piece of the packed picture; the colours on the way there
	{
		while (next_ && end_ - next_ >= 12) {
			const uint32_t n = word(next_);
			const uint8_t *const name = next_ + 4, *const d = next_ + 8;
			if (n > uint32_t(end_ - d) - 4) return false;
			next_ = d + n + 4;
			if (!memcmp(name, "IDAT", 4)) { if (!n) continue; in_ = d; inEnd_ = d + n; return true; }
			if (!memcmp(name, "IEND", 4)) return false;
			if (!memcmp(name, "PLTE", 4) && type_ == 3) {
				colours_ = n / 3 < 256 ? n / 3 : 256;
				for (uint32_t i = 0; i < colours_; ++i) { palette_[i].r = d[i * 3]; palette_[i].g = d[i * 3 + 1]; palette_[i].b = d[i * 3 + 2]; }
			} else if (!memcmp(name, "tRNS", 4)) {
				if (type_ == 3) for (uint32_t i = 0; i < n && i < 256; ++i) palette_[i].a = d[i];
				else if (type_ == 0 && n >= 2) { key_[0] = d[0] << 8 | d[1]; haveKey_ = true; }
				else if (type_ == 2 && n >= 6) { for (int i = 0; i < 3; ++i) key_[i] = d[i * 2] << 8 | d[i * 2 + 1]; haveKey_ = true; }
			}
		}
		return false;
	}
	void fill()
	{
		while (held_ <= 24) {
			if (in_ == inEnd_ && !chunk()) { held_ += 8; if (++dry_ > 8) bad_ = true; continue; }   // the last code may look past the end, no more than that in all
			hold_ |= uint32_t(*in_++) << held_;
			held_ += 8;
		}
	}
	uint32_t bits(uint32_t n)
	{
		if (!n) return 0;
		if (held_ < n) fill();
		const uint32_t v = hold_ & (n == 32 ? ~0u : (1u << n) - 1);
		hold_ >>= n; held_ -= n;
		return v;
	}
	uint32_t symbol(const Codes &c)
	{
		if (held_ < 15) fill();
		if (const uint32_t f = c.fast[hold_ & 511]) { hold_ >>= f & 15; held_ -= f & 15; return f >> 4; }
		uint32_t code = 0, first = 0, index = 0;
		for (int len = 1; len < 16; ++len) {
			code |= hold_ & 1; hold_ >>= 1; --held_;
			const uint32_t n = c.count[len];
			if (code - first < n && code >= first) return c.symbol[index + code - first];
			index += n; first = (first + n) << 1; code <<= 1;
		}
		bad_ = true;
		return 0;
	}
	bool make(Codes &c, const uint8_t *length, uint32_t n)
	{
		memset(&c, 0, sizeof c);
		for (uint32_t i = 0; i < n; ++i) ++c.count[length[i]];
		c.count[0] = 0;
		uint16_t at[17] = {}, code[17] = {};
		int left = 1;
		for (int i = 1; i < 16; ++i) {
			left = left * 2 - c.count[i];
			if (left < 0) return false;
			at[i + 1] = at[i] + c.count[i];
			code[i + 1] = (code[i] + c.count[i]) << 1;
		}
		for (uint32_t i = 0; i < n; ++i) if (const uint32_t len = length[i]) {
			c.symbol[at[len]++] = i;
			uint32_t v = code[len]++, turned = 0;
			if (len > 9) continue;
			for (uint32_t k = 0; k < len; ++k, v >>= 1) turned = turned << 1 | (v & 1);
			for (; turned < 512; turned += 1u << len) c.fast[turned] = i << 4 | len;
		}
		return true;
	}
	bool codes(bool fixed)
	{
		uint8_t length[320];
		if (fixed) {
			for (int i = 0; i < 288; ++i) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
			memset(length + 288, 5, 30);
			return make(lit_, length, 288) && make(dist_, length + 288, 30);
		}
		const uint32_t nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4;
		if (nl > 286 || nd > 30) return false;
		static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
		memset(length, 0, sizeof length);
		for (uint32_t i = 0; i < nc; ++i) length[order[i]] = bits(3);
		if (!make(lit_, length, 19)) return false;
		uint8_t all[320] = {};
		for (uint32_t i = 0; i < nl + nd;) {
			const uint32_t s = symbol(lit_);
			if (bad_) return false;
			if (s < 16) { all[i++] = s; continue; }
			if (s == 16 && !i) return false;
			const uint8_t v = s == 16 ? all[i - 1] : 0;
			uint32_t n = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
			if (i + n > nl + nd) return false;
			while (n--) all[i++] = v;
		}
		return all[256] && make(lit_, all, nl) && make(dist_, all + nl, nd);
	}
	// A row lies in the window as it was packed: take the filter off and hand it on.
	template <class Row> void rowDone(Row &row)
	{
		rowEnd_ += rowBytes_ + 1;
		if (y_ >= height) return;                    // more than the picture needs: as lodepng, not looked at
		uint32_t from = (at_ - rowBytes_ - 1) & (Window - 1);
		const uint8_t kind = window_[from];
		from = (from + 1) & (Window - 1);
		uint8_t *const now = row_[cur_], *const above = row_[cur_ ^ 1];
		const uint32_t first = rowBytes_ < Window - from ? rowBytes_ : Window - from, n = rowBytes_, l = left_;
		memcpy(now, window_ + from, first);
		memcpy(now + first, window_, n - first);
		switch (kind) {
		case 0: break;
		case 1: for (uint32_t i = l; i < n; ++i) now[i] += now[i - l]; break;
		case 2: for (uint32_t i = 0; i < n; ++i) now[i] += above[i]; break;
		case 3:
			for (uint32_t i = 0; i < l && i < n; ++i) now[i] += above[i] >> 1;
			for (uint32_t i = l; i < n; ++i) now[i] += (now[i - l] + above[i]) >> 1;
			break;
		case 4:
			for (uint32_t i = 0; i < l && i < n; ++i) now[i] += above[i];
			for (uint32_t i = l; i < n; ++i) {
				const int a = now[i - l], b = above[i], c = above[i - l], p = b - c, q = a - c, s = p + q;
				const int pa = p < 0 ? -p : p, pb = q < 0 ? -q : q, pc = s < 0 ? -s : s;
				now[i] += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
			}
			break;
		default: bad_ = true; return;
		}
		dots(now);
		row(y_, dot_);
		++y_; cur_ ^= 1;
	}
	void dots(const uint8_t *s)
	{
		if (type_ == 6 && depth_ == 8) { memcpy(dot_, s, width * 4); return; }
		if (type_ == 3 && depth_ == 8 && colours_ == 256) { for (uint32_t x = 0; x < width; ++x) dot_[x] = palette_[s[x]]; return; }
		if (type_ == 2 && depth_ == 8 && !haveKey_) { for (uint32_t x = 0; x < width; ++x, s += 3) dot_[x] = {s[0], s[1], s[2], 255}; return; }
		for (uint32_t x = 0; x < width; ++x) {
			Dot &d = dot_[x];
			if (type_ == 3 || (type_ == 0 && depth_ < 8)) {
				const uint32_t bit = x * depth_, v = s[bit >> 3] >> (8 - depth_ - (bit & 7)) & ((1u << depth_) - 1);
				if (type_ == 3) d = v < colours_ ? palette_[v] : Dot{0, 0, 0, 255};
				else { d.r = d.g = d.b = v * 255 / ((1u << depth_) - 1); d.a = haveKey_ && v == key_[0] ? 0 : 255; }
				continue;
			}
			const uint32_t step = depth_ / 8;
			const uint8_t *const q = s + x * left_;
			const auto full = [&](int k) { return step == 2 ? uint32_t(q[k * 2] << 8 | q[k * 2 + 1]) : uint32_t(q[k]); };
			if (type_ == 0 || type_ == 4) { d.r = d.g = d.b = q[0]; d.a = type_ == 4 ? q[step] : haveKey_ && full(0) == key_[0] ? 0 : 255; }
			else {
				d.r = q[0]; d.g = q[step]; d.b = q[2 * step];
				d.a = type_ == 6 ? q[3 * step] : haveKey_ && full(0) == key_[0] && full(1) == key_[1] && full(2) == key_[2] ? 0 : 255;
			}
		}
	}

	const uint8_t *p_ = nullptr, *end_ = nullptr, *next_ = nullptr, *in_ = nullptr, *inEnd_ = nullptr;
	uint32_t hold_ = 0, held_ = 0, at_ = 0, y_ = 0, cur_ = 0, rowEnd_ = 0, rowBytes_ = 0, left_ = 0, bits_ = 0, colours_ = 0, key_[3] = {};
	int dry_ = 0;
	uint8_t depth_ = 0, type_ = 0;
	bool bad_ = false, haveKey_ = false;
	Codes lit_, dist_;
	Dot palette_[256], dot_[1024];
	uint8_t row_[2][1024 * 4 + 8];
	uint8_t window_[Window];
};
