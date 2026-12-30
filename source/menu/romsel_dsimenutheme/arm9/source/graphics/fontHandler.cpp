#include <sys/stat.h>
// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "themePackIo.h"
#include "../homePaper.h"
#include "themeCircle.h"
#include "draw2d.h"
#include "common/dldiInternal.h"
// Modern-toolchain note: access()/F_OK (standard newlib POSIX, confirmed
// present in sys/unistd.h) are no longer pulled in transitively here.
#include <unistd.h>
#include "../navTransition.h"
#include "../navTrace.h"
#include "../navHistory.h"
#include "fontHandler.h"
#include "navSheetQueue.h"
#include "navSheetText.h"
#include "navFooter.h"
#include "../navSelectSheetView.h"
extern bool showdialogbox, dbox_showIcon;
#include "navControlBar.h"
#include "common/homeGuestFixed.h"
#include <nds/arm9/dldi.h>
#include <list>

#include "common/twlmenusettings.h"
#include "common/flashcard.h"
#include "common/logging.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "myDSiMode.h"
#include "startborderpal.h"
#include "TextEntry.h"
#include "ThemeConfig.h"
#include "ThemeTextures.h"
#include "themefilenames.h"
#include "paletteEffects.h"

FontGraphic *smallFont;
FontGraphic *largeFont;
FontGraphic *compactFont;
FontGraphic *esrbDescFont;

std::list<TextEntry> topText, bottomText;

bool shouldClear[] = {false, false};
#ifdef HOME_GUEST_HW
bool fontFromTheme;   // the theme brought its own letters (homeGuest/homePage.cpp)
#endif

// Checks if any of the specified files exists
// Crashes on CycloDS iEvolution
/*bool fileExists(std::vector<std::string_view> paths) {
	for (const std::string_view &path : paths) {
		if (access(path.data(), F_OK) == 0)
			return true;
	}

	return false;
}*/
bool fileExists(const char* path) {
	if (access(path, F_OK) == 0)
		return true;

	return false;
}

bool fontKeepLetter(const std::string &text, size_t i) {
	const std::u16string letters = FontGraphic::utf8to16(text);
	if (i >= letters.size()) return false;
	if (largeFont && letters[i] >= u' ') largeFont->keep(letters[i]);
	return true;
}

// The letters every screen may need, the one that says the card is gone included: Latin, and the menu's own words in
// whatever script they are.
static std::u16string letters(char16_t from, char16_t to) { std::u16string all; for (char16_t c = from; c <= to; c++) all += c; return all; }
void fontHoldText(const std::string *const *strings, size_t count) {
	FontGraphic *const fonts[] = {smallFont, largeFont == smallFont ? nullptr : largeFont};
	std::u16string text = letters(u' ', u'\u017F') + letters(u'\u2010', u'\u2026');   // in one go: they get one block of memory, and pieces that lie side by side one read
	for (size_t i = 0; i < count; i++) text += FontGraphic::utf8to16(*strings[i]);
	for (FontGraphic *f : fonts) if (f) f->hold(text);
}
#ifndef HOME_GUEST
// Another theme in the running menu waits for the plain ones only, a third of the reading; one of the others that its page shows is
// read as it is drawn. The menu's words in another script are all of them needed at once.
static int holdNext = 0;   // 1..4: the small font's accents, its signs and buttons, the same of the large one; 0: nothing is owed
void fontHoldFirst(const std::string *const *strings, size_t count) {
	for (size_t i = 0; i < count; i++) for (const char16_t c : FontGraphic::utf8to16(*strings[i])) if (c > u'\u017F' && (c < u'\u2010' || c > u'\u2026') && (c < u'\uE000' || c > u'\uE07F')) return fontHoldText(strings, count);
	const std::u16string plain = letters(u' ', u'~');
	smallFont->hold(plain);
	if (largeFont != smallFont) largeFont->hold(plain);
	holdNext = 1;
}
bool fontHoldOwes() { return holdNext != 0; }
void fontHoldStep() {
	if (!holdNext) return;
	(holdNext < 3 ? smallFont : largeFont)->hold(holdNext & 1 ? letters(u'\u007F', u'\u017F') : letters(u'\u2010', u'\u2026') + letters(u'\uE000', u'\uE006') + letters(u'\uE079', u'\uE07E'));
	holdNext = holdNext == 4 || (holdNext == 2 && largeFont == smallFont) ? 0 : holdNext + 1;
}
#endif

// The theme's own where it has one and that is wanted, else the chosen one, the default one, the menu's. A folder with only a small
// font has it for both.
static std::string fontsFolder() { return std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/extras/fonts/"; }
static std::string fontFolder() {
	if (ms().useThemeFont && (fileExists((TFN_FONT_SMALL_DSI).c_str()) || fileExists((TFN_FONT_SMALL).c_str()) || fileExists((TFN_FONT_LARGE_DSI).c_str()) || fileExists((TFN_FONT_LARGE).c_str())))
		return TFN_FONT_DIRECTORY;
	return fontsFolder() + ms().font;
}
static std::string fontFile(const std::string &folder, bool large) {
	const auto in = [&](const char *name) -> std::string {
		for (const char *end : {"-dsi.nftr", ".nftr"}) if (const std::string file = folder + name + end; fileExists(file.c_str())) return file;
		return "";
	};
	const char *const name = large ? "/large" : "/small";
	std::string file = in(name);
	if (file.empty() && large) file = in("/small");
	if (const std::string other = fontsFolder() + "Default" + name + ".nftr"; file.empty() && fileExists(other.c_str())) file = other;
	return file.empty() ? std::string("nitro:/graphics/font") + name + ".nftr" : file;
}

// Which they are is asked of the card a dozen times, some lines each: once for a theme.
struct FontFiles { std::string theme, small, large; };
static const FontFiles &fontFiles(bool anew = false) {
	static FontFiles f;
	if (const std::string theme = tfn().uiDirectory(); anew || f.theme != theme) {
		const std::string folder = fontFolder();
		f = {theme, fontFile(folder, false), fontFile(folder, true)};
	}
	return f;
}
void fontFilesLook() { fontFiles(true); }

#ifndef HOME_GUEST
void fontFileBytes(u32 &small, u32 &large) {
	const std::string a = fontFiles().small, b = fontFiles().large;
	struct stat st;
	const auto most = [&](const std::string &file) { return stat(file.c_str(), &st) ? 0 : std::min<u32>(st.st_size, FontTilePieces::Piece * FontTilePieces::Pool); };
	small = most(a);
	large = a == b ? 0 : most(b);
}
#endif

static std::string smallIs, largeIs;   // the files the two fonts are from
bool fontsStay() {
	return smallFont && largeFont && smallIs == fontFiles().small && largeIs == fontFiles().large;
}
#ifndef HOME_GUEST
std::string fontToCopy(ThemeFilenames &theme, bool large) {
	std::swap(tfn(), theme);
	const std::string file = large ? fontFiles().large : fontFiles().small, small = large ? fontFiles().small : "";
	std::swap(tfn(), theme);
	if (file == small) return "";
	const FontGraphic *const there = file == smallIs ? smallFont : file == largeIs ? largeFont : nullptr;
	if (there) themePackRecordFont(*there, file.c_str());
	return there ? "" : file;
}
#endif
void fontsLetGo() {
#ifndef HOME_GUEST
	holdNext = 0;
#endif
	smallIs.clear(); largeIs.clear();
	if (largeFont != smallFont) delete largeFont;   // a theme with only a small one has it under both names
	delete smallFont;
	smallFont = largeFont = nullptr;
}

// That file's letters. One that is no font: the folder's other one, the default one, the menu's own; `file` says which it was.
static FontGraphic *fontOf(std::string &file, bool large, bool useTileCache) {
	FontGraphic *font = new FontGraphic(file.c_str(), useTileCache);
	if (font->whole()) return font;
	const std::string name = std::string(large ? "/large" : "/small") + ".nftr";
	for (const std::string &next : {fontFolder() + name, fontsFolder() + "Default" + name, "nitro:/graphics/font" + name}) {
		if (next == file || (next[0] != 'n' && !fileExists(next.c_str()))) continue;
		delete font;
		font = new FontGraphic(next.c_str(), useTileCache);
		file = next;
		if (font->whole()) break;
	}
	return font;
}

void fontInit(bool live) {
	logPrint("fontInit() ");
	if (compactFont && !live) delete compactFont;
	if (!compactFont || !live) compactFont = new FontGraphic("nitro:/graphics/font/ds.nftr", false);

	// extern u32 rotatingCubesLoaded;
	// const bool useExpansionPak = (sys().isRegularDS() && ((*(u16*)(0x020000C0) != 0 && *(u16*)(0x020000C0) != 0x5A45) || *(vu16*)(0x08240000) == 1) && (*(u16*)(0x020000C0) != 0 || !rotatingCubesLoaded)
	// 						&& (io_dldi_data->disc.features & FEATURE_SLOT_NDS));
	const bool useTileCache = HG_GUEST_VALUE((!dsiFeatures() && !sys().dsDebugRam()), true); // Home: glyphs from the card (menuHome.cpp)

	// Load font graphics
	if (live && fontsStay()) {   // the next theme's are the same: only its copy hears of them
		themePackRecordFont(*smallFont, smallIs.c_str());
		if (largeFont != smallFont) themePackRecordFont(*largeFont, largeIs.c_str());
	} else {
		fontsLetGo();
		smallIs = fontFiles(!live).small; largeIs = fontFiles().large;
		const bool one = largeIs == smallIs;
		smallFont = fontOf(smallIs, false, useTileCache);
		if (one) { largeFont = smallFont; largeIs = smallIs; }
		else largeFont = fontOf(largeIs, true, useTileCache);
	}
#ifdef HOME_GUEST_HW
	fontFromTheme = fontFolder() == TFN_FONT_DIRECTORY;
#endif
	if (!live) fontColours();
	logPrint("Font inited\n");
}

void fontColours() {
	extern bool useTwlCfg;
	int themeColor = useTwlCfg ? *(u8*)HG_RELOC(0x02000444) : PersonalData->theme;

	// Load palettes
	u16 palette[] = {
		tc().fontPalette1(),
		tc().fontPalette2(),
		tc().fontPalette3(),
		tc().fontPalette4(),
		tc().fontPaletteDisabled1(),
		tc().fontPaletteDisabled2(),
		tc().fontPaletteDisabled3(),
		tc().fontPaletteDisabled4(),
		tc().fontPaletteTitlebox1(),
		tc().fontPaletteTitlebox2(),
		tc().fontPaletteTitlebox3(),
		tc().fontPaletteTitlebox4(),
		tc().fontPaletteDialog1(),
		tc().fontPaletteDialog2(),
		tc().fontPaletteDialog3(),
		tc().fontPaletteDialog4(),
		tc().fontPaletteOverlay1(),
		tc().fontPaletteOverlay2(),
		tc().fontPaletteOverlay3(),
		tc().fontPaletteOverlay4(),
		tc().fontPaletteUsername1(),
		tc().fontPaletteUsername2(),
		tc().fontPaletteUsername3(),
		tc().fontPaletteUsername4(),
		tc().fontPaletteDateTime1(),
		tc().fontPaletteDateTime2(),
		tc().fontPaletteDateTime3(),
		tc().fontPaletteDateTime4(),
	};
	u16 paletteSub[] = {
		tc().fontPalette1(),
		tc().fontPalette2(),
		tc().fontPalette3(),
		tc().fontPalette4(),
		tc().fontPaletteDisabled1(),
		tc().fontPaletteDisabled2(),
		tc().fontPaletteDisabled3(),
		tc().fontPaletteDisabled4(),
		tc().fontPaletteTitlebox1(),
		tc().fontPaletteTitlebox2(),
		tc().fontPaletteTitlebox3(),
		tc().fontPaletteTitlebox4(),
		tc().fontPaletteDialog1(),
		tc().fontPaletteDialog2(),
		tc().fontPaletteDialog3(),
		tc().fontPaletteDialog4(),
		tc().fontPaletteOverlay1(),
		tc().fontPaletteOverlay2(),
		tc().fontPaletteOverlay3(),
		tc().fontPaletteOverlay4(),
		tc().fontPaletteUsername1(),
		tc().fontPaletteUsername2(),
		tc().fontPaletteUsername3(),
		tc().fontPaletteUsername4(),
		tc().fontPaletteDateTime1(),
		tc().fontPaletteDateTime2(),
		tc().fontPaletteDateTime3(),
		tc().fontPaletteDateTime4(),
	};
	if (tc().usernameUserPalette()) {
		const int userPalOffset = 4 * (int)FontPalette::name;
		FILE *file = fopen((TFN_PALETTE_USERNAME).c_str(), "rb");
		if (file) {
			fseek(file, themeColor * 4 * sizeof(u16), SEEK_SET);
			fread(palette + userPalOffset, sizeof(u16), 4, file);
			fclose(file);
			// swap palette bytes
			for (int i = 0; i < 4; i++) {
				palette[userPalOffset + i] = (palette[userPalOffset + i] << 8 & 0xFF00) | palette[userPalOffset + i] >> 8;
				paletteSub[userPalOffset + i] = palette[userPalOffset + i];
			}
		}
		else {
			tonccpy(palette + userPalOffset, (tc().usernameEdgeAlpha() ? bmpPal_topSmallFontForAlpha : bmpPal_topSmallFont) + themeColor, 4 * sizeof(u16));
			tonccpy(paletteSub + userPalOffset, bmpPal_topSmallFont + themeColor, 4 * sizeof(u16));
		}
	}
	effectColorModePalette(palette, sizeof(palette) / sizeof(palette[0]));
	effectColorModePalette(paletteSub, sizeof(paletteSub) / sizeof(paletteSub[0]));
#ifndef HG_PAINTED
	tonccpy(BG_PALETTE + 1, paletteSub + 1, sizeof(palette) - sizeof(palette[0])); // entry 0 is on the screen already: d2Backdrop below
#else
	tonccpy(BG_PALETTE, paletteSub, sizeof(palette)); // For bottom screen
#endif
#ifndef HG_PAINTED
	d2Backdrop(); // entry 0 is what shows behind the base picture when it dims (draw2d.h)
#endif
#ifdef HOME_GUEST_HW
	tonccpy(BG_PALETTE_SUB + 1, palette + 1, sizeof(paletteSub) - sizeof(paletteSub[0])); // For top screen
	{ extern void homeTopBackdrop(u16); homeTopBackdrop(palette[0]); }   // entry 0 may be on the screen: the plain colour under a photo
#elif defined(HOME_GUEST)
	tonccpy(BG_PALETTE_SUB, palette, sizeof(paletteSub)); // For top screen
#else
	tonccpy(BG_PALETTE_SUB + 1, palette + 1, sizeof(paletteSub) - sizeof(paletteSub[0])); // For top screen
	BG_PALETTE_SUB[0] = themeCircleFirst(1, homePaperFirst(1, palette[0]));
#endif
	tex().dialogInk();
}

void esrbDescFontInit(bool dsFont) {
	esrbDescFont = new FontGraphic(dsFont ? "nitro:/graphics/font/ds.nftr" : "nitro:/graphics/font/small.nftr", false);
}

void esrbDescFontDeinit() {
	if (esrbDescFont)
		delete esrbDescFont;
	esrbDescFont = nullptr;
}

static std::list<TextEntry> &getTextQueue(bool top) {
	return top ? topText : bottomText;
}

// The SELECT keycap's enclosed interior, painted in the keyline colour on the
// TOP screen only - the same face rule the authored marks get (R13).
//
// The top-screen strips paint a 1px keyline beside all ink. Inside SELECT that
// keyline reaches almost every empty pixel, because the letters are 3px wide in
// a 27x9 box - but not quite all of them: seven pixels sit more than one pixel
// from any ink (right of the L, inside the C) and were left showing the
// backdrop through the key. Marking the whole interior as a face (level 1 with
// NAV_TEXT_FACE, FontGraphic.h) hands those seven to the same pass that
// already cleans the rest.
//
// SELECT'S OWN INK IS NOT TOUCHED. This only ever writes pixels the keycap left
// empty: the fill starts outside the 27x9 box and floods the background, so
// every pixel it marks is one the drawing above did not set. The bottom bar has
// no keyline and never gets a face, so that bar is byte-identical too.
static void selectButtonFace(int x0, int y0, int palette) {
    // 27 x 9 worked in a 29 x 11 frame, so the flood always has a border to
    // start from. Small enough to be a local; nothing is allocated.
    static const int W = NAV_SELECT_W + 2, H = NAV_SELECT_H + 2;
    u8 cell[W * H];
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int sx = x0 + x - 1, sy = y0 + y - 1;
            const bool ink = x > 0 && x <= NAV_SELECT_W && y > 0 && y <= NAV_SELECT_H
                && sx >= 0 && sx < 256 && sy >= 0 && sy < 192
                && FontGraphic::textBuf[1][sy * 256 + sx] == 4 * palette + 3;
            cell[y * W + x] = ink ? 2 : 0;   // 2 ink, 0 background, 1 reached
        }
    u16 stack[W * H];
    int sp = 0;
    cell[0] = 1;
    stack[sp++] = 0;
    while (sp) {
        const int c = stack[--sp], cx = c % W, cy = c / W;
        const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
        for (int k = 0; k < 4; ++k) {
            const int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
            const int ni = ny * W + nx;
            if (cell[ni]) continue;
            cell[ni] = 1;
            stack[sp++] = (u16)ni;
        }
    }
    for (int y = 1; y <= NAV_SELECT_H; ++y)
        for (int x = 1; x <= NAV_SELECT_W; ++x) {
            if (cell[y * W + x]) continue;   // ink, or reachable from outside
            const int sx = x0 + x - 1, sy = y0 + y - 1;
            if (sx >= 0 && sx < 256 && sy >= 0 && sy < 192)
                FontGraphic::textBuf[1][sy * 256 + sx] = (u8)(NAV_TEXT_FACE | (4 * palette + 1));
        }
}

FontGraphic *getFont(bool large) {
	return large ? largeFont : smallFont;
}

bool sheetRowsNeedMoreRoom(int top, int bottom) {
    return navSheetRowsNeedMoreRoom(bottomText, smallFont, largeFont, compactFont, top, bottom, ms().rtl());
}
bool sheetTextFits(std::string_view message, int width, int height) {
    return navSheetTextFits(FontGraphic::utf8to16(message), smallFont, largeFont, compactFont, width, height);
}

std::u16string sheetFooterText(std::string_view message) {
    return navSheetFooterText(FontGraphic::utf8to16(message), smallFont, largeFont, compactFont);
}

void fitDialogText() {
    navLayoutSheetText(bottomText, smallFont, largeFont, compactFont, false, ms().rtl());
}

static bool aheadSheet = false;
bool navTextAheadSheet() { return aheadSheet; }
const unsigned char *navTextAhead(void (*draw)(), bool sheet) {
	static u8 *ahead = nullptr;
	if (!ahead) ahead = new (std::nothrow) u8[256 * 192];
	if (!ahead || !bottomText.empty() || shouldClear[0] || FontGraphic::ahead()) return nullptr;
	const bool touched = FontGraphic::textTouched[0];
	FontGraphic::textTouched[0] = false;
	armFillMem32(ahead, 0, 256 * 192);
	FontGraphic::textBuf[0] = ahead; aheadSheet = sheet;
	const bool icon = dbox_showIcon;
	if (sheet) dbox_showIcon = false;
	navHeaderAhead(true);
	draw();
	navHeaderAhead(false);
	dbox_showIcon = icon;
	FontGraphic::textBuf[0] = FontGraphic::pageBuf[0]; aheadSheet = false;
	bottomText.clear(); shouldClear[0] = false;
	FontGraphic::textTouched[0] = touched || navTransitionActive();   // a row that moved meanwhile has put its words there
	return ahead;
}

void updateText(bool top, bool copyToScreen) {
	sassert(!top || !copyToScreen, "Top screen text must be copied\nmanually.");

	// Clear before redrawing
	if (shouldClear[top]) {
		armFillMem32(FontGraphic::textBuf[top], 0, 256 * 192);
		shouldClear[top] = false;
		FontGraphic::textTouched[top] = true;
	}

	// Draw text
	auto &text = getTextQueue(top);
	if (!text.empty()) FontGraphic::textTouched[top] = true;
	// Footer B: a sheet's control row leaves its body for the strip at its foot.
	if (!top && !navSelectViewActive()) navFooterSheetCapture(text);
	if (!top && !navSelectViewActive() && (showdialogbox || aheadSheet) && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL)
		navLayoutSheetText(text, smallFont, largeFont, compactFont, dbox_showIcon, ms().rtl());
	if (!top && !navSelectViewActive()) navFooterSheetPlace(text);
	for (auto it = text.begin(); it != text.end(); ++it) {
        if (it->selectButton) {
            // 3x5 letterforms inside a 27x9 pixel keycap, comparable in height
            // to the built-in D-pad glyph. No dependence on theme font width.
            //
            // NOT ONE PIXEL OF THIS DRAWING HAS CHANGED. The authored button
            // marks beside it were drawn to be its siblings, so it is the one
            // thing in the bar that had to stay exactly as it was.
            static const u8 letters[6][5] = {
                {7,4,7,1,7}, {7,4,6,4,7}, {4,4,4,4,7},
                {7,4,6,4,7}, {7,4,4,4,7}, {7,2,2,2,2}
            };
            auto dot = [&](int x, int y) {
                if (x >= 0 && x < 256 && y >= 0 && y < 192)
                    FontGraphic::textBuf[top][y * 256 + x] = 4 * (int)it->palette + 3;
            };
            for (int x = 2; x < 25; ++x) { dot(it->x + x, it->y); dot(it->x + x, it->y + 8); }
            for (int y = 2; y < 7; ++y) { dot(it->x, it->y + y); dot(it->x + 26, it->y + y); }
            dot(it->x + 1, it->y + 1); dot(it->x + 25, it->y + 1);
            dot(it->x + 1, it->y + 7); dot(it->x + 25, it->y + 7);
            for (int letter = 0; letter < 6; ++letter)
                for (int y = 0; y < 5; ++y)
                    for (int x = 0; x < 3; ++x)
                        if (letters[letter][y] & (4 >> x)) dot(it->x + 2 + letter * 4 + x, it->y + 2 + y);
            if (top) selectButtonFace(it->x, it->y, (int)it->palette);
            continue;
        }
		FontGraphic *font = it->compact ? compactFont : getFont(it->large);
		if (font)
			font->print(it->x, it->y, top, it->message, it->align, it->palette, false, it->control, it->scale);
	}
	text.clear();

	// Copy buffer to the screen
	if (!top && !aheadSheet) { navPaintHeader(); navTraceHud(3, 0); }
	// Published only when the page could differ from the last one published
	// (navPresentTextIfChanged): Browse's idle pass calls this every
	// iteration, and a publication writes 64 KB of VRAM - the 48 KB copy it
	// replaced was about 2 ms of that pass (lane/renderer-speed). Everything
	// that writes textBuf sets FontGraphic::textTouched (prints, marks, clears,
	// the header, the trace HUD, and fontTextTouched() from code that writes
	// it by hand).
	if (copyToScreen && !navTransitionOwnsText()) navPresentTextIfChanged();
}

void updateTextImg(u16* img, bool top) {
	if (top)	return;

	// Clear before redrawing
	if (shouldClear[top]) {
		armFillMem32(FontGraphic::textBuf[top], 0, 256 * 192);
		shouldClear[top] = false;
		FontGraphic::textTouched[top] = true;
	}

	// Draw text
	auto &text = getTextQueue(top);
	for (auto it = text.begin(); it != text.end(); ++it) {
		if (esrbDescFont)
			esrbDescFont->print(it->x, it->y, top, it->message, it->align, it->palette);
	}
	text.clear();

	u16 palette[] = {
		0x0000,
		0x6718,
		0x4A32,
		0x1064,
	};

	// Copy buffer to the image
	for (int i = 0; i < 256 * 192; i++) {
		if (FontGraphic::textBuf[top][i] != 0) {
			//img[i] = top ? BG_PALETTE[FontGraphic::textBuf[true][i]] : BG_PALETTE_SUB[FontGraphic::textBuf[false][i]];
			img[i] = palette[FontGraphic::textBuf[top][i]];
		}
	}
}

void clearText(bool top) {
	shouldClear[top] = true;
	if (!top) { navClearHeader(); navFooterSheetWiped(); }
}

void clearText() {
	clearText(true);
	clearText(false);
}

// Drops the lines printed since the last update, so a sheet can replace words already queued by its caller.
void dropQueuedText(bool top) {
	getTextQueue(top).clear();
}

void printSmall(bool top, int x, int y, std::string_view message, Alignment align, FontPalette palette, bool control) {
	getTextQueue(top).emplace_back(false, x, y, message, align, palette);
	getTextQueue(top).back().control = control;
}
void printSmall(bool top, int x, int y, std::u16string_view message, Alignment align, FontPalette palette, bool control) {
	getTextQueue(top).emplace_back(false, x, y, message, align, palette);
	getTextQueue(top).back().control = control;
}

void printLarge(bool top, int x, int y, std::string_view message, Alignment align, FontPalette palette) {
	getTextQueue(top).emplace_back(true, x, y, message, align, palette);
}
void printLarge(bool top, int x, int y, std::u16string_view message, Alignment align, FontPalette palette) {
	getTextQueue(top).emplace_back(true, x, y, message, align, palette);
}

int calcSmallFontWidth(std::string_view text) {
	if (smallFont)
		return smallFont->calcWidth(text);
	return 0;
}
int calcSmallFontWidth(std::u16string_view text) {
	if (smallFont)
		return smallFont->calcWidth(text);
	return 0;
}

int calcLargeFontWidth(std::string_view text) {
	if (largeFont)
		return largeFont->calcWidth(text);
	return 0;
}
int calcLargeFontWidth(std::u16string_view text) {
	if (largeFont)
		return largeFont->calcWidth(text);
	return 0;
}

// Ink widths and cap-height centres: what the control bars lay out on.
int calcSmallFontInk(std::string_view text, int *left) { return smallFont ? smallFont->calcInkWidth(text, left, true) : 0; }
int calcSmallFontInk(std::u16string_view text, int *left) { return smallFont ? smallFont->calcInkWidth(text, left, true) : 0; }
int calcCompactFontInk(std::u16string_view text, int *left) { return compactFont ? compactFont->calcInkWidth(text, left, true) : 0; }
int calcCompactFontInk(std::string_view text, int *left) { return calcCompactFontInk(FontGraphic::utf8to16(text), left); }

// The row through the middle of each control face's capitals, inside its tile.
int smallFontCapCentre(void) { return smallFont ? smallFont->capCentreRow() : 7; }
bool themeLettersClosed(int &inner, int &outer) {
	int in, out;
	return smallFont && largeFont && largeFont->closedLevels(inner, outer) && smallFont->closedLevels(in, out) && in == inner && out == outer;
}
int largeFontCapTop(void) { return largeFont ? largeFont->capCentreRow() - 5 : 0; }   // capitals: 9 to 11 rows about their centre
int compactFontCapCentre(void) { return compactFont ? compactFont->capCentreRow() : 5; }

// The glyph-box top row that puts this font's capitals on the bar axis.
int smallFontBarY(void) { return navBarTextY(smallFontCapCentre()); }
int compactFontBarY(void) { return navBarTextY(compactFontCapCentre()); }

// Mark to its word, ink to ink: one space of the control text, which is the
// system font's in both bars (navControlBar.h).
int smallFontMarkGap(void) { return smallFont ? navMarkWordGap(smallFont->calcWidth(u" ", true)) : 5; }
int compactFontMarkGap(void) { return compactFont ? navMarkWordGap(compactFont->calcWidth(u" ", true)) : 5; }

int calcSmallFontHeight(std::string_view text) { return calcSmallFontHeight(FontGraphic::utf8to16(text)); }
int calcSmallFontHeight(std::u16string_view text) {
	if (smallFont) {
		int pixels = 0;
		for (;;) {
			const auto end = text.find(u'\n');
			pixels += smallFont->lineHeight(text.substr(0, end));
			if (end == text.npos) break;
			text.remove_prefix(end+1);
		}
		return pixels;
	}

	return 0;
}

int calcLargeFontHeight(std::string_view text) { return calcLargeFontHeight(FontGraphic::utf8to16(text)); }
int calcLargeFontHeight(std::u16string_view text) {
	if (largeFont) {
		int pixels = 0;
		for (;;) {
			const auto end = text.find(u'\n');
			pixels += largeFont->lineHeight(text.substr(0, end));
			if (end == text.npos) break;
			text.remove_prefix(end+1);
		}
		return pixels;
	}

	return 0;
}

u8 smallFontHeight(void) {
	if (smallFont)
		return smallFont->height();
	return 0;
}

u8 largeFontHeight(void) {
	if (largeFont)
		return largeFont->height();
	return 0;
}

void printSelectButton(bool top, int x, int y, FontPalette palette) {
    auto &queue = getTextQueue(top);
    queue.emplace_back(false, x, y, std::string_view(), Alignment::left, palette);
    queue.back().selectButton = true;
}

void printCompact(bool top, int x, int y, std::u16string_view text, Alignment align, FontPalette palette, bool control) {
    getTextQueue(top).emplace_back(false, x, y, text, align, palette);
    getTextQueue(top).back().compact = true;
    getTextQueue(top).back().control = control;
}
void printCompact(bool top, int x, int y, std::string_view text, Alignment align, FontPalette palette, bool control) {
    printCompact(top,x,y,FontGraphic::utf8to16(text),align,palette,control);
}
int calcCompactFontWidth(std::u16string_view text) { return compactFont->calcWidth(text); }
bool compactFontCovers(std::u16string_view text) { return compactFont->covers(text); }
int calcCompactSheetFontWidth(std::u16string_view text) {
    auto *font = navCompactFace(text, smallFont, compactFont);
    if (font && !font->covers(text) && font->covers(text, true))
        return compactFont->calcWidth(text, true);
    return font ? FontGraphic::scaled(font->calcWidth(text), navCompactScale(font, compactFont)) : 0;
}
int compactFontHeight() { return compactFont->height(); }
int compactSheetFontHeight() { return std::max(int(compactFont->height()), FontGraphic::scaled(smallFont->height(), 6)); }

void printSheetBody(bool top, int x, int y, int bottom, std::u16string_view message, unsigned age) {
    auto &queue = getTextQueue(top);
    queue.emplace_back(false, x, y, message, Alignment::left, FontPalette::dialog);
    const unsigned pages = navFitPromptBody(queue.back(), smallFont, largeFont, compactFont, {x,y,238,bottom}, age/300);
    if (pages > 1)
        printCompact(top, 238, 16, std::to_string((age/300)%pages+1)+"/"+std::to_string(pages), Alignment::right, FontPalette::dialog);
}
void printSheetBody(bool top, int x, int y, int bottom, std::string_view message, unsigned age) {
    printSheetBody(top, x, y, bottom, FontGraphic::utf8to16(message), age);
}
