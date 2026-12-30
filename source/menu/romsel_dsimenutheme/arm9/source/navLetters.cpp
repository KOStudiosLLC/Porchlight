#include "navLetters.h"
#include "navGames.h"
#include "navFolderContents.h"
#include "navLetterForms.h"
#include <algorithm>
#include <cstring>

using namespace NavLetterForms;

namespace {
enum : u8 { White = 1, Tones = 2, Bands = 4, Lit = 14, Dark = 15 };                     // Tones + 3 * band + 0..2: the ground there, and the letter's edge on it
constexpr int key(char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : 26; }               // 26: the dots of "Other"

struct Sheet {
    u8 *const tiles;
    void set(int x, int y, int c) { u8 &two = tiles[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)]; two = x & 1 ? (two & 15) | c << 4 : (two & 0xF0) | c; }
    void ink(int x, int y, int level) { if (level && x >= 0 && x < 32) set(x, y, level == 3 ? White : Tones + y / 8 * 3 + level); }
    void form(const Form &f, int x, int y) {
        for (int v = 0, i = 0; v < f.high; ++v) for (int u = 0; u < f.wide; ++u, ++i) ink(x + u, y + v, dots[f.at + (i >> 2)] >> (i & 3) * 2 & 3);
    }
};
u16 toned(u16 c, int part, int of) {                                                    // brighter or darker
    auto one = [&](int v) { return std::min(31, (v * part + of / 2) / of); };
    return one(c & 31) | one(c >> 5 & 31) << 5 | one(c >> 10 & 31) << 10;
}
u16 whiter(u16 c, int thirds) {
    auto one = [&](int v) { return v + ((31 - v) * thirds + 1) / 3; };
    return one(c & 31) | one(c >> 5 & 31) << 5 | one(c >> 10 & 31) << 10;
}
}

void navLetterDraw(const std::string &name, unsigned char *tiles, unsigned short *palette) {
    const bool two = name.size() == 5 && !name.compare(1, 3, " - ");
    const int first = name == "Other" || name.empty() ? 26 : key(name[0]); const u16 ground = colour[first];
    palette[0] = 0; palette[White] = 0x7FFF; palette[Lit] = toned(ground, 132, 100); palette[Dark] = toned(ground, 76, 100);
    static const u8 band[Bands] = {109, 105, 101, 97};
    for (int b = 0; b < Bands; ++b) { const u16 c = toned(ground, band[b], 100); for (int l = 0; l < 3; ++l) palette[Tones + b * 3 + l] = whiter(c, l); }

    memset(tiles, 0, 512); Sheet s{tiles}; static const u8 round[] = {3, 2, 1};
    for (int y = 0; y < 32; ++y) {
        const int e = std::min(y, 31 - y), in = e < 3 ? round[e] : 0, c = y == 0 ? Lit : y == 31 ? Dark : Tones + y / 8 * 3;
        for (int x = in; x < 32 - in; ++x) s.set(x, y, c);
    }
    if (!two) { const Form &f = big[first]; s.form(f, 16 - (f.wide + 1) / 2, 16 - f.high / 2); return; }
    const Form &a = small[first], &b = small[key(name[4])]; const int dash = a.wide + b.wide <= 22 ? 4 : 3, x = 16 - (a.wide + b.wide + dash + 3) / 2, y = 10;
    s.form(a, x, y); s.form(b, x + a.wide + dash + 2, y);
    for (int v = 0; v < 2; ++v) for (int u = 0; u < dash; ++u) s.ink(x + a.wide + 1 + u, y + 6 + v, 3);
}

bool navLetterIs(const char *name) {
    if (!name || NavGames::row().letters.empty() || !NavGames::on() || NavGames::at() == NavGames::At::Folder) return false;   // asked for every tile
    for (const NavGames::Letters &l : NavGames::row().letters) if (NavGames::lettersName(l) == name) return true;
    return false;
}
bool navLetterPicture(const char *name, unsigned char *tiles, unsigned short *palette) {
    if (!navLetterIs(name)) return false;
    if (NavGames::grouping() == 1) {
        const int at = NavGames::letterByPath(std::string("games:/") + name);
        NavFolderContents::Child child;
        if (NavFolderContents::gamePicture(NavGames::firstGame(at).c_str(), child)) {
            memcpy(tiles, child.icon, sizeof child.icon);
            memcpy(palette, child.palette, sizeof child.palette);
            return true;
        }
    }
    navLetterDraw(name, tiles, palette); return true;
}
