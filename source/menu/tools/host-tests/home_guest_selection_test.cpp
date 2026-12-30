#include "homeGuestSelection.h"
#include <assert.h>
#include <stdio.h>
#include <string>

int main() {
    HomeGuestGameInfo info = {};
    info.magic = HGA_GAME_INFO_MAGIC;
    info.flags = HGA_GAME_INFO_PATHS;
    const std::string kart = "sd:/roms/nds/Sample/Sample Race (USA) (En,Fr,De,Es,It).nds";
    memcpy(info.ndsPath, kart.c_str(), kart.size() + 1);
    const std::string save = "sd:/roms/nds/Sample/saves/Sample Race (USA) (En,Fr,De,Es,It).sav";
    memcpy(info.savPath, save.c_str(), save.size() + 1);
    auto matches = [&](const std::string &s) { return hgaSelectedGameIsPaused(&info, s.c_str(), s.size()); };
    assert(matches(kart));
    assert(hgaGameInfoPathsValid(&info));
    info.savPath[0] = 0;
    assert(!hgaGameInfoPathsValid(&info) && !matches(kart));
    memset(info.savPath, 'x', sizeof(info.savPath));
    assert(!hgaGameInfoPathsValid(&info) && !matches(kart));
    memcpy(info.savPath, save.c_str(), save.size() + 1);
    // Two neighbours share a game code, but only one is paused.
    assert(!matches("sd:/roms/nds/Sample/Sample Race Changed v0.3.nds"));
    assert(!matches("sd:/roms/nds/Sample/Sample Party (Rev 2).nds"));
    assert(!matches("sd:/other/Sample Race (USA) (En,Fr,De,Es,It).nds"));
    assert(!matches(kart + ".bak"));
    assert(!matches(kart.substr(0, kart.size() - 1)));
    assert(!matches("fat:" + kart.substr(3)));
    assert(!matches(""));
    assert(!hgaSelectedGameIsPaused(nullptr, kart.c_str(), kart.size()));
    assert(!hgaSelectedGameIsPaused(&info, nullptr, kart.size()));
    info.magic = 0;
    assert(!matches(kart));
    info.magic = HGA_GAME_INFO_MAGIC; info.flags = 0;
    assert(!matches(kart));
    info.flags = HGA_GAME_INFO_PATHS | 2u;
    assert(!matches(kart));
    info.flags = HGA_GAME_INFO_PATHS;
    memset(info.ndsPath, 'x', sizeof(info.ndsPath));
    assert(!matches(std::string(sizeof(info.ndsPath), 'x')));
    assert(!matches(kart));
    puts("PASS: captured paused-game identity; same-code hack, other title/path, missing and malformed records refused");
}
