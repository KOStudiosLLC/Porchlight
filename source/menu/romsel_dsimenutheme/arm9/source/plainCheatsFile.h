#ifndef PLAIN_CHEATS_FILE_H
#define PLAIN_CHEATS_FILE_H
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "cheatListFile.h"

// The plain cheats: a few codes of a game's list in usrcheat.dat, with words of our own ("Lives never run out"). A plain cheat is only
// the PLACE of a code in that list. What is on is the list's own mark, so the plain page and the full list never say different things,
// and a start needs nothing new. The table (nitro:/plaincheats.bin) is made by tools/plain-cheats/make_table.py from cheats.tsv there.
// Nothing here loads a list: the longest one of ours has 174 KB.

struct PlainCheatHead { char magic[4]; uint16_t version, games, rows, rowSize; };
struct PlainCheatGame { char code[4]; uint32_t header; uint16_t first, count; };   // header: the number the list is found by
struct PlainCheatRow {
	char key[16];       // its words in the language files are PC_<key>
	char words[44];     // the English ones
	uint32_t at;        // where its code begins, from the beginning of the game's list
	uint32_t folder;    // the folder it stands in, when only one of that folder may be on; 0: none
	uint32_t sum;       // over its name, note and code: another list, or a newer one, and the plain cheat is not offered
	uint16_t length;    // words of code
	uint16_t seen;      // 1: somebody has seen it at work in the game
};
static_assert(sizeof(PlainCheatHead) == 12 && sizeof(PlainCheatGame) == 12 && sizeof(PlainCheatRow) == 76, "the table's layout");
enum { PLAIN_CHEATS_MOST = 8 };          // of one game

// -> how many of this game's rows are in `rows`
inline unsigned plainCheatRows(FILE *table, const char *code, uint32_t header, PlainCheatRow *rows) {
	PlainCheatHead head;
	if (fread(&head, sizeof(head), 1, table) != 1 || memcmp(head.magic, "PLCH", 4) || head.version != 1 || head.rowSize != sizeof(PlainCheatRow)) return 0;
	PlainCheatGame game;
	for (unsigned i = 0; i < head.games; ++i) {
		if (fread(&game, sizeof(game), 1, table) != 1) return 0;
		if (memcmp(game.code, code, 4) || game.header != header) continue;
		if (game.count > PLAIN_CHEATS_MOST || game.first + game.count > head.rows) return 0;
		if (fseek(table, sizeof(head) + head.games * sizeof(game) + game.first * sizeof(PlainCheatRow), SEEK_SET)) return 0;
		return fread(rows, sizeof(PlainCheatRow), game.count, table) == game.count ? game.count : 0;
	}
	return 0;
}

// Is it that code, whole and unchanged? And is it on?
inline bool plainCheatThere(CheatListPieces &list, const PlainCheatRow &row, bool &on) {
	uint32_t head, length;
	if (!list.word(row.at, head)) return false;
	const size_t codes = list.pastNames(row.at), end = row.at + 4 + size_t(head & 0x00ffffff) * 4;
	if (!codes || !list.word(codes, length) || length != row.length || codes + 4 + length * 4 != end) return false;
	uint32_t sum = 2166136261u;            // FNV-1a
	for (size_t at = row.at + 4; at < end; ++at) {
		const int b = list.byte(at);
		if (b < 0) return false;
		sum = (sum ^ b) * 16777619u;
	}
	on = head >> 24;
	return sum == row.sum;
}

// Goes over the list once: words of code that are on, without the code of `row` and what it takes the place of (`others`)
inline bool chosenBeside(CheatListPieces &list, size_t size, const PlainCheatRow &row, uint32_t &words, size_t *others, unsigned &othersFound, unsigned most) {
	uint32_t count, head, length;
	size_t at = list.pastText(0);
	bool met = false;                      // the walk came by `row` itself, in its folder: only then are its marks marks
	words = 0; othersFound = 0;
	if (!at || !list.word(at = (at + 3) & ~size_t(3), count)) return false;
	count &= 0x0fffffff;
	at += 9 * 4;
	for (uint32_t seen = 0; seen < count;) {
		if (!list.word(at, head)) return false;
		uint32_t inside = 1;
		bool same = false;                 // the folder of which only one may be on
		if (head >> 28 & 1) {
			same = row.folder && at == row.folder;
			inside = head & 0x00ffffff;
			if (!(at = list.pastNames(at))) return false;
			++seen;
		}
		for (; inside; --inside, ++seen) {
			if (!list.word(at, head)) return false;
			const size_t codes = list.pastNames(at), end = at + (size_t(head & 0x00ffffff) + 1) * 4;
			if (!codes || !list.word(codes, length) || end > size || codes + 4 + uint64_t(length) * 4 != end) return false;
			if (at == row.at) met = same == (row.folder != 0);
			else if (head >> 24) {
				if (!same) words += length;
				else if (othersFound == most) return false;
				else others[othersFound++] = at;
			}
			at = end;
		}
	}
	return met;
}

enum class PlainCheatSet : uint8_t { Done, NoRoom, Failed };   // NoRoom: with it the loader would take none at all; nothing was changed

// `file` is open for reading and writing. `room`: cheatRoom() of cheatsThatFit.h, bytes with the closing word.
inline PlainCheatSet plainCheatSet(FILE *file, long start, size_t size, const PlainCheatRow &row, bool on, uint32_t room) {
	uint8_t piece[512]; CheatListPieces list(file, start, size, piece, sizeof(piece));
	bool was;
	if (!plainCheatThere(list, row, was)) return PlainCheatSet::Failed;
	if (was == on) return PlainCheatSet::Done;
	if (on) {
		uint32_t words;
		size_t others[8];
		unsigned n;
		if (!chosenBeside(list, size, row, words, others, n, 8)) return PlainCheatSet::Failed;
		if ((uint64_t(words) + row.length + 1) * 4 > room) return PlainCheatSet::NoRoom;
		while (n) if (!list.mark(others[--n], false)) return PlainCheatSet::Failed;   // these first: never two of them on, whenever the power goes
	}
	return list.mark(row.at, on) && plainCheatThere(list, row, was) && was == on ? PlainCheatSet::Done : PlainCheatSet::Failed;
}
#endif
