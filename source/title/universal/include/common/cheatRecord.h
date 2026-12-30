#pragma once
// One game's record in the cheat file (usrcheat.dat), looked at before it is read for good.
#include <cstdint>
#include <cstring>

// True when everything the reader (parseFound) takes of the record lies inside it. The last record of the file has no end of its
// own: in a file cut short while it was copied it stops anywhere, and what lay behind it in memory was read as names and codes.
inline bool cheatRecordWhole(const char *record, size_t size) {
	const auto pastText = [&](size_t at) -> size_t {   // the place behind the text that begins at `at`; 0: it has no end in here
		const void *end = at < size ? memchr(record + at, 0, size - at) : nullptr;
		return end ? (const char *)end - record + 1 : 0;
	};
	const auto word = [&](size_t at, uint32_t &value) {
		if (at > size || size - at < 4) return false;
		memcpy(&value, record + at, 4);
		return true;
	};
	const auto pastNames = [&](size_t at) -> size_t {   // an entry's name and note, and on to the next whole word
		const size_t note = pastText(at + 4), end = note ? pastText(note) : 0;
		return (end + 3) & ~size_t(3);
	};
	uint32_t count, head, length;
	size_t at = pastText(0);
	if (!at) return false;
	at = (at + 3) & ~size_t(3);
	if (!word(at, count)) return false;
	count &= 0x0fffffff;
	at += 36;
	for (uint32_t seen = 0; seen < count;) {
		if (!word(at, head)) return false;
		uint32_t cheats = 1;
		if (head >> 28 & 1) {   // a folder, and how many cheats it holds
			cheats = head & 0x00ffffff;
			if (!(at = pastNames(at))) return false;
			++seen;
		}
		for (; cheats; --cheats, ++seen) {
			const size_t codes = pastNames(at);
			if (!codes || !word(at, head) || !word(codes, length) || length > (size - codes - 4) / 4) return false;
			at += ((head & 0x00ffffff) + 1) * 4;
		}
	}
	return true;
}
