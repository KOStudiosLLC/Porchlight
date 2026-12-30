#include "plainCheats.h"
#if !defined(HOME_GUEST) || HOME_WRITES      // a game that waits has its cheats from its start: a change counts at the next one
#include "cheat.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"

FILE *cheatFile(const char *how) {
	return fopen(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/extras/usrcheat.dat" : "fat:/_nds/TWiLightMenu/extras/usrcheat.dat", how);
}

// The words in the menu's language: one pass over its file, only when somebody asks, so that they take no memory otherwise
FILE *PlainCheats::language() {
	char path[64];
	snprintf(path, sizeof(path), "nitro:/languages/%s/language.ini", ms().getGuiLanguageString().c_str());
	FILE *f = fopen(path, "rb");
	if (f) setvbuf(f, nullptr, _IOFBF, 4096);
	return f;
}
bool PlainCheats::says(FILE *f) {
	char line[256];
	for (size_t read = 0; read < 4096; read += strlen(line)) {
		if (!fgets(line, sizeof(line), f)) return true;
		if (strncmp(line, "PC_", 3)) continue;
		char *text = strchr(line, '=');
		if (!text) continue;
		size_t key = text - line;
		while (key && line[key - 1] == ' ') --key;
		for (++text; *text == ' '; ++text) {}
		size_t end = strlen(text);
		while (end && (text[end - 1] == '\n' || text[end - 1] == '\r' || text[end - 1] == ' ')) --end;
		for (unsigned i = 0; end && i < _count; ++i)
			if (strlen(_rows[i].key) == key - 3 && !memcmp(_rows[i].key, line + 3, key - 3)) _words[i].assign(text, end);
	}
	return false;
}
unsigned PlainCheats::begin(uint32_t code, uint32_t header) {
	_count = _next = _have = 0;
	if (FILE *f = fopen("nitro:/plaincheats.bin", "rb")) { _have = plainCheatRows(f, (const char *)&code, header, _rows); fclose(f); }
	return _have;
}
bool PlainCheats::check(CheatListPieces &list) {
#ifndef PLAIN_CHEATS_TRY      // a build for trying them shows all of the table
	while (_next < _have && !_rows[_next].seen) ++_next;
#endif
	if (_next >= _have) return true;
	const PlainCheatRow &row = _rows[_next];
	list.hold(row.at);
	if (plainCheatThere(list, row, _on[_count])) {
		if (_next != _count) _rows[_count] = row;
		_words[_count] = _rows[_count].words;
		++_count;
	}
	return ++_next >= _have;
}

bool PlainCheats::find(const std::string &path) {
	_count = 0;
	CheatCodelist list;
	u32 code, header;
	if (!list.romData(path, code, header) || !begin(code, header)) return false;
	FILE *f = cheatFile("rb");
	if (!f) return false;
	if (list.searchCheatData(f, code, header, _start, _size)) {
		uint8_t piece[512]; CheatListPieces pieces(f, _start, _size, piece, sizeof(piece));
		while (!check(pieces)) {}
	}
	fclose(f);
	if (_count) if (FILE *own = language()) { while (!says(own)) {} fclose(own); }
	return _count;
}

PlainCheatSet PlainCheats::set(unsigned i, bool on) {
	if (i >= _count) return PlainCheatSet::Failed;
	FILE *f = cheatFile("r+b");
	if (!f) return PlainCheatSet::Failed;
	PlainCheatSet done = plainCheatSet(f, _start, _size, _rows[i], on, cheatRoomHere());
	look(f);   // what is on now is what the file says, whatever came of it: another one of the same folder may be off, too
	return fclose(f) ? PlainCheatSet::Failed : done;
}
void PlainCheats::look(FILE *f) {
	uint8_t piece[512]; CheatListPieces pieces(f, _start, _size, piece, sizeof(piece));
	for (unsigned k = 0; k < _count; ++k) { bool now; if (plainCheatThere(pieces, _rows[k], now)) _on[k] = now; }
}
void PlainCheats::look() { if (FILE *f = cheatFile("rb")) { look(f); fclose(f); } }
#endif
