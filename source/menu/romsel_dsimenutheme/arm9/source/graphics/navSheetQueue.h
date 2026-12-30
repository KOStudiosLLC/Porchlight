#pragma once
#include "navSheetLayout.h"
#include "TextEntry.h"
#include <list>
#include <utility>
#include <vector>

// The DS face is intentionally small but does not carry every script. Keep
// the same line height with the full face when its glyphs are needed.
inline FontGraphic *navCompactFace(std::u16string_view text, FontGraphic *small, FontGraphic *compact, bool control = false) {
    return compact && compact->covers(text, control) ? compact : small;
}
inline int navCompactScale(FontGraphic *font, FontGraphic *compact) {
    return font && compact && font->height() ? std::max(6, std::min(8, int(compact->height()) * 8 / font->height())) : 8;
}

// Try wrapping and reflowing authored line breaks before reducing the face.
// An alternative font is usable only if it has every glyph. A 6/8 floor keeps
// dense translations legible; a string still too long remains an audit failure.
inline void navFitSheetEntry(TextEntry &e, FontGraphic *small, FontGraphic *large,
                             FontGraphic *compact, NavSheet::Rect box) {
    auto *preferred = e.compact ? compact : e.large ? large : small;
    if (!preferred) return;
    FontGraphic *fonts[] = {preferred, preferred != small ? small : nullptr, preferred != compact ? compact : nullptr};
    const auto original = e.message;
    const auto words = NavSheet::content(original);
    const auto flowing = NavSheet::reflow(original);
    // The menu's system face carries extended Cyrillic (including Kazakh)
    // absent from the default NFTRs. Use its real glyphs instead of '?' boxes.
    if (!e.control && !preferred->covers(flowing) && (!small || !small->covers(flowing)) && preferred->covers(flowing, true)) e.control = true;
    const bool covered = (small && small->covers(original, e.control)) || preferred->covers(original, e.control);
    std::u16string best;
    FontGraphic *bestFont = preferred;
    int bestScale = 8;
    size_t bestLength = 0;
    bool complete = false;
    const int maxHeight = e.compact ? std::max(FontGraphic::scaled(preferred->lineHeight(flowing), e.scale), small ? FontGraphic::scaled(small->lineHeight(flowing), 6) : 0) : 192;
    for (int scale = e.control ? 8 : e.scale; scale >= (e.control ? 8 : 6) && !complete; --scale) {
        for (auto *font : fonts) {
            if (!font || !font->height() || ((font != preferred || covered) && !font->covers(flowing, e.control))) continue;
            const int height = e.control ? font->controlHeight() : font->lineHeight(flowing);
            if (FontGraphic::scaled(height, scale) > maxHeight) continue;
            const int lines = (box.bottom-box.top) / FontGraphic::scaled(height, scale);
            if (!lines) continue;
            auto measure = [&](std::u16string_view s) { return FontGraphic::scaled(font->calcWidth(s, e.control), scale); };
            for (const auto *copy : {&original, &flowing}) {
                if (!font->covers(*copy, e.control) && font->covers(flowing, e.control)) continue;
                auto laidOut = NavSheet::wrap(*copy, box.right-box.left, lines, measure);
                const auto kept = NavSheet::content(laidOut);
                complete = kept == words;
                if (complete || kept.size() > bestLength) {
                    bestLength = kept.size(); best = std::move(laidOut);
                    bestFont = font; bestScale = scale;
                }
                if (complete) break;
            }
            if (complete) break;
        }
    }
    e.message = std::move(best);
    e.compact = bestFont == compact;
    e.large = !e.compact && bestFont == large;
    e.scale = bestScale;
}

// A filename can be 255 characters and a refusal can name two of them. Such
// dynamic copy has no finite static fit. Show complete measured lines in
// successive pages, retaining all the words and keeping choices stationary.
inline unsigned navFitPromptBody(TextEntry &entry, FontGraphic *small, FontGraphic *large,
                                 FontGraphic *compact, NavSheet::Rect box, unsigned page) {
    const auto original = entry.message;
    navFitSheetEntry(entry, small, large, compact, box);
    if (NavSheet::content(original) == NavSheet::content(entry.message)) return 1;
    const auto flowing = NavSheet::reflow(original);
    const bool control = !small->covers(flowing) && small->covers(flowing, true);
    auto *font = control && compact ? compact : small;
    const int scale = control ? 8 : 6;
    const int height = control ? font->controlHeight() : font->lineHeight(flowing);
    const int perPage = std::max(1, (box.bottom-box.top) / FontGraphic::scaled(height, scale));
    const auto full = NavSheet::wrap(flowing, box.right-box.left-2, original.size()+1,
        [&](std::u16string_view s) { return FontGraphic::scaled(font->calcWidth(s,control), scale); });
    const unsigned lines = 1 + std::count(full.begin(), full.end(), u'\n');
    const unsigned pages = (lines+perPage-1)/perPage;
    size_t begin = 0, end = 0;
    for (unsigned line = 0; line < (page%pages)*perPage; ++line) begin = full.find(u'\n', begin)+1;
    end = begin;
    for (int line = 0; line < perPage; ++line) {
        end = full.find(u'\n', end);
        if (end == full.npos) { end = full.size(); break; }
        if (line+1 < perPage) ++end;
    }
    entry.message = full.substr(begin, end-begin);
    entry.large = false; entry.compact = font == compact; entry.control = control; entry.scale = scale;
    return pages;
}

// Shared by every queued dialog, including per-game settings and notices.
// Rows own vertical slots; neighboring anchors on one row own separate columns.
// Fit with the actual font before drawing, never crop half a glyph to make room.
inline void navLayoutSheetText(std::list<TextEntry> &entries, FontGraphic *small,
                               FontGraphic *large, FontGraphic *compact, bool icon = false, bool rtl = false) {
    struct Run { TextEntry *entry; FontGraphic *font; NavSheet::Rect box; int anchor; };
    std::vector<Run> runs;
    for (auto &entry : entries) {
        if (entry.selectButton || entry.message.empty()) continue;
        auto *font = entry.compact ? compact : entry.large ? large : small;
        if (!font) continue;
        const int anchor = entry.align == Alignment::center ? entry.x + 128 : entry.x;
        NavSheet::Rect box{NavSheet::Left, std::max(NavSheet::Top, entry.y), NavSheet::Right, NavSheet::Bottom};
        if (entry.align == Alignment::left) box.left = std::max(box.left, anchor);
        if (entry.align == Alignment::right) box.right = std::min(box.right, anchor);
        if (icon && box.top < 56 && box.top + font->lineHeight(entry.message) > 24) {
            if (rtl) box.right = std::min(box.right, 192);
            else box.left = std::max(box.left, 64);
        }
        runs.push_back({&entry, font, box, anchor});
    }
    for (auto &run : runs) for (const auto &other : runs) {
        if (&run == &other) continue;
        // Pointer marks may sit two rows above their label.
        if (std::abs(run.entry->y - other.entry->y) < 6 && run.anchor != other.anchor) {
            const auto isMark = [](const std::u16string &m) { return m == u">" || m == u"<" || m == u"x"; };   // x: a cheat that is on
            const bool pointer = isMark(run.entry->message);
            const bool otherPointer = isMark(other.entry->message);
            if (pointer) {
                if (run.anchor < other.anchor) run.box.right = std::min(run.box.right, other.anchor-2);
                else run.box.left = std::max(run.box.left, other.anchor+2);
                continue;
            }
            if (otherPointer) {
                if (run.entry->align == Alignment::center) {
                    const int gap = other.font->calcWidth(other.entry->message) + 2;
                    if (other.anchor < run.anchor) run.box.left = std::max(run.box.left, other.anchor+gap);
                    else run.box.right = std::min(run.box.right, other.anchor-gap);
                }
                continue;
            }
            const int split = (run.anchor + other.anchor) / 2;
            if (run.anchor < other.anchor) run.box.right = std::min(run.box.right, split - 2);
            else run.box.left = std::max(run.box.left, split + 2);
        }
    }
    for (auto &run : runs) for (const auto &other : runs) {
        if (&run == &other || other.entry->y <= run.entry->y) continue;
        if (run.box.left < other.box.right && other.box.left < run.box.right)
            run.box.bottom = std::min(run.box.bottom, std::max(NavSheet::Top, other.entry->y));
    }
    // Opposing label/value columns share the free room according to their
    // measured content. A short value must not strand half a row unused.
    for (auto &left : runs) for (auto &right : runs) {
        if (left.entry->align != Alignment::left || right.entry->align != Alignment::right
            || left.entry->y != right.entry->y || right.anchor-left.anchor < 100) continue;
        int peers = 0;
        for (const auto &r : runs) if (std::abs(r.entry->y-left.entry->y) < 6
            && r.entry->message != u">" && r.entry->message != u"<") ++peers;
        if (peers != 2) continue;
        auto width = [&](const Run &r) {
            FontGraphic *font = r.font;
            const bool control = r.entry->control || (!font->covers(r.entry->message) && font->covers(r.entry->message, true));
            int scale = 8, h = r.box.bottom-r.box.top;
            if ((control ? font->controlHeight() : font->lineHeight(r.entry->message)) > h && compact && (control ? compact->controlHeight() : compact->lineHeight(r.entry->message)) <= h && compact->covers(r.entry->message, control)) font = compact;
            while (!control && scale > 6 && FontGraphic::scaled(font->lineHeight(r.entry->message), scale) > h) --scale;
            return FontGraphic::scaled(font->calcWidth(r.entry->message, control), scale);
        };
        const int l = width(left), r = width(right), room = right.anchor-left.anchor-4;
        // Keep both words when their advances fit with a clear pixel between
        // them. A preferred four-pixel gap must not force an ellipsis (the
        // Kazakh Run in / Default pair needs 207 of this row's 208 pixels).
        if (l+r > room && l+r+1 <= right.anchor-left.anchor) {
            left.box.right = left.anchor+l;
            right.box.left = right.anchor-r;
            continue;
        }
        int split = (left.anchor+right.anchor)/2;
        if (l+r <= room) split = std::max(left.anchor+l+2, std::min(split, right.anchor-r-2));
        else if (l+r) split = left.anchor+2+(room*l)/(l+r);
        left.box.right = split-2; right.box.left = split+2;
    }
    for (auto &run : runs) {
        auto &e = *run.entry;
        navFitSheetEntry(e, small, large, compact, run.box);
        e.y = run.box.top;
        if (e.align == Alignment::left) e.x = run.box.left;
        else if (e.align == Alignment::right) e.x = run.box.right;
        else e.x = (run.box.left + run.box.right) / 2 - 128;
        // Advance and ink boxes are different in NFTR (Default's A extends
        // one pixel past its advance). Align the actual ink inside the slot
        // without narrowing already measured lines.
        auto *font = e.compact ? compact : e.large ? large : small;
        int first = 256, last = 0;
        std::u16string_view rest = e.message;
        while (!rest.empty()) {
            const auto end = rest.find(u'\n'); const auto line = rest.substr(0,end);
            int bearing = 0; const int ink = font->calcInkWidth(line, &bearing, e.control);
            const int advance = FontGraphic::scaled(font->calcWidth(line,e.control),e.scale);
            const int origin = e.align == Alignment::left ? e.x : e.align == Alignment::right ? e.x-advance : e.x+(256-advance)/2;
            if (ink) { first = std::min(first,origin+bearing*e.scale/8); last = std::max(last,origin+(bearing+ink-1)*e.scale/8+1); }
            if (end == rest.npos) break;
            rest.remove_prefix(end+1);
        }
        if (last > run.box.right) e.x -= last-run.box.right;
        else if (first < run.box.left) e.x += run.box.left-first;
        // calcInkWidth walks logical order. A bidi run's last drawn letter
        // can have the opposite bearing; leave its one-pixel NFTR overhang.
        if (e.align == Alignment::right && !e.control && std::any_of(e.message.begin(),e.message.end(),[](char16_t c) {
            return (c>=0x590 && c<=0x6ff) || (c>=0xfe70 && c<=0xfefc);
        })) e.x = std::min(e.x,run.box.right-1);
    }
}

// Probe a queued viewport before publication. The caller can reserve taller
// rows and redraw without ever displaying the shortened intermediate copy.
inline bool navSheetRowsNeedMoreRoom(const std::list<TextEntry> &entries, FontGraphic *small,
                                    FontGraphic *large, FontGraphic *compact, int top, int bottom, bool rtl = false) {
    auto fitted = entries;
    navLayoutSheetText(fitted, small, large, compact, false, rtl);
    auto original = entries.begin();
    for (const auto &entry : fitted) {
        if (original->y >= top && original->y < bottom
            && NavSheet::content(original->message) != NavSheet::content(entry.message)) return true;
        ++original;
    }
    return false;
}
inline bool navSheetTextFits(std::u16string_view message, FontGraphic *small, FontGraphic *large,
                             FontGraphic *compact, int width, int height) {
    TextEntry entry(false, 0, 0, message, Alignment::left, FontPalette::dialog);
    navFitSheetEntry(entry, small, large, compact, {0, 0, width, height});
    return NavSheet::content(entry.message) == NavSheet::content(message);
}

// Keep each button with its action on a two-line cheat footer. Break between
// the middle actions, rather than leaving a button alone at the line's end.
inline std::u16string navSheetFooterText(std::u16string_view message, FontGraphic *small,
                                       FontGraphic *large, FontGraphic *compact) {
    if (navSheetTextFits(message, small, large, compact, 224, 18)) return std::u16string(message);
    auto result = NavSheet::reflow(message);
    int count = 0;
    for (auto c : result) if (c >= 0xE000 && c <= 0xE003) ++count; // A, B, X, Y
    if (count < 2) return result;
    int seen = 0;
    for (size_t i = 0; i < result.size(); ++i) {
        if (result[i] < 0xE000 || result[i] > 0xE003 || seen++ != count/2) continue;
        while (i && result[i-1] == u' ') result.erase(--i, 1);
        result.insert(i, 1, u'\n');
        break;
    }
    return result;
}
