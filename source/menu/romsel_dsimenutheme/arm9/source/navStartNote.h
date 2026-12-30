#pragma once
// navStartNote.h - why the last start came to nothing, said by the game itself: in the title box, in place of its name, instead of
// a page over both screens. One at a time: the next start takes it away. Moving on in the row takes the words along, coming
// back shows them again. It knows its game by the whole path: two folders may hold a file of one name. Plain C++, no libnds: tools/host-tests/start_note_test.py runs this file.
#include <string>
#include <string_view>

enum class NavStartWhy : unsigned char { Nothing, Full, SaveUnread, SaveUnmade, CardCheck, Gone, PartMissing, Cheats, Failed };

class NavStartNote {
public:
    void starts(std::string_view entry) { game = entry; why = NavStartWhy::Nothing; }      // a start is asked for
    void failed(NavStartWhy what) { if (!game.empty()) why = what; }                          // ... and that is what became of it
    // Through a restart of the menu, as one line of the settings: "7 sd:/roms/nds/Name.nds". Empty: nothing to say. What makes no sense says nothing.
    std::string written() const { return game.empty() || why == NavStartWhy::Nothing ? std::string() : std::string(1, char('0' + int(why))) + ' ' + game; }
    void read(std::string_view line) {
        const int what = line.size() > 2 && line[1] == ' ' ? line[0] - '0' : 0;
        if (what > 0 && what <= int(NavStartWhy::Failed)) { game = line.substr(2); why = NavStartWhy(what); }
    }
    bool any() const { return why != NavStartWhy::Nothing; }
    NavStartWhy of(std::string_view entry) const { return !game.empty() && entry == game ? why : NavStartWhy::Nothing; }
private:
    std::string game;                       // its whole path
    NavStartWhy why = NavStartWhy::Nothing;
};
