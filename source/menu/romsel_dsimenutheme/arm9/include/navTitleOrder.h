#pragma once
// A title as its letters stand from left to right, for the one who draws it letter by letter (gameCaseDrawn.cpp). Hebrew and
// Arabic run from the right, numbers and Latin words inside them from the left, and an Arabic letter's form goes by its
// neighbours. The same rules as FontGraphic::print().
#include <algorithm>
#include <string>
#include <string_view>

namespace NavTitleOrder {
inline bool fromTheRight(char16_t c) { return (c >= 0x0590 && c <= 0x06FF) || (c >= 0xFE70 && c <= 0xFEFC); }
inline bool number(char16_t c) { return c >= u'0' && c <= u'9'; }
inline bool between(char16_t c) { return !number(c) && (c < u'A' || (c > u'Z' && c < u'a') || (c > u'z' && c < 127)); }   // takes the way of its neighbours
// Points and signs over a letter, and marks that only say the way: nothing of their own to print.
inline bool unseen(char16_t c) { return (c >= 0x0591 && c <= 0x05C7 && c != 0x05BE) || (c >= 0x064B && c <= 0x065F) || c == 0x0670 || c == 0x200E || c == 0x200F; }

// form(letter, before, after): an Arabic letter's form between two others, any other letter itself.
template <class Form> std::u16string shaped(std::u16string_view text, Form form) {
	std::u16string t, out;
	for (const char16_t c : text) if (!unseen(c)) t += c;
	for (size_t i = 0; i < t.size(); ++i) {
		const char16_t before = i ? t[i - 1] : 0;
		if (t[i] == 0x0644 && i + 1 < t.size() && t[i + 1] == 0x0627) { out += form(0xFEFB, before, i + 2 < t.size() ? t[i + 2] : 0); ++i; }   // lam and alef are one letter
		else out += form(t[i], before, i + 1 < t.size() ? t[i + 1] : 0);
	}
	return out;
}
// One line.
inline void arrange(std::u16string &line) {
	if (std::none_of(line.begin(), line.end(), fromTheRight)) return;
	std::reverse(line.begin(), line.end());
	const size_t n = line.size();
	for (size_t i = 0; i < n;) {
		if (fromTheRight(line[i]) || between(line[i])) {
			static constexpr char16_t Pairs[] = u"()[]{}<>";
			for (int k = 0; k < 8; ++k) if (line[i] == Pairs[k]) { line[i] = Pairs[k ^ 1]; break; }
			++i; continue;
		}
		size_t end = i;   // past the last letter or number before the next one from the right
		for (size_t k = i; k < n && !fromTheRight(line[k]); ++k) if (!between(line[k])) end = k + 1;
		std::reverse(line.begin() + i, line.begin() + end);
		i = end;
	}
}
}
