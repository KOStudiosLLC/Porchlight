#include "navStatusInk.h"
#include "FontGraphic.h"
#include "fontMapRead.h"
#include "themePackIo.h"
#include "navButtonMarks.h"
#include "navArabicMarks.h"
#include "navSystemFont.h"
#include <new>
#include <algorithm>

#include "common/logging.h"
#include "common/tonccpy.h"

alignas(32) u8 KEPT(FontGraphic::pageBuf)[2][256 * 192] KEPT_ROOM(u8[2][256 * 192]);     // filled by words
u8 *FontGraphic::textBuf[2] = {FontGraphic::pageBuf[0], FontGraphic::pageBuf[1]};
// // Increase to two if adding top screen support
bool FontGraphic::textTouched[2] = {true, true};
#ifdef HOME_GUEST_HW
bool FontGraphic::plain;
#endif

namespace {
bool arabicCombining(char16_t c) {
	// Intercept only the two missing supplements. Other marks already present
	// in an NFTR keep their existing glyph and coverage behaviour.
	return c == 0x064D || c == 0x0651;
}
struct MarkedArabic {
	std::u16string glyphs;
	std::vector<char16_t> marks;
	bool hasMarks = false;
	bool valid = true;
};
MarkedArabic prepareArabic(std::u16string_view text) {
	MarkedArabic out;
	out.glyphs.reserve(text.size()); out.marks.reserve(text.size());
	for (char16_t c : text) {
		if (arabicCombining(c)) {
			out.hasMarks = true;
			// Only the two shipped clusters have licensed, measured supplements.
			const bool supported = (c == 0x0651 && !out.glyphs.empty() && out.glyphs.back() == u'ل') ||
			                       (c == 0x064D && !out.glyphs.empty() && out.glyphs.back() == u'ر');
			if (supported && !out.marks.back()) { out.marks.back() = c; continue; }
			out.valid = false;
			c = 0xFFFD; // Invalid or orphan mark remains visible if printed.
		}
		out.glyphs.push_back(c); out.marks.push_back(0);
	}
	return out;
}
} // namespace

std::map<char16_t, std::array<char16_t, 3>> FontGraphic::arabicPresentationForms = {
	// Initial, Medial, Final
	{u'آ', {u'آ', u'ﺂ', u'ﺂ'}}, // Alef with madda above
	{u'أ', {u'أ', u'ﺄ', u'ﺄ'}}, // Alef with hamza above
	{u'ؤ', {u'ؤ', u'ﺆ', u'ﺆ'}}, // Waw with hamza above
	{u'إ', {u'إ', u'ﺈ', u'ﺈ'}}, // Alef with hamza below
	{u'ئ', {u'ﺋ', u'ﺌ', u'ﺊ'}}, // Yeh with hamza above
	{u'ا', {u'ا', u'ﺎ', u'ﺎ'}}, // Alef
	{u'ب', {u'ﺑ', u'ﺒ', u'ﺐ'}}, // Beh
	{u'ة', {u'ة', u'ﺔ', u'ﺔ'}}, // Teh marbuta
	{u'ت', {u'ﺗ', u'ﺘ', u'ﺖ'}}, // Teh
	{u'ث', {u'ﺛ', u'ﺜ', u'ﺚ'}}, // Theh
	{u'ج', {u'ﺟ', u'ﺠ', u'ﺞ'}}, // Jeem
	{u'ح', {u'ﺣ', u'ﺤ', u'ﺢ'}}, // Hah
	{u'خ', {u'ﺧ', u'ﺨ', u'ﺦ'}}, // Khah
	{u'د', {u'د', u'ﺪ', u'ﺪ'}}, // Dal
	{u'ذ', {u'ذ', u'ﺬ', u'ﺬ'}}, // Thal
	{u'ر', {u'ر', u'ﺮ', u'ﺮ'}}, // Reh
	{u'ز', {u'ز', u'ﺰ', u'ﺰ'}}, // Zain
	{u'س', {u'ﺳ', u'ﺴ', u'ﺲ'}}, // Seen
	{u'ش', {u'ﺷ', u'ﺸ', u'ﺶ'}}, // Sheen
	{u'ص', {u'ﺻ', u'ﺼ', u'ﺺ'}}, // Sad
	{u'ض', {u'ﺿ', u'ﻀ', u'ﺾ'}}, // Dad
	{u'ط', {u'ﻃ', u'ﻄ', u'ﻂ'}}, // Tah
	{u'ظ', {u'ﻇ', u'ﻈ', u'ﻆ'}}, // Zah
	{u'ع', {u'ﻋ', u'ﻌ', u'ﻊ'}}, // Ain
	{u'غ', {u'ﻏ', u'ﻐ', u'ﻎ'}}, // Ghain
	{u'ػ', {u'ػ', u'ػ', u'ػ'}}, // Keheh with two dots above
	{u'ؼ', {u'ؼ', u'ؼ', u'ؼ'}}, // Keheh with three dots below
	{u'ؽ', {u'ؽ', u'ؽ', u'ؽ'}}, // Farsi yeh with inverted v
	{u'ؾ', {u'ؾ', u'ؾ', u'ؾ'}}, // Farsi yeh with two dots above
	{u'ؿ', {u'ؿ', u'ؿ', u'ؿ'}}, // Farsi yeh with three docs above
	{u'ـ', {u'ـ', u'ـ', u'ـ'}}, // Tatweel
	{u'ف', {u'ﻓ', u'ﻔ', u'ﻒ'}}, // Feh
	{u'ق', {u'ﻗ', u'ﻘ', u'ﻖ'}}, // Qaf
	{u'ك', {u'ﻛ', u'ﻜ', u'ﻚ'}}, // Kaf
	{u'ل', {u'ﻟ', u'ﻠ', u'ﻞ'}}, // Lam
	{u'م', {u'ﻣ', u'ﻤ', u'ﻢ'}}, // Meem
	{u'ن', {u'ﻧ', u'ﻨ', u'ﻦ'}}, // Noon
	{u'ه', {u'ﻫ', u'ﻬ', u'ﻪ'}}, // Heh
	{u'و', {u'و', u'ﻮ', u'ﻮ'}}, // Waw
	{u'ى', {u'ﯨ', u'ﯩ', u'ﻰ'}}, // Alef maksura
	{u'ي', {u'ﻳ', u'ﻴ', u'ﻲ'}}, // Yeh

	{u'ﻻ', {u'ﻻ', u'ﻼ', u'ﻼ'}}, // Ligature lam with alef
};

// Specifically the Arabic letters that have supported presentation forms
bool FontGraphic::isArabic(char16_t c) {
	return (c >= 0x0622 && c <= 0x064A) || c == 0xFEFB;
}

bool FontGraphic::isStrongRTL(char16_t c) {
	// Hebrew, Arabic, or RLM
	return (c >= 0x0590 && c <= 0x05FF) || (c >= 0x0600 && c <= 0x06FF) || (c >= 0xFE70 && c <= 0xFEFC) || c == 0x200F;
}

bool FontGraphic::isWeak(char16_t c) {
	return c < 'A' || (c > 'Z' && c < 'a') || (c > 'z' && c < 127);
}

bool FontGraphic::isNumber(char16_t c) {
	return c >= '0' && c <= '9';
}

char16_t FontGraphic::arabicForm(char16_t current, char16_t prev, char16_t next) {
	if (isArabic(current)) {
		// If previous should be connected to
		if ((prev >= 0x626 && prev <= 0x62E && prev != 0x627 && prev != 0x629) || (prev >= 0x633 && prev <= 0x64A && prev != 0x648)) {
			if (isArabic(next)) // If next is arabic, medial
				return arabicPresentationForms[current][1];
			else // If not, final
				return arabicPresentationForms[current][2];
		} else {
			if (isArabic(next)) // If next is arabic, initial
				return arabicPresentationForms[current][0];
			else // If not, isolated
				return current;
		}
	}

	return current;
}

const NavArabicMarkGlyph *FontGraphic::arabicMarkGlyph(std::u16string_view text, size_t base, char16_t mark) const {
	const auto *face = navArabicMarksForFace(tileHeight);
	if (!face || base >= text.size()) return nullptr;
	const char16_t prev = base ? text[base-1] : 0;
	char16_t formed;
	if (mark == 0x0651 && text[base] == u'ل' && base+1 < text.size() && text[base+1] == u'ا')
		formed = arabicForm(u'ﻻ', prev, base+2 < text.size() ? text[base+2] : 0);
	else if (mark == 0x064D && text[base] == u'ر')
		formed = arabicForm(text[base], prev, base+1 < text.size() ? text[base+1] : 0);
	else return nullptr;
	return navArabicMarkFor(face, mark, formed);
}

int FontGraphic::lineHeight(std::u16string_view text) const {
	const auto marked = prepareArabic(text);
	if (!marked.hasMarks || !marked.valid) return tileHeight;
	int above = 0, below = 0;
	for (size_t i=0; i<marked.marks.size(); ++i) {
		if (!marked.marks[i]) continue;
		const auto *glyph = arabicMarkGlyph(marked.glyphs, i, marked.marks[i]);
		if (!glyph) return tileHeight;
		above = std::max(above, -int(glyph->top));
		below = std::max(below, int(glyph->top) + glyph->h - int(tileHeight));
	}
	return tileHeight + above + below;
}

// v14 emulator diagnostic only. It makes the first null-width use observable
// without claiming a production recovery or changing a physical-card artifact.
bool FontGraphic::diagnosticFontWidthsReady(const char* caller) const {
	if (fontWidths) {
		return true;
	}

	static const FontGraphic* reported[8] = {};
	bool known = false;
	for (auto& entry : reported) {
		if (entry == this) {
			known = true;
			break;
		}
		if (!entry) {
			entry = this;
			break;
		}
	}
	if (!known) {
		logPrint("fontdiag invalid caller=%s this=%08lx file=%08lx tiles=%d widths=%08lx\n",
			caller, (unsigned long)this, (unsigned long)file, tileAmount, (unsigned long)fontWidths);
	}
	return false;
}

#ifdef HG_PROFILE
extern "C" void hgProfileNote(const char *text, u32 a, u32 b);   // rig profiling builds (runtime/hgProfile.c)
#endif

template <class T> static T *fontRoom(size_t count, bool must) { return must ? new T[count] : new (std::nothrow) T[count]; }

// The file's tables and letters. False: no memory, no font, or not whole (fontInit() takes the next file then). tablesOnly: for the copy of a theme, which leaves a large font's letters out.
bool FontGraphic::read(FILE *file, bool must, bool tablesOnly) {
	// Get file size
	fseek(file, 0, SEEK_END);
	u32 fileSize = ftell(file);

	// Skip font info
	fseek(file, 0x14, SEEK_SET);
	tileOffset = fgetc(file);
	fseek(file, tileOffset-1, SEEK_CUR);
	tileOffset += 0x20;

	// Load glyph info
	u32 chunkSize = 0;
	fread(&chunkSize, 4, 1, file);
	tileWidth = fgetc(file);
	tileHeight = fgetc(file);
	fread(&tileSize, 2, 1, file);

	// Load character glyphs. A file that is no font, or one cut off in front of its letters' widths, is left empty here;
	// a letter is never larger than its place, nor are there more than fit.
	if (!tileWidth || !tileHeight || tileWidth > 64 || tileHeight > 64 || tileSize < (tileWidth * tileHeight + 3) / 4 ||
	    chunkSize < 0x10 + tileSize || (u32)tileOffset + 0x10 > fileSize || chunkSize - 0x10 > fileSize - tileOffset) {
		tileWidth = tileHeight = 0;
		return false;
	}
	tileAmount = std::min<u32>((chunkSize - 0x10) / tileSize, 0xFFFF);
	const bool without = tablesOnly && (u32)tileSize * tileAmount > ThemePackFontTiles;
	fseek(file, 4, SEEK_CUR);
	if (useTileCache) {
		fontTiles = fontRoom<u8>(tileSize * (tileAmount>tileCacheCount ? tileCacheCount : tileAmount), must);
	} else {
		const u32 bytes = tileSize * tileAmount;
		if (without) {}
		else if (bytes > FontTileBlocks::Smallest) {
			pieces.begin(fileno(file), ftell(file), tileSize, tileAmount);
			pieces.pool = fontTiles = fontRoom<u8>(pieces.poolBytes(), must);
		} else if ((fontTiles = fontRoom<u8>(bytes, must))) fread(fontTiles, tileSize, tileAmount, file);
	}

	// Load character widths
	fseek(file, 0x24, SEEK_SET);
	u32 locHDWC = 0;
	fread(&locHDWC, 4, 1, file);
	fseek(file, locHDWC-4, SEEK_SET);
	fread(&chunkSize, 4, 1, file);
	fseek(file, 8, SEEK_CUR);
	fontWidths = fontRoom<u8>(3 * tileAmount, must);
	if (fontWidths) {
		const int got = fread(fontWidths, 3, tileAmount, file);
		for (int i = got; i < tileAmount; i++) {          // no width of its own: the letter's whole place
			fontWidths[i * 3] = 0;
			fontWidths[i * 3 + 1] = fontWidths[i * 3 + 2] = tileWidth;
		}
		if (locHDWC < 4 || got <= 0) {
			delete[] fontWidths;
			fontWidths = nullptr;
		}
	}

	// Load character maps. A map may name a tile the font does not have -
	// a type-1 map marks each character it skips with tile 0xFFFF, and
	// Mario Kart DS's theme font has them - so every write is bounded by the
	// tiles this font carries: the unbounded one put two bytes 128 KB past
	// the end of fontMap when that theme loaded.
	fontMap = fontRoom<u16>(tileAmount, must);
	if (fontMap) memset(fontMap, 0, tileAmount * sizeof(u16));   // a letter no map names is none, not what lay there

	if (!(whole() || (without && fontWidths && fontMap)) || !nftrReadMaps(file, fileSize, fontMap, tileAmount, must)) {
		delete[] fontMap; fontMap = nullptr; tileAmount = 0;   // the rest goes with the font
		return false;
	}
	questionMark = getCharIndex(0xFFFD);
	if (questionMark == 0)
		questionMark = getCharIndex('?');
	return true;
}

#ifndef HOME_GUEST
FontGraphic::FontGraphic(FILE *there) { if (!read(there, false, true)) tileAmount = 0; }
#endif

FontGraphic::FontGraphic(const char* path, const bool set_useTileCache, const bool must) {
	// logPrint("FontGraphic::FontGraphic(%s, false)\n\n", path);
#ifdef HG_PROFILE
	hgProfileNote(path, set_useTileCache, 0);
#endif

	useTileCache = set_useTileCache;
	file = fopen(path, "rb");
	// Home: the tables below come from the prepared theme when it holds this
	// font (themePack.h); the normal menu records what the reads below make.
	if (file && themePackTakeFont(*this, path)) {
		// (the file stays open: a tile-cache font reads its glyphs from it)
	} else if (file) {
		if (!read(file, must, false)) {
			logPrint("font: %s is none, not whole, or no memory for it\n", path);
			fclose(file); file = nullptr;
			return;
		}
		themePackRecordFont(*this, path);
	}
	logPrint("fontdiag ctor path=%s this=%08lx file=%08lx tiles=%d widths=%08lx\n",
		path, (unsigned long)this, (unsigned long)file, tileAmount, (unsigned long)fontWidths);
}

FontGraphic::~FontGraphic(void) {
	if (file)
		fclose(file);
	if (fontTiles && !(packed && !useTileCache && !pieces.on()))
		delete[] fontTiles;
	if (packed) {
		delete[] packed;
		return;
	}
	if (fontWidths)
		delete[] fontWidths;
	if (fontMap)
		delete[] fontMap;
}

u8 FontGraphic::cacheSlot(u16 index) {
	int at = -1;
	for (int i = 0; i < tileCacheCount && at < 0; i++) {
		if (cacheAllocated[i] && indexCache[i] == index) return i;
		if (!cacheAllocated[i]) at = i;
	}
	for (int n = 0; at < 0 && n < tileCacheCount; n++) {
		if (++nextCachePos >= tileCacheCount) nextCachePos = 0;
		if (!cacheKept[nextCachePos]) at = nextCachePos;
	}
	if (at < 0) at = 0;
	cacheAllocated[at] = true;
	indexCache[at] = index;
	if (file) {
		fseek(file, tileOffset + (index * tileSize), SEEK_SET);
		fread(fontTiles + (at * tileSize), tileSize, 1, file);
	}
	return at;
}

void FontGraphic::hold(const std::u16string &text) {
	if (!pieces.on()) return;
	std::vector<uint32_t> letters;
	letters.reserve(text.size());
	for (char16_t c : text) letters.push_back(getCharIndex(c));
	pieces.hold(letters);
}

// One pixel of a packed 2-bits-per-pixel tile, 0..3.
static inline int tileLevel(const u8 *tile, int tileWidth, int x, int y) {
	const int n = y * tileWidth + x;
	return (tile[n >> 2] >> ((3 - (n & 3)) * 2)) & 3;
}

void FontGraphic::blitGlyph(const u8 *tile, u8 *dst, int glyphY, int palette, int scale) {
	for (int i = 0; i < tileHeight; i++) {
		for (int j = 0; j < tileWidth; j++) {
			const int n = i * tileWidth + j;
			const u8 px = tile[n / 4] >> ((3 - (n % 4)) * 2) & 3;
			if (px) {
				u8 &out = dst[(glyphY + i * scale / 8) * 256 + j * scale / 8];
				// Max coverage preserves one-pixel strokes when a sheet uses 6/8
				// or 7/8 size. At 8/8 this is exactly the ordinary glyph raster.
				const u8 level = scale == 8 ? px : std::max<int>(out & 3, px);
				out = 4 * palette + level;
			}
		}
	}
}

// One glyph's packed tile, whichever way this font stores them. `scratch` is
// only touched on the tile-cache path (a DS without DSi RAM), where the tile
// has to come off the card; on a DSi the whole font is already resident and
// this is a pointer into it. Returns nullptr if the font failed to load.
// Room for one letter read from the card (Home, the DS): 24 x 24 dots at two bits. With 64 bytes the large letters of four themes (19 x 19:
// 92) were never measured there, and Home set a page three rows higher than the menu.
const u8 *FontGraphic::tileFor(u16 index, Letter &scratch) {
	if (!fontTiles || index >= tileAmount)
		return nullptr;
	if (!useTileCache)
		return pieces.on() ? pieces.get(index) : fontTiles + index * tileSize;
	if (!file || tileSize > LetterBytes)
		return nullptr;
	fseek(file, tileOffset + (index * tileSize), SEEK_SET);
	if (fread(scratch, 1, tileSize, file) != tileSize)
		return nullptr;
	return scratch;
}

// The row through the middle of this font's CAPITALS, inside the glyph tile.
//
// Every bar in the menu hangs on one axis - screen row 181 - and everything on
// it is placed from this number rather than from its own ink: a word's glyph
// box goes at 181 - capCentreRow(), and a mark's centre row goes on the word's
// cap centre (navMarkTop). That is what stops the baseline moving when a label
// happens to have a descender, and what lets Persona's font - whose capitals
// sit a row lower in the tile than the stock font's - line up with the SELECT
// keycap instead of a pixel below it.
//
// Measured once per font from its own H, on the pixels at level 2 or 3 - the
// strokes the designer drew, not the faint level-1 feather an anti-aliaser lays
// beside them. That is not a detail: on the stock font H carries a level-1 row
// above its cap line and none below it, so the silhouette measures 2..11 and
// puts the centre on 6, a row below where the capitals are drawn. The same
// rows the old crisp rule measured, on every font it was measured on: stock
// small.nftr rows 3..11 -> 7, the compact ds.nftr 1..9 -> 5, Persona's
// small-dsi 4..12 -> 8. A font with no level-2 pixel in its H (a 1-bit font
// drawn at level 1) is measured on all of its ink instead.
u8 FontGraphic::capCentreRow() {
	if (capCentre)
		return capCentre;
	// The tile's own middle, used only if this font has no H at all.
	capCentre = (u8)((tileHeight ? tileHeight - 1 : 0) / 2);
	if (!fontMap || tileAmount <= 0)
		return capCentre;
	const u16 index = getCharIndex('H');
	if (fontMap[index] != 'H')
		return capCentre;                // getCharIndex fell back to '?'
	u8 scratch[LetterBytes];
	const u8 *tile = tileFor(index, scratch);
	if (!tile)
		return capCentre;
	for (int floor = 2; floor >= 1; --floor) {
		int first = -1, last = -1;
		for (int y = 0; y < tileHeight; ++y) {
			for (int x = 0; x < tileWidth; ++x) {
				if (tileLevel(tile, tileWidth, x, y) < floor)
					continue;
				if (first < 0)
					first = y;
				last = y;
				break;
			}
		}
		if (first >= 0) {
			capCentre = (u8)((first + last) / 2);
			break;
		}
	}
	return capCentre;
}

bool FontGraphic::closedLevels(int &inner, int &outer) {
	inner = outer = 0;
	u8 dots[24 * 24] = {}, scratch[LetterBytes];
	if (!fontMap || tileAmount <= 0 || tileWidth > 24 || tileHeight > 24) return false;
	const u16 index = getCharIndex('H');
	const u8 *tile = fontMap[index] == 'H' ? tileFor(index, scratch) : nullptr;
	if (!tile) return false;
	for (int y = 0; y < tileHeight; ++y) for (int x = 0; x < tileWidth; ++x) dots[y * 24 + x] = tileLevel(tile, tileWidth, x, y);
	return nav_ink_closed(dots, 24, tileWidth, tileHeight, &inner, &outer);
}

// Is this font's lettering BOLD - does the stem of a letter carry two whole
// pixels of ink across? What gives this face's control text the system font's
// bold weight (controlWeight): Persona 5's heavy lettering, and the words on its
// bars in a one-pixel line under it read as another theme's.
//
// Measured once, like capCentreRow(), on the letters that are nothing but
// stems - H I l n u h d b - over the three rows below the capitals' centre,
// where each of them is a stem or a bowl's side, never a bar. Every run of ink
// there at most four pixels long is one stroke's cross-section, weighed as its
// levels add up: level 3 is a whole pixel of ink, 2 two thirds, 1 a third. The
// median stroke decides, and two whole pixels (6) or more is bold. On the fonts
// the menu can load: the stock small font's strokes weigh 4 (a pixel and its
// faint neighbour), ds.nftr's and the pixel-font themes' 3, the serif themes'
// 5 (The Legend of Zelda, Hollow Knight), Persona 5's, Chrono Trigger's and
// Mario Kart DS's 6. A font with fewer than four strokes to weigh is not bold.
bool FontGraphic::stemsBold(void) {
	if (bold >= 0)
		return bold;
	bold = 0;
	if (!fontMap || tileAmount <= 0)
		return false;
	static const char16_t stems[] = {u'H', u'I', u'l', u'n', u'u', u'h', u'd', u'b'};
	const int centre = capCentreRow();
	u8 stroke[64];
	int count = 0;
	u8 scratch[LetterBytes];
	for (const char16_t c : stems) {
		const u16 index = getCharIndex(c);
		if (fontMap[index] != c)
			continue;                    // getCharIndex fell back to '?'
		const u8 *tile = tileFor(index, scratch);
		if (!tile)
			continue;
		for (int y = centre + 1; y <= centre + 3 && y < tileHeight; ++y) {
			for (int x = 0; x < tileWidth;) {
				if (!tileLevel(tile, tileWidth, x, y)) {
					++x;
					continue;
				}
				int ink = 0, run = 0;
				for (; x < tileWidth && tileLevel(tile, tileWidth, x, y); ++x, ++run)
					ink += tileLevel(tile, tileWidth, x, y);
				if (run <= 4 && count < 64)
					stroke[count++] = (u8)ink;
			}
		}
	}
	if (count < 4)
		return false;
	for (int i = 1; i < count; ++i)      // the lower median, of at most 64 small numbers
		for (int j = i; j > 0 && stroke[j - 1] > stroke[j]; --j) {
			const u8 t = stroke[j];
			stroke[j] = stroke[j - 1];
			stroke[j - 1] = t;
		}
	bold = stroke[(count - 1) / 2] >= 6;
	return bold;
}

// The weight this face's control text takes: bold where its own lettering is.
// The menu's compact face (ds.nftr, one-pixel strokes) is never bold, so the
// case's strips, the tightest of the bars, keep the regular weight in every
// theme: the Details strip's four groups measure 227 px in the bold, and its
// 240 px would leave them 4 px apart - closer than a mark sits to its word.
int FontGraphic::controlWeight(void) {
	return stemsBold() ? NAV_SYSFONT_BOLD : NAV_SYSFONT_REGULAR;
}

// One authored mark into textBuf, exactly as the SELECT keycap is drawn: const
// row bitmasks stamped at one ink level, no font tile, no sprite, no SD read.
//
// The FACE - the mark's enclosed interior - is written only on the TOP screen,
// and only as palette level 1. The top screen paints a 1px keyline beside all
// ink (drawGameCaseControls), which would otherwise leave backdrop-coloured
// specks in the middle of a ring or a tab; level 1 is what that pass repaints
// in the keyline colour. The bottom bar has no keyline, so a face there would
// be a visible grey blob, and it is never written.
void FontGraphic::drawMark(int index, int x, int y, bool top, int palette, int scale) {
	textTouched[top] = true;
	const int w = navMarks[index].w, h = navMarks[index].h;
	const int markTop = navMarkTop(index, 0, capCentreRow());
	const u8 ink = (u8)(4 * palette + 3);
	const u8 face = (u8)(NAV_TEXT_FACE | (4 * palette + 1));
	for (int row = 0; row < h; ++row) {
		const int py = y + (markTop + row) * scale / 8;
		if (py < 0 || py >= 192)
			continue;
		for (int col = 0; col < w; ++col) {
			const int px = x + col * scale / 8;
			if (px < 0 || px >= 256)
				continue;
			if (navMarkInkAt(index, col, row))
				textBuf[top][py * 256 + px] = ink;
			else if (top && navMarkFaceAt(index, col, row))
				textBuf[top][py * 256 + px] = face;
		}
	}
}

u16 FontGraphic::getCharIndex(char16_t c) {
	// Try a binary search
	int left = 0;
	int right = tileAmount - 1;

	while (left <= right) {
		int mid = left + ((right - left) / 2);
		if (fontMap[mid] == c) {
			return mid;
		}

		if (fontMap[mid] < c) {
			left = mid + 1;
		} else {
			right = mid - 1;
		}
	}

	return questionMark;
}

bool FontGraphic::glyph(char16_t c, Letter &scratch, Glyph &out) {
	if (!fontMap || !fontWidths || tileAmount <= 0) return false;
	const u16 index = getCharIndex(c);
	if (index >= tileAmount || fontMap[index] != c) return false;
	const u8 *tile = tileFor(index, scratch);
	if (!tile) return false;
	out = {tile, tileWidth, tileHeight, fontWidths[index * 3], fontWidths[index * 3 + 2]};
	return true;
}

std::u16string FontGraphic::utf8to16(std::string_view text) {
	std::u16string out;
	const auto next = [&text](uint i) { return i < text.size() ? text[i] & 0x3F : 0; };   // a name may end in the middle of a letter
	for (uint i=0;i<text.size();) {
		char16_t c = 0;
		if (!(text[i] & 0x80)) {
			c = text[i++];
		} else if ((text[i] & 0xE0) == 0xC0) {
			c  = (text[i] & 0x1F) << 6 | next(i + 1);
			i += 2;
		} else if ((text[i] & 0xF0) == 0xE0) {
			c  = (text[i] & 0x0F) << 12 | next(i + 1) << 6 | next(i + 2);
			i += 3;
		} else {
			i++; // out of range or something (This only does up to 0xFFFF since it goes to a U16 anyways)
		}
		out += c;
	}
	return out;
}

bool FontGraphic::covers(std::u16string_view text, bool control) {
	if (control && navSysFontCovers(text.data(), text.size())) return true;
	if (!fontMap || !fontWidths) return false;
	const auto marked = prepareArabic(text);
	if (marked.hasMarks) {
		if (!marked.valid) return false;
		text = marked.glyphs;
		for (size_t i = 0; i < text.size(); ++i)
			if (marked.marks[i] && !arabicMarkGlyph(text, i, marked.marks[i])) return false;
	}
	auto has = [&](char16_t c) { const auto index = getCharIndex(c); return index < tileAmount && fontMap[index] == c; };
	for (size_t i = 0; i < text.size(); ++i) {
		char16_t c = text[i];
		if (c == u'\n' || navMarkIndex(c) >= 0) continue;
		const char16_t prev = i ? text[i-1] : 0, next = i+1 < text.size() ? text[i+1] : 0;
		if (c == u'ل' && next == u'ا') {
			c = arabicForm(u'ﻻ', prev, i+2 < text.size() ? text[i+2] : 0); ++i;
		} else c = arabicForm(c, prev, next);
		if (!has(c)) return false;
		// Either bracket direction can be used by the bidi renderer.
		const char16_t brackets[] = u"()[]<>";
		for (int k = 0; k < 6; ++k) if (c == brackets[k] && !has(brackets[k ^ 1])) return false;
	}
	return true;
}

int FontGraphic::calcWidth(std::u16string_view text, bool control) {
	if (control && navSysFontCovers(text.data(), text.size()))
		return navSysTextWidth(text.data(), text.size(), controlWeight());
	if (!diagnosticFontWidthsReady("calcWidth")) {
		return 0;
	}
	const auto marked = prepareArabic(text);
	if (marked.hasMarks) {
		int width = 0;
		text = marked.glyphs;
		for (size_t i=0; i<text.size(); ++i) {
			if (text[i] == u'ل' && i+1 < text.size() && text[i+1] == u'ا') {
				const char16_t shaped = arabicForm(u'ﻻ', i ? text[i-1] : 0, i+2 < text.size() ? text[i+2] : 0);
				width += fontWidths[getCharIndex(shaped)*3+2]; ++i;
			} else if (const int button = plain ? -1 : navMarkIndex(text[i]); button >= 0) {
				width += navMarkAdvance(button, i+1 < text.size() ? text[i+1] : 0);
			} else {
				const char16_t shaped = arabicForm(text[i], i ? text[i-1] : 0, i+1 < text.size() ? text[i+1] : 0);
				width += fontWidths[getCharIndex(shaped)*3+2];
			}
		}
		return width;
	}

	uint x = 0;

	for (auto it = text.begin(); it != text.end(); ++it) {
		// An authored mark advances by its own ink width, not by a font glyph's
		// advance box, so every call site that centres or right-aligns a string
		// containing one measures what is actually drawn.
		const int mark = plain ? -1 : navMarkIndex((uint16_t)*it);
		if (mark >= 0) {
			x += navMarkAdvance(mark, (it + 1) != text.end() ? (uint16_t)*(it + 1) : 0);
			continue;
		}
		if (*it == u'ل' && it+1 != text.end() && *(it+1) == u'ا') {
			const u16 index = getCharIndex(arabicForm(u'ﻻ', it > text.begin() ? *(it-1) : 0, it+2 != text.end() ? *(it+2) : 0));
			x += fontWidths[(index * 3) + 2]; ++it; continue;
		}
		u16 index = getCharIndex(arabicForm(*it, it > text.begin() ? *(it - 1) : 0, it < text.end() - 1 ? *(it + 1) : 0));
		x += fontWidths[(index * 3) + 2];
	}

	return x;
}

// The VISIBLE extent of a printed string - first inked column to last - and
// where that ink starts relative to the print position.
//
// calcWidth() returns the advance box, which carries blank columns on both
// sides; laying a control bar out on that is what would put a mark 5 pixels
// from one word and 6 from another. The glyph box in the font's own width table
// is not the answer either: measured on the stock font, it claims a zero left
// bearing for M, O, B and P while the drawn glyph starts a column in, so it
// over-reports every label by one or two pixels.
//
// Control text the system font draws is measured from that font's tables,
// which are tight, so the answer is exact without touching a pixel.
//
// Anything else is measured off the tile: for each glyph, the first and last
// column carrying any ink at all, the faint anti-aliased edge included,
// because that is what print() lays down. Nothing is rasterised into a
// buffer, so this is safe to call while the other screen's text buffer is
// holding live text, which laying out the bottom bar does.
int FontGraphic::calcInkWidth(std::u16string_view text, int *leftOut, bool control) {
	if (control && navSysFontCovers(text.data(), text.size()))
		return navSysTextInk(text.data(), text.size(), leftOut, controlWeight());
	if (!diagnosticFontWidthsReady("calcInkWidth")) {
		if (leftOut)
			*leftOut = 0;
		return 0;
	}
	const auto marked = prepareArabic(text);
	if (marked.hasMarks) text = marked.glyphs;

	int x = 0, left = -1, right = 0;
	u8 scratch[LetterBytes];
	for (auto it = text.begin(); it != text.end(); ++it) {
		const int mark = navMarkIndex((uint16_t)*it);
		if (mark >= 0) {
			// An authored mark's ink fills its own box by construction, which
			// the packet's art lint checks, so its extent needs no measuring.
			if (left < 0)
				left = x;
			right = x + navMarks[mark].w;
			x += navMarkAdvance(mark, (it + 1) != text.end() ? (uint16_t)*(it + 1) : 0);
			continue;
		}
		const size_t offset = it - text.begin();
		const bool ligature = *it == u'ل' && offset+1 < text.size() && text[offset+1] == u'ا';
		const char16_t shaped = ligature
			? arabicForm(u'ﻻ', offset ? text[offset-1] : 0, offset+2 < text.size() ? text[offset+2] : 0)
			: arabicForm(*it, it > text.begin() ? *(it - 1) : 0, it < text.end() - 1 ? *(it + 1) : 0);
		const u16 index = getCharIndex(shaped);
		const u8 *tile = tileFor(index, scratch);
		if (tile) {
			const int bearing = fontWidths[index * 3];
			int first = -1, last = -1;
			for (int col = 0; col < tileWidth; ++col) {
				for (int row = 0; row < tileHeight; ++row) {
					if (!tileLevel(tile, tileWidth, col, row))
						continue;
					if (first < 0)
						first = col;
					last = col;
					break;
				}
			}
			if (first >= 0) {
				const int glyphLeft = x + bearing + first;
				if (left < 0) left = glyphLeft;
				else if (marked.hasMarks) left = std::min(left, glyphLeft);
				right = marked.hasMarks ? std::max(right, x + bearing + last + 1) : x + bearing + last + 1;
			}
			if (marked.hasMarks && marked.marks[offset]) {
				if (const auto *glyph = arabicMarkGlyph(text, offset, marked.marks[offset])) {
					const int markLeft = x + bearing + glyph->left;
					left = left < 0 ? markLeft : std::min(left, markLeft);
					right = std::max(right, markLeft + glyph->w);
				}
			}
		}
		x += fontWidths[(index * 3) + 2];
		if (ligature) ++it;
	}
	if (leftOut)
		*leftOut = left < 0 ? 0 : left;
	return left < 0 ? 0 : right - left;
}

int FontGraphic::controlHeight(void) {
	const int reach = capCentreRow() + NAV_SYSFONT_CAP_CENTRE + NAV_SYSFONT_BELOW + 1;
	return reach > tileHeight ? reach : tileHeight;
}

// Control text in the system font, on this font's frame: the capitals stand
// where this font's would, their middle row on this font's capCentreRow(), so
// every bar that places its words from capCentreRow() puts them on its axis
// whichever font draws them. Lines are this font's height apart, as print()
// spaces them; the alignments measure what this path draws. The weight is this
// face's (controlWeight).
void FontGraphic::printControl(int x, int y, bool top, std::u16string_view text, Alignment align, FontPalette palette) {
	textTouched[top] = true;
	const u8 ink = (u8)(4 * (int)palette + 3);
	const u8 face = top ? (u8)(NAV_TEXT_FACE | (4 * (int)palette + 1)) : 0;
	const int baseline = y + capCentreRow() + NAV_SYSFONT_CAP_CENTRE;
	const int weight = controlWeight();
	int line = 0;
	for (;;) {
		const size_t newline = text.find(u'\n');
		const std::u16string_view part = text.substr(0, newline);
		int left = x;
		if (align == Alignment::center)
			left = (256 - navSysTextWidth(part.data(), part.size(), weight)) / 2 + x;
		else if (align == Alignment::right)
			left = x - navSysTextWidth(part.data(), part.size(), weight);
		navSysTextDraw(textBuf[top], 256, 192, left, baseline + line * tileHeight,
		               part.data(), part.size(), ink, face, weight);
		if (newline == text.npos)
			break;
		text = text.substr(newline + 1);
		++line;
	}
}

ITCM_CODE void FontGraphic::print(int x, int y, bool top, std::u16string_view text, Alignment align, FontPalette palette, bool rtl, bool control, int scale) {
    if (text.empty()) return;
	textTouched[top] = true;
    // A bidi run cannot cross a line boundary. Previously left-aligned Hebrew
    // mixed with Latin walked a whole multiline message backwards, joining
    // pieces of different rows and exceeding their measured widths. Decide
    // direction independently on each authored/wrapped line, for every alignment.
    if (text.find(u'\n') != text.npos) {
        while (!text.empty()) {
            const auto end = text.find(u'\n');
            print(x, y, top, text.substr(0, end), align, palette, rtl, control, scale);
            if (end == text.npos) break;
            const auto line = text.substr(0, end);
            text.remove_prefix(end + 1); y += scaled(control ? controlHeight() : lineHeight(line), scale);
        }
        return;
    }
	if (control && navSysFontCovers(text.data(), text.size())) {
		printControl(x, y, top, text, align, palette);
		return;
	}
	if (!diagnosticFontWidthsReady("print")) {
		return;
	}
	const std::u16string_view logicalText = text;
	const auto marked = prepareArabic(text);
	int extraAbove = 0;
	if (marked.hasMarks) {
		bool valid = marked.valid;
		for (size_t i=0; valid && i<marked.marks.size(); ++i) {
			if (!marked.marks[i]) continue;
			const auto *glyph = arabicMarkGlyph(marked.glyphs, i, marked.marks[i]);
			if (!glyph) valid = false;
			else extraAbove = std::max(extraAbove, -int(glyph->top));
		}
		if (!valid) {
			std::u16string visible(logicalText);
			for (auto &c : visible) if (arabicCombining(c)) c = 0xFFFD;
			print(x, y, top, std::u16string_view(visible), align, palette, rtl, control, scale);
			return;
		}
		text = marked.glyphs;
	}

	// If RTL isn't forced, check for RTL text
	if (!rtl) {
		for (const auto c : text) {
			if (isStrongRTL(c)) {
				rtl = true;
				break;
			}
		}
	}
	auto ltrBegin = text.end(), ltrEnd = text.end();

	// Adjust x for alignment
	switch(align) {
		case Alignment::left: {
			break;
		} case Alignment::center: {
			size_t newline = text.find('\n');
			while (newline != text.npos) {
				print(x, y, top, text.substr(0, newline), align, palette, rtl);
				text = text.substr(newline + 1);
				newline = text.find('\n');
				y += tileHeight;
			}

			x = ((256 - scaled(calcWidth(logicalText), scale)) / 2) + x;
			break;
		} case Alignment::right: {
			size_t newline = text.find('\n');
			while (newline != text.npos) {
				print(x - calcWidth(text.substr(0, newline)), y, top, text.substr(0, newline), Alignment::left, palette, rtl);
				text = text.substr(newline + 1);
				newline = text.find('\n');
				y += tileHeight;
			}
			x = x - scaled(calcWidth(logicalText), scale);
			break;
		}
	}
	const int xStart = x;

	// Loop through string and print it
	for (auto it = (rtl ? text.end() - 1 : text.begin()); true; it += (rtl ? -1 : 1)) {
		// If we hit the end of the string in an LTR section of an RTL
		// string, it may not be done, if so jump back to printing RTL
		if (it == (rtl ? text.begin() - 1 : text.end())) {
			if (ltrBegin == text.end() || (ltrBegin == text.begin() && ltrEnd == text.end())) {
				break;
			} else {
				it = ltrBegin;
				ltrBegin = text.end();
				rtl = true;
			}
		}

		// If at the end of an LTR section within RTL, jump back to the RTL
		if (it == ltrEnd && ltrBegin != text.end()) {
			if (ltrBegin == text.begin() && (!isWeak(*ltrBegin) || isNumber(*ltrBegin)))
				break;

			it = ltrBegin;
			ltrBegin = text.end();
			rtl = true;
		// If in RTL and hit a non-RTL character that's not punctuation, switch to LTR
		} else if (rtl && !isStrongRTL(*it) && (!isWeak(*it) || isNumber(*it))) {
			// Save where we are as the end of the LTR section
			ltrEnd = it + 1;

			// Go back until an RTL character or the start of the string
			bool allNumbers = true;
			while (!isStrongRTL(*it) && it != text.begin()) {
				// Check for if the LTR section is only numbers,
				// if so they won't be removed from the end
				if (allNumbers && !isNumber(*it) && !isWeak(*it))
					allNumbers = false;
				it--;
			}

			// Save where we are to return to after printing the LTR section
			ltrBegin = it;

			// If on an RTL char right now, add one
			if (isStrongRTL(*it)) {
				it++;
			}

			// Remove all punctuation and, if the section isn't only numbers,
			// numbers from the end of the LTR section
			if (allNumbers) {
				while (isWeak(*it) && !isNumber(*it)) {
					if (it != text.begin())
						ltrBegin++;
					it++;
				}
			} else {
				while (isWeak(*it)) {
					if (it != text.begin())
						ltrBegin++;
					it++;
				}
			}

			// But then allow all numbers directly touching the strong LTR or with 1 weak between
			while ((it - 1 >= text.begin() && isNumber(*(it - 1))) || (it - 2 >= text.begin() && isWeak(*(it - 1)) && isNumber(*(it - 2)))) {
				if (it - 1 != text.begin())
					ltrBegin--;
				it--;
			}

			rtl = false;
		}

		if (*it == '\n') {
			x = xStart;
			y += tileHeight;
			continue;
		}

		// An authored button mark. This is the one hook the whole family needs:
		// every place the menu prints a mark - both control bars, the details
		// action row, the SELECT menu, preferences, the launch screens, the
		// cover inspector, and any translated string that used \a \b \x \y \l
		// \r \d - prints it as one of these private-use code points, so drawing
		// them here covers all of them at once and no call site has to change.
		{
			const int mark = plain ? -1 : navMarkIndex((uint16_t)*it);
			if (mark >= 0) {
				drawMark(mark, xStart + (x-xStart) * scale / 8, y, top, (int)palette, scale);
				// The kern that binds an L tab to an R tab only applies in
				// drawing order; by the time a mark is reached the bidi pass
				// above has already switched to LTR for it.
				x += navMarkAdvance(mark, (!rtl && (it + 1) != text.end()) ? (uint16_t)*(it + 1) : 0);
				continue;
			}
		}

		// Brackets are flipped in RTL
		u16 index;
		size_t markBase = it - text.begin();
		if (rtl) {
			switch(*it) {
				case '(':
					index = getCharIndex(')');
					break;
				case ')':
					index = getCharIndex('(');
					break;
				case '[':
					index = getCharIndex(']');
					break;
				case ']':
					index = getCharIndex('[');
					break;
				case '<':
					index = getCharIndex('>');
					break;
				case '>':
					index = getCharIndex('<');
					break;
				case u'ا':
					// لا ligature
					if (it > text.begin() && *(it - 1) == u'ل') {
						index = getCharIndex(arabicForm(u'ﻻ', it - 1 > text.begin() ? *(it - 2) : 0, it < text.end() - 1 ? *(it + 1) : 0));
						markBase = (it - text.begin()) - 1;
						--it;
						break;
					}

					// fall through
				default:
					index = getCharIndex(arabicForm(*it, it > text.begin() ? *(it - 1) : 0, it < text.end() - 1 ? *(it + 1) : 0));
					break;
			}
		} else {
			index = getCharIndex(*it);
		}

        // Keep separators and their neighbouring letters on the same baseline.
		const int glyphY = y + scaled(extraAbove, scale);
        const int glyphX = xStart + (x-xStart + fontWidths[index * 3]) * scale / 8;
        const bool room = plain ? x >= 0 && x + fontWidths[index * 3 + 2] < 256 && glyphY >= 0 && glyphY + tileHeight < 192 :
            glyphX >= 0 && glyphX + scaled(tileWidth, scale) <= 256 && glyphY >= 0 && glyphY + scaled(tileHeight, scale) <= 192;
		if (useTileCache) {
			const u8 cachePos = cacheSlot(index);

			// Don't draw off screen chars
			if (room) {
				u8 *dst = textBuf[top] + glyphX;
				const u8 *tile = fontTiles + (cachePos * tileSize);
				blitGlyph(tile, dst, glyphY, (int)palette, scale);
			}
		} else {
			// Don't draw off screen chars
			if (room) {
				u8 *dst = textBuf[top] + glyphX;
				const u8 *tile = pieces.on() ? pieces.get(index) : fontTiles + index * tileSize;
				if (tile) blitGlyph(tile, dst, glyphY, (int)palette, scale);
			}
		}
		if (marked.hasMarks && markBase < marked.marks.size() && marked.marks[markBase]) {
			const auto *glyph = arabicMarkGlyph(text, markBase, marked.marks[markBase]);
			if (glyph) for (int row=0; row<glyph->h; ++row) {
				const int py = y + (extraAbove + glyph->top + row) * scale / 8;
				if (py < 0 || py >= 192) continue;
				for (int col=0; col<glyph->w; ++col) {
					const int px = xStart + (x-xStart + fontWidths[index*3] + glyph->left + col) * scale / 8;
					if (px < 0 || px >= 256) continue;
					const u8 ink = glyph->ink[row*((glyph->w+3)/4) + col/4];
					const u8 level = (ink >> ((3-(col&3))*2)) & 3;
					if (!level) continue;
					u8 &dst = textBuf[top][py*256+px];
					dst = 4*(int)palette + (scale == 8 ? level : std::max<int>(dst & 3, level));
				}
			}
		}

		x += fontWidths[(index * 3) + 2];
	}
}

// Footer B's text (graphics/navFooterStrip.h): the system font from this file's
// copy of its tables, so the footer does not keep a second one.
int navFooterTextInk(const char16_t *s, size_t n, int *left, int weight) { return navSysTextInk(s, n, left, weight); }
void navFooterTextDraw(uint8_t *buf, int w, int h, int x, int baseline, const char16_t *s, size_t n,
                       uint8_t ink, int weight) {
	navSysTextDraw(buf, w, h, x, baseline, s, n, ink, 0, weight);
}
bool navFooterTextCovers(const char16_t *s, size_t n) { return navSysFontCovers(s, n); }
