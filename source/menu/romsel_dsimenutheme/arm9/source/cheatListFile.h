#ifndef CHEAT_LIST_FILE_H
#define CHEAT_LIST_FILE_H
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

// The cheat file (usrcheat.dat) without loading a list: the longest one of a game has 326 KB, the menu never holds more than a piece.
// What a start takes (cheat.cpp, parseFound) and what is shown here are the same: the same entries, the same marks, the same damage.

// A part of the file, a small piece at a time. The pieces begin where the card's do: then nothing is read twice.
class CheatListPieces {
	FILE *_file;
	long _start;
	size_t _size, _room, _have = 0, _hold = 0;
	long _from = 0;                        // the piece's first byte, from the part's beginning: up to 511 before it
	uint8_t *_piece;
	bool at(size_t at) {
		if (long(at) >= _from && long(at) - _from < long(_have)) return true;
		if (at >= _size) return false;
		const size_t first = _hold <= at && at - _hold + 512 < _room ? _hold : at;      // the entry one is at stays in the piece as a whole
		const long begin = (_start + long(first)) & ~511L;
		_have = 0; _from = begin - _start;
		if (fseek(_file, begin, SEEK_SET)) return false;
		++reads;
		_have = fread(_piece, 1, std::min<size_t>(_room, _start + _size - begin), _file);
		return long(at) - _from < long(_have);
	}
public:
	unsigned reads = 0;                    // so often the card was asked: who goes over a list in steps ends one with it
	CheatListPieces(FILE *file, long start, size_t size, uint8_t *piece, size_t room) : _file(file), _start(start), _size(size), _room(room), _piece(piece) {}   // room: 512 times something
	size_t size() const { return _size; }
	void part(long start, size_t size) { _start = start; _size = size; _have = _hold = 0; }
	void hold(size_t entry) { _hold = entry; }
	int byte(size_t i) {                   // -1: not in the part, or not to be read
		if (!at(i)) return -1;
		return _piece[long(i) - _from];
	}
	bool word(size_t i, uint32_t &value) {
		value = 0;
		for (unsigned k = 0; k < 4; ++k) { const int b = byte(i + k); if (b < 0) return false; value |= uint32_t(b) << (8 * k); }
		return true;
	}
	size_t pastText(size_t i) {            // 0: it has no end in here
		while (at(i)) {
			const uint8_t *const from = _piece + (long(i) - _from), *const end = (const uint8_t *)memchr(from, 0, _piece + _have - from);
			if (end) return i + (end - from) + 1;
			i = _from + _have;
		}
		return 0;
	}
	size_t pastNames(size_t entry, uint32_t *noteAt = nullptr) {     // an entry's name and note, and on to the next whole word; 0: not in here
		const size_t note = pastText(entry + 4), end = note ? pastText(note) : 0;
		if (noteAt) *noteAt = note;
		return (end + 3) & ~size_t(3);
	}
	bool text(size_t i, char *to, size_t most) {                     // at most so many bytes with the closing one
		for (size_t n = 0; n < most; ++n) { const int b = byte(i + n); if (b < 0) break; if (!(to[n] = b)) return true; }
		if (most) to[most - 1] = 0;
		return false;
	}
	bool mark(size_t entry, bool on) {     // the list's own mark: the last byte of an entry's first word
		_have = 0;
		return !fseek(_file, _start + entry + 3, SEEK_SET) && fputc(on ? 1 : 0, _file) != EOF && !fflush(_file);
	}
};

// Where a game's list lies. `file` stands for the whole file; afterwards for the list alone. As CheatCodelist::searchCheatData, in larger pieces and one
// game further with each call: at is 0 before the first.
enum class CheatListSought : uint8_t { Further, Found, None };
inline CheatListSought cheatListFind(CheatListPieces &file, uint32_t code, uint32_t header, size_t &at, long &start, size_t &size) {
	static const char Magic[] = "R4 CheatCode";
	uint32_t here[4], next[4];
	const auto entry = [&](size_t at, uint32_t *e) { for (unsigned i = 0; i < 4; ++i) if (!file.word(at + 4 * i, e[i])) return false; return true; };
	if (!at) { for (unsigned i = 0; i < 12; ++i) if (file.byte(i) != Magic[i]) return CheatListSought::None; at = 0x100; }
	if (!entry(at, here) || !entry(at += 16, next)) return CheatListSought::None;     // a file cut short: no cheats
	if (here[0] == code && here[1] == header) {
		const size_t whole = file.size(), end = next[2] ? next[2] : whole;
		if (!here[2] || here[2] >= whole || end <= here[2] || end > whole) return CheatListSought::None;
		file.part(start = here[2], size = end - here[2]);
		return CheatListSought::Found;
	}
	return next[2] ? CheatListSought::Further : CheatListSought::None;
}

// Over a game's list, or over one of its groups, entry by entry; never past a damaged spot.
class CheatListWalk {
	CheatListPieces &_list;
	uint32_t _at = 0, _left = 0, _in = 0;  // the next entry; so many to come, and in this group
	bool _chosen = false, _whole = false;
public:
	enum Met : uint8_t { Group, Cheat, End, Damaged };
	uint32_t at = 0, note = 0, codes = 0, length = 0;    // what was met: its place (its name stands four bytes on), its note's, its code's, words of code
	uint32_t group = 0;                    // the group it stands in; 0: in none
	bool one = false;                      // only one of that group may be on
	bool on = false, spare = false;        // it is on; spare: it has the mark, but one before it in a group of that kind has it too, and a start takes that one
	explicit CheatListWalk(CheatListPieces &list) : _list(list) {
		const size_t count = (list.pastText(0) + 3) & ~size_t(3);
		if (!count || !list.word(count, _left)) return;
		_left &= 0x0fffffff; _at = count + 9 * 4; _whole = true;
	}
	CheatListWalk(CheatListPieces &list, uint32_t group) : _list(list), _at(group), _left(1), _whole(true) {}
	Met next() {
		if (!_whole) return Damaged;
		for (uint32_t head;;) {
			if (!_in) { group = 0; one = false; if (!_left) return End; }
			_list.hold(_at);
			if (!_list.word(_at, head)) break;
			if (_left) --_left;
			if (!_in && head >> 28 & 1) {
				group = at = _at; one = head >> 24 == 0x11; _chosen = false; _in = head & 0x00ffffff;
				if (!(_at = _list.pastNames(_at, &note))) break;
				return Group;
			}
			codes = _list.pastNames(_at, &note);
			if (!codes || !_list.word(codes, length) || length > (_list.size() - codes - 4) / 4) break;
			at = _at; _at += ((head & 0x00ffffff) + 1) * 4;
			if (_in) --_in;
			if (!length) continue;         // no code: a line of text among the cheats, there is nothing to turn on
			on = head >> 24 && !(one && _chosen); spare = head >> 24 && !on;
			if (on) _chosen = true;
			return Cheat;
		}
		_whole = false;
		return Damaged;
	}
};
#endif
