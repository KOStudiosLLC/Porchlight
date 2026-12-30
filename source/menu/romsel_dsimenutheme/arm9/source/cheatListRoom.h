#ifndef CHEAT_LIST_ROOM_H
#define CHEAT_LIST_ROOM_H
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

// What the cheat list takes beside its record (CheatCodelist::parseFound), found by going over the record once and keeping nothing.
// `record` starts with the game's title and stands on a word; `most`: entries that can be in it. An entry is `entry` bytes and a
// pointer in the list on the screen; a title or note over 15 letters stands in a request of its own. While an entry is made both
// words exist twice, so the longest pair is counted again; the rest is for what lies between the pieces.
inline size_t cheatListRoom(const char *record, size_t most, size_t entry) {
	const auto word = [record](size_t at) { uint32_t w; memcpy(&w, record + at, 4); return w; };
	size_t at = (strlen(record) + 4) & ~size_t(3), words = 0, longest = 0;
	const uint32_t count = word(at) & 0x0fffffff;
	at += 9 * 4;
	const auto entryAt = [&](size_t text) {   // -> behind its title and note
		const size_t title = strlen(record + text), note = strlen(record + text + title + 1);
		size_t both = 0;
		for (const size_t n : {title, note}) if (n > 15) both += (n + 1 + 4 + 7) & ~size_t(7);
		words += both; longest = std::max(longest, both);
		return (text + title + 1 + note + 1 + 3) & ~size_t(3);
	};
	for (uint32_t i = 0; i < count;) {
		uint32_t inside = 1;
		if (word(at) >> 28 & 1) { inside = word(at) & 0x00ffffff; at = entryAt(at + 4); ++i; }
		for (; inside; --inside, ++i) { entryAt(at + 4); at += ((word(at) & 0x00ffffff) + 1) * size_t(4); }
	}
	return std::min<size_t>(count, most) * (entry + 4) + words + longest + 8192;
}
#endif
