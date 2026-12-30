#ifndef PLAIN_CHEATS_H
#define PLAIN_CHEATS_H
#include <string>
#include "plainCheatsFile.h"

// "Which plain cheats has this game, which are on, switch this one." For the case's page of cheats; it needs nothing else of the cheats.
//   PlainCheats cheats;
//   if (cheats.find(path)) for (unsigned i = 0; i < cheats.count(); ++i) draw(cheats.words(i), cheats.on(i));
//   if (cheats.set(i, true) == PlainCheatSet::NoRoom) say(STR_CHEATS_NO_ROOM);
// - Ask only where today's page offers cheats (perGameSettings.cpp, showCheats): not for homebrew and DSiWare.
// - set() writes at once: nothing to save, nothing to throw away. Ask on() of all of them again after it. A choice made in the full list is seen after look().
// - A game without a list, with another list than the one read for the table, or with nothing seen at work has none: find() is false.
// - About 850 bytes; make it where the page keeps its things, not deep in the stack.
FILE *cheatFile(const char *how);        // usrcheat.dat on the card the menu runs from
class PlainCheats {
public:
	bool find(const std::string &path);
	unsigned count() const { return _count; }
	const std::string &words(unsigned i) const { return _words[i]; }    // in the menu's language, English where that has none
	bool on(unsigned i) const { return _on[i]; }
	PlainCheatSet set(unsigned i, bool on);
	void look();                                                        // asks again which are on
	// find() in small steps, for who has the game's list open already: begin(), then check() until it says true, then says() until it does
	unsigned begin(uint32_t code, uint32_t header);                               // so many the table has for this game
	bool check(CheatListPieces &list);                                  // one of them: does it stand there, unchanged, and is it on
	static FILE *language();
	bool says(FILE *language);                                          // the words in the menu's language, 4 KB of its file at a time
	const PlainCheatRow &row(unsigned i) const { return _rows[i]; }
	void changed(uint32_t at, uint32_t folder, bool on) { for (unsigned i = 0; i < _count; ++i) if (_rows[i].at == at) _on[i] = on; else if (folder && _rows[i].folder == folder) _on[i] = false; }     // somebody else has switched this code
private:
	void look(FILE *file);
	unsigned _have = 0, _next = 0;
	PlainCheatRow _rows[PLAIN_CHEATS_MOST];
	std::string _words[PLAIN_CHEATS_MOST];
	bool _on[PLAIN_CHEATS_MOST];
	unsigned _count = 0;
	long _start = 0;
	size_t _size = 0;
};
#endif
