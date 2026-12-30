// A theme's pictures (graphics/Texture.cpp): .grf, .png and .bmp, and what the menu does with every one of them.
// sources: romsel_dsimenutheme/arm9/source/graphics/Texture.cpp universal/source/lodepng/lodepng.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "card.h"
#include "pictures.h"
#include "graphics/Texture.h"
#include "graphics/themePackIo.h"
bool useTwlCfg = false;
u16 *colorTable = nullptr;
bool themePackTake(Texture &, const std::string &, const std::string &, const std::string &) { return false; }
void themePackRecord(const Texture &, const std::string &, const std::string &, const std::string &) {}
void effectColorModePalette(u16 *palette, u16 n) { Card::touch(palette, n * 2); }
void effectColorModeBmpPalette(u16 *p, u16 n) { Card::touch(p, n * 2); }

const unsigned headerBytes = 60;
void seeds(const Add &add) {
	using namespace Pictures;
	add(grf(16, 16, false)); add(grf(32, 256, false)); add(grf(256, 192, true)); add(grf(16, 8, true)); add(grf(64, 64, false, 4));
	add(png(256, 192)); add(png(20, 9)); add(bmp16(24, 10)); add(bmp16(24, 10, false)); add(bmp4(32, 16)); add(bmp16(256, 192));
}
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/theme/picture.grf", data, size);
	Texture t("sd:/theme/picture", "sd:/theme/none");
	static u16 screen[256 * 192];
	const size_t dots = size_t(t.texWidth()) * t.texHeight();
	switch (t.type()) {
	case TextureType::Unknown:
		Card::must(!dots && !t.texture(), "a picture that is none has a size or dots");
		return;
	case TextureType::PalettedGrf: case TextureType::PalettedBmp:
		Card::must(t.texWidth() <= 1024 && t.texHeight() <= 1024 && !(t.texWidth() & (t.texWidth() - 1)), "a sprite sheet the video chip can not take");
		Card::must(t.paletteLength() >= 1, "no colours");
		Card::touch(t.bytes(), dots / 2);                // glTexImage2D
		Card::touch(t.palette(), 32);                    // glColorSubTableEXT(16)
		break;
	case TextureType::Bmp: case TextureType::Png:
		Card::must(t.texLength() >= dots, "fewer dots than width times height");
		Card::touch(t.texture(), dots * 2);              // the status icons, the buttons, the battery
		break;
	default: break;
	}
	t.copy(screen, true);                                // a background; also over the end of the one screen
	t.applyUserPaletteFile("sd:/theme/picture.grf", [](u16 *p, u8 n) { Card::touch(p, n * 2); });
}
