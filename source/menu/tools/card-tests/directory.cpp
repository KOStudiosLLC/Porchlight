// The real navReadFolder, its sorting and RAM cache, and the tile's index
// reader share the same directory. Host readdir replaces the DSi directory driver.
#include <cerrno>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include "sample.h"
#include "navListingInputs.h"
#include "navListingCache.h"
#include "navFirstFolder.h"
#include "dirEntry.h"
#include "common/inifile.cpp"

#ifdef HOME_GUEST
constexpr auto role = "Home";
#else
constexpr auto role = "menu";
#endif
struct TWLSettings {
    enum { ESortAlphabetical, ESortRecent, ESortMostPlayed, ESortFileType, ESortCustom };
    bool showHidden = false;
    int sortMethod = ESortAlphabetical;
};
static TWLSettings &ms() { static TWLSettings x; return x; }
struct System { bool isRunFromSD() { return true; } bool dsDebugRam() { return false; } };
static System &sys() { static System x; return x; }
namespace NavGames { static std::string key() { return "sd:/roms/nds"; } }
struct NavDirWalk {
    struct Extra { bool known = false; u32 size = 0, time = 0; int attrs = 0; };
    DIR *d;
    explicit NavDirWalk(DIR *f) : d(f) {}
    dirent *next(Extra &) { return readdir(d); }
};
static int FAT_getAttr(const char *) { return 0; }
static bool dsiFeatures() { return true; }
static bool navLibraryRecent() { return false; }
static bool navLibraryEnabled() { return true; }
static bool navFoldersShown() { return true; }
static bool navTrace() { return false; }
static bool navTransitionHolding() { return false; }
void navLogNote(const char *) {}
static u32 navTicks() { return 0; }
static u32 navTicksToUs(u32) { return 0; }
static void navIoDelay() {}
static void bgOperations(bool) {}
static void recalculateBoxesCount() {}
static void logPrint(const char *, ...) {}
static void printSmall(bool, int, int, const char *) { require(false, "directory open"); }
static const char *STR_UNABLE_TO_OPEN_DIRECTORY = "";
static void navRecentListing(std::vector<DirEntry>&, const std::vector<std::string_view>&) {}
static bool navOrderListing(const char *, std::vector<DirEntry>& rows) {
    NavListing::orderRow(rows, ms().sortMethod, nullptr);
    return false;
}
static u32 navListingSignature(const char *, const std::vector<std::string_view>&) { return 1; }
struct NavFooterListHold {};
static struct { void drop() {} } listAhead;
static char path[PATH_MAX];
static std::string navBrowsePath;
static int file_count, fileStartPos, navBrowseFileStart;
static bool dirInfoIniFound, backFound, navRestoreBrowseListing;
static int PAGENUM = 0;
static bool pageLoaded[NAV_DIRINFO_MAX_PAGES], dirContentBlankFilled[NAV_DIRINFO_MAX_PAGES];
static bool lockOutDirContentBlankFilling;
using std::vector;
static u32 vblankCount, navBgOpsObjTicks, navBgOpsSndTicks;
static std::vector<DirEntry> navBrowseEntries;
static char *here(char *p, size_t n) {
    require(n > 13, "working folder buffer");
    return strcpy(p, "sd:/roms/nds");
}
#define getcwd here
#include "folderReader.inc"
#undef getcwd

static void writeFile(const char *name, const std::string &bytes) {
    std::ofstream f(name, std::ios::binary);
    f << bytes;
    f.close();
    require(bool(f), std::string("write fixture ") + name);
}

int main() {
    struct Case { const char *label; const char *data; int count; };
    const Case cases[] = {
        {"absent", nullptr, -1},
        {"empty", "", -1},
        {"directory", nullptr, -1},
        {"comments", "; first download\r\n", -1},
        {"missing list", "[INFO]\nGAMES=1\n", -1},
        {"stopped copy", "[INFO]\nGAMES=2\n[LIST]\n0=Sky.nds\n", -1},
        {"blank row", "[INFO]\nGAMES=3\n[LIST]\n0=Sky.nds\n1=\n2=Arc.nds\n", -1},
        {"not a number", "[INFO]\nGAMES=unknown\n", -1},
        {"over capacity", "[INFO]\nGAMES=4001\n", -1},
        {"negative count", "[INFO]\nGAMES=-1\n", -1},
        {"empty by choice", "[INFO]\nGAMES=0\n", 0},
        {"cleared list", "[INFO]\nGAMES=0\n[LIST]\n0=Sky.nds\n", 0},
        {"stale tail", "[INFO]\nGAMES=1\n[LIST]\n0=Sky.nds\n1=Arc.nds\n", 1},
        {"complete", "[INFO]\nGAMES=2\n[LIST]\n0=Sky.nds\n1=Arc.nds\n", 2},
        {"old hex count", "[INFO]\rGAMES=0x01\r[LIST]\r0=Sky.nds\r", 1},
    };
    int failed = 0;
    for (const auto &c : cases) {
        const auto folder = std::string(role) + " " + c.label;
        require(!mkdir(folder.c_str(), 0700) && !chdir(folder.c_str()), "separate directory fixture");
        writeFile("Sky.nds", "");
        writeFile("Arc.nds", "");
        writeFile("Orbit.gba", "");
        writeFile("Arc.menu.png", "sidecar");
        writeFile("Other.sav", "progress");
        if (c.data) writeFile("dirInfo.twlm.ini", c.data);
        if (!strcmp(c.label, "directory")) require(!mkdir("dirInfo.twlm.ini", 0700), "directory fixture");
        NavListingCache::resetForTest();
        std::vector<DirEntry> rows;
        navReadFolder(rows, {".nds", ".gba"});
        int count = -1;
        std::string first;
        const bool listed = NavListing::dirInfoListing(".", &count, &first);
        auto present = [&](const char *name) {
            return std::count_if(rows.begin(), rows.end(), [&](const DirEntry &e) { return e.name == name; }) == 1;
        };
        bool passed = c.count < 0 ? !dirInfoIniFound && !listed && present("Sky.nds") && present("Arc.nds") &&
                present("Orbit.gba") && !present("Arc.menu.png") && file_count == int(rows.size()) :
                dirInfoIniFound && listed && file_count == c.count && count == c.count &&
                first == (c.count ? "Sky.nds" : "");
        const bool usedIndex = dirInfoIniFound;
        const int reported = file_count;
        if (listed && dirInfoIniFound) {
            updateDirectoryContents(rows);
            passed &= rows.size() == size_t(c.count);
            if (c.count > 0) passed &= !rows.empty() && rows.front().name == first;
            if (c.count == 2) passed &= rows.size() == 2 && rows.back().name == "Arc.nds";
        }
        if (c.data) {
            std::ifstream original("dirInfo.twlm.ini", std::ios::binary);
            const std::string got{std::istreambuf_iterator<char>(original), std::istreambuf_iterator<char>()};
            passed &= original.is_open() && !original.bad() && got == c.data;
        }
        if (!strcmp(c.label, "stopped copy")) {
            // A failed index is never cached. The next visit sees a finished download.
            writeFile("dirInfo.twlm.ini", "[INFO]\nGAMES=1\n[LIST]\n0=Arc.nds\n");
            std::vector<DirEntry> retry;
            navReadFolder(retry, {".nds", ".gba"});
            updateDirectoryContents(retry);
            passed &= dirInfoIniFound && file_count == 1 && retry.size() == 1 && retry.front().name == "Arc.nds";
        }
        std::ifstream progress("Other.sav");
        std::string word;
        passed &= bool(progress >> word) && word == "progress";
        std::printf("%s %s %s: index=%d tile=%d count=%d entries=%zu\n", passed ? "PASS" : "FAIL",
                    role, c.label, usedIndex, listed, reported, rows.size());
        failed += !passed;
        require(!chdir(".."), "return from fixture");
    }
    std::string all = "[INFO]\nGAMES=" + std::to_string(NAV_DIRINFO_MAX_ENTRIES) + "\n[LIST]\n";
    for (int i=0; i<NAV_DIRINFO_MAX_ENTRIES; ++i) all += std::to_string(i) + "=Game" + std::to_string(i) + ".nds\n";
    const auto full = std::string(role) + " last page";
    require(!mkdir(full.c_str(), 0700) && !chdir(full.c_str()), "last page fixture");
    writeFile("dirInfo.twlm.ini", all);
    NavListingCache::resetForTest();
    std::vector<DirEntry> last;
    navReadFolder(last, {".nds"});
    require(dirInfoIniFound && file_count == NAV_DIRINFO_MAX_ENTRIES, "full legacy index accepted");
    PAGENUM = NAV_DIRINFO_MAX_PAGES-1;
    lockOutDirContentBlankFilling = false;
    updateDirectoryContents(last);
    require(last.size() == size_t(file_count) && last.back().name == "Game3999.nds", "last page accessible");
    PAGENUM = 0;
    updateDirectoryContents(last);
    require(last.size() == size_t(file_count) && last.front().name == "Game0.nds" &&
            last.back().name == "Game3999.nds", "first and last pages agree");
    std::printf("PASS %s complete legacy index, first and last pages of %d names\n", role, file_count);
    return failed != 0;
}
