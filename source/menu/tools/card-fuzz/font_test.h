// A font file made here (NFTR as the menu reads it), and FontGraphic.cpp with nothing around it.
#pragma once
#include "card.h"
#define private public
#include "graphics/FontGraphic.h"
#undef private
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}
void logPrint(const char *, ...) {}
#include "nftr.h"
// Everything the menu asks of a font, with one text.
inline void ask(FontGraphic &f, std::string_view text) {
	const std::u16string t = FontGraphic::utf8to16(text);
	int a = 0, b = 0;
	f.hold(t); f.keep(u'A');
	f.calcWidth(t); f.calcWidth(t, true); f.calcInkWidth(t, &a); f.covers(t); f.lineHeight(t); f.capCentreRow(); f.stemsBold(); f.closedLevels(a, b); f.controlHeight();
	FontGraphic::Letter scratch; FontGraphic::Glyph g;
	if (f.glyph(u'A', scratch, g)) for (int y = 0; y < g.h; ++y) for (int x = 0; x < g.w; ++x) g.level(x, y);
	int row = 0;
	for (Alignment to : {Alignment::left, Alignment::center, Alignment::right}) for (bool rtl : {false, true}) for (bool control : {false, true})
		f.print(to == Alignment::right ? 250 : 3, row += 13, row & 1, t, to, FontPalette::regular, rtl, control, row % 3 ? 8 : 6);
}
