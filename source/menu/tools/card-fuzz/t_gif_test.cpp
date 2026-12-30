// The player's own start animation (extras/splashtop.gif, splashbottom.gif): title's and the booter's graphics/gif.cpp, lzw.cpp.
// sources: title/arm9/source/graphics/gif.cpp title/arm9/source/graphics/lzw.cpp
// include: title/arm9/source title/arm9/source/graphics title/arm9/include universal/include
#include "card.h"
#include "graphics/gif.hpp"
u16 *colorTable = nullptr;

// Codes of one length: a "clear" often enough that they never grow.
static std::string packed(int bits, const std::string &dots) {
	std::string out; uint32_t hold = 0; int n = 0;
	const auto put = [&](unsigned code) { hold |= code << n; for (n += bits + 1; n >= 8; n -= 8, hold >>= 8) out += char(hold); };
	int since = 0;
	put(1 << bits);
	for (char c : dots) { if (++since >= (1 << bits) - 2) { put(1 << bits); since = 1; } put(uint8_t(c)); }
	put((1 << bits) + 1);
	if (n) out += char(hold);
	return out;
}
static std::string image(int x, int y, int w, int h, int own = 0, int delay = 5) {
	Card::Bytes b;
	b.u8(0x21).u8(0xF9).u8(4).u8(1 | (delay == 6 ? 2 : 0) | (delay == 7 ? 8 : 0)).u16(delay).u8(3).u8(0);
	b.u8(0x2C).u16(x).u16(y).u16(w).u16(h).u8(own ? 0x81 : 0);
	if (own) b.pattern(12);
	std::string dots; for (int i = 0; i < w * h; ++i) dots += char((i * 7 + i / w) & 3);
	const std::string data = packed(own == 2 ? 8 : 2, dots);
	b.u8(own == 2 ? 8 : 2);
	for (size_t at = 0; at < data.size(); at += 255) { const std::string part = data.substr(at, 255); b.u8(part.size()); b += part; }
	b.u8(0);
	return b;
}
static std::string gif(int w, int h, const std::string &images, bool loops = false) {
	Card::Bytes b;
	b.text("GIF89a").u16(w).u16(h).u8(0x81).u8(1).u8(0).pattern(12);
	if (loops) b.u8(0x21).u8(0xFF).u8(11).text("NETSCAPE2.0").u8(3).u8(1).u16(0).u8(0);
	b.u8(0x21).u8(0xFE).u8(2).text("hi").u8(0);
	b += images;
	b.u8(0x3B);
	return b;
}
const unsigned headerBytes = 0x40;
void seeds(const Add &add) {
	add(gif(256, 192, image(0, 0, 24, 9) + image(8, 5, 30, 4, 1, 6) + image(1, 1, 9, 9, 2, 7)));
	add(gif(256, 192, image(100, 90, 12, 12), true));
	add(gif(20, 10, image(0, 0, 20, 10)));
	add(gif(320, 240, image(0, 0, 320, 240)));              // larger than the screen: its middle
	add(gif(256, 192, "", true));                           // no picture in it
}
static void play(const char *path) {
	Gif top, low;
	top.load("sd:/extras/splashtop.gif", true, true);
	low.load(path, false, true);
	for (int i = 0; i < 40; ++i) {
		Gif::timerHandler();
		if (top.waitingForInput()) top.resume();
		if (low.waitingForInput()) low.resume();
	}
	low.pause(); low.unpause(); low.displayFrame(); top.displayFrame();
	Card::must(top.loopForever() || top.currentFrame() > 0 || top.finished(), "the start animation never ends");
	Gif::forget();
}
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/extras/splashtop.gif", data, size);
	play("sd:/extras/splashtop.gif");
	play("sd:/none");
}
