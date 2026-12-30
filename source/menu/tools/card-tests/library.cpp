#include "library.h"

int main() {
    makeLibrary();
    put("/roms/nds/Atlas.nds", "");   // empty names only, never a game
    put("/roms/nds/Orbit.gba", "");
    put("/roms/nds/Atlas.menu.png", "");
    settle();
    for (auto mode : {"ok", "folder", "temporary folder", "locked", "locked temporary",
                      "read-only card", "full", "removed"}) {
        resetCard();
        const std::string which(mode);
        const auto path = cache + (which.find("tempor") != std::string::npos ? ".tmp" : "");
        const bool dir = which.find("folder") != std::string::npos;
        const bool locked = which.find("locked") != std::string::npos;
        sys().locked = which == "read-only card";
        if (dir) require(f_mkdir(path.c_str()) == FR_OK, "folder with the cache name");
        if (locked) {
            put(path, "locked");
            require(f_chmod(path.c_str(), AM_RDO, AM_RDO) == FR_OK, "read-only cache");
        }
        if (which == "full") {
            fill();
            DWORD left; FATFS *volume;
            require(f_getfree("", &left, &volume) == FR_OK && !left, "card has no free space");
        }
        boot();
        events.clear();
        findRow(which == "removed");
        mount();
        if (dir) check(folder(path), which + " still exists");
        if (locked) check(slurp(path) == "locked" && (ff_getAttr(path.c_str()) & AM_RDO), which + " stays protected");
        if (sys().locked) check(events.empty(), "no writes to a locked card");
        check(NavGames::on() && NavGames::row().loose.size() == 2 &&
              NavGames::row().loose[0].path == "/roms/nds/Atlas.nds" &&
              NavGames::row().loose[1].path == "/roms/nds/Orbit.gba", which + " lists both names");
        check(slurp("/other.sav") == "unrelated" && slurp("/_nds/TWiLightMenu/cache/note.txt") == "keep",
              which + " leaves neighbours alone");
        if (which == "ok" || which == "removed") {
            boot();
            if (which == "removed") findRow();
            check(NavGames::on() && NavGames::row().loose.size() == 2 && NavGames::inMemory.empty(),
                  which + " persists the row after a working start");
        }
    }
    resetCard();
    boot();
    findRow();
    put((cache + ".tmp"), "earlier attempt");
    put("/roms/nds/Moon.sfc", "");
    boot();
    check(NavGames::row().loose.size() == 2, "old row on a warm start");
    findRow();
    boot();
    check(NavGames::on() && NavGames::row().loose.size() == 3 &&
          slurp(cache + ".tmp") == "(none)", "replace ordinary cache files with the new row");
    resetCard();
    require(f_mkdir(cache.c_str()) == FR_OK, "folder where a stale cache would be");
    boot();
    NavGames::search.walk.cut = true;
    NavGames::search.walk.most = NavGames::MostFolders;
    NavGames::search.found();
    mount();
    check(folder(cache), "a search that hit the folder limit leaves the directory in place");
    return failures ? 1 : 0;
}
