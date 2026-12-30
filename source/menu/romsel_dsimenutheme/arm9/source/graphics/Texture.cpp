#include "Texture.h"
#include "themePackIo.h"
#include "paletteEffects.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "common/lodepng.h"
#ifndef HOME_GUEST
#include "pngRows.h"
#include <sys/stat.h>
#endif
// #include "common/ColorLut.h"
#include <math.h>
#include <algorithm>
#include <new>
#include "common/homeGuestFixed.h"
extern bool useTwlCfg;
extern u16* colorTable;
#ifdef HG_PROFILE
extern "C" void hgProfileNote(const char *text, u32 a, u32 b);   // rig profiling builds (runtime/hgProfile.c)
#endif

Texture::Texture(const std::string &filePath, const std::string &fallback1, const std::string &fallback2, Fit fit) noexcept
	: _paletteLength(0), _texLength(0), _texCmpLength(0), _texHeight(0), _texWidth(0), _type(TextureType::Unknown) {
	// Home: the theme load's textures come from the prepared-theme pack when it
	// holds them (themePack.h); the normal menu records what it decodes below.
	if (themePackTake(*this, filePath, fallback1, fallback2)) {
		if (fits(fit)) return;
		drop();
	}
	// A picture that is cut off, or says of itself what is not so, is none: the next one is looked for, in the end the menu's own.
	for (const std::string *path : {&filePath, &fallback1, &fallback2}) {
		for (const char *extension : extensions) {
			if (path->empty()) break;
			const std::string name = *path + extension;
			FILE *file = fopen(name.c_str(), "rb");
			if (!file) continue;
			_type = findType(file);
#ifdef HG_PROFILE
			hgProfileNote(name.c_str(), (u32)_type, 0);
#endif
			bool good = false;
			switch (_type) {
			case TextureType::PalettedGrf:
				nocashMessage("loading paletted");
				good = loadPaletted(file);
				break;
			case TextureType::Bmp:
			case TextureType::PalettedBmp:
				nocashMessage("loading bmp");
				good = loadBitmap(file);
				break;
			case TextureType::Png:
				nocashMessage("loading png");
				good = loadPNG(file, name);
				break;
			case TextureType::CompressedGrf:
				nocashMessage("loading compressed");
				good = loadCompressed(file);
				break;
			default:
				break;
			}
			fclose(file);
			if (good && fits(fit)) {
				themePackRecord(*this, filePath, fallback1, fallback2);
				return;
			}
			drop();
			_texWidth = _texHeight = 0;
		}
	}
	themePackRecord(*this, filePath, fallback1, fallback2);
}

TextureType Texture::findType(FILE *file) {

	fseek(file, 0, SEEK_SET);
	u32 magic[12] = {0};
	fread(&magic, sizeof(u32), 12, file);

	if (((u16)magic[0] & 0xffff) == BMP_ID('B', 'M')) {
		// Only 4 and 16 bit are supported currently
		if ((magic[7] & 0xFFFF) == 4)
			return TextureType::PalettedBmp;
		else if ((magic[7] & 0xFFFF) == 16)
			return TextureType::Bmp;
		return TextureType::Unknown;
	} else if (magic[0] == CHUNK_ID('\x89', 'P', 'N', 'G')) {
		return TextureType::Png;
	} else if (magic[0] == CHUNK_ID('R', 'I', 'F', 'F') && magic[2] == CHUNK_ID('G', 'R', 'F', ' ') &&
		magic[3] == CHUNK_ID('H', 'D', 'R', ' ') && magic[9] == CHUNK_ID('G', 'F', 'X', ' ')) {
		switch (magic[11] & 0xF0) {
		// may not be the case for general GRF, but for our case
		// We're going to assume all paletted textures are not compressed.
		case 0x00:
			return TextureType::PalettedGrf;
		// LZ77 Compressed
		case 0x10:
			return TextureType::CompressedGrf;
		default:
			return TextureType::Unknown;
		}
	}

	return TextureType::Unknown;
}

// The largest picture taken, by side and by dots: no theme needs more, and a larger one would take the menu's memory.
static constexpr u32 MostSide = 1024, MostDots = 256 * 1024, Screen = 256 * 192;

bool Texture::room(u32 words, u32 paletteLength) noexcept {
	_texture.reset(new (std::nothrow) u16[words]());
	if (paletteLength) _palette.reset(new (std::nothrow) u16[std::max<u32>(16, paletteLength)]());   // the chip and copy() take sixteen
	_paletteLength = paletteLength;
	return _texture && (!paletteLength || _palette);
}

bool Texture::sized() const noexcept {
	return _texWidth && _texHeight && _texWidth <= MostSide && _texHeight <= MostSide && _texWidth * _texHeight <= MostDots;
}

bool Texture::fits(Fit fit) const noexcept {
	const bool sprites = _type & TextureType::Paletted;
	switch (fit) {
	case Fit::Any: return true;
	case Fit::Screen: return screen();
	case Fit::Dots: return _type & TextureType::Bitmap && _texWidth <= 256 && _texHeight <= 192;
	case Fit::Sheet: return sprites;
	case Fit::Page: return sprites && screen();
	case Fit::Icon: return sprites && _texWidth == 32 && _texHeight >= 32;
	}
	return false;
}

// A sheet of sprites as the video chip counts it: its width a power of two.
bool Texture::sheet() const noexcept { return _texWidth >= 8 && !(_texWidth & (_texWidth - 1)); }

bool Texture::loadBitmap(FILE *file) noexcept {
	u8 head[54];
	fseek(file, 0, SEEK_SET);
	if (fread(head, 1, sizeof head, file) != sizeof head) return false;
	const auto word = [&head](int at) { return (u32)(head[at] | head[at + 1] << 8 | head[at + 2] << 16 | (u32)head[at + 3] << 24); };
	const u32 offset = word(10), headerSize = word(14), bitDepth = word(28) & 0xFFFF;
	_texWidth = word(18);
	_texHeight = word(22);
	const bool downwards = (s32)_texHeight < 0;               // some tools write the top row first
	if (downwards) _texHeight = -_texHeight;
	if (!sized() || headerSize > 0x10000 || (bitDepth == 4 ? !sheet() : bitDepth != 16)) return false;
	fseek(file, 0, SEEK_END);
	const u32 there = ftell(file);
	const u32 row = (_texWidth * bitDepth + 7) / 8, padded = (row + 3) & ~3;
	// Rows are filled up to four bytes; the files that are not are still taken.
	const u32 step = offset + padded * (_texHeight - 1) + row <= there ? padded : row;
	if (offset > there || step * (_texHeight - 1) + row > there - offset) return false;
	// Its own length of the dots is not asked: many tools write 0 there.
	_texLength = (_texWidth * _texHeight * bitDepth + 15) / 16;
	u32 colors = word(46);
	if (colors == 0 || colors > 16) colors = 16;
	if (!room(_texLength, bitDepth == 4 ? colors : 0)) return false;

	if (bitDepth == 4) {
		fseek(file, 0xE + headerSize, SEEK_SET);
		for (u32 i = 0; i < colors; i++) {
			u32 color;
			if (fread(&color, sizeof(u32), 1, file) != 1) return false;
			u8 r = lroundf(((color >> 16) & 0xFF) * 31 / 255.0f) & 0x1F;
			u8 g = lroundf(((color >> 8) & 0xFF) * 31 / 255.0f) & 0x1F;
			u8 b = lroundf((color & 0xFF) * 31 / 255.0f) & 0x1F;

			_palette[i] = BIT(15) | b << 10 | g << 5 | r;
			if (colorTable) {
				_palette[i] = colorTable[_palette[i] % 0x8000] | BIT(15);
			}
		}
	}

	for (uint y = 0; y < _texHeight; y++) {
		u8 *const to = (u8 *)_texture.get() + y * _texWidth * bitDepth / 8;
		const u32 bytes = _texWidth * bitDepth / 8;
		fseek(file, offset + (downwards ? y : _texHeight - y - 1) * step, SEEK_SET);
		if (fread(to, 1, bytes, file) != bytes) return false;

		if (bitDepth == 16) { // Filter
			for (uint x = 0; x < _texWidth; x++) {
				_texture[(y * _texWidth) + x] = bmpToDS(_texture[(y * _texWidth) + x]);
			}
		} else { // Swap nibbles
			for (uint x = 0; x < bytes; x++) to[x] = to[x] << 4 | to[x] >> 4;
		}
	}
	return true;
}

#ifndef HOME_GUEST
// The same dots as below out of the file and 50 KB; lodepng wants 0.4 MB for a wallpaper. False: nothing was changed, lodepng's turn.
bool Texture::loadPNGRows(const std::string &path) {
	FILE *const f = fopen(path.c_str(), "rb");
	if (!f)
		return false;
	setvbuf(f, NULL, _IONBF, 0);
	struct stat st;
	const u32 bytes = fstat(fileno(f), &st) == 0 && st.st_size > 0 && st.st_size <= 512 * 1024 ? st.st_size : 0;
	std::unique_ptr<u8[]> packed(bytes ? new (std::nothrow) u8[bytes] : nullptr);
	const bool whole = packed && fread(packed.get(), 1, bytes, f) == bytes;
	fclose(f);
	return whole && loadPNGRows(packed.get(), bytes);
}

bool Texture::loadPNGRows(const u8 *data, u32 size) {
	std::unique_ptr<PngRows> png(new (std::nothrow) PngRows);
	if (!png || !png->open(data, size))
		return false;
	std::unique_ptr<u16[]> dots(new (std::nothrow) u16[png->width * png->height]());
	if (!dots)
		return false;
	const u32 width = png->width;
	if (!png->run([&](u32 y, const PngRows::Dot *d) {
		u16 *to = &dots[y * width];
		for (u32 x = 0; x < width; ++x, ++d, ++to)
			if (d->a == 0xFF)
				*to = bmpToDS((d->r >> 3) << 10 | (d->g >> 3) << 5 | d->b >> 3);
	}))
		return false;
	_texWidth = width;
	_texHeight = png->height;
	_texLength = width * png->height;
	_texture = std::move(dots);
	return true;
}

// What the loaders will ask for, out of the file's own words: no more than the file holds, and no more dots than one screen has, for
// which the caller has seen to it that there is room.
static bool honest(TextureType type, const u8 *data, u32 size) {
	constexpr u32 Most = 256 * 192 * 2;
	const auto word = [&](u32 at) { u32 w = ~0u; if (at + 4 <= size) memcpy(&w, data + at, 4); return w; };
	switch (type) {
	case TextureType::PalettedGrf: return (word(44) >> 8) <= std::min(Most, size - 48);
	case TextureType::CompressedGrf: return word(40) >= 4 && word(40) <= std::min(Most, size - 44);
	case TextureType::Bmp:
	case TextureType::PalettedBmp: {
		const u32 w = word(18), h = word(22);
		return size >= 54 && w <= 1024 && h <= 1024 && word(34) <= std::min(Most, size) && w * h * (word(28) & 0xFFFF) / 8 <= (word(34) & ~1u);
	}
	case TextureType::Png: {
		const u32 w = __builtin_bswap32(word(16)), h = __builtin_bswap32(word(20));
		return w <= 1024 && h <= 1024 && w * h * 2 <= Most;
	}
	default: return true;
	}
}
// A picture that is not honest or not whole, or that wants lodepng, keeps its type and has no dots: it is read from its file then.
Texture::Texture(const u8 *data, u32 size) noexcept
	: _paletteLength(0), _texLength(0), _texCmpLength(0), _texHeight(0), _texWidth(0), _type(TextureType::Unknown) {
	FILE *const file = data && size ? fmemopen(const_cast<u8 *>(data), size, "rb") : nullptr;
	if (!file)
		return;
	_type = findType(file);
	bool whole = false;
	if (!honest(_type, data, size)) {}
	else if (_type == TextureType::PalettedGrf) whole = loadPaletted(file);
	else if (_type == TextureType::CompressedGrf) whole = loadCompressed(file);
	else if (_type == TextureType::Bmp || _type == TextureType::PalettedBmp) whole = loadBitmap(file);
	else if (_type == TextureType::Png) whole = loadPNGRows(data, size);
	fclose(file);
	if (!whole)
		_texture.reset();
}

#endif
bool Texture::loadPNG(FILE *file, const std::string &path) noexcept {
	// Its size stands at the front: a photo of the camera's is not unpacked to learn that it is too large.
	u8 head[24];
	fseek(file, 0, SEEK_SET);
	if (fread(head, 1, sizeof head, file) != sizeof head) return false;
	_texWidth = head[16] << 24 | head[17] << 16 | head[18] << 8 | head[19];
	_texHeight = head[20] << 24 | head[21] << 16 | head[22] << 8 | head[23];
	fseek(file, 0, SEEK_END);
	if (!sized() || ftell(file) > (1 << 20)) return false;
#ifndef HOME_GUEST
	if (loadPNGRows(path)) return true;
#endif
	std::vector<unsigned char> buffer;
	unsigned width = 0, height = 0;
	if (lodepng::decode(buffer, width, height, path) != 0 || width != _texWidth || height != _texHeight || buffer.size() / 4 != width * height) return false;
	_texLength = _texWidth * _texHeight;
	if (!room(_texLength, 0)) return false;

	// Convert to DS bitmap format
	for (uint i=0;i<_texLength;i++) {
		if (buffer[(i * 4) + 3] == 0xFF) { // Only keep full opacity pixels
			_texture[i] = bmpToDS((buffer[i * 4] >> 3) << 10 | (buffer[(i * 4) + 1] >> 3) << 5 | buffer[(i * 4) + 2] >> 3);
		}
	}
	return true;
}

bool Texture::loadPaletted(FILE *file) noexcept {

	GrfHeader header;
	fseek(file, 5 * sizeof(u32), SEEK_SET);
	if (fread(&header, sizeof(GrfHeader), 1, file) != 1) return false;

	_texHeight = header.texHeight;
	_texWidth = header.texWidth;

	// Skip 'G' 'F' 'X'[datasize]
	fseek(file, 2 * sizeof(u32), SEEK_CUR);
	u32 textureLengthInBytes = 0;
	if (fread(&textureLengthInBytes, sizeof(u32), 1, file) != 1) return false;

	_texLength = (textureLengthInBytes >> 9); // palette length in ints sizeof(unsigned int);
	if (!sized() || !sheet() || _texLength > MostDots || _texLength * 4 < _texWidth * _texHeight) return false;   // four dots in a word

	const long dots = ftell(file);
	// Skip 'P' 'A' 'L'[datasize]
	fseek(file, dots + _texLength * sizeof(u16) + 2 * sizeof(u32), SEEK_SET);
	u32 paletteLength = 0;
	if (fread(&paletteLength, sizeof(u32), 1, file) != 1) return false;
	paletteLength >>= 9; // palette length in shorts. / sizeof(unsighed shor)
	if (!paletteLength) return false;
	if (paletteLength > 16) paletteLength = 16;               // a dot has four bits; the tool writes all 256 unless told not to

	if (!room(_texLength, paletteLength) || fread(_palette.get(), sizeof(u16), paletteLength, file) != paletteLength) return false;
	fseek(file, dots, SEEK_SET);
	if (fread(_texture.get(), sizeof(u16), _texLength, file) != _texLength) return false;
	effectColorModePalette(_palette.get(), _paletteLength);
	return true;
}

// Whether the packed dots can be unpacked: the console's own routine reads on behind a cut end, and writes as much as they say.
static bool unpacks(const u8 *in, u32 bytes) {
	if (bytes < 4) return false;
	const u8 *const end = in + bytes;
	const u32 length = in[1] | in[2] << 8 | in[3] << 16;
	in += 4;
	for (u32 at = 0; at < length;) {
		if (in >= end) return false;
		u8 bits = *in++;
		if (!bits && length - at >= 8 && end - in >= 8) { in += 8; at += 8; continue; }
		for (int i = 0; i < 8 && at < length; ++i, bits <<= 1) {
			if (!(bits & 0x80)) { if (in >= end) return false; ++in; ++at; continue; }
			if (end - in < 2 || (u32)((in[0] & 15) << 8 | in[1]) + 1 > at) return false;
			at += (in[0] >> 4) + 3;
			in += 2;
		}
	}
	return true;
}

bool Texture::loadCompressed(FILE *file) noexcept {

	GrfHeader header;
	fseek(file, 5 * sizeof(u32), SEEK_SET);
	if (fread(&header, sizeof(GrfHeader), 1, file) != 1) return false;

	_texHeight = header.texHeight;
	_texWidth = header.texWidth;

	// Skip 'G' 'F' 'X'[datasize]
	fseek(file, sizeof(u32), SEEK_CUR);
	// read chunk length
	if (fread(&_texCmpLength, sizeof(u32), 1, file) != 1) return false; // this includes size of the header word
	if (!sized() || _texCmpLength > MostDots * 2 || !room((_texCmpLength + 1) >> 1, 0)) return false;
	_texCmpLength = fread(_texture.get(), sizeof(u8), _texCmpLength, file);

	if (!unpacks((const u8 *)_texture.get(), _texCmpLength)) return false;
	_texLength = (*((u32*)_texture.get()) >> 9); // palette length in ints sizeof(unsigned int);
	return *(u32 *)_texture.get() >> 8 <= Screen * sizeof(u16);   // copy() unpacks it whole, onto a screen
}

void Texture::applyPaletteEffect(Texture::PaletteEffect effect) {
	if (_type & TextureType::Paletted) {
		effect(_palette.get(), _paletteLength);
	}
}

void Texture::applyBitmapEffect(Texture::BitmapEffect effect) {
	if (_type & TextureType::Bitmap) {
		effect(_texture.get(), _texLength);
	}
}

void Texture::applyUserPaletteFile(const std::string &filePath, Texture::PaletteEffect fallbackEffect) {
	if (_type & TextureType::Paletted) {
		FILE *file = fopen(filePath.c_str(), "rb");
		if (file) {
			u16 *pal = _palette.get();
			int offset = ((useTwlCfg ? *(u8*)HG_RELOC(0x02000444) : PersonalData->theme) * _paletteLength);
			fseek(file, sizeof(u16) * offset, SEEK_SET);
			const int got = fread(pal, sizeof(u16), _paletteLength, file);   // a shorter file: the rest keeps the picture's own colours
			fclose(file);
			// swap palette bytes
			for (int i = 0; i < got; i++) {
				pal[i] = (pal[i] << 8 & 0xFF00) | pal[i] >> 8;
			}
		}
		else {
			fallbackEffect(_palette.get(), _paletteLength);
		}
	}
}

u16 Texture::bmpToDS(u16 val) {
	// Return 0 for #ff00ff
	if ((val & 0x7FFF) == 0x7C1F)
		return 0;

	val = ((val >> 10) & 31) | (val & (31 << 5)) | ((val & 31) << 10) | BIT(15);
	if (colorTable) {
		return colorTable[val % 0x8000] | BIT(15);
	}
	return val;
}

// `dst` holds one screen.
// LZ77 into main memory. The console's own routine runs from its slow memory, a byte at a time: a screen took it five refreshes, and a press that came meanwhile waited behind it.
__attribute__((target("arm"), optimize("O2"), noinline)) static void unpack(const u8 *from, u8 *to) {
	u32 left = from[1] | from[2] << 8 | from[3] << 16; from += 4;
	while (left) {
		u32 flags = u32(*from++) << 24;
		for (int i = 0; i < 8 && left; ++i, flags <<= 1) {
			if (!(flags >> 31)) { *to++ = *from++; --left; continue; }
			u32 n = (from[0] >> 4) + 3; const u8 *was = to - ((from[0] & 15) << 8 | from[1]) - 1; from += 2;
			if (n > left) n = left;
			left -= n;
			do *to++ = *was++; while (--n);
		}
	}
}

void Texture::copy(u16 *dst, bool vram) const {
	switch(_type) {
		case TextureType::PalettedGrf:
		case TextureType::PalettedBmp:
			for (u32 i = 0; i < std::min(_texWidth * _texHeight, Screen) / 2; i++) {
				u8 byte = ((u8 *)_texture.get())[i];
				*(dst++) = _palette[byte & 0xF];
				*(dst++) = _palette[byte >> 4];
			}
			break;
		case TextureType::Bmp:
		case TextureType::Png:
			tonccpy(dst, _texture.get(), std::min(_texLength, Screen) * sizeof(u16));
			break;
		case TextureType::CompressedGrf:
			if (!vram && *(const u8 *)_texture.get() == 0x10) unpack((const u8 *)_texture.get(), (u8 *)dst);
			else decompress((u8 *)_texture.get(), (u8 *)dst, vram ? LZ77Vram : LZ77);
			effectColorModeBmpPalette(dst, _texLength);
			break;
		case TextureType::Unknown:
		case TextureType::Bitmap: // ingore the bitfields
		case TextureType::Paletted:
		case TextureType::Compressed:
			break;
	}
}
