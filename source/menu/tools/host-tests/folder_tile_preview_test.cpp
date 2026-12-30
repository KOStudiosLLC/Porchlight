// The folder tile's preview: what a folder with no picture of its own shows.
//
// Build (tools/host-tests/run-folder-tile-b.sh does exactly this):
//   c++ -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -O1 -g \
//       -fsanitize=address,undefined -fno-sanitize-recover=all \
//       -I tools/host-tests/shim -I romsel_dsimenutheme/arm9/source \
//       -I romsel_dsimenutheme/arm9/include -I universal/include \
//       tools/host-tests/folder_tile_preview_test.cpp \
//       romsel_dsimenutheme/arm9/source/navFolderPreview.cpp \
//       universal/source/common/inifile.cpp -o folder_tile_preview_test
// Run:
//   folder_tile_preview_test [<directory of generated .idx files>]
//   folder_tile_preview_test --catalogue <card root> <catalogue dir> before|after
//       (the generated-catalogue disagreement fixture; the runner builds it)
// Prints PASS/FAIL per check and exits 1 on any FAIL.
//
// Everything under test is the PRODUCT'S code, compiled in: navFolderPreview.cpp,
// navListing.h (the row's gates and sort), navListingInputs.h (the row's .ini
// readers) over the real CIniFile, and navCatalogue.h's own .idx validation. What
// the test supplies is only what the card supplies on the console: a directory
// tree, the FAT hidden attribute (a table here, FAT_getAttr() there) and the
// three order files.
//
// The yardstick is REFERENCE_ROW below: getDirectoryContents()'s scan loop and
// its five sort branches as they stood BEFORE this change (92694a8ea), copied
// verbatim. Every answer the tile gives is held against the first game and the
// count that code produces for the same folder, so the check covers both halves
// at once: the tile agrees with the row, and moving the row's code into
// navListing.h did not change what the row lists.
//
//   Part 1  the stack of cards: count rule and seat
//   Part 2  the .idx field the generator writes still passes the console's own
//           v1 validation (the console no longer reads it - see Part 8)
//   Part 3  not one card access at page fill; one bounded step per call
//   Part 4  what the tile shows: games, empty, sub-folders only, no banner,
//           not a DS ROM
//   Part 5  hidden games: the FAT attribute, dot-files, a failed attribute read
//   Part 6  the order the owner sees: Alphabetical, Recent, Most Played, File
//           type, Custom - and dirInfo.twlm.ini
//   Part 7  the cache: kept across folder changes, and dropped by the row's own
//           relist when a hide, unhide, delete or reorder changed the tile
//   Part 8  differential: 600 random folders, tile against REFERENCE_ROW
//   Part 9  negative controls - these must fail
//   Part 10 the 3D folder's papers (navFolderContents.cpp) use the same rule:
//           a game hidden with the menu is a paper no more than it is the
//           tile's picture - read live here, and from a generated catalogue
//           in the --catalogue fixture

#include <filesystem>
#include <cstdlib>
#include <string>
#include "navFolderPreview.h"
#include "navFolderContents.h"
#include "navFolderCardsArt.h"
#include "navCatalogue.h"
#include "navListing.h"
#include "navListingInputs.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <random>
#include <set>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// inifile.cpp's SetInt() formats through stringtool.cpp's formatString(), which
// is newlib-only (vasiprintf). GetInt() with a default calls SetInt() on a miss,
// so the host needs one. It only writes the default back into the in-memory copy.
std::string formatString(const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return buf;
}

static int failures = 0;
static void check(bool condition, const char *what) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) ++failures;
}

// ---------------------------------------------------------------------------
// The card: a real directory tree, a FAT attribute table and three .ini files.
// ---------------------------------------------------------------------------
static std::string g_root;
static std::set<std::string> g_hidden;       // full paths FAT_getAttr() reports ATTR_HIDDEN for
static std::set<std::string> g_attrFails;    // full paths FAT_getAttr() fails on (-1)
static std::string g_recentIni, g_timesIni, g_orderIni;
static int g_attributeCalls = 0;

// The .ini key for a folder is its getcwd() form on the console, "sd:/Mixed".
// The host path is "/tmp/.../Mixed", and CIniFile drops every line that starts
// with '/' as a comment, so the fixture keys its files the console's way.
static std::string iniKey(const std::string &folder) { return "sd:" + folder.substr(g_root.size()); }

static int fixtureAttributes(const char *path) {
    ++g_attributeCalls;
    if (g_attrFails.count(path)) return -1;
    return g_hidden.count(path) ? NavListing::AttrHidden : 0x20;   // 0x20: the archive bit, as FAT sets it
}
static void fixtureApplyOrder(const char *folder, int sortMethod, std::vector<NavListing::Entry> &entries) {
    const NavListing::OrderFiles files = {&g_recentIni, &g_timesIni};
    NavListing::applySortInputs(files, iniKey(folder).c_str(), sortMethod, entries);
}
// The folder's hand-made order as the order store reads it: gameorder.ini's
// [ORDER] line for the folder's key (navFolderOrderStore.h, Store::get()).
static std::vector<std::string> fixtureOrderOf(const std::string &folder) {
    std::vector<std::string> names;
    CIniFile ini(g_orderIni);
    ini.GetStringVector("ORDER", iniKey(folder), names, ':');
    return names;
}
static bool fixtureSavedOrder(const char *folder, std::vector<std::string> &names) {
    names = fixtureOrderOf(folder);
    return !names.empty();
}
static bool fixtureDirInfo(const char *folder, int *count, std::string *first) {
    return NavListing::dirInfoListing(folder, count, first);
}
static void useFixtureSource() {
    NavFolderPreview::Source s;
    s.attributes = fixtureAttributes;
    s.applyOrder = fixtureApplyOrder;
    s.savedOrder = fixtureSavedOrder;
    s.dirInfo = fixtureDirInfo;
    NavFolderPreview::setSource(s);
}

static void mkdirp(const std::string &p) { ::mkdir(p.c_str(), 0777); }

static void writeFile(const std::string &p, const std::vector<uint8_t> &bytes) {
    FILE *f = std::fopen(p.c_str(), "wb");
    if (!f) { std::printf("FAIL: cannot write %s\n", p.c_str()); ++failures; return; }
    if (!bytes.empty()) std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
}
static void writeText(const std::string &p, const std::string &text) {
    writeFile(p, std::vector<uint8_t>(text.begin(), text.end()));
}

// A minimal .nds: a header whose banner pointer at 0x68 points at a banner
// whose version, icon and palette are all the tile ever reads. The icon's first
// byte is `id`, so an icon on a tile names the file it came from.
static std::vector<uint8_t> fakeRom(uint8_t id, uint16_t version = 1) {
    const uint32_t bannerOffset = 0x4000;
    std::vector<uint8_t> rom(bannerOffset + 0x240, 0);
    rom[0x68] = (uint8_t)(bannerOffset & 0xFF);
    rom[0x69] = (uint8_t)((bannerOffset >> 8) & 0xFF);
    rom[bannerOffset] = (uint8_t)(version & 0xFF);
    rom[bannerOffset + 1] = (uint8_t)(version >> 8);
    for (int i = 0; i < 512; ++i) rom[bannerOffset + 0x20 + i] = (uint8_t)(i ? (id + (i & 0x0F)) : id);
    for (int i = 0; i < 16; ++i) {
        const uint16_t c = (uint16_t)(id * 16 + i);
        rom[bannerOffset + 0x220 + i * 2] = (uint8_t)(c & 0xFF);
        rom[bannerOffset + 0x220 + i * 2 + 1] = (uint8_t)(c >> 8);
    }
    return rom;
}
static std::vector<uint8_t> romWithoutBanner() { return std::vector<uint8_t>(0x1000, 0); }
// A Mega Drive image the row lists (entry point in range) or skips (not).
static std::vector<uint8_t> megaDrive(bool valid) {
    std::vector<uint8_t> md(0x200, 0);
    md[6] = 0x02;                  // big-endian entry point 0x00000200: in range, listed
    if (!valid) md[4] = 0x7F;      // a first byte the row's check rejects: skipped
    return md;
}

static const std::string_view kExt[] = {".nds", ".dsi", ".gba", ".md"};
static NavFolderPreview::Policy policyFor(int sortMethod, bool showHidden = false, bool showDirectories = true,
                                          bool libraryView = false) {
    NavFolderPreview::Policy p;
    p.sortMethod = sortMethod;
    p.showHidden = showHidden;
    p.showDirectories = showDirectories;
    p.libraryView = libraryView;
    p.extendedCapacity = false;
    p.extensions = kExt;
    p.extensionCount = 4;
    return p;
}

struct Answer { bool known = false; int items = 0; int iconId = -1; int cards = 0; };

// Queue one folder as the page fill would, then run the idle service until its
// answer lands. `answeredAtFill` says whether the cache answered at page fill.
static Answer tileFor(const std::string &folder, const NavFolderPreview::Policy &policy, uint32_t stamp = 1000,
                      bool *answeredAtFill = nullptr, int slot = 0) {
    NavFolderPreview::resetPage();
    const uint8_t *icon = nullptr;
    const bool atFill = NavFolderPreview::queue(slot, folder.c_str(), stamp, 0, policy, &icon);
    if (answeredAtFill) *answeredAtFill = atFill;
    Answer a;
    if (!atFill) {
        const uint32_t abandonedBefore = NavFolderPreview::stats().abandoned;
        for (int i = 0; i < 20000; ++i) {
            const NavFolderPreview::Result r = NavFolderPreview::service(true, slot);
            if (r.changed && r.slot == slot) { icon = r.icon; break; }
            if (NavFolderPreview::stats().abandoned != abandonedBefore) break;
        }
    }
    a.known = NavFolderPreview::known(slot);
    a.items = NavFolderPreview::itemCount(slot);
    a.cards = NavFolderPreview::cardsBehind(slot);
    // A per-system icon (the row's GBA, GB, ... icon) is 1000 + its type.
    a.iconId = !a.known || !NavFolderPreview::hasIcon(slot) ? -1
             : NavFolderPreview::systemIcon(slot) ? 1000 + NavFolderPreview::systemIcon(slot)
             : icon ? icon[0] : -1;
    return a;
}

// ---------------------------------------------------------------------------
// REFERENCE_ROW: getDirectoryContents() at 92694a8ea, the scan loop and the
// five sort branches, copied verbatim - with lane/reorder-mechanics' Custom
// branch and hand-made order (5676023f4, the row the owner has now), copied
// verbatim too. The only substitutions are what the host must supply:
// FAT_getAttr -> fixtureAttributes on the full path, the .md fopen on the full
// path, getcwd() -> the folder's own path, the entry cap written out, and the
// order store's get() -> gameorder.ini's [ORDER] line, which is what it reads.
// Everything that decides is the row's text.
// ---------------------------------------------------------------------------
struct DirEntry {
    DirEntry(std::string name, bool isDirectory, int position, int customPos) : name(name), isDirectory(isDirectory), position(position), customPos(customPos) {}
    std::string name;
    bool isDirectory;
    int position;
    bool customPos;
};

static bool extension(const std::string_view filename, const std::vector<std::string_view> extensions) {
    for (std::string_view extension : extensions) {
        if ((strlen(filename.data()) > strlen(extension.data())) && (strcasecmp(filename.substr(filename.size() - extension.size()).data(), extension.data()) == 0)) {
            return true;
        }
    }
    return false;
}

static bool nameEndsWith(const std::string_view name, const std::vector<std::string_view> extensionList) {
    if (name.size() == 0)
        return false;

    if (extensionList.size() == 0)
        return true;

    if (name.substr(0, 2) == "._")
        return false; // Don't show macOS's index files

    for (const std::string_view &ext : extensionList) {
        if (name.length() > ext.length() && strcasecmp(name.substr(name.length() - ext.length()).data(), ext.data()) == 0)
            return true;
    }
    return false;
}

static bool dirEntryPredicate(const DirEntry &lhs, const DirEntry &rhs) {
    if (lhs.isDirectory && !lhs.customPos && !rhs.isDirectory) {
        return true;
    }
    if (!lhs.isDirectory && rhs.isDirectory && !rhs.customPos) {
        return false;
    }
    if (lhs.customPos || rhs.customPos) {
        if (!lhs.customPos)	return false;
        else if (!rhs.customPos)	return true;

        if (lhs.position < rhs.position)	return true;
        else return false;
    }
    return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
}

static std::vector<DirEntry> REFERENCE_ROW(const std::string &folder, const NavFolderPreview::Policy &pol,
                                           bool *backFoundOut = nullptr) {
    using u8 = uint8_t; using u32 = uint32_t;
    const bool showHidden = pol.showHidden, showDirectories = pol.showDirectories;
    const std::vector<std::string_view> extensionList(pol.extensions, pol.extensions + pol.extensionCount);
    const int capacity = pol.extendedCapacity ? NAVCAT_MAX_ENTRIES : NAVCAT_MAX_ENTRIES / 2;
    std::vector<DirEntry> dirContents;
    int file_count = 0;
    bool backFound = false;
    int backPos = 0;
    if (backFoundOut) *backFoundOut = false;
    DIR *pdir = opendir(folder.c_str());
    if (!pdir) return dirContents;
    while (1) {
        dirent *pent = readdir(pdir);
        if (pent == nullptr || !(file_count >= 0 && file_count < capacity)) {
            break;
        }
        const std::string full = folder + "/" + pent->d_name;
        const int attrs = !showHidden ? fixtureAttributes(full.c_str()) : 0;

        // Now that we've got the attrs and the name, skip if we should be hiding this
        if (!showHidden && (attrs & 0x02 || (pent->d_name[0] == '.' && strcmp(pent->d_name, "..") != 0)))
            continue;

        bool emplaceBackDirContent = false;
        if (showDirectories) {
            if (!backFound && (pent->d_type == DT_DIR) && (strcmp(pent->d_name, "..") == 0)) {
                backFound = true;
                backPos = file_count;
                file_count++;
            }
            emplaceBackDirContent =
            ((pent->d_type == DT_DIR && strcmp(pent->d_name, ".") != 0 && strcmp(pent->d_name, "..") != 0 && pent->d_name[0] != '_'
                && strcmp(pent->d_name, "saves") != 0 && strcmp(pent->d_name, "ramdisks") != 0 && strcmp(pent->d_name, "System Volume Information") != 0)
                || nameEndsWith(pent->d_name, extensionList));
        } else {
            emplaceBackDirContent = (pent->d_type != DT_DIR && nameEndsWith(pent->d_name, extensionList));
        }
        if (emplaceBackDirContent) {
            if ((pent->d_type != DT_DIR) && extension(pent->d_name, {".md"})) {
                FILE* mdFile = fopen(full.c_str(), "rb");
                if (mdFile) {
                    u8 segaEntryPointReversed[4] = {0};
                    u8 segaEntryPointU8[4] = {0};
                    u32 segaEntryPoint = 0;
                    fseek(mdFile, 4, SEEK_SET);
                    (void)fread(&segaEntryPointReversed, 1, 4, mdFile);
                    for (int i = 0; i < 4; i++) {
                        segaEntryPointU8[3-i] = segaEntryPointReversed[i];
                    }
                    memcpy(&segaEntryPoint, segaEntryPointU8, 4);

                    char segaString[5] = {0};
                    fseek(mdFile, 0x100, SEEK_SET);
                    (void)fread(segaString, 1, 4, mdFile);
                    fclose(mdFile);

                    if (!((segaEntryPointReversed[0] == 0) && ((strcmp(segaString, "SEGA") == 0) || ((segaEntryPoint >= 8) && (segaEntryPoint < 0x3FFFFF))))) {
                        // Invalid string or entry point found
                        continue;
                    }
                }
            }
            dirContents.emplace_back(pent->d_name, showDirectories ? (pent->d_type == DT_DIR) : false, file_count, false);
            file_count++;
        }
    }
    closedir(pdir);

    const std::string cwd = iniKey(folder);   // getcwd(path, PATH_MAX)
    const char *path = cwd.c_str();
    if (pol.sortMethod == 0) { // Alphabetical
        std::sort(dirContents.begin(), dirContents.end(), dirEntryPredicate);
    } else if (pol.sortMethod == 1) { // Recent
        CIniFile recentlyPlayedIni(g_recentIni);
        std::vector<std::string> recentlyPlayed;
        recentlyPlayedIni.GetStringVector("RECENT", path, recentlyPlayed, ':');

        int i = 0;
        for (const std::string &recentlyPlayedName : recentlyPlayed) {
            for (DirEntry &dirEntry : dirContents) {
                if (recentlyPlayedName == dirEntry.name) {
                    dirEntry.position = i++;
                    dirEntry.customPos = true;
                    break;
                }
            }
        }
        sort(dirContents.begin(), dirContents.end(), dirEntryPredicate);
    } else if (pol.sortMethod == 2) { // Most Played
        CIniFile timesPlayedIni(g_timesIni);

        for (DirEntry &dirEntry : dirContents) {
            dirEntry.position = timesPlayedIni.GetInt(path, dirEntry.name, 0);
        }

        std::sort(dirContents.begin(), dirContents.end(), [](const DirEntry &lhs, const DirEntry &rhs) {
                if (!lhs.isDirectory && rhs.isDirectory)
                    return false;
                else if (lhs.isDirectory && !rhs.isDirectory)
                    return true;

                if (lhs.position > rhs.position)
                    return true;
                else if (lhs.position < rhs.position)
                    return false;
                else
                    return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
            });
    } else if (pol.sortMethod == 3) { // File type
        sort(dirContents.begin(), dirContents.end(), [](const DirEntry &lhs, const DirEntry &rhs) {
                if (!lhs.isDirectory && rhs.isDirectory)
                    return false;
                else if (lhs.isDirectory && !rhs.isDirectory)
                    return true;

                int extCmp = strcasecmp(lhs.name.substr(lhs.name.find_last_of('.') + 1).c_str(), rhs.name.substr(rhs.name.find_last_of('.') + 1).c_str());
                if (extCmp == 0)
                    return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
                else
                    return extCmp < 0;
            });
    } else if (pol.sortMethod == 4) { // Custom
        // Folders first, then by name; a folder's saved order goes on top of
        // this just below, like every other sort's.
        sort(dirContents.begin(), dirContents.end(), dirEntryPredicate);
    }
    // A folder arranged by hand keeps that arrangement whatever the global
    // sort is (owner, 2026-09-22); every other folder keeps the global sort.
    // Outside the DSi library view the stock rule stands: only under Custom.
    if (NavFolderOrder::savedOrderApplies(pol.libraryView, pol.sortMethod == 4)) {
        std::vector<std::string> savedOrder = fixtureOrderOf(folder);
        if (!savedOrder.empty()) {
            NavFolderOrder::applySaved(dirContents, savedOrder, [](const DirEntry &e) -> const std::string & { return e.name; });
        }
    }
    if (backFound) {
        dirContents.insert(dirContents.begin(), {"..", true, backPos, false});
    }
    if (backFoundOut) *backFoundOut = backFound;
    return dirContents;
}

// What the row would make the tile show, from REFERENCE_ROW: count and the
// first game (a non-directory entry). `iconIds` names each DS ROM with a
// readable banner, by full path; any other first game means no picture.
static Answer referenceTile(const std::string &folder, const NavFolderPreview::Policy &pol,
                            const std::map<std::string, int> &iconIds, std::string *firstName = nullptr) {
    Answer a;
    a.known = true;
    // getDirectoryContents()'s dirInfo branch: the count from INFO/GAMES and,
    // for page 0, the entries from LIST/0... (updateDirectoryContents()).
    const std::string dirInfo = folder + "/dirInfo.twlm.ini";
    if (access(dirInfo.c_str(), F_OK) == 0) {
        CIniFile twlmDirInfo(dirInfo);
        a.items = std::min(navDirInfoClampEntryCount(twlmDirInfo.GetInt("INFO", "GAMES", 0)), NavFolderPreview::MaxItems);
        a.cards = nav_cards_behind(a.items);
        const std::string first = twlmDirInfo.GetString("LIST", "0", "");
        if (firstName) *firstName = first;
        const int type = first.empty() ? 0 : NavListing::rowIconType(first.c_str());
        auto it = iconIds.find(folder + "/" + first);
        a.iconId = type ? 1000 + type : first.empty() || it == iconIds.end() ? -1 : it->second;
        if (a.iconId < 0) a.cards = 0;      // cards only under a picture: never a stack of blank ones
        return a;
    }
    bool backFound = false;
    const std::vector<DirEntry> row = REFERENCE_ROW(folder, pol, &backFound);
    // navFolderPreviewReconcile()'s own summary of a finished row.
    int items = 0;
    const DirEntry *first = nullptr;
    NavListing::summariseRow(row, backFound, &items, &first);
    a.items = std::min(items, NavFolderPreview::MaxItems);
    a.cards = nav_cards_behind(a.items);
    if (first && firstName) *firstName = first->name;
    // The picture (lead, 2026-09-24): the first game in the row's order that
    // the row draws with a picture - a per-system icon for anything that is not
    // a DS ROM, a DS ROM's banner when it has one the row can draw (iconIds);
    // a DS ROM without one (the row's "?") and an .argv are skipped, at most
    // MaxBannerReads DS ROMs are tried. (Every sub-folder in these fixtures is
    // empty, so the walk below a folder never adds a picture here.)
    int tried = 0;
    for (const DirEntry &e : row) {
        if (e.isDirectory) continue;
        const int type = NavListing::rowIconType(e.name.c_str());
        if (type) { a.iconId = 1000 + type; break; }
        const size_t n = e.name.size();
        const bool argv = n > 5 && strcasecmp(e.name.c_str() + n - 5, ".argv") == 0;
        if (argv) continue;
        if (tried++ >= NavFolderPreview::MaxBannerReads) break;
        auto it = iconIds.find(folder + "/" + e.name);
        if (it != iconIds.end()) { a.iconId = it->second; break; }
    }
    if (a.iconId < 0) a.cards = 0;
    return a;
}

static bool same(const Answer &a, const Answer &b) {
    return a.known == b.known && a.items == b.items && a.iconId == b.iconId && a.cards == b.cards;
}

static std::string describe(const Answer &a) {
    char buf[96];
    if (!a.known) return "unknown";
    std::snprintf(buf, sizeof(buf), "items %d, cards %d, icon %d", a.items, a.cards, a.iconId);
    return buf;
}

// ---------------------------------------------------------------------------
// Part 2's fixture: a v1 .idx built here, byte by byte, from the format in
// navCatalogue.h - never from the generator, so the two cannot drift together.
// ---------------------------------------------------------------------------
struct BuiltIdx {
    std::vector<uint8_t> bytes;
    const NavCatalogueFormat::Header *header() const { return (const NavCatalogueFormat::Header *)bytes.data(); }
    const NavCatalogueFormat::Entry *entry(int i) const {
        return (const NavCatalogueFormat::Entry *)(bytes.data() + NAVCAT_HDR_BYTES + i * NAVCAT_ENTRY_BYTES);
    }
};

// `preview`: 0 = an .idx without the field, 1 = count only, 2 = count and a 544-byte record.
static BuiltIdx buildIdx(int preview, uint8_t itemCount) {
    const char *name = "Action RPGs";
    const uint32_t nameBytes = (uint32_t)std::strlen(name) + 1;
    uint32_t stringPool = NAVCAT_HDR_BYTES + NAVCAT_ENTRY_BYTES;
    uint32_t iconPool = stringPool + ((nameBytes + 31) & ~31u);
    const uint32_t iconBytes = preview == 2 ? NAVCAT_ICON_STATIC_BYTES : 0;
    const uint32_t total = iconPool + iconBytes;
    BuiltIdx b;
    b.bytes.assign(total, 0);
    NavCatalogueFormat::Header h = {};
    std::memcpy(h.magic, "TWLCAT\0\0", 8);
    h.version = NAVCAT_VERSION;
    h.entryCount = 1;
    h.entryStride = NAVCAT_ENTRY_BYTES;
    h.artWidth = NAVCAT_ART_W;
    h.artHeight = NAVCAT_ART_H;
    h.artRecordBytes = NAVCAT_ART_FIELD_BYTES;
    h.tableOffset = NAVCAT_HDR_BYTES;
    h.stringPoolOffset = stringPool;
    h.iconPoolOffset = iconPool;
    h.idxBytes = total;
    NavCatalogueFormat::Entry e = {};
    e.nameOffset = stringPool;
    e.titleOffset = NAVCAT_NO_OFFSET;
    e.iconOffset = NAVCAT_NO_OFFSET;
    e.iconKind = NAVCAT_ICON_NONE;
    e.artOffset = NAVCAT_NO_OFFSET;
    e.f0Offset = NAVCAT_NO_OFFSET;
    e.primeOffset = NAVCAT_NO_OFFSET;
    e.flags = NAVCAT_E_ISDIR;
    if (preview) { e.flags |= NAVCAT_E_FOLDERPREVIEW; e.reserved0 = itemCount; }
    if (preview == 2) {
        e.iconKind = NAVCAT_ICON_STATIC;
        e.iconOffset = iconPool;
        for (uint32_t i = 0; i < iconBytes; ++i) b.bytes[iconPool + i] = (uint8_t)(i & 0xFF);
    }
    std::memcpy(b.bytes.data(), &h, sizeof(h));
    std::memcpy(b.bytes.data() + stringPool, name, nameBytes);
    e.entryCrc32 = NavCatalogueFormat::crc32((const u8 *)&e, NAVCAT_ENTRY_BYTES - 4);
    std::memcpy(b.bytes.data() + NAVCAT_HDR_BYTES, &e, sizeof(e));
    h.crc32 = NavCatalogueFormat::crc32(b.bytes.data() + 48, (u32)total - 48);
    std::memcpy(b.bytes.data(), &h, sizeof(h));
    return b;
}

static int checkGeneratedIdxDir(const char *dir);
static int catalogueFixture(const char *card, const char *catDir, const char *phase);

// The folders Parts 3-7 use, laid out once. Each DS ROM's icon names it.
static std::map<std::string, int> g_ids;
static void rom(const std::string &rel, int id, uint16_t version = 1) {
    writeFile(g_root + "/" + rel, fakeRom((uint8_t)id, version));
    g_ids[g_root + "/" + rel] = id;
}

int main(int argc, char **argv) {
    if (argc == 5 && !std::strcmp(argv[1], "--catalogue")) return catalogueFixture(argv[2], argv[3], argv[4]);

    // ----------------------------------------------------------- Part 1
    std::printf("-- Part 1: the stack of cards --\n");
    check(nav_cards_behind(0) == 0, "an empty folder gets no cards");
    check(nav_cards_behind(1) == 0, "one item: the icon sits straight on the shell");
    check(nav_cards_behind(2) == 1, "two items: one card behind");
    check(nav_cards_behind(3) == 2, "three items: two cards behind");
    check(nav_cards_behind(255) == 2, "the clamped maximum: still two cards");
    check(NAV_CARD_STEP == 2, "each card behind peeks two pixels");
    struct { int n, x0, x1, y0, y1; } boxes[] = {{0, 16, 47, 17, 48}, {1, 15, 48, 15, 48}, {2, 14, 49, 13, 48}};
    for (const auto &b : boxes) {
        int x0 = 999, x1 = -999, y0 = 999, y1 = -999;
        for (int k = 0; k <= b.n; ++k) {
            if (!b.n) break;
            const int cx = NAV_CARD_SEAT_X - b.n + NAV_CARD_STEP * k, cy = NAV_CARD_SEAT_Y - NAV_CARD_STEP * k;
            x0 = std::min(x0, cx); x1 = std::max(x1, cx + NAV_CARD_W - 1);
            y0 = std::min(y0, cy); y1 = std::max(y1, cy + NAV_CARD_H - 1);
        }
        const int ix = NAV_CARD_SEAT_X - b.n, iy = NAV_CARD_SEAT_Y;
        x0 = std::min(x0, ix); x1 = std::max(x1, ix + 31); y0 = std::min(y0, iy); y1 = std::max(y1, iy + 31);
        char what[160];
        std::snprintf(what, sizeof(what), "%d card(s) behind: art box %d..%d x %d..%d, centred on the face", b.n, x0, x1, y0, y1);
        check(x0 == b.x0 && x1 == b.x1 && y0 == b.y0 && y1 == b.y1 && x0 + x1 == 63, what);
    }
    check(NAV_FOLDER_ART_DX == 0 && NAV_FOLDER_ART_DY == 4, "the folder art seat: centred, dropped 4 px");

    // ----------------------------------------------------------- Part 2
    std::printf("\n-- Part 2: an .idx carrying the generator's folder field still loads --\n");
    {
        const BuiltIdx oldIdx = buildIdx(0, 0), countOnly = buildIdx(1, 7), withIcon = buildIdx(2, 3);
        for (const auto *b : {&oldIdx, &countOnly, &withIcon}) {
            check(NavCatalogueFormat::headerSane(b->header(), (u32)b->bytes.size()), "the console's own headerSane() accepts it");
            check(NavCatalogueFormat::entrySane(b->bytes.data(), b->entry(0), b->header()),
                  "the console's own entrySane() accepts the directory entry");
        }
        check(NAVCAT_E_FOLDERPREVIEW == BIT(24) && !(NAVCAT_E_FOLDERPREVIEW & 0x00FFFFFFu),
              "the field sits in a bit no v1 flag uses, so nothing else misreads it");
    }
    if (argc > 1) check(checkGeneratedIdxDir(argv[1]) == 0, "every real generated .idx passes the console's own v1 validation");

    char tmpl[] = "/tmp/folder-tile-b2-XXXXXX";
    const char *made = mkdtemp(tmpl);
    static std::string mine; if (made) { mine = made; atexit([] { std::error_code e; std::filesystem::remove_all(mine, e); }); }   // 195 MB each time
    check(made != nullptr, "a scratch card is created");
    if (!made) return 1;
    g_root = made;
    g_recentIni = g_root + "/recentlyplayed.ini";
    g_timesIni = g_root + "/timesplayed.ini";
    g_orderIni = g_root + "/gameorder.ini";
    writeText(g_recentIni, "[RECENT]\n");
    writeText(g_timesIni, "");
    writeText(g_orderIni, "[ORDER]\n");
    useFixtureSource();

    // The folders.
    mkdirp(g_root + "/One");         rom("One/alpha.nds", 11);
    mkdirp(g_root + "/Two");         rom("Two/bravo.nds", 21); rom("Two/alpha.nds", 22);
    mkdirp(g_root + "/Many");        for (int i = 1; i <= 6; ++i) rom("Many/0" + std::to_string(i) + " Game.nds", 30 + i);
    writeFile(g_root + "/Many/readme.txt", {'x'});
    mkdirp(g_root + "/Empty");
    mkdirp(g_root + "/OnlyFolders"); mkdirp(g_root + "/OnlyFolders/Inner A"); mkdirp(g_root + "/OnlyFolders/Inner B");
    mkdirp(g_root + "/NoBanner");    writeFile(g_root + "/NoBanner/01 Broken.nds", romWithoutBanner()); rom("NoBanner/02 Good.nds", 51);
    mkdirp(g_root + "/GbaFirst");    writeFile(g_root + "/GbaFirst/a.gba", {'g'}); rom("GbaFirst/b.nds", 61);
    mkdirp(g_root + "/Mixed");       rom("Mixed/alpha.nds", 71); rom("Mixed/bravo.nds", 72); rom("Mixed/zulu.nds", 73);
    mkdirp(g_root + "/Mixed/Sub");   mkdirp(g_root + "/Mixed/_system"); mkdirp(g_root + "/Mixed/saves");
    rom("Mixed/.dotgame.nds", 79);
    const std::string mixed = g_root + "/Mixed";

    // ----------------------------------------------------------- Part 3
    std::printf("\n-- Part 3: not one card access at page fill; one bounded step per call --\n");
    {
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetPage();
        NavFolderPreview::resetStats();
        g_attributeCalls = 0;
        const NavFolderPreview::Policy pol = policyFor(NavListing::SortRecent);
        const uint8_t *icon = nullptr;
        for (int slot = 0; slot < 8; ++slot)
            check(!NavFolderPreview::queue(slot, (g_root + "/Many").c_str(), 1000, 0, pol, &icon) && !icon,
                  "queue() of an unread folder answers nothing yet");
        const NavFolderPreview::Stats &s = NavFolderPreview::stats();
        check(s.scansStarted == 0 && s.readdirCalls == 0 && s.filesOpened == 0 && s.orderReads == 0
              && g_attributeCalls == 0, "a whole page of queue() calls opens, reads and asks nothing");
        for (int i = 0; i < 50; ++i) NavFolderPreview::service(false, 0);
        check(s.scansStarted == 0 && s.readdirCalls == 0 && g_attributeCalls == 0,
              "fifty service() calls with no budget still touch nothing");
        for (int slot = 0; slot < 8; ++slot)
            check(!NavFolderPreview::known(slot) && NavFolderPreview::cardsBehind(slot) == 0,
                  "an unread folder answers 'not known': plain tile, no cards, no picture");

        NavFolderPreview::resetPage();
        NavFolderPreview::resetStats();
        g_attributeCalls = 0;
        NavFolderPreview::queue(0, (g_root + "/Many").c_str(), 2000, 0, pol, &icon);
        int steps = 0, worstReaddir = 0, worstOpens = 0, worstOrder = 0, touched = 0;
        uint32_t lastReaddir = 0, lastOpens = 0, lastOrder = 0;
        NavFolderPreview::Result r;
        for (; steps < 1000; ++steps) {
            r = NavFolderPreview::service(true, 0);
            worstReaddir = std::max(worstReaddir, (int)(s.readdirCalls - lastReaddir));
            worstOpens = std::max(worstOpens, (int)(s.filesOpened - lastOpens));
            worstOrder = std::max(worstOrder, (int)(s.orderReads - lastOrder));
            lastReaddir = s.readdirCalls; lastOpens = s.filesOpened; lastOrder = s.orderReads;
            touched += r.touchedCard;
            if (r.changed) { ++steps; break; }
        }
        check(r.changed && NavFolderPreview::known(0), "the read converges to an answer given idle calls");
        check(worstReaddir <= NavFolderPreview::EntriesPerTick && worstOpens <= 1 && worstOrder <= 1,
              "no call reads more than EntriesPerTick entries, opens more than one file or reads more than one .ini");
        check(s.filesOpened == 1, "exactly ONE game is opened for a folder: the first one");
        check(touched == steps, "every step that read the card says so, so the loop takes its card budget");
        check(steps >= 4, "the work really was spread over several bounded steps");
    }

    // ----------------------------------------------------------- Part 4
    std::printf("\n-- Part 4: what the tile shows --\n");
    {
        NavFolderPreview::forgetCache();
        struct Case { const char *folder; const char *what; };
        const Case cases[] = {
            {"One", "one game: its icon, no cards"},
            {"Two", "two games: the first one's icon and one card behind"},
            {"Many", "six games: an icon and two cards behind"},
            {"Empty", "an empty folder: a plain tile, nothing on it"},
            {"OnlyFolders", "only empty sub-folders: the plain tile"},
            {"NoBanner", "first game has no banner (the row's \"?\"): skipped - the second game's picture"},
            {"GbaFirst", "first game is a GBA ROM: the row's own GBA icon"},
            {"Mixed", "a sub-folder and hidden entries: counted and skipped exactly as the row does"},
        };
        for (const Case &c : cases) {
            const NavFolderPreview::Policy pol = policyFor(NavListing::SortAlphabetical);
            const std::string folder = g_root + "/" + c.folder;
            const Answer tile = tileFor(folder, pol), row = referenceTile(folder, pol, g_ids);
            char what[256];
            std::snprintf(what, sizeof(what), "%s - tile %s, row %s", c.what, describe(tile).c_str(), describe(row).c_str());
            check(same(tile, row), what);
        }
        const Answer empty = tileFor(g_root + "/Empty", policyFor(0));
        check(empty.known && empty.items == 0 && empty.cards == 0 && empty.iconId == -1, "the empty folder is known to be empty");
        const Answer only = tileFor(g_root + "/OnlyFolders", policyFor(0));
        check(only.items == 2 && only.cards == 0 && only.iconId == -1, "two empty sub-folders: counted, and no blank card");
        const Answer mixedTile = tileFor(mixed, policyFor(0));
        check(mixedTile.items == 4 && mixedTile.iconId == 71,
              "Mixed: alpha, bravo, zulu and Sub are listed; _system, saves and .dotgame are not");
    }

    // ----------------------------------------------------------- Part 5
    std::printf("\n-- Part 5: games hidden by the menu --\n");
    {
        NavFolderPreview::forgetCache();
        const NavFolderPreview::Policy pol = policyFor(NavListing::SortAlphabetical);
        g_hidden.insert(mixed + "/alpha.nds");
        Answer tile = tileFor(mixed, pol), row = referenceTile(mixed, pol, g_ids);
        char what[200];
        std::snprintf(what, sizeof(what), "first game hidden with the FAT attribute: bravo is the picture and the count drops (tile %s)",
                      describe(tile).c_str());
        check(same(tile, row) && tile.iconId == 72 && tile.items == 3, what);
        g_hidden.insert(mixed + "/bravo.nds");
        g_hidden.insert(mixed + "/zulu.nds");
        NavFolderPreview::forgetCache();
        tile = tileFor(mixed, pol); row = referenceTile(mixed, pol, g_ids);
        check(same(tile, row) && tile.items == 1 && tile.iconId == -1,
              "every game hidden: the sub-folder alone is left - no cards, no picture");
        g_hidden.insert(mixed + "/Sub");
        NavFolderPreview::forgetCache();
        tile = tileFor(mixed, pol); row = referenceTile(mixed, pol, g_ids);
        check(same(tile, row) && tile.known && tile.items == 0, "and with the sub-folder hidden too, the tile is the empty tile");
        g_hidden.clear();

        const NavFolderPreview::Policy shown = policyFor(NavListing::SortAlphabetical, true);
        g_hidden.insert(mixed + "/alpha.nds");
        NavFolderPreview::forgetCache();
        tile = tileFor(mixed, shown); row = referenceTile(mixed, shown, g_ids);
        std::snprintf(what, sizeof(what), "with Show hidden files on, the hidden game and the dot-file are listed again (tile %s)",
                      describe(tile).c_str());
        check(same(tile, row) && tile.items == 5 && tile.iconId == 79, what);
        g_hidden.clear();

        g_attrFails.insert(mixed + "/alpha.nds");
        NavFolderPreview::forgetCache();
        tile = tileFor(mixed, pol); row = referenceTile(mixed, pol, g_ids);
        check(same(tile, row) && tile.iconId == 72,
              "an entry whose attributes cannot be read is hidden on the tile exactly as on the row");
        g_attrFails.clear();
    }

    // ----------------------------------------------------------- Part 6
    std::printf("\n-- Part 6: the order the owner sees --\n");
    {
        NavFolderPreview::forgetCache();
        const std::string key = iniKey(mixed);
        struct O { int method; const char *recent, *order, *times; int wantIcon; const char *what; };
        const O orders[] = {
            {0, "", "", "", 71, "Alphabetical: alpha"},
            {1, "zulu.nds:alpha.nds", "", "", 73, "Recent: the last game played, zulu, even though alpha sorts first"},
            {1, "missing.nds:bravo.nds", "", "", 72, "Recent: a name no longer in the folder is skipped, bravo is next"},
            {1, "Sub:zulu.nds", "", "", 73, "Recent naming a sub-folder: the first GAME is still zulu"},
            {2, "", "", "alpha.nds = 1\nzulu.nds = 9\nbravo.nds = 9\n", 72, "Most Played: bravo and zulu tie at 9, name breaks the tie"},
            {3, "", "", "", 71, "File type: all .nds, then by name"},
            {4, "", "zulu.nds:bravo.nds:alpha.nds", "", 73, "Custom: reordered so zulu leads"},
            {4, "", "Sub:bravo.nds:zulu.nds", "", 72, "Custom with the sub-folder first and alpha unplaced: bravo"},
        };
        for (const O &o : orders) {
            writeText(g_recentIni, std::string("[RECENT]\n") + (o.recent[0] ? key + " = " + o.recent + "\n" : ""));
            writeText(g_orderIni, std::string("[ORDER]\n") + (o.order[0] ? key + " = " + o.order + "\n" : ""));
            writeText(g_timesIni, o.times[0] ? "[" + key + "]\n" + o.times : "");
            NavFolderPreview::forgetCache();
            const NavFolderPreview::Policy pol = policyFor(o.method);
            const Answer tile = tileFor(mixed, pol), row = referenceTile(mixed, pol, g_ids);
            char what[256];
            std::snprintf(what, sizeof(what), "%s (tile %s, row %s)", o.what, describe(tile).c_str(), describe(row).c_str());
            check(same(tile, row) && tile.iconId == o.wantIcon, what);
        }
        writeText(g_recentIni, "[RECENT]\n");
        writeText(g_orderIni, "[ORDER]\n");
        writeText(g_timesIni, "");

        // A hand-made order (lane/reorder-mechanics): in the DSi library view it
        // wins under every sort; outside it only Custom uses it.
        {
            writeText(g_recentIni, "[RECENT]\n" + key + " = zulu.nds\n");
            writeText(g_orderIni, "[ORDER]\n" + key + " = bravo.nds:zulu.nds:alpha.nds\n");
            struct L { int method; bool library; int wantIcon; const char *what; };
            const L cases[] = {
                {1, true, 72, "library view, Recent: the hand-made order leads (bravo), not the game played last"},
                {1, false, 73, "no library view, Recent: the game played last (zulu) - a hand-made order is Custom's only"},
                {0, true, 72, "library view, Alphabetical: the hand-made order leads (bravo)"},
                {0, false, 71, "no library view, Alphabetical: alpha"},
                {3, true, 72, "library view, File type: the hand-made order leads (bravo)"},
                {4, false, 72, "no library view, Custom: the hand-made order (bravo)"},
            };
            for (const L &c : cases) {
                NavFolderPreview::forgetCache();
                const NavFolderPreview::Policy pol = policyFor(c.method, false, true, c.library);
                const Answer tile = tileFor(mixed, pol), row = referenceTile(mixed, pol, g_ids);
                char what[256];
                std::snprintf(what, sizeof(what), "%s (tile %s, row %s)", c.what, describe(tile).c_str(), describe(row).c_str());
                check(same(tile, row) && tile.iconId == c.wantIcon, what);
            }
            // The view is part of the tile's key: switching it answers nothing from the other view's cache.
            NavFolderPreview::forgetCache();
            bool atFill = true;
            tileFor(mixed, policyFor(1, false, true, true));
            const Answer other = tileFor(mixed, policyFor(1, false, true, false), 1000, &atFill);
            check(!atFill && other.iconId == 73, "switching the library view: nothing cached under the other view is used");
            writeText(g_recentIni, "[RECENT]\n");
            writeText(g_orderIni, "[ORDER]\n");
        }

        // A folder listed from its own dirInfo.twlm.ini shows that list.
        mkdirp(g_root + "/Listed");
        rom("Listed/zeta.nds", 91);
        rom("Listed/aaa.nds", 92);
        writeText(g_root + "/Listed/dirInfo.twlm.ini", "[INFO]\nGAMES = 7\n[LIST]\n0 = zeta.nds\n1 = aaa.nds\n2 = item2.nds\n3 = item3.nds\n4 = item4.nds\n5 = item5.nds\n6 = item6.nds\n");
        const Answer listed = tileFor(g_root + "/Listed", policyFor(0));
        check(listed.items == 7 && listed.iconId == 91, "dirInfo.twlm.ini: its GAMES count and its LIST 0, not the directory");
        writeText(g_root + "/Listed/dirInfo.twlm.ini", "[INFO]\nGAMES = 7\n[LIST]\n0 = zeta.nds\n1 = aaa.nds\n");
        NavFolderPreview::forgetCache();
        const Answer incomplete = tileFor(g_root + "/Listed", policyFor(0));
        check(incomplete.items == 2 && incomplete.iconId == 92, "an incomplete index uses the folder's real count and first game");
    }

    // ----------------------------------------------------------- Part 7
    std::printf("\n-- Part 7: the cache, and the row's relist keeping it true --\n");
    {
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetStats();
        const NavFolderPreview::Policy pol = policyFor(NavListing::SortAlphabetical);
        const NavFolderPreview::Stats &s = NavFolderPreview::stats();
        bool atFill = false;
        Answer a = tileFor(mixed, pol, 1000, &atFill);
        check(!atFill && a.iconId == 71, "first sight of Mixed this session: read in idle slices");
        const uint32_t opens = s.filesOpened;
        a = tileFor(mixed, pol, 1000, &atFill);
        check(atFill && a.iconId == 71 && s.filesOpened == opens,
              "back on the parent later: answered at page fill from memory, no card access");

        // The owner opens Mixed and the row lists it: nothing changed, nothing dropped.
        std::string first;
        Answer row = referenceTile(mixed, pol, g_ids, &first);
        check(!NavFolderPreview::reconcile(mixed.c_str(), row.items, first.c_str()),
              "the owner opens Mixed and nothing changed: the cached tile stands");
        check(!NavFolderPreview::reconcile((mixed + "/").c_str(), row.items, first.c_str()),
              "the same folder reported with a trailing slash is the same folder");

        // He hides alpha. The row rebuilds Mixed's listing, which reports the truth.
        g_hidden.insert(mixed + "/alpha.nds");
        row = referenceTile(mixed, pol, g_ids, &first);
        check(NavFolderPreview::reconcile(mixed.c_str(), row.items, first.c_str()),
              "hide the first game: the relist inside Mixed drops its cached tile");
        a = tileFor(mixed, pol, 1000, &atFill);
        check(!atFill && a.iconId == 72 && a.items == 3,
              "back on the parent: Mixed is read again and shows bravo, one item fewer - the stamp never moved");

        // He unhides it.
        g_hidden.clear();
        row = referenceTile(mixed, pol, g_ids, &first);
        check(NavFolderPreview::reconcile(mixed.c_str(), row.items, first.c_str()), "unhide: dropped again");
        a = tileFor(mixed, pol, 1000, &atFill);
        check(!atFill && a.iconId == 71 && a.items == 4, "and alpha is back on the tile");

        // A change that leaves the tile the same keeps it (and keeps the count exact).
        row = referenceTile(mixed, pol, g_ids, &first);
        check(!NavFolderPreview::reconcile(mixed.c_str(), row.items + 3, first.c_str()),
              "seven items instead of four is still two cards and the same game: kept");
        NavFolderPreview::reconcile(mixed.c_str(), row.items, first.c_str());

        // Deleting a game behind the first: count 4 -> 3 is still two cards, 3 -> 2 is not.
        check(!NavFolderPreview::reconcile(mixed.c_str(), 3, first.c_str()), "four to three items: same two cards, kept");
        check(NavFolderPreview::reconcile(mixed.c_str(), 2, first.c_str()), "three to two items: one card fewer, dropped");

        // A reorder into Custom changes the policy itself, so every folder misses.
        a = tileFor(mixed, pol, 1000);
        writeText(g_orderIni, "[ORDER]\n" + iniKey(mixed) + " = zulu.nds:alpha.nds:bravo.nds\n");
        a = tileFor(mixed, policyFor(NavListing::SortCustom), 1000, &atFill);
        check(!atFill && a.iconId == 73, "switching to Custom order: nothing cached under the old order is used");
        // Reordering again inside Mixed under Custom: the relist reports the new first game.
        writeText(g_orderIni, "[ORDER]\n" + iniKey(mixed) + " = bravo.nds:zulu.nds:alpha.nds\n");
        row = referenceTile(mixed, policyFor(NavListing::SortCustom), g_ids, &first);
        check(NavFolderPreview::reconcile(mixed.c_str(), row.items, first.c_str()) && first == "bravo.nds",
              "moving bravo to the front: the relist drops the tile that still showed zulu");
        a = tileFor(mixed, policyFor(NavListing::SortCustom), 1000, &atFill);
        check(!atFill && a.iconId == 72, "and the parent shows bravo");
        writeText(g_orderIni, "[ORDER]\n");

        // The folder's own FAT stamp is still part of the key.
        NavFolderPreview::forgetCache();
        tileFor(mixed, pol, 1000);
        tileFor(mixed, pol, 1001, &atFill);
        check(!atFill, "a folder whose own FAT stamp moved is read again");

        // Page state: a page flip forgets every slot, the lifted tile survives it.
        NavFolderPreview::resetPage();
        tileFor(g_root + "/Two", pol, 1000, nullptr, 3);
        NavFolderPreview::copySlot(3, 40);
        NavFolderPreview::resetPage();
        check(NavFolderPreview::known(40) && NavFolderPreview::cardsBehind(40) == 1 && NavFolderPreview::hasIcon(40),
              "the raised tile of a reorder keeps its cards and picture across a page flip");
        bool anyKnown = false;
        for (int slot = 0; slot < 40; ++slot) anyKnown |= NavFolderPreview::known(slot);
        check(!anyKnown, "a page reset leaves no row slot known, so no tile can show the last page's folder");
        NavFolderPreview::clearSlot(40);

        // The tiles nearest the cursor are read first.
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetPage();
        const char *names[] = {"One", "Two", "Many", "Empty", "OnlyFolders", "NoBanner", "GbaFirst", "Mixed"};
        const uint8_t *icon = nullptr;
        for (int slot = 0; slot < 8; ++slot) NavFolderPreview::queue(slot, (g_root + "/" + names[slot]).c_str(), 1000, 0, pol, &icon);
        std::vector<int> orderSeen;
        for (int i = 0; i < 20000 && orderSeen.size() < 8; ++i) {
            const NavFolderPreview::Result r = NavFolderPreview::service(true, 6);
            if (r.changed) orderSeen.push_back(r.slot);
        }
        check(orderSeen.size() == 8 && orderSeen[0] == 6 && (orderSeen[1] == 7 || orderSeen[1] == 5),
              "with the cursor on slot 6, slot 6 is read first and its neighbours next");

        // A row whose folders do not all lie in one folder (Browse on the games, navGames.h): none of them is forgotten.
        mkdirp(g_root + "/Else"); mkdirp(g_root + "/Else/Inner"); rom("Else/Inner/zulu.nds", 91);
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetPage();
        const char *mixed[] = {"Two", "Many", "Else/Inner", "Mixed"};
        for (int slot = 0; slot < 4; ++slot) NavFolderPreview::queue(slot, (g_root + "/" + mixed[slot]).c_str(), 1000, 0, pol, &icon);
        for (int i = 0; i < 20000; ++i) NavFolderPreview::service(true, 0);
        check(NavFolderPreview::known(0) && NavFolderPreview::known(1) && NavFolderPreview::known(2) && NavFolderPreview::known(3)
              && NavFolderPreview::itemCount(0) == 2 && NavFolderPreview::itemCount(2) == 1,
              "folders from two places in one row: each tile is read");
    }

    // ----------------------------------------------------------- Part 8
    std::printf("\n-- Part 8: differential, 600 random folders against the row's own code --\n");
    {
        std::mt19937 rng(20260922);
        auto pick = [&rng](int n) { return (int)(rng() % (unsigned)n); };
        const char *stems[] = {"alpha", "Bravo", "charlie", "Delta", "echo", "0001 Foxtrot", "golf", "Hotel", "india",
                               "Juliet", "kilo", "_lima", ".mike", "._november", "oscar", "Papa", "saves", "quebec"};
        const char *exts[] = {".nds", ".NDS", ".dsi", ".gba", ".md", ".txt", "", ".nds.bak", ".Nds"};
        int agree = 0, trials = 0, orderMattered = 0, hiddenMattered = 0, customFolders = 0;
        std::string firstDisagreement;
        for (int t = 0; t < 600; ++t) {
            const std::string folder = g_root + "/R" + std::to_string(t);
            mkdirp(folder);
            std::set<std::string> used;   // case-insensitive uniqueness, as on FAT
            std::vector<std::string> names;
            std::map<std::string, int> ids;
            const int n = pick(12);
            for (int k = 0; k < n; ++k) {
                std::string name = std::string(stems[pick(18)]) + (pick(4) ? "" : std::to_string(pick(3)));
                const bool dir = pick(5) == 0;
                if (!dir) name += exts[pick(9)];
                else if (pick(4) == 0) name += ".nds";   // a folder named like a game: listed as a folder
                std::string lower = name;
                for (char &c : lower) c = (char)std::tolower((unsigned char)c);
                if (!used.insert(lower).second) continue;
                const std::string full = folder + "/" + name;
                if (dir) mkdirp(full);
                else if (NavListing::isMegaDriveName(name.c_str())) writeFile(full, megaDrive(pick(2) == 0));
                else if (pick(6) == 0) writeFile(full, romWithoutBanner());
                else {
                    const int id = 1 + (t * 13 + k) % 250;
                    // One in eight carries a banner version the tile will not draw.
                    writeFile(full, fakeRom((uint8_t)id, pick(8) ? 1 : 0x55));
                    ids[name] = id;
                }
                if (pick(5) == 0) g_hidden.insert(full);
                if (pick(40) == 0) g_attrFails.insert(full);
                names.push_back(name);
            }
            // Only a banner of a known version and a DS ROM extension can be a picture.
            std::map<std::string, int> pictured;
            for (auto &kv : ids) {
                FILE *f = std::fopen((folder + "/" + kv.first).c_str(), "rb");
                uint8_t v[2] = {0, 0};
                if (f) { std::fseek(f, 0x4000, SEEK_SET); (void)std::fread(v, 1, 2, f); std::fclose(f); }
                const bool ds = [&] {
                    const std::string &s = kv.first;
                    for (const char *e : {".nds", ".dsi", ".ids", ".srl", ".app"}) {
                        const size_t el = std::strlen(e);
                        if (s.size() > el && strcasecmp(s.c_str() + s.size() - el, e) == 0) return true;
                    }
                    return false;
                }();
                if (ds && v[0] == 1 && v[1] == 0) pictured[folder + "/" + kv.first] = kv.second;
            }
            // The three order files, each naming some of these, some missing, some twice.
            std::string recent, order, times;
            for (int k = 0, m = pick(5); k < m && !names.empty(); ++k) recent += (k ? ":" : "") + (pick(6) ? names[pick((int)names.size())] : std::string("gone.nds"));
            for (int k = 0, m = pick(7); k < m && !names.empty(); ++k) order += (k ? ":" : "") + names[pick((int)names.size())];
            for (const std::string &nm : names) if (pick(2)) times += nm + " = " + std::to_string(pick(4)) + "\n";
            writeText(g_recentIni, "[RECENT]\n" + (recent.empty() ? std::string() : iniKey(folder) + " = " + recent + "\n"));
            writeText(g_orderIni, "[ORDER]\n" + (order.empty() ? std::string() : iniKey(folder) + " = " + order + "\n"));
            writeText(g_timesIni, times.empty() ? std::string() : "[" + iniKey(folder) + "]\n" + times);

            const int methods[] = {0, 1, 2, 3, 4, 7};
            NavFolderPreview::Policy pol = policyFor(methods[pick(6)], pick(4) == 0, pick(6) != 0, pick(3) == 0);
            NavFolderPreview::forgetCache();
            const Answer tile = tileFor(folder, pol), row = referenceTile(folder, pol, pictured);
            ++trials;
            if (same(tile, row)) ++agree;
            else if (firstDisagreement.empty())
                firstDisagreement = folder + " method " + std::to_string(pol.sortMethod) + ": tile " + describe(tile) + ", row " + describe(row);
            // Coverage, so a pass cannot be hollow: how often the order files
            // and the hidden bit actually decided the answer.
            NavFolderPreview::Policy byName = pol;
            byName.sortMethod = NavListing::SortAlphabetical;
            if (!same(row, referenceTile(folder, byName, pictured))) ++orderMattered;
            if (!pol.showHidden && !g_hidden.empty()) {
                const std::set<std::string> keep = g_hidden;
                g_hidden.clear();
                if (!same(row, referenceTile(folder, pol, pictured))) ++hiddenMattered;
                g_hidden = keep;
            }
            {
                std::set<std::string> listedNames;
                for (const std::string *line : {&recent, &order}) {
                    size_t at = 0;
                    while (at <= line->size()) {
                        const size_t colon = line->find(':', at);
                        listedNames.insert(line->substr(at, colon == std::string::npos ? std::string::npos : colon - at));
                        if (colon == std::string::npos) break;
                        at = colon + 1;
                    }
                }
                const bool listsOrder = pol.sortMethod == NavListing::SortRecent || pol.sortMethod == NavListing::SortCustom
                                        || pol.libraryView;
                for (const std::string &nm : names) {
                    struct stat st;
                    if (listsOrder && listedNames.count(nm) && stat((folder + "/" + nm).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
                        ++customFolders;
                        break;
                    }
                }
            }
            g_hidden.clear();
            g_attrFails.clear();
        }
        char what[400];
        std::snprintf(what, sizeof(what), "%d of %d random folders: the tile's count and first game are the row's%s%s",
                      agree, trials, firstDisagreement.empty() ? "" : " - first disagreement: ", firstDisagreement.c_str());
        check(agree == trials && trials == 600, what);
        std::snprintf(what, sizeof(what), "and the sample is not hollow: the order files decided %d answers, the hidden bit %d, "
                      "and %d folders had an order naming a sub-folder (a Recent position - the predicate's non-transitive case - or a hand-made order)", orderMattered, hiddenMattered, customFolders);
        check(orderMattered >= 40 && hiddenMattered >= 40 && customFolders >= 10, what);
        writeText(g_recentIni, "[RECENT]\n");
        writeText(g_orderIni, "[ORDER]\n");
        writeText(g_timesIni, "");
    }

    // ----------------------------------------------------------- Part 9
    std::printf("\n-- Part 9: negative controls (each must be caught) --\n");
    {
        const NavFolderPreview::Policy pol = policyFor(NavListing::SortRecent);
        writeText(g_recentIni, "[RECENT]\n" + iniKey(mixed) + " = zulu.nds\n");
        // A tile that sorts by name alone - b3269a34e's fallback for Recent -
        // shows alpha where the row leads with zulu.
        NavFolderPreview::forgetCache();
        const Answer byName = tileFor(mixed, policyFor(NavListing::SortAlphabetical));
        const Answer rowRecent = referenceTile(mixed, pol, g_ids);
        check(!same(byName, rowRecent), "name order in a Recent folder disagrees with the row (the old fallback would be caught)");
        // A tile that ignores the FAT attribute - no attribute reader at all.
        NavFolderPreview::Source blind;
        blind.applyOrder = fixtureApplyOrder;
        blind.savedOrder = fixtureSavedOrder;
        blind.dirInfo = fixtureDirInfo;
        NavFolderPreview::setSource(blind);
        g_hidden.insert(mixed + "/zulu.nds");
        NavFolderPreview::forgetCache();
        const Answer ignoresHidden = tileFor(mixed, pol);
        check(!same(ignoresHidden, referenceTile(mixed, pol, g_ids)),
              "a tile that never asks for FAT attributes counts and shows a hidden game (caught)");
        useFixtureSource();
        // A cache nobody reconciles: the hide above is invisible to it.
        NavFolderPreview::forgetCache();
        g_hidden.clear();
        tileFor(mixed, pol);
        g_hidden.insert(mixed + "/zulu.nds");
        bool atFill = false;
        const Answer stale = tileFor(mixed, pol, 1000, &atFill);
        check(atFill && !same(stale, referenceTile(mixed, pol, g_ids)),
              "without the relist's reconcile the cache would still show zulu after it was hidden (caught)");
        g_hidden.clear();
        // Order read with the wrong key (a trailing slash the ini does not use).
        std::vector<NavListing::Entry> es(2);
        es[0].name = "alpha.nds"; es[1].name = "zulu.nds";
        const NavListing::OrderFiles files = {&g_recentIni, &g_timesIni};
        NavListing::applySortInputs(files, (iniKey(mixed) + "/").c_str(), NavListing::SortRecent, es);
        std::vector<NavListing::Entry> es2 = es;
        es2[0].customPos = es2[1].customPos = false;
        NavListing::applySortInputs(files, iniKey(mixed).c_str(), NavListing::SortRecent, es2);
        check(!es[1].customPos && es2[1].customPos,
              "the .ini key is the getcwd() form exactly: 'sd:/Mixed' finds zulu, 'sd:/Mixed/' finds nothing");
        writeText(g_recentIni, "[RECENT]\n");
    }

    // ----------------------------------------------------------- Part 10
    std::printf("\n-- Part 10: the 3D folder's papers follow the same rule --\n");
    {
        mkdirp(g_root + "/Papers");
        rom("Papers/alpha.nds", 81);
        rom("Papers/bravo.nds", 82);
        const std::string papers = g_root + "/Papers";
        const std::vector<std::string_view> ext(kExt, kExt + 4);
        auto sample = [&](bool showHidden) {
            NavFolderContents::cancel();
            NavFolderContents::begin(0, 7, 1, papers.c_str(), nullptr, showHidden, true, ext);
            NavFolderContents::Sample got{};
            for (int i = 0; i < 400 && !got.ready; ++i) got = NavFolderContents::tick(0, 7, 1);
            return got;
        };
        auto has = [](const NavFolderContents::Sample &smp, int id) {
            for (int i = 0; i < smp.count; ++i)
                if (smp.children[i].hasIcon && smp.children[i].icon[0] == id) return true;
            return false;
        };
        NavFolderContents::setAttributeReader(fixtureAttributes);
        g_hidden.insert(papers + "/alpha.nds");
        const NavFolderContents::Sample hid = sample(false);
        NavFolderPreview::forgetCache();
        const Answer tile = tileFor(papers, policyFor(NavListing::SortAlphabetical));
        check(hid.ready && hid.count == 1 && !has(hid, 81) && has(hid, 82),
              "alpha hidden with the menu: the papers hold bravo only");
        check(tile.iconId == 82 && tile.items == 1, "and the tile shows bravo: the hidden first game is on neither");
        const NavFolderContents::Sample shown = sample(true);
        check(shown.ready && shown.count == 2 && has(shown, 81), "with Show hidden files on, alpha is a paper again");
        NavFolderContents::setAttributeReader(nullptr);
        const NavFolderContents::Sample blind = sample(false);
        check(blind.count == 2 && has(blind, 81),
              "negative control: a sampler that never asks for FAT attributes shows the hidden game (caught)");
        NavFolderContents::setAttributeReader(fixtureAttributes);
        g_hidden.clear();
        NavFolderContents::cancel();
    }

    // ----------------------------------------------------------- Part 11
    std::printf("\n-- Part 11: failed reads, a reused slot, the time budget, big folders --\n");
    {
        const NavFolderPreview::Policy pol = policyFor(NavListing::SortAlphabetical);
        const NavFolderPreview::Stats &st = NavFolderPreview::stats();
        // A first game that cannot be opened is not a game without a picture.
        mkdirp(g_root + "/Locked");
        rom("Locked/alpha.nds", 101);
        rom("Locked/bravo.nds", 102);
        const std::string locked = g_root + "/Locked";
        ::chmod((locked + "/alpha.nds").c_str(), 0);
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetStats();
        bool atFill = false;
        Answer a = tileFor(locked, pol, 1000, &atFill);
        check(a.known && a.items == 2 && a.iconId == 102 && st.transientFailures == 1,
              "the first game will not open: this page shows the next game's picture, not kept");
        ::chmod((locked + "/alpha.nds").c_str(), 0644);
        a = tileFor(locked, pol, 1000, &atFill);
        check(!atFill && a.iconId == 101, "and that is not remembered: the next page reads it again and shows alpha");
        a = tileFor(locked, pol, 1000, &atFill);
        check(atFill && a.iconId == 101, "once it has been read, it is remembered");
        const Answer nb1 = tileFor(g_root + "/NoBanner", pol, 1000, &atFill);
        const Answer nb2 = tileFor(g_root + "/NoBanner", pol, 1000, &atFill);
        check(atFill && nb1.iconId == 51 && nb2.iconId == 51,
              "a first game with no banner IS a definite answer (skipped): remembered, not read again");

        // A slot reused while its read is in flight takes the new folder's answer.
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetPage();
        const uint8_t *icon = nullptr;
        NavFolderPreview::queue(0, (g_root + "/Many").c_str(), 1000, 0, pol, &icon);
        NavFolderPreview::service(true, 0);                          // Many's read is under way
        NavFolderPreview::queue(0, (g_root + "/Two").c_str(), 1000, 0, pol, &icon);
        NavFolderPreview::Result r;
        for (int i = 0; i < 1000; ++i) { r = NavFolderPreview::service(true, 0); if (r.changed) break; }
        check(r.changed && r.slot == 0 && r.icon && r.icon[0] == 22 && NavFolderPreview::itemCount(0) == 2,
              "queue() on a slot with a read in flight: the new folder's answer lands, never the old one's");

        // The time budget: a clock that moves 2 ms a look stops each step after two entries.
        static uint32_t fakeNow = 0;
        NavFolderPreview::Source timed;
        timed.attributes = fixtureAttributes;
        timed.applyOrder = fixtureApplyOrder;
        timed.savedOrder = fixtureSavedOrder;
        timed.dirInfo = fixtureDirInfo;
        timed.clock = [] { return fakeNow += 2000; };
        timed.clockPerMs = 1000;
        NavFolderPreview::setSource(timed);
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetPage();
        NavFolderPreview::resetStats();
        NavFolderPreview::queue(0, (g_root + "/Many").c_str(), 1000, 0, pol, &icon);
        uint32_t last = 0, worst = 0;
        for (int i = 0; i < 1000; ++i) {
            r = NavFolderPreview::service(true, 0);
            worst = std::max(worst, st.readdirCalls - last);
            last = st.readdirCalls;
            if (r.changed) break;
        }
        check(r.changed && r.icon && r.icon[0] == 31 && worst <= 2,
              "with a slow card (2 ms a look against a 3 ms budget) no step reads more than two entries, and the answer is the same");
        useFixtureSource();

        // Big folders: the row's entry cap (Back counted), and dirInfo.twlm.ini
        // found even past the cap.
        std::mt19937 rng(92694);
        int agree = 0, capped = 0, withIni = 0;
        std::string firstBad;
        for (int t = 0; t < 10; ++t) {
            const std::string folder = g_root + "/Big" + std::to_string(t);
            mkdirp(folder);
            // Nine at the DSi's own cap (512 with Back), one at the extended one (1024).
            const int n = t == 9 ? 1500 : 700 + (int)(rng() % 500);
            std::map<std::string, int> ids;
            for (int k = 0; k < n; ++k) {
                char name[64];
                std::snprintf(name, sizeof(name), "%s%04d game.nds", (rng() % 9 == 0) ? "." : "", (int)(rng() % 10000));
                const std::string full = folder + "/" + name;
                if (rng() % 7 == 0) { mkdirp(full + " dir"); continue; }
                const int id = 1 + (int)(rng() % 250);
                writeFile(full, fakeRom((uint8_t)id));
                ids[full] = id;
                if (rng() % 6 == 0) g_hidden.insert(full);
            }
            if (t % 3 == 2) {
                ++withIni;
                writeText(folder + "/dirInfo.twlm.ini", "[INFO]\nGAMES = 9\n[LIST]\n0 = 0001 game.nds\n1 = item1.nds\n2 = item2.nds\n3 = item3.nds\n4 = item4.nds\n5 = item5.nds\n6 = item6.nds\n7 = item7.nds\n8 = item8.nds\n");
                writeFile(folder + "/0001 game.nds", fakeRom(77));
                ids[folder + "/0001 game.nds"] = 77;
            }
            NavFolderPreview::Policy big = pol;
            big.extendedCapacity = t == 9;
            NavFolderPreview::forgetCache();
            const Answer tile = tileFor(folder, big), row = referenceTile(folder, big, ids);
            // The count behind the clamp, so an entry gained or lost at the cap
            // (Back counted or not) cannot hide inside the 255 the tile shows.
            bool bf = false;
            const std::vector<DirEntry> fullRow = REFERENCE_ROW(folder, big, &bf);
            int rowItems = 0;
            const DirEntry *rowFirst = nullptr;
            NavListing::summariseRow(fullRow, bf, &rowItems, &rowFirst);
            if (access((folder + "/dirInfo.twlm.ini").c_str(), F_OK) == 0) rowItems = 9;
            if (rowItems >= (big.extendedCapacity ? NAVCAT_MAX_ENTRIES : NAVCAT_MAX_ENTRIES / 2) - 1) ++capped;
            if (same(tile, row) && NavFolderPreview::stats().lastItems == rowItems) ++agree;
            else if (firstBad.empty())
                firstBad = folder + ": tile " + describe(tile) + " (" + std::to_string(NavFolderPreview::stats().lastItems) +
                           " behind the clamp), row " + describe(row) + " (" + std::to_string(rowItems) + ")";
            g_hidden.clear();
        }
        char what[300];
        std::snprintf(what, sizeof(what), "%d of 10 folders of 700-1500 entries agree with the row, count behind the clamp included "
                      "(%d reached the row's cap, %d are listed from dirInfo.twlm.ini)%s%s", agree, capped, withIni,
                      firstBad.empty() ? "" : " - first disagreement: ", firstBad.c_str());
        check(agree == 10 && capped >= 5 && withIni >= 3, what);

        // A folder with more raw entries than the tile will examine is left
        // unknown - the plain tile - rather than half-read.
        mkdirp(g_root + "/Crowded");
        for (int k = 0; k < NavFolderPreview::ExaminedBudget + 8; ++k) {
            char name[64];
            std::snprintf(name, sizeof(name), "/Crowded/.junk%05d", k);
            writeFile(g_root + name, {});
        }
        rom("Crowded/zz game.nds", 44);
        NavFolderPreview::forgetCache();
        NavFolderPreview::resetStats();
        const Answer crowded = tileFor(g_root + "/Crowded", pol);
        check(!crowded.known && st.abandoned == 1, "past ExaminedBudget raw entries: unknown, a plain tile, nothing claimed");
    }

    NavFolderPreview::cancel();
    std::printf("\n%s: %d checks failed\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Every real generated .idx in a directory, through the console's own checks.
// ---------------------------------------------------------------------------
static int checkGeneratedIdxDir(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return 1;
    int bad = 0, files = 0, previews = 0;
    while (struct dirent *ent = readdir(d)) {
        const size_t n = std::strlen(ent->d_name);
        if (n < 5 || std::strcmp(ent->d_name + n - 4, ".idx") != 0) continue;
        const std::string path = std::string(dir) + "/" + ent->d_name;
        FILE *f = std::fopen(path.c_str(), "rb");
        if (!f) continue;
        std::fseek(f, 0, SEEK_END);
        const long len = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        std::vector<uint8_t> blob((size_t)len);
        const bool read = std::fread(blob.data(), 1, blob.size(), f) == blob.size();
        std::fclose(f);
        if (!read) { ++bad; continue; }
        ++files;
        const auto *h = (const NavCatalogueFormat::Header *)blob.data();
        if (!NavCatalogueFormat::headerSane(h, (u32)blob.size())) { ++bad; continue; }
        for (int i = 0; i < (int)h->entryCount; ++i) {
            const auto *e = (const NavCatalogueFormat::Entry *)(blob.data() + h->tableOffset + i * NAVCAT_ENTRY_BYTES);
            if (!NavCatalogueFormat::entrySane(blob.data(), e, h)) ++bad;
            if (e->flags & NAVCAT_E_FOLDERPREVIEW) ++previews;
        }
    }
    closedir(d);
    std::printf("   %d .idx files, %d entries with the folder field, %d rejected\n", files, previews, bad);
    return files > 0 && !bad ? 0 : 1;
}

// ---------------------------------------------------------------------------
// The generated-catalogue disagreement fixture. The runner builds a card whose
// roms/nds/Mixed holds alpha, bravo and gamma with bravo played last, runs the
// real generator over it (ds/tools/build_catalogue.py), then:
//   before: the parent .idx's baked preview and the live tile agree (bravo, 3)
//   after:  bravo hidden (chflags hidden = the FAT hidden bit, as the generator
//           itself reads it) and gamma played since - the .idx still says
//           bravo/3 and its stamp still matches, while the tile says gamma/2.
// The hidden bit is read the way the generator reads it: st_flags & UF_HIDDEN.
// ---------------------------------------------------------------------------
static std::string g_card;
static int flagAttributes(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return -1;
    return (st.st_flags & 0x8000u) ? NavListing::AttrHidden : 0x20;
}
static void cardApplyOrder(const char *folder, int sortMethod, std::vector<NavListing::Entry> &entries) {
    // The console's key is the getcwd() form, "sd:/roms/nds/Mixed".
    const std::string key = "sd:" + std::string(folder).substr(g_card.size());
    const std::string recent = g_card + "/_nds/TWiLightMenu/extras/recentlyplayed.ini";
    const std::string times = g_card + "/_nds/TWiLightMenu/extras/timesplayed.ini";
    const NavListing::OrderFiles files = {&recent, &times};
    NavListing::applySortInputs(files, key.c_str(), sortMethod, entries);
}
static bool cardSavedOrder(const char *folder, std::vector<std::string> &names) {
    const std::string key = "sd:" + std::string(folder).substr(g_card.size());
    CIniFile ini(g_card + "/_nds/TWiLightMenu/extras/gameorder.ini");
    ini.GetStringVector("ORDER", key, names, ':');
    return !names.empty();
}

static int catalogueFixture(const char *card, const char *catDir, const char *phase) {
    g_card = card;
    while (!g_card.empty() && g_card.back() == '/') g_card.pop_back();
    const bool after = !std::strcmp(phase, "after");
    std::printf("-- the generated catalogue against the live folder (%s) --\n", phase);

    // The parent's .idx, found the way navCatalogue.cpp's buildFolderKey() names it.
    const char *canon = "/roms/nds";
    const uint32_t h = navFnv1a(canon, (u32)std::strlen(canon));
    char key[64];
    std::snprintf(key, sizeof(key), "nds_%08lx", (unsigned long)h);
    const std::string idxPath = std::string(catDir) + "/" + key + ".idx";
    FILE *f = std::fopen(idxPath.c_str(), "rb");
    check(f != nullptr, ("the generator wrote the parent catalogue " + std::string(key) + ".idx").c_str());
    if (!f) return 1;
    std::fseek(f, 0, SEEK_END);
    const long len = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> blob((size_t)len);
    (void)std::fread(blob.data(), 1, blob.size(), f);
    std::fclose(f);
    const auto *hdr = (const NavCatalogueFormat::Header *)blob.data();
    check(NavCatalogueFormat::headerSane(hdr, (u32)blob.size()), "it passes the console's own header check");
    const NavCatalogueFormat::Entry *mixedEntry = nullptr;
    for (int i = 0; i < (int)hdr->entryCount; ++i) {
        const auto *e = (const NavCatalogueFormat::Entry *)(blob.data() + hdr->tableOffset + i * NAVCAT_ENTRY_BYTES);
        if (!std::strcmp((const char *)blob.data() + e->nameOffset, "Mixed")) mixedEntry = e;
    }
    check(mixedEntry && (mixedEntry->flags & NAVCAT_E_FOLDERPREVIEW) && mixedEntry->iconOffset != NAVCAT_NO_OFFSET,
          "its Mixed entry carries a baked folder preview with a picture");
    if (!mixedEntry) return 1;
    const int bakedItems = mixedEntry->reserved0;
    const int bakedIcon = blob[mixedEntry->iconOffset];

    // The directory stamp the old route checked (b3269a34e: e->mtime == the live
    // listing's st_mtime for the folder), which nothing inside the folder moves.
    struct stat dst;
    const std::string mixedPath = g_card + "/roms/nds/Mixed";
    stat(mixedPath.c_str(), &dst);
    const bool stampStillMatches = mixedEntry->mtime == (uint32_t)dst.st_mtime;

    // The live tile, read the row's way.
    NavFolderPreview::Source s;
    s.attributes = flagAttributes;
    s.applyOrder = cardApplyOrder;
    s.savedOrder = cardSavedOrder;
    s.dirInfo = fixtureDirInfo;
    NavFolderPreview::setSource(s);
    NavFolderPreview::forgetCache();
    static const std::string_view ext[] = {".nds"};
    NavFolderPreview::Policy pol;
    pol.sortMethod = NavListing::SortRecent;
    pol.extensions = ext;
    pol.extensionCount = 1;
    const Answer tile = tileFor(mixedPath, pol, (uint32_t)dst.st_mtime);

    char what[256];
    std::snprintf(what, sizeof(what), "catalogue says %d items, icon %d; the live tile says %s", bakedItems, bakedIcon,
                  describe(tile).c_str());
    std::printf("   %s\n", what);

    // The 3D folder's papers for the same folder, read the way the console
    // reads them: through Mixed's OWN generated catalogue (the runner links
    // "sd:" in the working directory to the card, so the console's own path
    // and catalogue key work unchanged), verified live, FAT hidden bit included.
    NavFolderContents::setAttributeReader(flagAttributes);
    NavFolderContents::cancel();
    const std::vector<std::string_view> papersExt(ext, ext + 1);
    NavFolderContents::begin(0, 9, 1, "sd:/roms/nds/Mixed", catDir, false, true, papersExt);
    NavFolderContents::Sample papers{};
    for (int i = 0; i < 400 && !papers.ready; ++i) papers = NavFolderContents::tick(0, 9, 1);
    bool bravoPaper = false;
    for (int i = 0; i < papers.count; ++i) bravoPaper |= papers.children[i].hasIcon && papers.children[i].icon[0] == 0x62;
    std::printf("   the papers: %d children%s\n", papers.count, bravoPaper ? ", bravo among them" : ", no bravo");
    if (!after) {
        check(tile.items == bakedItems && tile.iconId == bakedIcon,
              "right after generation the two agree (bravo, played last, leads Recent; 3 items)");
        check(papers.ready && papers.count == 3 && bravoPaper, "and bravo is one of the three papers");
    } else {
        check(papers.ready && papers.count == 2 && !bravoPaper,
              "the papers, read through Mixed's own catalogue, leave the hidden bravo out too");
        check(stampStillMatches, "hiding a game and playing another moved no stamp: the old route would have accepted the record");
        check(!(tile.items == bakedItems && tile.iconId == bakedIcon),
              "the baked record is stale: it still says bravo and 3 items");
        check(tile.items == 2 && tile.iconId == 0x63,
              "the tile shows gamma - played since - and 2 items, bravo hidden: what the owner sees inside");
    }
    std::printf("\n%s: %d checks failed\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
