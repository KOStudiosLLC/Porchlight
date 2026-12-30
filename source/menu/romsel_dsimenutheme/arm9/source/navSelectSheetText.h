#pragma once
#include "graphics/FontGraphic.h"
#include <cstring>

namespace NavSelectSheet {
// One face for the entire run. The print path consumes this exact choice;
// fitting never removes glyphs, changes advances or thresholds pixels.
struct TextRun {
    FontGraphic *font = nullptr;
    bool compact = false, control = false;
    int width = 0, left = 0;
};
inline TextRun fitText(std::u16string_view s, int room, FontGraphic &small, FontGraphic &compact) {
    const struct { FontGraphic *font; bool compact, control; } choices[] = {
        {&small, false, true}, {&compact, true, false},
        {&small, false, false}, {&compact, true, true}
    };
    for (const auto &c : choices) {
        if (!c.font->covers(s, c.control) || c.font->controlHeight() > 24) continue;
        int left = 0;
        const int width = c.font->calcInkWidth(s, &left, c.control);
        // Include the advance box: FontGraphic's native blitter writes whole
        // glyph tiles, including their transparent margins.
        if (width <= room && c.font->calcWidth(s, c.control) <= room + 2)
            return {c.font, c.compact, c.control, width, left};
    }
    return {};
}

// Measure and place the complete rendered run. NFTR's advance/ink estimate
// does not model the bidi drawing order exactly; translating the entire run
// by its actual ink edge preserves every glyph and every internal advance.
// The unpainted footer rows are scratch until the footer (always last).
// Call after clearing the page; body ink must end before row 168.
inline bool paintText(std::u16string_view s, const TextRun &run, int left, int axis,
                      uint8_t *scratch, FontPalette palette = FontPalette::dialog,
                      Alignment align = Alignment::left) {
    if (!run.font) return false;
    constexpr int ScratchY = 168, ScratchRows = 24, MeasurePalette = 24;
    auto *page = FontGraphic::textBuf[false];
    std::memset(page + ScratchY * 256, 0, ScratchRows * 256);
    run.font->print(8, ScratchY, false, s, Alignment::left, FontPalette(MeasurePalette), false, run.control);
    std::memcpy(scratch, page + ScratchY * 256, ScratchRows * 256);
    std::memset(page + ScratchY * 256, 0, ScratchRows * 256);
    int edge = 256, right = -1;
    for (int y = 0; y < ScratchRows; ++y) for (int x = 0; x < 256; ++x)
        if (scratch[y * 256 + x]) { edge = std::min(edge, x); right = std::max(right, x); }
    if (right < 0) return s.empty();
    const int width = right - edge + 1;
    if (align == Alignment::right) left -= width;
    else if (align == Alignment::center) left += (256-width)/2;
    if (left < 16 || left + width > 240) return false;
    const int top = axis - run.font->capCentreRow();
    for (int y = 0; y < ScratchRows; ++y) for (int x = edge; x <= right; ++x) {
        const unsigned p = scratch[y * 256 + x];
        if (!p) continue;
        if (top + y < 0 || top + y >= 192) return false;
        page[(top+y)*256+left+x-edge] = uint8_t(4*int(palette)+(p&3));
    }
    FontGraphic::textTouched[false] = true;
    return true;
}
}
