#include "navLibrary.h"
#include "navGenreKey.h"
#include "homePaper.h"
#include "pages/pageAsk.h"
#include "navTransition.h"
#include "common/homeGuestFixed.h"
#include "navSelectSheetView.h"
#include "coldPages.h"
#include "language.h"
#include "gameCase.h"
#include "navRecent.h"
#include "navFirstFolder.h"
#include "navGames.h"
#include <algorithm>
#include <cerrno>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include <nds.h>
#include <fat.h>
#include "common/bootstrapsettings.h"
#include "common/inifile.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "graphics/fontHandler.h"
#include "graphics/navControlBar.h"
#include "navUndo.h"
#include "graphics/navFooter.h"
#include "fileBrowse.h"
#include "navArtwork.h"
#include "navCatalogue.h"
#include "navGameKey.h"
#include "navHistory.h"
#include "common/homeNotes.h"
#include "navInput.h"
#include "navDialogInput.h"
#include "ndsheaderbanner.h"
#include "sound.h"
#include "quickSwapPage.h"

extern bool showdialogbox, dbox_showIcon, dbox_selectMenu, dboxStopped;
extern int file_count;
extern void bgOperations(bool);

namespace {
CIniFile library;
bool loaded = false, recent = false, dirty = false;
bool browseAll = false;    // PREFERENCES, BROWSE_ALL: kept beside the list, for it is asked several times for every tile of a row
bool noRoom = false;       // the last save found the card full
bool unread = false;       // the list is on the card and could not be read: see load()
uint32_t noteSeen = 0;     // the last note of Home's that the list holds
std::string storePath;
NavRecent::Snapshot recentSnapshot;
constexpr int limit = NavRecent::Limit;
std::string browseKey() { return ms().secondaryDevice ? "FOLDER_FAT" : "FOLDER_SD"; }
using NavRecent::validPath;
std::vector<std::string> storedPaths() {
    std::vector<std::string> paths;
    for (int i = 0; i < limit; ++i) paths.push_back(library.GetString("RECENT", std::to_string(i), ""));
    return paths;
}
void noteLaunched(const std::string &path) {
    const auto paths = NavRecent::launched(storedPaths(), path);
    for (int i = 0; i < limit; ++i)
        library.SetString("RECENT", std::to_string(i), i < (int)paths.size() ? paths[i] : "");
    recentSnapshot.invalidate();
    dirty = true;
}
bool forget(const std::string &path) {
    auto paths = storedPaths();
    const auto left = std::remove(paths.begin(), paths.end(), path);
    if (left == paths.end()) return false;
    paths.erase(left, paths.end());
    for (int i = 0; i < limit; ++i)
        library.SetString("RECENT", std::to_string(i), i < (int)paths.size() ? paths[i] : "");
    recentSnapshot.invalidate();
    return true;
}
// A list that is there and cannot be read is not an empty one: the one before it is shown, or none, and until it has been
// read nothing is saved over it (navLibrarySave). Reading the .bak alone would forget that the first one was unread.
void load() {
    library = CIniFile();
    const bool read = library.LoadIniFile(storePath);
    unread = library.Unread();
    if (unread) navLogNote("nav: library could not be read; nothing is saved over it");
    if (!read || unread) library.LoadIniFile(storePath + ".bak");
    browseAll = library.GetInt("PREFERENCES", "BROWSE_ALL", 0) != 0;
    if (ms().groupBy < 0 && library.HasItem("PREFERENCES", "GROUP_BY"))
        ms().groupBy = std::clamp(library.GetInt("PREFERENCES", "GROUP_BY", 0), 0, 3);
    if (ms().groupBy > 0) browseAll = false;
    // Home started games itself and could not write that down (startedByHome.h; the menu: homeSwitch.cpp, catchUp): they are the
    // ones played last. Home itself reads them here too, else the game just left would not stand beside the one that runs.
#ifdef HOME_GUEST
    // Those that were gone into and are closed by now belong among them; the open ones navLibraryHeld puts first.
    std::vector<HomeStarted::Visit> closed;
    HomeNotes::closedOnes(library.GetInt("PREFERENCES", "HOME_NOTE", 0), std::max(bs().playedBefore, 0), closed);
    const auto games = HomeStarted::withVisits(bs().startedByHome, std::move(closed));
#else
    const auto &games = bs().startedByHome;      // (with all that was played without a start: homeSwitch.cpp, playedByHops)
#endif
    for (auto it = games.rbegin(); it != games.rend(); ++it) if (validPath(it->path)) noteLaunched(it->path);
    if (!games.empty() && validPath(games[0].path)) navHistoryRemember("recent:/", games[0].path, 0);
    // What was chosen in Home (homeNotes.h). Behind its starts: a game that it started again after removing it has no such note any more.
    int start = library.GetInt("PREFERENCES", "START_VIEW", 0), caseArt = library.GetInt("PREFERENCES", "CASE_ART", 1), all = browseAll;
    std::vector<std::string> gone;
    const uint32_t seen = library.GetInt("PREFERENCES", "HOME_NOTE", 0);
    noteSeen = HomeNotes::overLibrary(seen, start, caseArt, all, gone);
    if (noteSeen == seen) return;
    library.SetInt("PREFERENCES", "START_VIEW", start);
    library.SetInt("PREFERENCES", "CASE_ART", caseArt);
    library.SetInt("PREFERENCES", "BROWSE_ALL", browseAll = all != 0);
    library.SetInt("PREFERENCES", "HOME_NOTE", noteSeen);
    for (const auto &path : gone) forget(path);
    dirty = HG_GUEST_VALUE(true, false);
}
}

uint32_t homeNotesOverSettings(uint32_t seen, std::string (&folder)[2], int &preview, int &sfx) {   // twlmenusettings.cpp
    return HomeNotes::overSettings(seen, folder, preview, sfx);
}
uint32_t navLibraryNoteSeen() { return noteSeen; }

bool navLibraryEnabled() { return ms().theme == TWLSettings::EThemeDSi && !ms().macroMode; }
bool navLibraryRecent() { return navLibraryEnabled() && recent; }
static bool browseChanged = false;
int navLibraryGrouping() {
    return browseAll ? 0 : std::clamp(ms().groupBy, 0, 3);
}
const char *navLibraryGroupLabel() {
    const char *const choices[] = {"My folders", "Genre", "A to Z", "All games"};
    return choices[navLibraryGrouping()];
}
static int lastTurn = 0, fromGroup = 0;
static bool fromFiles = false, beforeGroup = false;
static std::string fromLetter;
void navLibraryGroupCancel() {
    navLibraryBrowseSet(!fromFiles);
    ms().groupBy = fromGroup;
    library.SetString("BROWSE", "LETTER", fromLetter);
    dirty = true;
    browseChanged = beforeGroup;
    lastTurn = 0;
}
int navLibraryGroupSlide() {
    const int by = lastTurn;
    lastTurn = 0;
    return navLibraryBrowseGames() && navLibraryGrouping() != fromGroup ? by : 0;
}
void navLibraryGroupTurn(int by) {
    if (!lastTurn) {
        fromGroup = navLibraryGrouping();
        fromFiles = browseAll;
        beforeGroup = browseChanged;
        fromLetter = library.GetString("BROWSE", "LETTER", "");
    }
    lastTurn = by < 0 ? -1 : 1;
    const int group = (navLibraryGrouping() + (by < 0 ? 3 : 1)) % 4;
    if (!fromFiles && group == fromGroup) { navLibraryGroupCancel(); return; }
    navLibraryBrowseSet(true);
    ms().groupBy = group;
    library.SetString("BROWSE", "LETTER", "");
    browseChanged = dirty = true;
}
#ifndef HOME_GUEST
// Same path in the real row, a group or Recent. A code alone collides
// across homebrew and an override for one copy must not affect a second.
int navLibraryGenre(const std::string &path, int turn) {
    if (path.empty()) return -1;
    const std::string key = navGenreKey(path);
    const int said = library.HasItem("GENRE", key) ? library.GetInt("GENRE", key, -1) : -2;
    const int old = said >= 0 && said < 16 ? said : -1;
    if (!turn) return said == -2 ? -2 : old;
    const int next = (old + (turn < 0 ? 17 : 19)) % 17 - 1;
    library.SetInt("GENRE", key, next);
    dirty = true;
    if (navLibraryGrouping() == 1) NavGames::heard(nullptr);
    return next;
}
#endif
bool navLibraryBrowseNew() { return browseChanged; }
bool navLibraryBrowseChanged() { const bool was = browseChanged; browseChanged = false; return was; }
bool navLibraryBrowseGames() { return !browseAll; }
// Artwork (navArtwork.h). Only what somebody has chosen stands in the list: GetInt would write its default into it for every game asked about.
static std::string artOf(const char *id, u16 header) { char game[8]; id ? snprintf(game, sizeof(game), "%.4s", id) : snprintf(game, sizeof(game), "H%04X", header); return game; }
static int artSaid(const char *section, const std::string &item) { return library.HasItem(section, item) ? library.GetInt(section, item, -1) : -1; }
bool NavArtwork::originals() { return artSaid("PREFERENCES", "ARTWORK") == 1; }
bool NavArtwork::original(const char *id, u16 header) { const int own = artSaid("ARTWORK", artOf(id, header)); return own < 0 ? originals() : own == 1; }
bool NavArtwork::original(int slot) { return original(isHomebrew[slot] ? nullptr : gameTid[slot], headerCRC[slot]); }
static bool artChanged = false; static unsigned artTurns = 0;
static void artChosen() { navGameForget(); artChanged = dirty = true; ++artTurns; }
unsigned NavArtwork::turns() { return artTurns; }
bool NavArtwork::changed() { const bool was = artChanged; artChanged = false; return was; }
void NavArtwork::choose(bool all) { library.SetInt("PREFERENCES", "ARTWORK", all); artChosen(); }
void NavArtwork::choose(int slot, bool original) {
    library.SetInt("ARTWORK", artOf(isHomebrew[slot] ? nullptr : gameTid[slot], headerCRC[slot]), original == originals() ? -1 : original);
    artChosen();
}
bool navLibraryCaseArt() { return library.GetInt("PREFERENCES", "CASE_ART", 1) != 0; }
int navLibraryOpensOn(int to) {
    const int is = std::clamp(library.GetInt("PREFERENCES", "START_VIEW", 0), 0, 2);
    if (to < 0 || to == is) return is;
    library.SetInt("PREFERENCES", "START_VIEW", to); dirty = true;
    return to;
}
void navLibraryCaseArtSet(bool on) { if (on != navLibraryCaseArt()) { library.SetInt("PREFERENCES", "CASE_ART", on); dirty = true; } }
void navLibraryBrowseSet(bool games) { if (games == browseAll) { browseAll = !games; if (browseAll) ms().groupBy = 0; library.SetInt("PREFERENCES", "BROWSE_ALL", browseAll); browseChanged = dirty = true; } }

std::vector<std::string> navLibraryRecentPaths() {
    std::vector<std::string> paths;
    for (const auto &entry : navLibraryRecentEntries()) paths.push_back(entry.path);
    return paths;
}

const std::vector<NavRecent::Entry> &navLibraryRecentEntries() {
    return recentSnapshot.get(storedPaths(), [](const std::string &p, uint32_t &size) {
        struct stat st;
        // Missing media stays in history so reinserting it restores the entry.
        // It is omitted from the visible row and can never be launched blindly.
        if (stat(p.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
        size = st.st_size;
        return true;
    }, [](const std::string &p) {
        // Hidden games do not show in Recent (owner decision row 104), whether
        // hidden with this menu or on a computer. FAT_getAttr() returns -1 when
        // it cannot be read, whose low bits carry the hidden flag, so an entry
        // the card cannot answer is hidden - the same rule the Browse listing
        // applies (NavListing::hiddenFromRow). One read per stored entry, only
        // when the snapshot is (re)built, at most Limit of them (navRecent.h).
        // What lies in "Deleted" is not started, from here neither.
        return (FAT_getAttr(p.c_str()) & ATTR_HIDDEN) || NavFileOps::within(p, NavFileOps::deletedFolder(NavFileOps::deviceOf(p)));
    });
}

// "Deleted" where it is a folder like any other (Home, another look): nobody stands in it there, or a game would start from it (navUndo.h).
static void leaveDeleted() {
    std::string &now = ms().romfolder[ms().secondaryDevice];
    const std::string device = NavFileOps::deviceOf(now);
    if (device.empty() || !NavFileOps::within(now, NavFileOps::deletedFolder(device))) return;
    now = device + "/";
    chdir(now.c_str());
}

void navLibraryInit() {
    if (!navLibraryEnabled()) leaveDeleted();
    if (loaded || !navLibraryEnabled()) return;
    loaded = true;
    storePath = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/nav-library.ini";
    load();
    navLibraryRecentEntries();
    auto folder = library.GetString("BROWSE", browseKey(), "");
    // Never shown a folder of this card, and nobody chose one: where the games are.
    std::string &now = ms().romfolder[ms().secondaryDevice];
    if (folder.empty() && (now == "sd:/" || now == "fat:/")) {
        folder = NavFirstFolder::find(now);
        if (folder.size() > now.size()) folder.pop_back();   // a folder's name ends without a slash, the top's with one
    }
    if (!folder.empty() && chdir(folder.c_str()) == 0) now = folder;
#ifdef HOME_GUEST
    leaveDeleted();
#endif
    int start = std::clamp(library.GetInt("PREFERENCES", "START_VIEW", 0), 0, 2);
#ifndef HOME_GUEST
    if (homePaperFromPage()) start = 2;   // back from Settings or the manual, or in another theme: to where one was (navLibraryLeaves), whatever a start opens on
#endif
    recent = (start == 0 || (start == 2 && library.GetInt("PREFERENCES", "LAST_VIEW", 0) == 0));
    // Nothing played yet (a new card): Recent has nothing to show, the games are in Browse.
    if (recent && navLibraryRecentEntries().empty()) recent = false;
    NavGames::init();
    NavGames::settle();
    if (!NavGames::goKey(library.GetString("BROWSE", "LETTER", "")) && !navLibraryGrouping() && NavGames::at() == NavGames::At::Row && !NavGames::row().letters.empty())
        if (const std::string name = navHistoryName(NavGames::home()); name.find('.') != name.npos) {   // Home went to a game of a heap: to its letter
            NavGames::goGame(NavGames::home() + "/" + name);
            if (NavGames::letter() >= 0) navHistoryRemember(NavGames::key(), name, 0);
        }
    navLibraryRememberBrowse();
}

void navLibraryRememberBrowse() {
    if (!loaded) return;
    auto folder = ms().romfolder[ms().secondaryDevice];
    if (library.GetString("BROWSE", browseKey(), "") != folder) {
        library.SetString("BROWSE", browseKey(), folder);
        dirty = true;
    }
    const std::string letter = NavGames::letter() >= 0 ? NavGames::key() : std::string();
    if (library.GetString("BROWSE", "LETTER", "") != letter) { library.SetString("BROWSE", "LETTER", letter); dirty = true; }
}

#ifndef HOME_GUEST
// The menu's first start after games that Home started itself: load() notes them, and they are on the card before the loader's
// file forgets them (homeSwitch.cpp, catchUp). What comes after this reads the list as at every start.
void navLibraryCatchUp() {
    if (loaded || !navLibraryEnabled()) return;
    storePath = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/nav-library.ini";
    load();
    navLibrarySave();
    navHistorySave(true);
}
#endif

void navLibraryForLaunch(const std::string &folder) {
    if (!loaded && navLibraryEnabled()) {
        loaded = true;
        storePath = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/nav-library.ini";
        load();
    }
    navLibraryBrowseForLaunch(folder);
}

void navLibraryBrowseForLaunch(const std::string &folder) {
    recent = false;
    if (chdir(folder.c_str()) == 0) ms().romfolder[ms().secondaryDevice] = folder;
    navLibraryRememberBrowse();
}

void navLibraryViewOnly(bool value) { recent = value; }   // to prepare the other row out of sight: nothing is remembered

#ifdef HOME_GUEST
// The held game is the one played last, as navLibraryRecordLaunch notes it at a launch of the menu's own. One that its icon
// in the console's menu started is in none of the menu's notes: it goes first into Recent, and Home opens on Recent unless
// the row it would open on is the game's own folder. In memory only: Home saves neither file.
void navLibraryHeld(const std::string &path) {
    if (!loaded || !validPath(path)) return;
#if QUICK_SWAP && defined(HOME_GUEST)
    // The games that wait are its first tiles after the held one, and Home opens on it.
    static std::vector<std::string> open; open = storedPaths();
    if (quickSwapOn()) recent = true;
    quickSwapList([](const std::string &p) { open = NavRecent::launched(open, p); });
    const auto stored = storedPaths(), next = NavRecent::launched(open, path); open.clear();
    const bool other = !std::equal(next.begin(), next.end(), stored.begin(), stored.begin() + std::min(stored.size(), next.size()));
#else
    const auto stored = storedPaths();
#endif
#if QUICK_SWAP && defined(HOME_GUEST)
    if (other) {
        const auto &paths = next;
#else
    if (stored[0] != path) {
        const auto paths = NavRecent::launched(stored, path);
#endif
        for (int i = 0; i < limit; ++i)
            library.SetString("RECENT", std::to_string(i), i < (int)paths.size() ? paths[i] : "");
        recentSnapshot.invalidate(); navTransitionForget(true);
    }
    std::string folder = ms().romfolder[ms().secondaryDevice];
    if (!folder.empty() && folder.back() != '/') folder += '/';
    const size_t cut = path.find_last_of('/') + 1;
    if (!recent && (NavGames::grouped() || path.compare(0, cut, folder) == 0)) {
        NavGames::goGame(path);
        navHistoryRemember(NavGames::key(), NavGames::grouped() ? path : path.substr(cut), 0);   // its page
        return;
    }
    recent = true;
    navHistoryRemember("recent:/", path, 0);   // its page here: a game that Home started itself is in none of the menu's notes, and the page would be made for the game before it, then again
}
#endif

#ifndef HOME_GUEST
// The row Home will open on over the game that was just started (navLibraryRecordLaunch), found as navLibraryInit and
// navLibraryHeld find it there; and that game's path.
bool navLibraryHomeRecent(const std::string &path) {
    const int start = std::clamp(library.GetInt("PREFERENCES", "START_VIEW", 0), 0, 2);
    if (start == 0 || (start == 2 && library.GetInt("PREFERENCES", "LAST_VIEW", 0) == 0)) return true;
    std::string folder = ms().romfolder[ms().secondaryDevice];
    if (!folder.empty() && folder.back() != '/') folder += '/';
    return path.compare(0, path.find_last_of('/') + 1, folder) != 0;
}
std::string navLibraryLaunched() { return library.GetString("RECENT", "0", ""); }
#endif

#ifndef HOME_GUEST
// To a page that comes back here (fileBrowse.cpp, leaveToPage).
void navLibraryLeaves() {
    if (!loaded) return;
    if ((library.GetInt("PREFERENCES", "LAST_VIEW", 0) == 0) != recent) navLibrarySetRecent(recent);
    navLibrarySave();
}
#endif

void navLibrarySetRecent(bool value) {
    recent = value;
    library.SetInt("PREFERENCES", "LAST_VIEW", value ? 0 : 1);
    dirty = true;
}

// Hiding or unhiding an entry in Browse does not edit its history - a hide is
// a view concern, not a deletion - so the stored list keeps it. But its
// visibility has changed, and a snapshot built before the toggle would keep
// showing it (or keep hiding it). Invalidate it so the next Recent build asks
// the card again and the row reflects the card. No card read happens here; the
// (at most 20) attribute reads cost the rebuild once, not this call.
void navLibraryOnHide(const std::string &path) {
    (void)path;
    recentSnapshot.invalidate(); navTransitionForget(true);
}

bool navLibraryPending() { return dirty; }
bool navLibraryNoRoom() { return dirty && noRoom; }

void navLibraryReload() {
    // Reload the file owner, not startup policy: Init would chdir and apply
    // START_VIEW again in the middle of a drop. Keep the live Browse surface.
    if (!loaded || storePath.empty()) return;
    dirty = false;
    load();
    recentSnapshot.invalidate(); navTransitionForget(true);
}

void navLibrarySave() {
    HG_UNWRITTEN_SKIP();
    if (!dirty || storePath.empty()) return;
    if (unread) { noRoom = false; return; }
    // Write a complete replacement before replacing the old file. A failed
    // write leaves the previous history intact and is retried at the next save.
    const auto tmp = storePath + ".tmp";
    const auto backup = storePath + ".bak";
    // The new file takes the old backup's room on the card. One made from nothing has to look for free room first, and on a full card that was a third
    // of a second at every start of a game. The backup goes anyway once the new file is whole, and until then the file itself is untouched.
    if (access(storePath.c_str(), F_OK) == 0 && access(backup.c_str(), F_OK) == 0) { remove(tmp.c_str()); rename(backup.c_str(), tmp.c_str()); }
    errno = 0;
    const bool written = library.SaveIniFile(tmp);
    // Made but not filled, and no fault of the card: full.
    noRoom = !written && errno != EIO && errno != ENODEV && errno != EROFS && access(tmp.c_str(), F_OK) == 0;
    if (!written) { navLogNote("nav: library write failed; retrying"); return; }
    // libfat does not replace an existing destination on rename. Keep a
    // recoverable previous file through both renames, including a power loss.
    const bool hadFile = access(storePath.c_str(), F_OK) == 0;
    if (hadFile) {
        if (access(backup.c_str(), F_OK) == 0 && remove(backup.c_str()) != 0) {
            navLogNote("nav: library backup removal failed; retrying"); return;
        }
        if (rename(storePath.c_str(), backup.c_str()) != 0) {
            navLogNote("nav: library backup rename failed; retrying"); return;
        }
    }
    if (rename(tmp.c_str(), storePath.c_str()) == 0) dirty = false;
    else {
        if (hadFile) rename(backup.c_str(), storePath.c_str());
        navLogNote("nav: library rename failed; previous history retained");
    }
}

void navLibraryRecordLaunch(const std::string &name) {
    if (!navLibraryEnabled()) return;
    char buf[PATH_MAX];
    if (!getcwd(buf, sizeof(buf))) return;
    std::string path = buf;
    if (path.back() != '/') path += '/';
    path += name;
    if (!validPath(path)) return;
    noteLaunched(path);
    navTransitionForget(true);
    navLibrarySave();
    navHistoryRemember("recent:/", path, 0);
    navHistorySave(true);
}

static bool recentSheetAsks() {
    NavDialogInput dialogInput(NavArb::CtxDialog);
    showdialogbox = true; dbox_showIcon = dbox_selectMenu = false;
    clearText(); updateText(false);
    bgOperations(true);
    /* Entrance is awaited by the first complete text publication. */
    printLarge(false, 0, 26, "Remove from Recent?", Alignment::center, FontPalette::dialog);
    printSmall(false, 0, 88, "The game stays on your SD card.", Alignment::center, FontPalette::dialog);
    printSmall(false, 0, 157, "\uE000 Remove    \uE001 Cancel", Alignment::center, FontPalette::dialog);
    updateText(false);
    dialogInput.shown();
    bool confirmed = false;
    for (;;) {
        const unsigned pressed = dialogInput.take();
        bgOperations(true);
        if (pressed == NavArb::ActDialogCancel) break;
        if (pressed == NavArb::ActDialogOk) { confirmed = true; break; }
    }
    return confirmed;
}
bool navLibraryRemoveRecent(const std::string &path) {
    if (!navLibraryRecent() || !validPath(path)) return false;
    const auto previous = storedPaths();
    if (std::find(previous.begin(), previous.end(), path) == previous.end()) return false;
    const int said = PAGE_SHOW(pageSay(Say::Recent), CURPOS);
    bool confirmed = said < 0 ? recentSheetAsks() : said;
    if (confirmed) {
        forget(path); navTransitionForget(true);
        bool saved;
#ifdef HOME_GUEST
        if (HG_WRITE_VALUE(false, true)) saved = HomeNotes::keepGone(path); else
#endif
        { dirty = true; navLibrarySave(); saved = !dirty; }
        if (!saved) {
            for (int i = 0; i < limit; ++i)
                library.SetString("RECENT", std::to_string(i), previous[i]);
            recentSnapshot.invalidate(); navTransitionForget(true);
            confirmed = false;
            navLogNote("nav: Recent removal could not be saved");
            if (PAGE_SHOW(pageSay(Say::NotRemoved), CURPOS, true) >= 0) return false;
            snd().playWrong();
            NavDialogInput errorInput(NavArb::CtxDialog);
            clearText();
            printLarge(false, 0, 26, "Couldn't remove it", Alignment::center, FontPalette::dialog);
            printSmall(false, 0, 157, "\uE001 Back", Alignment::center, FontPalette::dialog);
            updateText(false);
            do { bgOperations(true); } while (errorInput.take() != NavArb::ActDialogCancel);
        } else if (said < 0) snd().playSelect();
    } else if (said < 0) snd().playBack();
    if (said >= 0) return confirmed;      // the page has gone, and its sounds with it
    showdialogbox = false;
    clearText(); updateText(false);
    for (int i = 0; i < 12; ++i) bgOperations(true);
    return confirmed;
}

NavGameLocation::NavGameLocation(const std::string &path) {
    if (path.empty()) return;
    char buf[PATH_MAX];
    if (!validPath(path) || !getcwd(buf, sizeof(buf))) { ok = false; return; }
    cwd = buf;
    originalDevice = ms().secondaryDevice;
    device = path.compare(0, 5, "fat:/") == 0;
    folder = ms().romfolder[device];
    cursor = ms().cursorPosition[device]; page = ms().pagenum[device];
    auto parent = path.substr(0, path.rfind('/'));
    if (parent.back() == ':') parent += '/';   // a game at the top of the card: "sd:" alone is no folder
    if (chdir(parent.c_str()) != 0) { ok = false; return; }
    ms().cursorPosition[device] = ms().cursorPosition[originalDevice];
    ms().pagenum[device] = ms().pagenum[originalDevice];
    ms().secondaryDevice = device;
    ms().romfolder[device] = parent;
    restore = true;
}

NavGameLocation::~NavGameLocation() {
    if (!restore) return;
    chdir(cwd.c_str());
    ms().romfolder[device] = folder;
    ms().cursorPosition[device] = cursor; ms().pagenum[device] = page;
    ms().secondaryDevice = originalDevice;
}

NavSelectionAction navLibrarySelectionAction(int slot) {
    if (slot<0) slot=CURPOS;
    if (slot<0 || slot>=40 || slot+PAGENUM*40>=file_count) return NavSelectionAction::None;
    if (isDirectory[slot]) return navFolderTile(slot) && !navBackTile(slot) ? NavSelectionAction::Open : NavSelectionAction::Back;
    if (NavUndo::here()) return !NavUndo::asks() ? NavUndo::sinks() ? NavSelectionAction::Remove : NavSelectionAction::Restore : NavUndo::counts() ? NavSelectionAction::Remove : NavSelectionAction::None;
    if (isCutShort[slot] && !isValid[slot]) return NavSelectionAction::None;   // its programs are not in the file
    return isTwlm[slot] ? NavSelectionAction::Open : NavSelectionAction::Play;
}
const std::string &navLibraryActionLabel(NavSelectionAction action) {
    static const std::string empty;
    switch (action) {
        case NavSelectionAction::Open: return STR_NAV_OPEN;
        case NavSelectionAction::Back: return STR_BACK;
        case NavSelectionAction::Play: return STR_NAV_PLAY;
        case NavSelectionAction::Restore: return STR_FO_RESTORE;
        case NavSelectionAction::Remove: return STR_FO_REMOVE;
        default: return empty;
    }
}

unsigned navLibraryPrimaryAction() {
    if (CURPOS < 0 || CURPOS >= 40 || CURPOS + PAGENUM * 40 >= file_count) return 0;
#ifdef WIDE_TILES
    extern bool folderTilesFor(int);
    if (folderTilesFor(CURPOS)) return KEY_Y;
#endif
    if (navLibrarySelectionAction()==NavSelectionAction::Open || navLibrarySelectionAction()==NavSelectionAction::Back || NavUndo::here()) return KEY_A;
    return !ms().kioskMode && isValid[CURPOS] && !isTwlm[CURPOS] ? KEY_Y : 0;
}

// The corner arrows are drawn only while that direction can turn a page:
// graphics.cpp gates `buttonarrowImage` on exactly these two flags, and
// drawShoulders() greys the top-screen L/R labels from them too. A corner with
// no arrow is not a button, so it must not fire the page action there - doing
// so would either buzz or silently jump the cursor, with nothing on screen
// having offered it.
bool navPageArrowLive(bool right) {
    extern bool showLshoulder, showRshoulder;
    return right ? showRshoulder : showLshoulder;
}

// Geometry AND liveness in one place. The touch rectangle used to be spelled
// out at half a dozen call sites, and the gate below was added to only one of
// them (the touch-DOWN edge), so a tap held past the key-repeat delay came back
// through the raw-rectangle path and stepped the cursor off an arrow that was
// not drawn.
bool navPageArrowTouched(int px, int py, bool right) {
    if (ms().theme != TWLSettings::EThemeDSi) return false;
    if (py <= 171) return false;
    if (!(right ? px > 236 : px < 19)) return false;
    return navPageArrowLive(right);
}

// A tap on the bottom bar: a page-arrow corner while it turns a page, else
// the footer place under it and only the key that place shows (graphics/navFooter.h).
unsigned navLibraryFooterAction(int x) {
    if (x < 19) return navPageArrowLive(false) ? KEY_L : 0;
    if (x > 236) return navPageArrowLive(true) ? KEY_R : 0;
    return navFooterTouch(x);
}

// While an entry is carried the bar says what A would do with it and what B
// would; null when nothing is carried.
void navLibraryCarryFooter(const char *drop, const char *back, int down) {
    navFooterCarry(drop, back, down);
}

// Home plays the clips itself since it has the hardware's pictures: the page says so, and they can be chosen again. (It used to read "Cover"
// there while a clip ran, and a change of that line took the clips away until Home was closed.)
#if defined(HOME_GUEST) && !defined(HOME_GUEST_HW)
static constexpr bool ClipsHere = false;
#else
static constexpr bool ClipsHere = true;
#endif

LIST_COLD void navLibraryPreferences() {
    NavDialogInput dialogInput(NavArb::CtxPrefs);
    const bool redesigned = navSelectViewActive();
#ifdef HOME_GUEST
    // Where Home may not write: a note (homeNotes.h). A loader that takes none: what is changed here lasts as long as Home.
    const bool notes = HG_WRITE_VALUE(false, true), kept = !notes || HomeNotes::can();
    std::string hint = kept ? "" : STR_HOME_PREFERENCES_TRANSIENT;
#else
    const std::string hint;
#endif
    int row = 0;
    int start = std::clamp(library.GetInt("PREFERENCES", "START_VIEW", 0), 0, 2);
    bool games = navLibraryBrowseGames();
    const bool gamesBefore = games;
#ifdef HOME_GUEST
    const auto chosen = [&] { return HomeNotes::Preferences{start, navLibraryCaseArt(), !games, ms().gamePreview, ms().gameSfx}; };
    HomeNotes::Preferences onCard = chosen();
    // On the card before the page goes. Not taken: the page says so once, and the next press leaves it.
    const auto refused = [&] {
        const HomeNotes::Preferences now = chosen();
        if (!notes || !kept || !memcmp(&now, &onCard, sizeof(now)) || HomeNotes::keep(now)) return false;
        onCard = now;
        hint = "Couldn't save";
        snd().playWrong();
        return true;
    };
#endif
    enum { StartOn, BrowseWhat, Preview, Audio, Artwork };
    const int count = 5;
    const char *starts[] = {"Recent", "Browse", "Last used"};
    const char *labels[] = {"Start screen", "Show in folders", "Preview", "Preview sound", "Artwork"};
    int preview = ClipsHere && ms().gamePreview ? 0 : gameCaseAvailable() && navLibraryCaseArt() ? 1 : 2;
    const char *previews[] = {"Gameplay", "Game case", "Cover"};
    const auto valueOf = [&](int i) { return i == StartOn ? starts[start] : i == BrowseWhat ? (games ? "Games" : "All files") : i == Preview ? previews[preview] : i == Artwork ? (NavArtwork::originals() ? "Original" : "English") : (ms().gameSfx ? "On" : "Off"); };
    showdialogbox = true; dbox_showIcon = dbox_selectMenu = false;
#if NAV_SELECT_SHEET
    if (redesigned) {
        navSelectViewPage(NavSelectSheet::Page::Preferences,count,0);
        snd().playSelect();
    } else
#endif
    { clearText(); updateText(false); bgOperations(true); }
    /* Entrance is awaited by the first complete text publication. */
    for (;;) {
#if NAV_SELECT_SHEET
        if (redesigned) {
            std::string names[count],values[count];
            for(int i=0;i<count;++i) {
                names[i]=labels[i];
                values[i]=valueOf(i);
            }
            const std::string footer="\uE07E Change    \uE001 Back";
            if(!navSelectViewText("Preferences",hint,names,values,nullptr,footer))break;
        } else
#endif
        {
        clearText();
        printLarge(false, 0, 22, "Preferences", Alignment::center, FontPalette::dialog);
        if (!hint.empty()) printSmall(false, 0, 42, hint, Alignment::center, FontPalette::dialog);
        for (int i = 0; i < count; ++i) {
            printSmall(false, 18, 62 + i * 19, (row == i ? "> " : "  ") + std::string(labels[i]), Alignment::left, FontPalette::dialog);
            printSmall(false, 238, 62 + i * 19, valueOf(i), Alignment::right, FontPalette::dialog);
        }
        // One D-pad with its left and right arms filled, not two D-pads: the
        // mark means one control, and the pair read as two separate buttons.
        printSmall(false, 0, 157, "\uE07E Change    \uE001 Done", Alignment::center, FontPalette::dialog);
        updateText(false);
        }
        unsigned pressed;
        dialogInput.shown();
        do { pressed = dialogInput.take(); if(!redesigned || !pressed) bgOperations(true); } while (!pressed);
#if NAV_SELECT_SHEET
        if(redesigned) row=pressed==NavArb::ActPrefChange?navSelectViewChosen():navSelectViewRow();
#endif
        if (pressed == NavArb::ActPrefClose) {
#ifdef HOME_GUEST
            if (refused()) continue;
#endif
            if(redesigned)snd().playBack();
            break;
        }
        if (!redesigned && pressed == NavArb::ActPrefUp) row = (row + count - 1) % count;
        if (!redesigned && pressed == NavArb::ActPrefDown) row = (row + 1) % count;
        if (pressed == NavArb::ActPrefPrevious || pressed == NavArb::ActPrefNext || pressed == NavArb::ActPrefChange) {
            if (row == StartOn) start = (start + (pressed == NavArb::ActPrefPrevious ? 2 : 1)) % 3;
            else if (row == BrowseWhat) games = !games;
            else if (row == Preview) {
                do { preview = (preview + (pressed == NavArb::ActPrefPrevious ? 2 : 1)) % 3; }
                while ((preview == 0 && !ClipsHere) || (preview == 1 && !gameCaseAvailable()));
                ms().gamePreview = ClipsHere && preview == 0;
                library.SetInt("PREFERENCES", "CASE_ART", preview == 1);
            }
            else if (row == Artwork) NavArtwork::choose(!NavArtwork::originals());
            else ms().gameSfx = ms().gameSfx ? 0 : 2;
        }
        snd().playSelect();
    }
    library.SetInt("PREFERENCES", "START_VIEW", start);
    if (games != gamesBefore) { browseAll = !games; if (browseAll) ms().groupBy = 0; library.SetInt("PREFERENCES", "BROWSE_ALL", browseAll); browseChanged = true; }
    // Guest preferences remain in memory; never schedule a rejected SD write.
    dirty = HG_WRITE_VALUE(true, false);
#if NAV_SELECT_SHEET
    if (redesigned) {
        extern void navDeferPreferencesSave();
        HG_IF_WRITES(navDeferPreferencesSave());
        return;
    }
#endif
    HG_IF_WRITES(navLibrarySave(); ms().saveSettings());
    showdialogbox = false;
    clearText(); updateText(false);
    for (int i = 0; i < 12; ++i) bgOperations(true);
}
