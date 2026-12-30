// A theme's numbers together with its pictures: theme.ini (graphics/ThemeConfig.cpp) says how large the sprites of a sheet are and
// where the battery stands; the sheet is cut up and the battery drawn by it. The file: two bytes, that many of theme.ini, the picture.
// sources: romsel_dsimenutheme/arm9/source/graphics/Texture.cpp universal/source/lodepng/lodepng.cpp romsel_dsimenutheme/arm9/source/graphics/ThemeConfig.cpp universal/source/common/inifile.cpp universal/source/common/stringtool.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// flags: -Dvasiprintf=vasprintf
// cut: romsel_dsimenutheme/arm9/source/graphics/ThemeTextures.cpp get_tex_size ThemeTextures::loadTexture ThemeTextures::drawBatteryImage ThemeTextures::drawBatteryImageMacro
// cut: romsel_dsimenutheme/arm9/source/graphics/draw2d.cpp loadTileSet
#include "card.h"
#include "pictures.h"
#include <algorithm>
#include <memory>
#define SCREEN_WIDTH 256
#define SCREEN_HEIGHT 192
#define BIT(n) (1 << (n))
#define ITCM_CODE
#define D2_PROF(x)
#include "gl2d.h"
#include "graphics/Texture.h"
#include "graphics/ThemeConfig.h"
#include "common/twlmenusettings.h"
#include "graphics/themePackIo.h"
#include "graphics/themefilenames.h"
ThemeFilenames::ThemeFilenames() : _uiDirectory("sd:/theme") {}
bool useTwlCfg = false;
u16 *colorTable = nullptr;
bool themePackTake(Texture &, const std::string &, const std::string &, const std::string &) { return false; }
void themePackRecord(const Texture &, const std::string &, const std::string &, const std::string &) {}
void effectColorModePalette(u16 *palette, u16 n) { Card::touch(palette, n * 2); }
void effectColorModeBmpPalette(u16 *p, u16 n) { Card::touch(p, n * 2); }
TWLSettings::TWLSettings() {}
bool firmFilePending(const char *) { return false; }

// What the cut functions stand on, no more.
static struct { int batteryX, batteryY; struct { int left, width, height; } battery; int batterySourceY(int y) const { return y; } } statusGrid;
namespace StatusLayout { static int even(int n) { return n + (n & 1); } }
struct ThemeTextures {
	unique_ptr<glImage[]> loadTexture(int *, const Texture &, unsigned, int, int, GL_TEXTURE_TYPE_ENUM);
	void drawBatteryImage(int, bool, bool);
	void drawBatteryImageMacro(int, bool, bool);
	const Texture *tex = nullptr;
	const Texture *batteryTexture(int, bool, bool) { return tex; }
	int statusIconBatteryY(const Texture *) { return tc().batteryRenderY(); }
	void beginBgMainModify() {} void commitBgMainModify() {}
	void queueBgSubCommitRect(int y, int h, int x0, int x1, bool) { Card::must(y >= 0 && h > 0 && y + h <= 192 && x0 >= 0 && x1 <= 256 && x0 < x1, "a part of the screen that is none"); }
	void stageRowsChanged(int a, int b) { Card::must(a >= 0 && a < b && b <= 192, "rows that are none"); }
	static u16 _bgSubBuffer[256 * 192], _bgSubBuffer2[256 * 192], _bgMainBuffer[256 * 192], _topBorderBuffer[256 * 192];
	bool _bgSubDeferred = false, _bgSubLocked = false;
};
u16 ThemeTextures::_bgSubBuffer[256 * 192], ThemeTextures::_bgSubBuffer2[256 * 192], ThemeTextures::_bgMainBuffer[256 * 192], ThemeTextures::_topBorderBuffer[256 * 192];
static u16 vram[256 * 192], *_frameBufferBot[2] = {vram, vram};
#define BG_GFX_SUB vram
static bool boxArtColorDeband = true;
static bool clipFadeDue() { return false; }
static bool launchCardHoldsStage() { return false; }
static bool quickSwapWhole() { return false; }
static u32 sheetBytes;
static int d2GenTexture() { return 1; }
static void d2DeleteTexture(int *id) { *id = 0; }
static void d2TexSource(int, int, int, const u8 *) {}
static void d2TexImage(int, int, int, const u8 *) {}
static void d2TexPalette(int, int n, const u16 *p) { if (p) Card::touch(p, std::min(n, 16) * 2); }
#include "cut/loadTileSet.inc"
static int d2LoadTileSetKept(glImage *s, int tw, int th, int bw, int bh, GL_TEXTURE_TYPE_ENUM t, int sx, int sy, int, int n, const u16 *p, const u8 *d) { return loadTileSet(true, s, tw, th, bw, bh, t, sx, sy, n, p, d); }
#include "cut/get_tex_size.inc"

const unsigned headerBytes = 2;
static std::string both(const std::string &ini, const std::string &picture) { return Card::Bytes().u16(ini.size()) + ini + picture; }
void seeds(const Add &add) {
	using namespace Pictures;
	const std::string sheet = grf(32, 256, false), battery = png(18, 11);
	add(both("[THEME]\r\nStartBorderSpriteW=32\r\nStartBorderSpriteH=80\r\nBubbleTipSpriteW=11\r\nBubbleTipSpriteH=8\r\n", sheet));
	add(both("[THEME]\r\nStartBorderSpriteW=0\r\nStartBorderSpriteH=0\r\nBubbleTipSpriteW=0\r\nBubbleTipSpriteH=-8\r\n", sheet));
	add(both("[THEME]\r\nStartBorderSpriteW=1\r\nStartBorderSpriteH=1\r\nBubbleTipSpriteW=1\r\nBubbleTipSpriteH=1\r\n", grf(256, 1024, false)));
	add(both("[THEME]\r\nBatteryRenderX=235\r\nBatteryRenderY=5\r\n", battery));
	add(both("[THEME]\r\nBatteryRenderX=256\r\nBatteryRenderY=256\r\n", battery));
	add(both("[THEME]\r\nBatteryRenderX=-10\r\nBatteryRenderY=-3000\r\n", battery));
	add(both("[THEME]\r\nBatteryRenderX=2147483647\r\nBatteryRenderY=0x7FFFFFFF\r\nTimeRenderX=-2147483648\r\n", battery));
	add(both("[MACRO]\r\nBatteryRenderX=250\r\nBatteryRenderY=190\r\n", battery));
}
static void sprites(const Texture &t, int asked, int w, int h) {
	static ThemeTextures all;
	int id = 0;
	const auto got = all.loadTexture(&id, t, asked, w, h, GL_RGB16);
	for (int i = 0; i < asked; ++i) {
		const glImage &s = got[i];
		if (!s.textureID) continue;
		Card::must(s.width > 0 && s.height > 0 && s.u_off + s.width <= (int)t.texWidth() && s.v_off + s.height <= (int)t.texHeight(), "a sprite outside its sheet");
	}
}
void one(const uint8_t *data, size_t size) {
	const size_t n = size < 2 ? 0 : std::min<size_t>(data[0] | data[1] << 8, size - 2), from = std::min<size_t>(2, size);
	const std::string dir = tfn().uiDirectory();
	Card::put(dir + "/theme.ini", data + from, n);
	Card::put(dir + "/picture.grf", data + from + n, size - from - n);
	for (int macro : {0, 1}) {
		ms().macroMode = macro; ms().theme = macro ? TWLSettings::EThemeSaturn : TWLSettings::EThemeDSi;
		tc().~ThemeConfig(); new (&tc()) ThemeConfig(); tc().loadConfig();
		const Texture sheet(dir + "/picture", "", Texture::Fit::Sheet), dots(dir + "/picture", "", Texture::Fit::Dots), page(dir + "/picture", "", Texture::Fit::Page), icon(dir + "/picture", "", Texture::Fit::Icon);
		if (sheet.texture()) {
			sprites(sheet, 1, tc().bubbleTipSpriteW(), tc().bubbleTipSpriteH());
			sprites(sheet, 3, tc().startBorderSpriteW(), tc().startBorderSpriteH());
			sprites(sheet, 8, 16, 16); sprites(sheet, 16, 64, 64); sprites(sheet, 4, 8, 8);
		}
		if (page.texture()) Card::touch(page.bytes(), 256 * 192 / 2);
		if (icon.texture()) { Card::touch(icon.bytes(), 512); Card::touch(icon.palette(), 32); }
		if (dots.texture()) {
			ThemeTextures all; all.tex = &dots;
			statusGrid = {tc().batteryRenderX(), tc().batteryRenderY(), {0, (int)dots.texWidth(), (int)dots.texHeight()}};
			for (bool locked : {false, true}) { all._bgSubLocked = locked; all.drawBatteryImage(4, true, false); }
			all.drawBatteryImageMacro(4, true, false);
		}
	}
}
