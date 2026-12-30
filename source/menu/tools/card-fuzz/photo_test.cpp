// Pictures of the owner's that are drawn as they are: the photo on the top screen (graphics.cpp), the loader's screenshots, the
// border around a GBA game (gbaswitch.cpp), covers (coverLoad.cpp), and a game's preview (gamePreview.cpp): its film and its stills.
// The file: kind, second kind, how many pieces of 64 KB it is longer (if the next byte is L), then the file.
// bits: 32
// sources: universal/source/lodepng/lodepng.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// cut: romsel_dsimenutheme/arm9/source/graphics/graphics.cpp loadPhoto loadBootstrapScreenshot reloadPhoto
// cut: romsel_dsimenutheme/arm9/source/graphics/color.cpp alphablend
// cut: romsel_dsimenutheme/arm9/source/gbaswitch.cpp loadGbaBorder
// cut: romsel_dsimenutheme/arm9/source/gamePreview.cpp lz4BlockDecode packbitsDecode readVideoHeader videoFrameOffset videoFirstRead videoReadChunk videoAsyncDecode allocPackSlot allocPackBuffer decodePngInto openBin continueBinLoad
#include "card.h"
#include "pictures.h"
#include <algorithm>
#include <memory>
#include <new>
#include <dirent.h>
#include <nds.h>
#include "pngSize.h"
#define BIT(n) (1 << (n))
#define SCREEN_WIDTH 256
#define SCREEN_HEIGHT 192
#define logPrint(...) ((void)0)
#define HG_GUEST_VALUE(menu, home) (menu)
typedef unsigned int uint;

static struct Machine { bool isRunFromSD() { return true; } } machine;
#define sys() machine
static struct Settings { std::string getGuiLanguageString() { return "en"; } } settings;
#define ms() settings
static u16 *photoA, *photoB, screenA[256 * 192], screenB[256 * 192], vram[2][256 * 256];
#define BG_BMP_RAM(n) (vram[(n) / 8])
static struct Textures {
	u16 *photoBuffer() { return photoA; } u16 *photoBuffer2() { return photoB; } void photoChanged() {}
	u16 *beginBgSubModify() { return screenA; } u16 *bgSubBuffer2() { return screenB; } void commitBgSubModify() {}
} textures;
#define tex() textures
static u16 *colorTable; static bool boxArtColorDeband = true; static uint photoWidth, photoHeight;
static std::string currentPhotoPath; static bool currentPhotoIsBootstrap; static int currentBootstrapPhoto;
static void dmaFillHalfWords(u16 v, void *to, u32 n) { for (u32 i = 0; i < n / 2; ++i) ((u16 *)to)[i] = v; }
static void *tonccpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
static void toncset(void *p, int v, u32 n) { memset(p, v, n); }
static void toncset16(void *p, u16 v, u32 n) { for (u32 i = 0; i < n; ++i) ((u16 *)p)[i] = v; }
using std::min;
#include "cut/alphablend.inc"
#include "cut/loadPhoto.inc"
#include "cut/loadGbaBorder.inc"

#define PREVIEW_W 256
#define PREVIEW_H 192
#define PREVIEW_PIXELS (PREVIEW_W * PREVIEW_H)
#define PREVIEW_BYTES (PREVIEW_PIXELS * 2)
#define PREVIEW_IDX_BYTES PREVIEW_PIXELS
#define PREVIEW_VIDEO_READ_CHUNK (24 * 1024)
#define PREVIEW_READ_CHUNK (32 * 1024)
#define PREVIEW_PACK_MAX (PREVIEW_IDX_BYTES + 1024)
#define PREVIEW_VIDEO_FIRST_CHUNK (32 * 1024)
#define PREVIEW_MAX_INDEXED 8192
#define GAMEPREVIEW_MAX_FRAMES 3
#define CARDRUN_SECTOR 512
enum { VcRaw, VcPackBits, VcLz4 };
struct CardRun { bool armed; }; static CardRun videoRun;
static int videoCodec, videoFrameCount, videoFps, videoInterval, videoStageFrame, loadSlot; static bool videoPacked, videoIndexed, videoStageDone, loadBroken;
static long videoFileSize; static u32 videoIndexStart, *videoIndex, videoDataStart, videoFramePos, videoNextPos, videoRawNeed, statFramesDecoded, statBytesRead; static size_t loadOffset;
static u16 palette[256]; static u8 *idxStage, *packAlloc[2], *packBase[2], *packBuf; static FILE *loadFile; static char loadPath[320];
static bool buildIndexedPath(int, const char *ending) { snprintf(loadPath, sizeof loadPath, "sd:/preview/0%s", ending); return true; }
static struct Slots { u16 at[PREVIEW_PIXELS]; bool ensureStill(int) { return true; } bool markReady(int) { return true; } } previewSlots;
static u16 *slot(int n) { return n == 0 ? previewSlots.at : nullptr; }
static void navTraceState(const char *) {} static void navTakeCardBudget() {} static u8 *videoSlotPtr(int s, u32 at) { return packBase[s] + (at & 511); }
static void closeLoad() { if (loadFile) fclose(loadFile); loadFile = nullptr; loadSlot = -1; loadOffset = 0; }
static size_t previewRead(void *to, u32 at, u32 want, bool) { return fseek(loadFile, at, SEEK_SET) ? 0 : fread(to, 1, want, loadFile); }
bool lz4BlockDecode(const u8 *, u32, u8 *, u32); bool packbitsDecode(const u8 *, u32, u8 *, u32); u32 videoFirstRead(int); bool allocPackSlot(int); bool allocPackBuffer();
#include "cut/lz4BlockDecode.inc"

// The decode of a cover: what the thread does with the file's bytes.
#define Thread int
#define MAIN_THREAD_PRIO 0
#define threadJoin(t) ((void)0)
#define threadPrepare(...) ((void)0)
#define threadAttachLocalStorage(...) ((void)0)
#define threadStart(t) ((void)0)
void navTakeCardBudget(void);
#include "coverLoad.cpp"

using Card::Bytes;
const unsigned headerBytes = 4 + 80;
static std::string shots(int n) {
	Bytes b;
	for (int i = 0; i < n; ++i) { b.fill(0x200); Bytes one; one.text("BM").u32(0x18046).fill(0x40).pattern(256 * 192 * 2); one.resize(0x18400 - 0x200); b += one; }
	return b;
}
static std::string film(int codec, int frames) {        // stripes, packed as simply as it goes
	Bytes b, table, body;
	b.text("TWPV").u8(1).u8(15).u16(frames).u16(256).u16(192).u8(8).u8(codec | 2).u16(0).pattern(512);
	uint32_t at = 16 + 512 + frames * 4;
	for (int i = 0; i < frames; ++i) {
		Bytes one;
		if (codec == 1) for (int n = 0; n < PREVIEW_IDX_BYTES / 128; ++n) one.u8(129).u8(n + i);      // 128 of one
		else { one.u8(0x1F).u8(i).u16(1); int left = PREVIEW_IDX_BYTES - 1 - 5 - 4 - 15; for (; left >= 255; left -= 255) one.u8(255); one.u8(left); one.u8(0x50).pattern(5); }
		table.u32(at); at += 4 + one.size(); body.u32(one.size()).append(one);
	}
	return b + table + body;
}
void seeds(const Add &add) {
	const auto file = [&](int kind, int second, const std::string &s) { add(std::string{char(kind), char(second), 0, 0} + s); };
	file(0, 0, Pictures::png(208, 156)); file(0, 1, Pictures::png(20, 30)); file(0, 0, Pictures::png(400, 300)); add(std::string("\0\0\x60L", 4) + Pictures::png(8, 8));
	file(1, 0, shots(1)); file(2, 0, Pictures::png(256, 192)); file(2, 0, Pictures::png(256, 193)); file(2, 0, Pictures::png(10, 10));
	file(3, 0, Pictures::png(128, 115)); file(3, 0, Pictures::png(900, 700)); file(4, 0, Pictures::png(256, 192)); file(4, 0, Pictures::png(700, 300)); file(4, 0, Bytes().pattern(PREVIEW_BYTES));
	file(5, 0, film(1, 3)); file(5, 1, film(4, 3)); file(5, 0, film(4, 1));
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const int kind = data[0] % 6;
	const char *const rest = (const char *)data + 4; const size_t n = size - 4;
	static bool made;
	if (!made) { made = true; photoA = (u16 *)std::malloc(208 * 156 * 2); photoB = (u16 *)std::malloc(208 * 156 * 2); idxStage = (u8 *)std::malloc(PREVIEW_IDX_BYTES); Card::put("nitro:/graphics/photo_default.png", Pictures::png(208, 156)); Card::put("nitro:/graphics/gbaborder.png", Pictures::png(256, 192)); }
	const char *const at = kind == 1 ? "sd:/_nds/nds-bootstrap/screenshots.tar" : kind == 4 ? "sd:/preview/0.png" : "sd:/picture";
	Card::put(at, rest, n);
	if (data[3] == 'L') truncate(at, n + (data[2] << 16));
	switch (kind) {
	case 0: photoWidth = photoHeight = 9999; loadPhoto(at, data[1] & 1); Card::must(photoWidth <= 208 && photoHeight <= 156, "a photo larger than its place"); break;
	case 1: currentPhotoIsBootstrap = true; currentBootstrapPhoto = data[1] % 50; photoWidth = photoHeight = 10; reloadPhoto(); Card::must(photoWidth <= 208, "a photo"); break;
	case 2: loadGbaBorder(at); break;
	case 3: {
		coverLoadAtOnce(true); coverLoadStart(at, nullptr, 0);
		CoverLoad now; int turns = 0; while ((now = coverLoadStep()) == CoverLoad::Busy) Card::must(++turns < 100, "a cover that is never there");
		CoverPixels image; unsigned w, h;
		if (now == CoverLoad::Ready) { Card::must(coverLoadTake(image, w, h) && w <= 256 && h <= 192, "a cover larger than the screen"); Card::touch(image.at.get(), w * h * 4); }
		coverLoadCancel(); break; }
	case 4:
		if (data[1] & 1 || n == PREVIEW_BYTES) { rename(at, "sd:/preview/0.bin"); if (openBin(0)) while (loadFile && !continueBinLoad()) {} closeLoad(); unlink("sd:/preview/0.bin"); }
		else decodePngInto(0);
		break;
	case 5:
		loadFile = fopen(at, "rb"); videoRawNeed = 0; loadOffset = 0; loadBroken = false; videoStageFrame = 0; videoStageDone = false; videoFrameCount = 0;
		if (readVideoHeader(loadFile, n)) for (int f = 0; f < 4 && f < videoFrameCount && !loadBroken; ++f) {
			videoStageFrame = f; videoStageDone = false; loadOffset = 0; videoRawNeed = 0; videoFramePos = videoIndexed ? videoFrameOffset(f) : videoNextPos;
			for (int turns = 0; !videoReadChunk() && !loadBroken;) Card::must(++turns < 100, "a film's picture that is never there");
			if (!loadBroken) Card::touch(idxStage, PREVIEW_IDX_BYTES);
		}
		closeLoad(); delete[] videoIndex; videoIndex = nullptr; for (int i : {0, 1}) { delete[] packAlloc[i]; packAlloc[i] = nullptr; } packBuf = nullptr;
		break;
	}
	unlink(at);
}
