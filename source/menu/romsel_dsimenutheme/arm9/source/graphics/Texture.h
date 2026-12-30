#pragma once
#ifndef __TWILIGHTMENU_TEXTURES_CLASS__
#define __TWILIGHTMENU_TEXTURES_CLASS__

#define BMP_ID(a,b)         ((u16)( (a) | (b)<<8 ))
#define CHUNK_ID(a,b,c,d)   ((u32)( (a) | (b)<<8 | (c)<<16 | (d)<<24 ))

#include <memory>
#include <string>
#include "nds.h"

using std::unique_ptr;

struct GrfHeader
{
	u8  gfxAttr, mapAttr, mmapAttr, palAttr;
	u8  tileWidth, tileHeight;
	u8  metaWidth, metaHeight;
	u32 texWidth, texHeight;
};

enum TextureType {
	Unknown = 0,

	// Bitfields
	Bitmap = 1,
	Paletted = 2,
	Compressed = 4,

	// Types
	CompressedGrf = 8 | Compressed,
	PalettedGrf = 8 | Paletted,
	Bmp = 16 | Bitmap,
	PalettedBmp = 16 | Paletted,
	Png = 32 | Bitmap,
};

class Texture
{
	friend struct ThemePackAccess;   // the prepared-theme pack (themePackIo.cpp) reads and fills these fields
	typedef void (*PaletteEffect)(u16* palette, u8 paletteLength);
	typedef void (*BitmapEffect)(u16* texture, u32 texLength);

	constexpr const static char *extensions[] = {".grf", ".png", ".bmp"};

	private:
		unique_ptr<u16[]> _palette;
		unique_ptr<u16[]> _texture;
		u8 _paletteLength;
		u32 _texLength; // in words
		u32 _texCmpLength;
		u32 _texHeight;
		u32 _texWidth;
		TextureType _type;
	
	public:
		// What the picture is for. A file of another kind or shape is passed over: whoever draws it counts on this.
		enum class Fit : u8 {
			Any,
			Screen,   // a whole screen
			Dots,     // dots with their own colours, no larger than a screen (battery, volume, shoulders)
			Sheet,    // sprites with a palette
			Page,     // the same, and a whole screen of them (dialogbox)
			Icon,     // with a palette, 32 wide and at least as high
		};
		Texture(const std::string& filePath, const std::string& fallback1, const std::string& fallback2, Fit fit = Fit::Any) noexcept;
		Texture(const std::string& filePath, const std::string& fallback, Fit fit = Fit::Any) noexcept : Texture(filePath, fallback, "", fit) {};
#ifndef HOME_GUEST
		// Out of a file that lies in memory, for the thread that prepares a theme (themeMake.h). Unknown: not a picture. No
		// texture(): one that cannot be read this way, or is not whole.
		Texture(const u8 *data, u32 size) noexcept;
#endif
		Texture(const Texture &) = delete;
		Texture(Texture&&) = default;

		virtual ~Texture() = default;

		void applyPaletteEffect(PaletteEffect effect);
		void applyBitmapEffect(BitmapEffect effect);
		void applyUserPaletteFile(const std::string &filePath, PaletteEffect fallbackEffect);

		static u16 bmpToDS(u16 val);

		const u16 *palette() const { return _type & TextureType::Paletted ? (u16*)_palette.get() : NULL; }
		const u16 *texture() const { return _texture.get(); }
		const u8 *bytes() const { return (u8*)_texture.get(); }

		u32 texHeight() const { return _texHeight; };
		u32 texWidth() const { return _texWidth; };
		u32 pixelCount() const { return _texHeight * _texWidth; };
		u8 paletteLength() const { return _type & TextureType::Paletted ? _paletteLength : 0;};
		// Fit to be a whole screen's picture.
		bool screen() const { return _texLength >= 256 * 192 / (_type & TextureType::Paletted ? 4 : 1) && (_type & TextureType::Compressed || _texWidth == 256); }
		u32 texLength() const { return _texLength; };
		u32 texCmpLength() const { return _texCmpLength; };

		TextureType type() const { return _type; }

		void copy(u16 *dst, bool vram) const;

		// Its dots and colours go back to the heap; copy() does nothing from then on.
		void drop() { _palette.reset(); _texture.reset(); _paletteLength = 0; _texLength = _texCmpLength = 0; _type = TextureType::Unknown; }

	private:
		TextureType findType(FILE* file);
		// false: it is no picture, or not whole; the fields are then as they may be
		bool loadBitmap(FILE* file) noexcept;
		bool loadPaletted(FILE* file) noexcept;
		bool loadCompressed(FILE* file) noexcept;
		bool loadPNG(FILE* file, const std::string &path) noexcept;
		bool room(u32 words, u32 paletteLength) noexcept;   // both empty, all zeros
		bool sized() const noexcept;
		bool fits(Fit fit) const noexcept;
		bool sheet() const noexcept;
#ifndef HOME_GUEST
		bool loadPNGRows(const std::string &path);
		bool loadPNGRows(const u8 *data, u32 size);
#endif
};


#endif