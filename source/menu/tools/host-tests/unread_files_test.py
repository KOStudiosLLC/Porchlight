#!/usr/bin/env python3
"""A file that could not be read is never saved over: the Recent list, a game's own options, the loader's settings.

CIniFile itself refuses to save what it could not read (inifile_inplace_save_test.py). That is lost where the answer of one
read is kept and a SECOND one does the saving: the list fell back to a .bak that was not there, and was then written empty; a
game's options page showed the defaults, read the file again at Back and wrote them, the number of its save with them; the
same with the loader's and GBARunner2's settings. Run here on a card whose reads fail: the menu's own functions, cut out of
their files, with the real CIniFile, navRecent.h and homeSettingsStore.cpp. The hand-made order has its own: nav_reorder_test.py."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; A = R / 'romsel_dsimenutheme/arm9/source'; U = R / 'universal'
def cut(path, *heads):
    text = path.read_text(); out = []
    for h in heads:
        if text.count(h) != 1:
            if h == 'void load() {': continue          # before Dec 2026 there was none
            sys.exit('FAIL: not once in %s: %s' % (path.name, h))
        a = text.index(h); out.append(text[a:text.index('\n}\n', a) + 3])
    return '\n'.join(out)
library = cut(A / 'navLibrary.cpp', 'std::vector<std::string> storedPaths() {', 'void noteLaunched(const std::string &path) {', 'bool forget(const std::string &path) {', 'void load() {', 'void navLibraryRememberBrowse() {', 'void navLibraryBrowseForLaunch(const std::string &folder) {',
    'void navLibraryCatchUp() {', 'void navLibraryForLaunch(const std::string &folder) {', 'bool navLibraryPending() { return dirty; }\nbool navLibraryNoRoom() { return dirty && noRoom; }\n\nvoid navLibraryReload() {', 'void navLibrarySave() {', 'void navLibraryRecordLaunch(const std::string &name) {')
library = library.replace('void navLibraryBrowseForLaunch', 'void navLibraryForLaunch(const std::string &);\nvoid navLibrarySave();\nvoid navLibraryBrowseForLaunch', 1)
game = cut(A / 'perGameSettings.cpp', 'void loadPerGameSettings (std::string filename) {', 'COLD_PAGE_CODE(pgs) bool savePerGameSettings (std::string filename) {')
asks = re.findall(r'^static bool (?:onDSi|colourMemory|registersShut)\(\) \{ return (?:HG_GUEST_VALUE|sys\(\)).*\}$', (A / 'perGameSettings.cpp').read_text(), re.M)   # what the rows ask of the console, as the menu does
if len(asks) != 3: sys.exit('FAIL: not three questions to the console in perGameSettings.cpp')
game = '\n'.join(asks) + '\n' + game
boot = cut(U / 'source/common/bootstrapsettings.cpp', 'void BootstrapSettings::loadSettings()\n{', 'bool BootstrapSettings::saveSettings()\n{')
gba = cut(R / 'universal/include/settings/gbarunner2settings.inc', 'void GBAR2Settings::loadSettings()\n{', 'void GBAR2Settings::saveSettings()\n{')
SPY = r'''
#include <cstdio>
FILE *spy_fopen(const char *, const char *);
int spy_ferror(FILE *);
#define fopen spy_fopen
#define ferror spy_ferror
'''
SRC = r'''
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "common/inifile.h"
#include "common/homeSettingsStore.h"
#include "common/startedByHome.h"
#include "navRecent.h"
// The card: reads of this file fail, on opening or in the middle.
static std::string noOpen, noRead; static FILE *torn = nullptr;
FILE *spy_fopen(const char *p, const char *m) {
    if (m[0] == 'r' && !noOpen.empty() && noOpen == p) { errno = EIO; return nullptr; }
    FILE *f = std::fopen(p, m); if (f && !noRead.empty() && noRead == p) torn = f; return f;
}
int spy_ferror(FILE *f) { if (f == torn) { torn = nullptr; return 1; } return std::ferror(f); }
static void healthy() { noOpen.clear(); noRead.clear(); torn = nullptr; }
static std::string slurp(const std::string &p) { std::string s; FILE *f = std::fopen(p.c_str(), "rb"); if (!f) return "(none)"; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); std::fclose(f); return s; }
static void put(const std::string &p, const std::string &s) { FILE *f = std::fopen(p.c_str(), "wb"); fwrite(s.data(), 1, s.size(), f); std::fclose(f); }
static int bad = 0; static void is(bool ok, const char *what) { bad += !ok; printf("%s: %s\n", ok ? "PASS" : "FAIL", what); }

#define HG_GUEST_SKIP()
#define HG_UNWRITTEN_SKIP()
#define HG_UNWRITTEN_RETURN(v)
#define HG_WRITE_VALUE(e, v) (e)
#define HG_IF_WRITES(stmt) stmt
#define COLD_PAGE_CODE(x)
#define CURPOS 0
#define KEY_L 512
#define KEY_DOWN 128
#define KEY_SELECT 4
struct TWLSettings { enum { ENdsBootstrap = 1, EDSiRetail = 0, EThemeDSi = 0 }; int groupBy = -1; typedef int TSoundFreq; typedef int TConsoleModel; typedef int TSaveRelocation;
    std::string romfolder[2] = {"sd:/roms", ""}; int secondaryDevice = 0, ignoreBlacklists = 0, consoleModel = 0, fcGameLoader = 1, macroMode = 0, sleepMode = 1, soundFreq = 0, theme = EThemeDSi; bool unread = false; };
static TWLSettings &ms() { static TWLSettings t; return t; }
struct Sys { bool isRunFromSD() { return true; } bool dsiWramAccess() { return true; } bool dsiWramMirrored() { return false; } bool arm7SCFGLocked() { return false; } };
static Sys &sys() { static Sys s; return s; }
static bool dsiFeatures() { return true; } static bool isDSiMode() { return true; } static bool sdFound() { return true; } static bool flashcardFound() { return false; }
struct Bs { std::vector<StartedByHome> startedByHome; }; static Bs &bs() { static Bs b; return b; }   // the games that Home started itself
#define HG_GUEST_VALUE(menu, home) (menu)
static uint32_t noteSeen; static std::string goneInHome;       // what was chosen in Home: homeNotes.h, home_notes_test
namespace HomeNotes { static uint32_t overLibrary(uint32_t seen, int &, int &, int &, std::vector<std::string> &gone) { if (goneInHome.empty()) return seen; gone.push_back(goneInHome); return 5; } }
static void navLogNote(const char *) {} static void navTransitionForget(bool) {} static bool navLibraryEnabled() { return true; }
namespace NavGames { static int letter() { return -1; } static std::string key() { return {}; } }
static void navHistoryRemember(const std::string &, const std::string &, int) {} static void navHistorySave(bool) {}

// ---- the Recent list
namespace list {
CIniFile library; bool loaded = false, recent = false, dirty = false, noRoom = false, unread = false, browseAll = false; std::string storePath; constexpr int limit = NavRecent::Limit;
struct { void invalidate() {} } recentSnapshot; using NavRecent::validPath; std::string browseKey() { return "FOLDER_SD"; }
#define chdir(p) 0
#define getcwd(b, n) strcpy(b, "sd:/roms")
''' + library + r'''
#undef chdir
#undef getcwd
static void menuStarts() { library = CIniFile(); loaded = recent = dirty = noRoom = unread = false; storePath.clear(); navLibraryForLaunch("sd:/roms"); }
static const std::string File = "sd:/_nds/TWiLightMenu/nav-library.ini";
static std::string of(std::vector<const char *> games) { std::string s = "[RECENT]\r\n"; int i = 0; for (auto g : games) s += std::to_string(i++) + "=sd:/roms/" + g + ".nds\r\n"; return s + "\r\n[BROWSE]\r\nFOLDER_SD=sd:/roms/old\r\n"; }
static bool shows(std::vector<const char *> games) { const auto p = storedPaths(); for (size_t i = 0; i < p.size(); ++i) if (p[i] != (i < games.size() ? "sd:/roms/" + std::string(games[i]) + ".nds" : "")) return false; return true; }
static void test() {
    const std::string full = of({"a", "b", "c", "d"}), before = of({"b", "c", "d"}), Bak = File + ".bak", Tmp = File + ".tmp";
    for (int way = 0; way < 2; ++way) for (int bak = 0; bak < 2; ++bak) {
        std::string &fault = way ? noRead : noOpen; char what[160]; const char *how = way ? "breaks off in the middle" : "does not open", *with = bak ? "with a .bak" : "no .bak";
        auto named = [&](const char *t) { snprintf(what, sizeof(what), "Recent, %s, %s: %s", how, with, t); return what; };
        healthy(); remove(Bak.c_str()); remove(Tmp.c_str()); put(File, full); if (bak) put(Bak, before);
        fault = File; menuStarts(); healthy();          // one bad moment at the start; the card is well again when the game is started
        is(bak ? shows({"b", "c", "d"}) : way ? shows({"a", "b", "c", "d"}) : shows({}), named("what is shown"));
        navLibraryRecordLaunch("new.nds");
        is(slurp(File) == full && slurp(Bak) == (bak ? before : "(none)") && slurp(Tmp) == "(none)", named("starting a game leaves the list on the card as it was"));
        is(navLibraryPending() && !navLibraryNoRoom(), named("the change still counts as not saved, and not as a full card"));
        navLibraryReload(); navLibraryRecordLaunch("new.nds");
        is(shows({"new", "a", "b", "c", "d"}) && slurp(File).find("4 = sd:/roms/d.nds") != std::string::npos && !navLibraryPending(), named("read again, the list is whole and is saved"));
    }
    healthy(); remove(Bak.c_str()); remove(Tmp.c_str()); put(File, full); menuStarts(); noOpen = File; navLibraryReload(); healthy(); navLibraryRecordLaunch("new.nds");
    is(slurp(File) == full, "Recent, unreadable when it is read again after a file was moved: left as it was");
    remove(File.c_str()); menuStarts(); navLibraryRecordLaunch("new.nds");
    is(shows({"new"}) && slurp(File).find("0 = sd:/roms/new.nds") != std::string::npos, "Recent, a new card without a list: it is made");
    remove(File.c_str()); put(Bak, before); noOpen = Bak; menuStarts(); healthy(); navLibraryRecordLaunch("new.nds");
    is(slurp(File) == "(none)" && slurp(Bak) == before, "Recent, only the .bak is there and it does not open: left as it was");
    remove(File.c_str()); put(Bak, before); menuStarts(); navLibraryRecordLaunch("new.nds");
    is(shows({"new", "b", "c", "d"}) && slurp(File).find("3 = sd:/roms/d.nds") != std::string::npos, "Recent, power cut between the two renames: the .bak goes on");
    remove(Bak.c_str()); put(File, full); bs().startedByHome = {{"sd:/roms/c.nds", 1}}; menuStarts();
    is(shows({"c", "a", "b", "d"}) && navLibraryPending(), "Recent, Home had started a game itself: the menu's next start has it first");
    // Home starts x, y, x and d, one after another; each start writes the loader's file as homeStartTextPiece does.
    CIniFile ini; ini.SetString("NDS-BOOTSTRAP", "NDS_PATH", "sd:/roms/a.nds");
    for (const char *g : {"x", "y", "x", "d"}) {
        const auto were = HomeStarted::read(ini); ini.SetString("NDS-BOOTSTRAP", "NDS_PATH", std::string("sd:/roms/") + g + ".nds");
        ini.SetInt("NDS-BOOTSTRAP", "STARTED_BY_HOME", 1); HomeStarted::write(ini, were);
    }
    put("sd:/ini", ini.Text()); CIniFile back; back.LoadIniFile("sd:/ini"); bs().startedByHome = HomeStarted::read(back);
    const auto &g = bs().startedByHome;
    is(g.size() == 3 && g[0].path == "sd:/roms/d.nds" && g[0].times == 1 && g[1].path == "sd:/roms/x.nds" && g[1].times == 2 && g[2].path == "sd:/roms/y.nds" && g[2].times == 1, "started by Home: four starts, the last one first, the game started twice counts twice");
    menuStarts(); is(shows({"d", "x", "y", "a", "b", "c"}), "Recent, Home had started several games: all of them, in their order");
    library = CIniFile(); loaded = false; navLibraryCatchUp(); bs().startedByHome.clear();
    const auto line = [&](int i, const char *n) { return slurp(File).find(std::to_string(i) + " = sd:/roms/" + n + ".nds") != std::string::npos; };
    is(line(0, "d") && line(1, "x") && line(2, "y") && line(3, "a") && !navLibraryPending(), "Recent, Home had started several games: on the card before the loader's file forgets them");
    menuStarts(); is(shows({"d", "x", "y", "a", "b", "c"}), "Recent, and the menu then opens on that list");
    put(File, full); remove(Bak.c_str()); bs().startedByHome = {{"sd:/roms/c.nds", 1}}; library = CIniFile(); loaded = dirty = unread = false; noOpen = File; navLibraryCatchUp(); healthy();
    is(slurp(File) == full && navLibraryPending(), "Recent, Home had started a game and the list does not open: left as it was, and still to be saved"); put(File, full); remove(Bak.c_str());
    back.SetInt("NDS-BOOTSTRAP", "STARTED_BY_HOME", 0); HomeStarted::write(back, {}); is(HomeStarted::read(back).empty() && back.Text().find("sd:/roms/x") == std::string::npos, "started by Home: noted once, the list is empty");
    back.SetString("NDS-BOOTSTRAP", "NDS_PATH", "sd:/roms/z.nds"); back.SetInt("NDS-BOOTSTRAP", "STARTED_BY_HOME", 1); is(HomeStarted::read(back).size() == 1, "started by Home: the next one begins a new list");
    bs().startedByHome.clear(); menuStarts(); is(shows({"a", "b", "c", "d"}), "Recent, an ordinary start: as it was");
    put(File, full); goneInHome = "sd:/roms/b.nds"; menuStarts();
    is(shows({"a", "c", "d"}) && navLibraryPending(), "Recent, a game was removed in Home: gone, and still to be saved");
    navLibrarySave(); goneInHome.clear(); menuStarts();
    is(shows({"a", "c", "d"}) && !navLibraryPending() && slurp(File).find("HOME_NOTE = 5") != std::string::npos, "Recent, and it stays gone, with the note's number");
}
}

// ---- a game's own options
char pergamefilepath[256]; static bool isHomebrew[1], isModernHomebrew[1], isDSiWare[1]; static int unitCode[1]; static char gameTid[1][5] = {"ABCE"};
static const char colorLutBlacklist[][4] = {"ZZZ"}, twlClockExcludeList[][4] = {"ZZZ"}, cardReadDMAExcludeList[][4] = {"ZZZ"}, asyncReadExcludeList[][4] = {"ZZZ"};
static bool blacklisted_colorLut, blacklisted_boostCpu, blacklisted_cardReadDma, blacklisted_asyncCardRead;
static int perGameSettings_directBoot, perGameSettings_dsiMode, perGameSettings_dsPhatColors, perGameSettings_language, perGameSettings_region, perGameSettings_saveNo, perGameSettings_ramDiskNo, perGameSettings_boostCpu,
    perGameSettings_boostVram, perGameSettings_cardReadDMA, perGameSettings_asyncCardRead, perGameSettings_bootstrapFile, perGameSettings_wideScreen, perGameSettings_dsiwareBooter, perGameSettings_useBootstrap,
    perGameSettings_fcGameLoader, perGameSettings_fcGameLoaderCheat, perGameSettings_saveRelocation, perGameSettings_remappedKeys[12];
''' + game + r'''
static void options(const std::string card) {      // sd: the settings store looks at these paths too; fat: a flashcard, it does not
    ms().secondaryDevice = card == "fat:"; printf("a game's options on %s\n", card.c_str());
    const std::string file = card + "/_nds/TWiLightMenu/gamesettings/g.nds.ini", was = "[GAMESETTINGS]\r\nSAVE_NUMBER=2\r\nLANGUAGE=1\r\nNO_SHOW_AP_MSG=1\r\n";
    // The options page as it is: an error at the read shows "could not be loaded", A reads again, only B leaves (home_settings_page_test.py).
    healthy(); put(file, was); noOpen = file; loadPerGameSettings("g.nds"); healthy();
    const bool told = homeSettingsError()[0] != 0; is(told, "a game's options, the file does not open: the page is told, and offers to read again");
    if (!told) { perGameSettings_boostCpu = 1; savePerGameSettings("g.nds"); }      // else the page shows the defaults: one is changed, Back
    is(slurp(file) == was, "a game's options, the file does not open: the number of its save stays 2");
    loadPerGameSettings("g.nds"); is(!homeSettingsError()[0] && perGameSettings_saveNo == 2, "a game's options, read again: they are there");
    noRead = file; loadPerGameSettings("g.nds"); healthy(); is(homeSettingsError()[0] != 0, "a game's options, the read breaks off: the page is told");
    loadPerGameSettings("g.nds"); perGameSettings_boostCpu = 1; noOpen = file; const bool saved = savePerGameSettings("g.nds"); healthy();
    is(!saved && homeSettingsError()[0] && slurp(file) == was, "a game's options, the file does not open at Back: not saved, and said");
    is(savePerGameSettings("g.nds") && slurp(file).find("SAVE_NUMBER=2") != std::string::npos && slurp(file).find("NO_SHOW_AP_MSG=1") != std::string::npos && slurp(file).find("BOOST_CPU = 1") != std::string::npos, "a game's options, Back once more: saved with all the rest");
    remove(file.c_str()); loadPerGameSettings("g.nds"); is(!homeSettingsError()[0] && savePerGameSettings("g.nds"), "a game's options, a game without a file: no error, and one is made");
}

// ---- the loader's settings, and GBARunner2's
#define BOOTSTRAP_INI_FC "fat:/b.ini"
#define GBARUNNER2_INI "sd:/_nds/g2.ini"
static const char *bootstrapinipath = "sd:/_nds/nds-bootstrap.ini";
static char *itoa(int v, char *s, int) { sprintf(s, "%x", v); return s; }
struct BootstrapSettings { int playedBefore = -1; int b4dsMode = 0; bool debug = false, logging = false; int romreadled = 0, dmaromreadled = -1; bool preciseVolumeControl = false; int soundFreq = 0; bool sdNand = false; int consoleModel = 0, bootstrapHotkey = 0x284, screenSwapHotkey = 0x740, saveRelocation = 1; bool unread = false; std::vector<StartedByHome> startedByHome; void loadSettings(); bool saveSettings(); };
struct GBAR2Settings { bool useBottomScreen = false, bottomScreenPrefered = false, frame = true, centerMask = true, gbaColors = false, mainMemICache = true, wramICache = true, skipIntro = false, unread = false; void loadSettings(); void saveSettings(); };
''' + boot + gba + r'''
template <class T> static void settings(const char *file, const std::string &was, const std::string &own, const char *name) {
    char what[120]; healthy(); put(file, was);
    { T s; noOpen = file; s.loadSettings(); healthy(); s.saveSettings(); snprintf(what, sizeof(what), "%s, the file does not open: the defaults are not saved over it", name); is(slurp(file) == was, what);
      s.loadSettings(); s.saveSettings(); snprintf(what, sizeof(what), "%s, read again: saved, and the player's own stay", name); is(slurp(file) != was && slurp(file).find(own) != std::string::npos, what); }
    remove(file); T s; s.loadSettings(); s.saveSettings(); snprintf(what, sizeof(what), "%s, no file: one is made", name); is(slurp(file) != "(none)", what); remove(file);
}
int main() {
    list::test(); options("sd:"); options("fat:");
    settings<BootstrapSettings>("sd:/_nds/nds-bootstrap.ini", "[NDS-BOOTSTRAP]\r\nHOTKEY=123\r\nLOGGING=1\r\n", "HOTKEY=123", "the loader's settings");
    settings<GBAR2Settings>(GBARUNNER2_INI, "[emulation]\nskipIntro=true\n", "skipIntro=true", "GBARunner2's settings");
    return bad != 0;
}
'''
wires = {   # one read, one save, and the first says whether the second may: what is not run here
    'the list is read in one place': (A / 'navLibrary.cpp').read_text().count('library.LoadIniFile(') == 2,
    "the menu's settings": 'unread = settingsini.Unread();' in (U / 'source/common/twlmenusettings.cpp').read_text() and re.search(r'bool TWLSettings::saveSettings\(\)\s*\{\s*if \(unread\) return false;', (U / 'source/common/twlmenusettings.cpp').read_text()),
    'the places have one file and one read': (A / 'navHistory.cpp').read_text().count('history.LoadIniFile(') == 1 and 'history = ' not in (A / 'navHistory.cpp').read_text(),
}
def build(d, src, name, show):
    (d / (name + '.cpp')).write_text(src)
    subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-I', str(A), '-I', str(U / 'include'), '-isystem', str(d / 'shim'), '-o', str(d / name), str(d / (name + '.cpp')), *map(str, d.glob('*.o'))], check=True)
    home = d / (name + '.card')
    for card in ('sd:', 'fat:'): (home / card / '_nds/TWiLightMenu/gamesettings').mkdir(parents=True)
    r = subprocess.run([str(d / name)], cwd=home, capture_output=True, text=True)
    if show: print(r.stdout, end='')
    return r.returncode, r.stdout
failed = 0
with tempfile.TemporaryDirectory() as t:
    d = Path(t); (d / 'shim').mkdir(); (d / 'shim/malloc.h').write_text('#include <stdlib.h>\n'); (d / 'spy.h').write_text(SPY)
    for s, extra in (('inifile.cpp', ['-include', str(d / 'spy.h')]), ('stringtool.cpp', ['-Dvasiprintf=vasprintf']), ('homeSettingsStore.cpp', [])):
        subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-c', *extra, '-I', str(U / 'include'), '-I', str(U / 'home_guest/include'), '-isystem', str(d / 'shim'), str(U / 'source/common' / s), '-o', str(d / (s + '.o'))], check=True)
    failed |= build(d, SRC, 'test', True)[0]
    for name, ok in wires.items():
        print(('PASS' if ok else 'FAIL') + ': wiring: ' + name); failed |= not ok
    for i, (name, old, new, says) in enumerate((
        ('the .bak says whether the list was read', '    unread = library.Unread();\n', '', 'leaves the list on the card as it was'),
        ('the error of the read before stays', '\thomeSettingsAnew();\n\tCIniFile pergameini( pergamefilepath );\n\tif (pergameini.Unread()) homeSettingsUnread();', '\tCIniFile pergameini( pergamefilepath );\n\tif (pergameini.Unread()) homeSettingsUnread();', 'read again: they are there'),
        ('the list is saved all the same', '    if (unread) { noRoom = false; return; }\n', '', 'leaves the list on the card as it was'),
        ('the options page is not told', 'if (pergameini.Unread()) homeSettingsUnread();', '', 'the number of its save stays 2'),
        ('Back does not look', 'if (pergameini.Unread()) { homeSettingsUnread(); return false; }', '', 'the file does not open at Back'),
        ("the loader's defaults are saved", '\tunread = bootstrapini.Unread();\n', '', "the loader's settings, the file does not open"),
        ("GBARunner2's defaults are saved", '\tunread = gbarunner2ini.Unread();\n', '', "GBARunner2's settings, the file does not open"))):
        if SRC.count(old) != 1: print('FAIL: control, not there once: ' + name); failed = 1; continue
        code, out = build(d, SRC.replace(old, new), 'control%d' % i, False)
        caught = code and any(l.startswith('FAIL') and says in l for l in out.splitlines()); failed |= not caught
        print(('PASS' if caught else 'FAIL') + ': control caught: ' + name)
print('RESULT:', 'FAIL' if failed else 'PASS'); sys.exit(1 if failed else 0)
