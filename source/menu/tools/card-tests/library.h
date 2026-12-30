// The real Browse search, cache writer and reader. Only device callbacks,
// clocks, settings and the value reported by the heap are supplied here.
#pragma once
#include <algorithm>
#include <chrono>
#include <dirent.h>
#include <string_view>
#include "card.h"
#include "navGames.h"
#include "navFirstFolder.h"
#include "navListing.h"

using u8 = uint8_t;
using u32 = uint32_t;
using Clock = std::chrono::steady_clock;
static u32 navTicks() {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
}
static u32 navTicksToUs(u32 n) { return n; }
static bool navTrace() { return false; }
static void navLogNote(const char *) {}
static bool navLibraryBrowseGames() { return true; }
static bool navLibraryEnabled() { return true; }
static bool homeSwitchLaunchPending() { return false; }
struct System {
    bool locked = false;
    bool isRunFromSD() const { return true; }
    bool cardsAreReadOnly() const { return locked; }
};
static System &sys() { static System s; return s; }
struct Settings {
    std::string romfolder[1] = {"sd:/roms/nds"};
    bool secondaryDevice = false, kioskMode = false, showHidden = false;
};
static Settings &ms() { static Settings s; return s; }

static int walkedEntries, openDirs;
struct FatDir { FF_DIR dir; dirent ent; };
static FatDir *openFatDir(const char *name) {
    std::unique_ptr<FatDir> f(new FatDir{});
    if (setErr(f_opendir(&f->dir, local(name)))) return nullptr;
    ++openDirs;
    return f.release();
}
static int closeFatDir(FatDir *f) {
    --openDirs;
    const int r = setErr(f_closedir(&f->dir));
    delete f;
    return r;
}
struct NavDirWalk {
    struct Extra { bool known = false; int attrs = -1; u32 size = 0, time = 0; };
    FatDir *f;
    NavDirWalk(FatDir *dir, bool, const std::string &) : f(dir) {}
    dirent *next(Extra &out) {
        FF_FILINFO info{};
        if (setErr(f_readdir(&f->dir, &info)) || !info.fname[0]) return nullptr;
        ++walkedEntries;
        require(strlen(info.fname) < sizeof f->ent.d_name, "fixture fits a directory entry");
        strcpy(f->ent.d_name, info.fname);
        f->ent.d_type = (info.fattrib & AM_DIR) ? DT_DIR : DT_REG;
        out = {true, info.fattrib, info.fsize, (u32(info.fdate) << 16) | info.ftime};
        return &f->ent;
    }
};
static int handleStat(FILE *f, struct stat *st) {
    *st = {};
    st->st_size = f_size(&handles.at(f)->fil);
    return 0;
}
static int keepFile(FILE *f) { return setErr(f_sync(&handles.at(f)->fil)); }
static const std::vector<std::string_view> extensions = {
    ".nds", ".dsi", ".gba", ".gbc", ".sfc", ".nes", ".png", ".avi", ".argv", ".md"
};
struct Heap { unsigned fordblks = 12u << 20; };
static char *fake_heap_end;
#include "fat_cut_on.h"
#define DIR FatDir
#define opendir openFatDir
#define closedir closeFatDir
#define fstat(f, st) handleStat(f, st)
#define fsync(f) keepFile(f)
#define mkdir(name, mode) setErr(f_mkdir(local(name)))
#define chdir(name) (folder(local(name)) ? 0 : -1)
#define mallinfo() Heap()
#define sbrk(amount) fake_heap_end
#include "common/firmFile.h"
#include "navGames.inc"
#undef sbrk
#undef mallinfo
#undef chdir
#undef mkdir
#undef fsync
#undef fstat
#undef closedir
#undef opendir
#undef DIR
#include "fat_cut_off.h"

static const std::string cache = "/_nds/TWiLightMenu/cache/games.bin";
static void makeLibrary() {
    blankCard();
    for (auto name : {"/_nds", "/_nds/TWiLightMenu", "/_nds/TWiLightMenu/cache", "/roms", "/roms/nds"})
        require(f_mkdir(name) == FR_OK, std::string("fixture folder ") + name);
    put("/_nds/TWiLightMenu/cache/note.txt", "keep");
    put("/other.sav", "unrelated");
    settle();
}
static void boot() {
    require(handles.empty() && !openDirs, "files closed between starts");
    mount();
    NavGames::inMemory.clear();  // a new program starts with empty RAM
    NavGames::isNew = false;
    NavGames::init();
}
#ifndef HOME_GUEST
static void findRow(bool pull = false) {
    unsigned steps = 0;
    while (NavGames::service(extensions)) {
        require(++steps < 10000, "finish the library search");
        if (pull && NavGames::search.stage == NavGames::Search::Writes &&
            NavGames::search.out && !NavGames::search.written) refuse = true;
    }
    require(!pull || refuse, "remove card at cache write");
    refuse = false;
    require(!openDirs && handles.empty(), "search closes all files and folders");
}
#endif
