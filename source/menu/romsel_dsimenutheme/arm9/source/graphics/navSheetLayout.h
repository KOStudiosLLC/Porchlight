#pragma once
#include <algorithm>
#include <string>
#include <string_view>

// Sheet-local content bounds, inside the stock panel's rounded edge. The
// geometry is independent of screen position: clipping happens before scrolling.
namespace NavSheet {
constexpr int Left = 16, Right = 240, Top = 16, Bottom = 178;
struct Rect { int left, top, right, bottom; };
inline std::u16string content(std::u16string_view text) {
    std::u16string out;
    for (auto c : text) if (c != u' ' && c != u'\n' && c != u'\t' && c != u'\r') out += c;
    return out;
}
inline std::u16string reflow(std::u16string_view text) {
    std::u16string out(text);
    for (auto &c : out) if (c == u'\n' || c == u'\t' || c == u'\r') c = u' ';
    return out;
}
inline bool intersects(Rect a, Rect b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}
inline bool contains(Rect r, int x, int y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
inline void popScalar(std::u16string &s) {
    if (s.empty()) return;
    const char16_t tail = s.back(); s.pop_back();
    if (tail >= 0xdc00 && tail <= 0xdfff && !s.empty() && s.back() >= 0xd800 && s.back() <= 0xdbff) s.pop_back();
}
// Preserve authored line breaks; ellipsize each line to its measured slot.
// A final omitted line is indicated too. Never slice a UTF-8 sequence or UTF-16 pair.
template<class Measure>
std::u16string fit(std::u16string_view text, int width, int lines, Measure measure) {
    if (width <= 0 || lines <= 0) return {};
    std::u16string result;
    for (int row = 0; row < lines && !text.empty(); ++row) {
        const auto end = text.find(u'\n');
        std::u16string line(text.substr(0, end));
        const bool more = end != text.npos;
        const bool omitted = more && row + 1 == lines;
        if (measure(line) > width || omitted) {
            while (!line.empty() && measure(line + u"…") > width) popScalar(line);
            if (measure(line + u"…") <= width) line += u'…';
            else line.clear();
        }
        if (row) result += u'\n';
        result += line;
        if (!more) break;
        text.remove_prefix(end + 1);
    }
    return result;
}
}

namespace NavSheet {
// Body copy wraps by measured pixels. Prefer spaces, but permit a whole scalar
// break for names and CJK text without spaces. The last visible line gets ….
template<class Measure>
std::u16string wrap(std::u16string_view text, int width, int lines, Measure measure) {
    std::u16string laidOut, line;
    while (!text.empty()) {
        const size_t n = text.front() >= 0xd800 && text.front() <= 0xdbff && text.size() > 1
            && text[1] >= 0xdc00 && text[1] <= 0xdfff ? 2 : 1;
        const auto scalar = text.substr(0, n);
        if (scalar == u"\n") { laidOut += line + u'\n'; line.clear(); text.remove_prefix(n); continue; }
        if (!line.empty() && measure(line + std::u16string(scalar)) > width) {
            const auto space = line.find_last_of(u' ');
            if (space != line.npos && space > 0) {
                laidOut += line.substr(0, space) + u'\n'; line.erase(0, space + 1);
            } else { laidOut += line + u'\n'; line.clear(); }
        }
        line += scalar; text.remove_prefix(n);
    }
    laidOut += line;
    return fit(laidOut, width, lines, measure);
}
}
