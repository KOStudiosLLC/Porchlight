#pragma once
// gameinfo/library.pack: title, maker, year, genre and a few sentences for thousands of games in one file, made by the
// library tool. (Files of their own would take a 32 KB cluster each.) Nothing of it is kept in memory: a question costs
// the 32-byte head, a run of the first keys, one block of 64 rows and the record. The layout is written down in the
// tool's pack.py.
#include "navGameIdentity.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace NavFacts {
enum Field { Title, Publisher, Year, Genre, Description, Source, Fields };
struct Record { std::string field[Fields]; };

inline uint32_t idKey(const char *id) {
	return (uint32_t)(uint8_t)id[0] << 24 | (uint32_t)(uint8_t)id[1] << 16 | (uint32_t)(uint8_t)id[2] << 8 | (uint8_t)id[3];
}
// The same for "Mario & Luigi: Partners in Time" and "MARIO AND LUIGI - PARTNERS IN TIME"; 0: nothing to ask with.
inline uint32_t titleKey(std::string_view title) {
	bool other = false;   // letters from U+3000 on: no words there, the letters themselves without spaces
	for (const char c : title) other |= (unsigned char)c >= 0xE3;
	std::string said;
	if (other) {
		for (size_t i = 0; i < title.size(); ++i) {
			if (title.compare(i, 3, "\u3000") == 0) i += 2;
			else if (title[i] != ' ') said += title[i];
		}
	} else for (const auto &w : NavGameIdentity::words(title)) { if (!said.empty()) said += ' '; said += w; }
	uint32_t h = 2166136261u;
	for (const char c : said) h = (h ^ (unsigned char)c) * 16777619u;
	return said.empty() ? 0 : h;
}

// `read(offset, buffer, bytes)`: true when all of them came. `size`: the file's size; a file cut short answers nothing.
template <class Read> bool find(Read read, uint32_t size, uint32_t key, bool byTitle, Record &out) {
	constexpr uint32_t Block = 64, Head = 32, MostBytes = 4000;
	uint8_t buf[512];
	const auto word = [&buf](uint32_t at) { return (uint32_t)buf[at] | (uint32_t)buf[at + 1] << 8 | (uint32_t)buf[at + 2] << 16 | (uint32_t)buf[at + 3] << 24; };
	if (!key || size < Head || !read(0, buf, Head) || std::string_view((char *)buf, 8) != "TWFACTS1" || word(28) != size) return false;
	const uint32_t ids = word(8), rows = byTitle ? word(12) : ids, table = byTitle ? word(20) : word(16), records = word(24);
	if (ids > size / 8 || rows > size / 8 || table > size || records > size || table + rows * 8 > records) return false;
	// The block: the last whose first key is not past ours.
	const uint32_t blocks = (rows + Block - 1) / Block, tops = Head + (byTitle ? (ids + Block - 1) / Block * 4 : 0);
	uint32_t block = blocks;
	for (uint32_t b = 0; b < blocks; b += sizeof(buf) / 4) {
		const uint32_t n = blocks - b < sizeof(buf) / 4 ? blocks - b : sizeof(buf) / 4;
		if (!read(tops + b * 4, buf, n * 4)) return false;
		uint32_t i = 0;
		while (i < n && word(i * 4) <= key) block = b + i++;
		if (i < n) break;
	}
	if (block == blocks) return false;
	const uint32_t first = block * Block, n = rows - first < Block ? rows - first : Block;
	if (!read(table + first * 8, buf, n * 8)) return false;
	uint32_t at = ~0u;
	for (uint32_t i = 0; i < n; ++i) if (word(i * 8) == key) at = word(i * 8 + 4);
	if (at > size - records - 2 || !read(records + at, buf, 2)) return false;
	const uint32_t bytes = buf[0] | buf[1] << 8;
	if (bytes > MostBytes || bytes > size - records - at - 2) return false;
	std::string text(bytes, 0);
	if (!read(records + at + 2, (uint8_t *)&text[0], bytes)) return false;
	size_t from = 0;
	for (auto &f : out.field) {
		const size_t end = text.find('\0', from);
		f = text.substr(from, end == text.npos ? text.npos : end - from);
		from = end == text.npos ? text.size() : end + 1;
	}
	return true;
}
}
