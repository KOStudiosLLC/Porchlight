// system_text_layout_test.cpp - the control bars laid out and drawn by the
// product's own code, in the system font, and measured pixel by pixel.
//
// Built by system_text_layout_test.py, which compiles this file together with
// the menu's real FontGraphic.cpp and includes slices it cuts out of the real
// fontHandler.cpp, navLibrary.cpp, gameOverview.cpp and ThemeTextures.cpp
// (sliced.inc): the footer's layout and draw, the Details hint strips, and the
// page strip's measuring. Nothing here restates a layout rule; it only feeds
// the menu's code the states it can be in and reads what it drew.
//
// argv: <root> <back-labels.txt> <small font .nftr> <regular|bold|any>
// The last says which weight of the system font the bars drawn in that face
// must take (FontGraphic::controlWeight): the tree's own small font the regular,
// the test's emboldened copy of it the bold; a theme font given on the command
// line either. The case's strips are the compact face's, regular in every run.
// Prints one line per failure, then PASS or FAIL.

#include <nds.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "common/tonccpy.h"
#include "fontHandler.h"
#include "navControlBar.h"
#include "navSystemFont.h"
#include "pagerLayout.h"

// This harness loads NFTR files directly; no prepared Home theme pack exists.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}

FontGraphic *smallFont = nullptr, *largeFont = nullptr, *compactFont = nullptr;

// ---------------------------------------------------------------- the state
struct TWLSettings {
	enum { EThemeDSi = 0, ETheme3DS = 1 };
	int theme = EThemeDSi;
	bool macroMode = false;
};
static TWLSettings settingsState;
static TWLSettings &ms() { return settingsState; }
bool showLshoulder = true, showRshoulder = true;

enum class NavSelectionAction { None, Open, Back, Play };
static std::string STR_NAV_OPEN = "Open", STR_BACK = "Back", STR_NAV_PLAY = "Play";
static std::string STR_PAGER_PREV = "Prev", STR_PAGER_NEXT = "Next";
static unsigned statePrimary = KEY_Y;
static NavSelectionAction stateSelection = NavSelectionAction::Play;
static bool stateRecent = true;
bool navLibraryEnabled() { return true; }
bool navLibraryRecent() { return stateRecent; }
unsigned navLibraryPrimaryAction() { return statePrimary; }
NavSelectionAction navLibrarySelectionAction() { return stateSelection; }
const std::string &navLibraryActionLabel(NavSelectionAction action) {
	static const std::string empty;
	switch (action) {
		case NavSelectionAction::Open: return STR_NAV_OPEN;
		case NavSelectionAction::Back: return STR_BACK;
		case NavSelectionAction::Play: return STR_NAV_PLAY;
		default: return empty;
	}
}
static int stateInterior = 0;
static bool gameCaseItemSelectable(int = -1) { return true; }

// ------------------------------------------------------- the text queue
// What the menu queues, drawn afterwards by the real FontGraphic::print, the
// way fontHandler.cpp's updateText() draws it.
struct Queued {
	bool top, compact, select, control;
	int x, y;
	std::u16string text;
	Alignment align;
	FontPalette palette;
};
static std::vector<Queued> queued;
static void enqueue(bool top, bool compact, bool select, bool control, int x, int y,
                    std::u16string text, Alignment align, FontPalette palette) {
	queued.push_back({top, compact, select, control, x, y, std::move(text), align, palette});
}
void printSmall(bool top, int x, int y, std::string_view m, Alignment a, FontPalette p, bool c) {
	enqueue(top, false, false, c, x, y, FontGraphic::utf8to16(m), a, p);
}
void printSmall(bool top, int x, int y, std::u16string_view m, Alignment a, FontPalette p, bool c) {
	enqueue(top, false, false, c, x, y, std::u16string(m), a, p);
}
void printCompact(bool top, int x, int y, std::u16string_view m, Alignment a, FontPalette p, bool c) {
	enqueue(top, true, false, c, x, y, std::u16string(m), a, p);
}
void printCompact(bool top, int x, int y, std::string_view m, Alignment a, FontPalette p, bool c) {
	enqueue(top, true, false, c, x, y, FontGraphic::utf8to16(m), a, p);
}
void printSelectButton(bool top, int x, int y, FontPalette p) {
	enqueue(top, false, true, true, x, y, u"", Alignment::left, p);
}
void clearText(bool top) {
	queued.erase(std::remove_if(queued.begin(), queued.end(), [&](const Queued &q) { return q.top == top; }),
	             queued.end());
}

#include "sliced.inc"

// ------------------------------------------------------------ the checks
static int failures = 0;
static bool quiet = false;      // negative controls count failures without printing them
static void fail(const char *fmt, ...) {
	++failures;
	if (quiet)
		return;
	va_list ap;
	va_start(ap, fmt);
	std::printf("FAIL ");
	std::vprintf(fmt, ap);
	std::printf("\n");
	va_end(ap);
}
static std::string narrow(const std::u16string &s) {
	std::string out;
	for (char16_t c : s) {
		if (c < 0x80) out += (char)c;
		else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
		else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
	}
	return out;
}

// The SELECT keycap, drawn as fontHandler.cpp draws it: a 27 x 9 box of ink.
static void drawSelect(uint8_t *buf, int x0, int y0, uint8_t ink) {
	auto dot = [&](int x, int y) { if (x >= 0 && x < 256 && y >= 0 && y < 192) buf[y * 256 + x] = ink; };
	for (int x = 2; x < 25; ++x) { dot(x0 + x, y0); dot(x0 + x, y0 + 8); }
	for (int y = 2; y < 7; ++y) { dot(x0, y0 + y); dot(x0 + 26, y0 + y); }
}

// Draw one screen's queue into FontGraphic::textBuf, as updateText() would.
static int shift = 0;           // negative control: move every print down by this
static bool forceTheme = false; // negative control: draw control text in the theme font
static void rasterise(bool top) {
	std::memset(FontGraphic::textBuf[top], 0, 256 * 192);
	for (const Queued &q : queued) {
		if (q.top != top)
			continue;
		if (q.select) {
			drawSelect(FontGraphic::textBuf[top], q.x, q.y + shift, (uint8_t)(4 * (int)q.palette + 3));
			continue;
		}
		FontGraphic *font = q.compact ? compactFont : smallFont;
		font->print(q.x, q.y + shift, top, q.text, q.align, q.palette, false, q.control && !forceTheme);
	}
}

struct Box { int x0, y0, x1, y1; bool any; };
static Box inkIn(const uint8_t *buf, int x0, int x1, int y0, int y1) {
	Box b = {1 << 30, 1 << 30, -1, -1, false};
	for (int y = std::max(0, y0); y <= std::min(191, y1); ++y)
		for (int x = std::max(0, x0); x <= std::min(255, x1); ++x) {
			const uint8_t v = buf[y * 256 + x];
			if (!v || (v & NAV_TEXT_FACE)) continue;
			b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x);
			b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
			b.any = true;
		}
	return b;
}

// Is the word at [inkX, inkX+w) exactly the system font's glyphs on the bar's
// baseline, at one ink level, with nothing else in that box?
static void checkSystemWord(const char *where, const uint8_t *buf, int printX, const std::u16string &word,
                            uint8_t ink, int weight) {
	static uint8_t expect[256 * 192];
	std::memset(expect, 0, sizeof expect);
	const int baseline = NAV_BAR_AXIS + NAV_SYSFONT_CAP_CENTRE;
	navSysTextDraw(expect, 256, 192, printX, baseline, word.data(), word.size(), ink, 0, weight);
	int left = 0;
	const int w = navSysTextInk(word.data(), word.size(), &left, weight);
	for (int y = NAV_BAR_TOP; y <= NAV_BAR_BOTTOM; ++y)
		for (int x = std::max(0, printX + left); x < std::min(256, printX + left + w); ++x) {
			const uint8_t got = buf[y * 256 + x];
			if (got != expect[y * 256 + x]) {
				fail("%s: \"%s\" pixel (%d,%d) is %d, the system font on the row-%d baseline says %d",
				     where, narrow(word).c_str(), x, y, got, baseline, expect[y * 256 + x]);
				return;
			}
		}
	// The capitals' own rows, stated plainly: a capital's first and last row.
	for (char16_t c : word) {
		if (c >= u'A' && c <= u'Z') {
			bool top = false, bottom = false;
			for (int x = std::max(0, printX + left); x < std::min(256, printX + left + w); ++x) {
				top |= buf[(NAV_BAR_AXIS - NAV_SYSFONT_CAP_CENTRE) * 256 + x] != 0;
				bottom |= buf[(NAV_BAR_AXIS + NAV_SYSFONT_CAP_CENTRE) * 256 + x] != 0;
			}
			if (!top || !bottom)
				fail("%s: \"%s\" has no ink on rows %d and %d, where its capitals stand", where,
				     narrow(word).c_str(), NAV_BAR_AXIS - NAV_SYSFONT_CAP_CENTRE, NAV_BAR_AXIS + NAV_SYSFONT_CAP_CENTRE);
			break;
		}
	}
}

// A mark's ink rows: its own centre row on the axis.
static void checkMark(const char *where, const uint8_t *buf, int x, char16_t mark) {
	const int index = navMarkIndex((uint16_t)mark);
	const Box b = inkIn(buf, x, x + navMarks[index].w - 1, NAV_BAR_TOP, NAV_BAR_BOTTOM);
	const int half = (navMarks[index].h - 1) / 2;
	if (!b.any || b.y0 != NAV_BAR_AXIS - half || b.y1 != NAV_BAR_AXIS + half)
		fail("%s: mark U+%04X rows %d..%d, its centre belongs on row %d (%d..%d)", where, (unsigned)mark,
		     b.y0, b.y1, NAV_BAR_AXIS, NAV_BAR_AXIS - half, NAV_BAR_AXIS + half);
}

// ------------------------------------------------------------- the footer
// The bottom bar's footer is footer B's (graphics/navFooter.h): drawn as
// sprites from navFooterStrip.h in the system font, and held to the same rules
// - capitals on 177..185, marks centred on 181, SELECT fixed, every word
// fitting its place in both weights, every translation of the verb, the touch
// under each place - by footer_strip_test.py.

// A translation of "Back" and whether the font under test carries it (kept for
// the command line; the footer's own check reads the translations itself).
struct BackLabel { std::string kind, text; };

// ------------------------------------------------------- the hint strips
static void checkHintStrip(bool cartridge, bool caseHere = true, bool drawnBox = false, int sides = 3) {
	char where[160];
	queued.clear();
	hintStrip(cartridge, caseHere, drawnBox, sides);
	rasterise(true);
	const uint8_t *buf = FontGraphic::textBuf[1];
	const uint8_t ink = (uint8_t)(4 * (int)FontPalette::titlebox + 3);
	const Box all = inkIn(buf, 0, 255, 0, 191);
	if (caseHere ? !all.any || all.x0 < NAV_HINT_X || all.x1 >= NAV_HINT_X + NAV_HINT_W : all.any)
		fail("hint strip %s: ink spans x %d..%d, outside %d..%d", cartridge ? "(card)" : "(case)", all.x0, all.x1,
		     NAV_HINT_X, NAV_HINT_X + NAV_HINT_W - 1);
	const char *labels[] = {"Turn", "Zoom", "Auto", "Inspect"};
	const int markGap = compactFontMarkGap();
	int lastRight = -1000, index = 0;
	for (size_t k = 0; k < queued.size(); ++k) {
		const Queued &q = queued[k];
		if (!q.top || q.compact)
			continue;
		// q is a mark or SELECT; the next queued entry is its word.
		const Queued &w = queued[k + 1];
		std::snprintf(where, sizeof where, "hint strip %s, %s", cartridge ? "(card)" : "(case)", labels[index]);
		int markRight;
		if (q.select) {
			const Box s = inkIn(buf, q.x, q.x + NAV_SELECT_W - 1, NAV_BAR_TOP, NAV_BAR_BOTTOM);
			if (s.y0 != NAV_BAR_SELECT_Y || s.y1 != NAV_BAR_SELECT_Y + NAV_SELECT_H - 1)
				fail("%s: SELECT rows %d..%d", where, s.y0, s.y1);
			markRight = q.x + NAV_SELECT_W - 1;
		} else {
			int x = q.x;
			for (size_t c = 0; c < q.text.size(); ++c) {
				checkMark(where, buf, x, q.text[c]);
				x += navSysCharAdvance(q.text[c], c + 1 < q.text.size() ? q.text[c + 1] : 0, smallFont->controlWeight());
			}
			markRight = q.x + navSysTextInk(q.text.data(), q.text.size(), nullptr, smallFont->controlWeight()) - 1;
		}
		if (!w.compact || !w.control)
			fail("%s: the word is not queued as compact control text", where);
		if (compactFont->controlWeight() != NAV_SYSFONT_REGULAR)
			fail("%s: the compact face's words are not the regular weight", where);
		checkSystemWord(where, buf, w.x, w.text, ink, compactFont->controlWeight());
		int left = 0;
		const int wordInk = navSysTextInk(w.text.data(), w.text.size(), &left, compactFont->controlWeight());
		if (w.x + left - markRight - 1 != markGap)
			fail("%s: %d px from mark to word, the rule is %d", where, w.x + left - markRight - 1, markGap);
		if (index > 0 && q.x - lastRight - 1 < NAV_GROUP_GAP_MIN)
			fail("%s: %d px from the previous group, minimum %d", where, q.x - lastRight - 1, NAV_GROUP_GAP_MIN);
		lastRight = w.x + left + wordInk - 1;
		++index;
		++k;
	}
	if (index != (!caseHere ? 0 : cartridge || drawnBox || !sides ? 3 : 4))   // nothing to turn; no scan behind a drawn box, or none on the card
		fail("hint strip %s: %d groups drawn", cartridge ? "(card)" : "(case)", index);
}

// The two strips the open case shows: one centred string each.
static void checkInteriorStrip(int interior) {
	char where[160];
	stateInterior = interior;
	queued.clear();
	interiorStrip(interior);
	rasterise(true);
	const uint8_t *buf = FontGraphic::textBuf[1];
	const uint8_t ink = (uint8_t)(4 * (int)FontPalette::titlebox + 3);
	for (const Queued &q : queued) {
		std::snprintf(where, sizeof where, "interior strip %d \"%s\"", interior, narrow(q.text).c_str());
		// One weight for the case: its strips are the compact face's, as the
		// Details strip's words are.
		if (!q.compact || !q.control)
			fail("%s: not queued as compact control text - the case's strips would change weight", where);
		const int weight = (q.compact ? compactFont : smallFont)->controlWeight();
		const int width = navSysTextWidth(q.text.data(), q.text.size(), weight);
		const int x = (256 - width) / 2 + q.x;
		// Each piece: marks centred on the axis, words the system font on it.
		int pen = x;
		size_t start = 0;
		while (start < q.text.size()) {
			size_t end = start;
			const bool isMark = navMarkIndex((uint16_t)q.text[start]) >= 0;
			while (end < q.text.size() && q.text[end] != u' ' &&
			       (navMarkIndex((uint16_t)q.text[end]) >= 0) == isMark)
				++end;
			if (end == start) {
				pen += navSysCharAdvance(q.text[start], 0, weight);
				++start;
				continue;
			}
			const std::u16string piece = q.text.substr(start, end - start);
			if (isMark) {
				int mx = pen;
				for (size_t c = 0; c < piece.size(); ++c) {
					checkMark(where, buf, mx, piece[c]);
					mx += navSysCharAdvance(piece[c], c + 1 < piece.size() ? piece[c + 1] : 0, weight);
				}
			} else {
				checkSystemWord(where, buf, pen, piece, ink, weight);
			}
			for (size_t c = start; c < end; ++c)
				pen += navSysCharAdvance(q.text[c], c + 1 < q.text.size() ? q.text[c + 1] : 0, weight);
			start = end;
		}
	}
}

// ------------------------------------------------------------ the page strip
static void checkPager(FontGraphic *font, const char *fontName) {
	char where[160];
	PagerBand band;
	const PagerInk prev = pagerMeasureBand(font, FontGraphic::utf8to16(STR_PAGER_PREV), band);
	const PagerInk next = pagerMeasureBand(font, FontGraphic::utf8to16(STR_PAGER_NEXT), band);
	const int gap = navMarkWordGap(font->calcWidth(u" ", true));
	const int textY = navBarTextY(font->capCentreRow());
	for (int pages = 2; pages <= 250; pages = pages < 20 ? pages + 1 : pages * 2) {
		for (int page = 1; page <= pages; page = page < 3 ? page + 1 : page * 3) {
			const std::string text = "Page " + std::to_string(page) + " / " + std::to_string(pages);
			std::snprintf(where, sizeof where, "page strip (%s) \"%s\"", fontName, text.c_str());
			const std::u16string label16 = FontGraphic::utf8to16(text);
			const PagerInk label = pagerMeasureBand(font, label16, band);
			const PagerPlan plan = pagerOwnedPlan(gap, textY, prev, next, label, font->calcWidth(label16, true));
			if (!plan.words)
				fail("%s: \"Prev\" %d px and \"Next\" %d px differ by more than the 3 px the strip allows - "
				     "the words would vanish", where, prev.w, next.w);
			if (!plan.labelFits)
				fail("%s: the label does not fit between the two sides", where);
			// Every capital on rows 177..185, the digits too; "g" hangs below.
			if (plan.labelY + label.y != NAV_BAR_AXIS - NAV_SYSFONT_CAP_CENTRE)
				fail("%s: the label's top ink row is %d, its capitals start on %d", where, plan.labelY + label.y,
				     NAV_BAR_AXIS - NAV_SYSFONT_CAP_CENTRE);
			// One ink level, nothing faint.
			for (int y = 0; y < font->controlHeight(); ++y)
				for (int x = 0; x < 256; ++x) {
					const uint8_t v = FontGraphic::textBuf[1][y * 256 + x];
					if (v && v != 4 * (int)FontPalette::overlay + 3) {
						fail("%s: a pixel at level %d - the system font is one ink level", where, v & 3);
						y = 1 << 20;
						break;
					}
				}
		}
	}
	std::snprintf(where, sizeof where, "page strip (%s)", fontName);
	if (textY + prev.y != NAV_BAR_AXIS - NAV_SYSFONT_CAP_CENTRE ||
	    textY + prev.y + prev.h - 1 != NAV_BAR_AXIS + NAV_SYSFONT_CAP_CENTRE)
		fail("%s: \"Prev\" on rows %d..%d, its capitals belong on %d..%d", where, textY + prev.y,
		     textY + prev.y + prev.h - 1, NAV_BAR_AXIS - NAV_SYSFONT_CAP_CENTRE, NAV_BAR_AXIS + NAV_SYSFONT_CAP_CENTRE);
	const PagerInk tab = pagerMeasure(font, u"");
	if (textY + tab.y != NAV_BAR_AXIS - (navMarks[navMarkIndex(0xE004)].h - 1) / 2)
		fail("%s: the L tab starts on row %d, its centre belongs on %d", where, textY + tab.y, NAV_BAR_AXIS);
}

// ------------------------------------------------------------------- main
static std::vector<BackLabel> readBacks(const char *path) {
	std::vector<BackLabel> out;
	std::ifstream in(path);
	std::string line;
	while (std::getline(in, line)) {
		const size_t tab = line.find('\t');
		if (tab != std::string::npos)
			out.push_back({line.substr(0, tab), line.substr(tab + 1)});
	}
	return out;
}

static void runAll(const std::vector<BackLabel> &backs) {
	(void)backs;
	checkHintStrip(false);
	checkHintStrip(true);
	checkHintStrip(false, true, true);
	checkHintStrip(false, true, false, 0);
	checkHintStrip(false, false);
	checkInteriorStrip(1);
	checkInteriorStrip(2);
	checkPager(smallFont, "small font");
}

// Run `body` with failures silenced; true when it failed at least once.
template <typename F> static bool caught(F body) {
	const int before = failures;
	quiet = true;
	body();
	quiet = false;
	const bool any = failures > before;
	failures = before;
	return any;
}

int main(int argc, char **argv) {
	if (argc < 5) {
		std::printf("usage: %s <root> <back-labels.txt> <small font> <regular|bold|any>\n", argv[0]);
		return 2;
	}
	const std::string expectWeight = argv[4];
	const std::string root = argv[1];
	const std::vector<BackLabel> backs = readBacks(argv[2]);
	const std::string fonts = root + "/romsel_dsimenutheme/nitrofiles/graphics/font/";
	const std::vector<std::string> smallFonts = {argv[3]};
	compactFont = new FontGraphic((fonts + "ds.nftr").c_str(), false);
	if (!compactFont->height()) {
		std::printf("FAIL cannot read %sds.nftr\n", fonts.c_str());
		return 1;
	}
	int checkedFonts = 0;
	for (const std::string &path : smallFonts) {
		delete smallFont;
		smallFont = new FontGraphic(path.c_str(), false);
		if (!smallFont->height()) {
			std::printf("FAIL cannot read %s\n", path.c_str());
			return 1;
		}
		// The weight of the bars drawn in this face (FontGraphic::controlWeight).
		const char *weight = smallFont->controlWeight() == NAV_SYSFONT_BOLD ? "bold" : "regular";
		std::printf("font %s: cap centre row %d, the system font's %s weight, %zu Back labels\n", path.c_str(),
		            smallFont->capCentreRow(), weight, backs.size());
		if (expectWeight != "any" && expectWeight != weight)
			fail("font %s: its bars took the %s weight, this font's lettering is %s", path.c_str(), weight,
			     expectWeight.c_str());
		runAll(backs);
		++checkedFonts;
	}

	// Negative controls: each is a real defect, and the checks above must see it.
	int missed = 0;
	auto control = [&](const char *name, bool hit) {
		std::printf("negative control %-58s %s\n", name, hit ? "caught" : "MISSED");
		missed += !hit;
	};
	control("words one row low (baseline 186)", caught([&] { shift = 1; runAll(backs); shift = 0; }));
	control("control text in the theme font, not the system font", caught([&] { forceTheme = true; runAll(backs); forceTheme = false; }));
	control("\"Next\" 4 px wider than \"Prev\" (the words would vanish)", caught([&] {
		STR_PAGER_NEXT = "Next!!"; checkPager(smallFont, "small font"); STR_PAGER_NEXT = "Next"; }));

	if (failures || missed) {
		std::printf("FAIL %d failure(s), %d negative control(s) missed\n", failures, missed);
		return 1;
	}
	std::printf("PASS system text layout (the page strip in the %s weight, the case's strips the regular): "
	            "both hint strips, both case strips, the page strip; %d font(s); 3 negative controls caught "
	            "(the footer: footer_strip_test.py)\n",
	            smallFont->controlWeight() == NAV_SYSFONT_BOLD ? "bold" : "regular", checkedFonts);
	return 0;
}
