#!/usr/bin/env python3
"""A game whose own options could not be read never starts on save 1 without a word.

loadPerGameSettings() gives the defaults then, and the number of the save with them. The options page says so
(unread_files_test.py); a start did not: it went on with save 1, and the player's own save looked gone. Run here on a card whose
reads fail, with the real CIniFile and homeSettingsStore.cpp: the menu's two starts (a game, DSiWare), the cheats in the middle
of one, the start by itself after switching on and the way back of a flashcard's save (title), each cut out of its file."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; A = R / 'romsel_dsimenutheme/arm9/source'; T = R / 'title/arm9/source'; U = R / 'universal'
menu, title = (A / 'main.cpp').read_text(), (T / 'main.cpp').read_text()
def fn(text, head, must=True):
    m = re.findall(r'^(?:__attribute__\(\(noinline\)\) )?(?:static )?(?:bool|void|int|unsigned) ' + head + r' ?\([^\n]*\{\n.*?^}\n', text, re.M | re.S)
    if must and len(m) != 1: sys.exit('FAIL: not once: ' + head)
    return max(m, key=len) if m else ''
def between(text, after, start, end):
    a = text.index(after); a = text.index(start, a); a = text.rindex('\n', 0, a) + 1; return text[a:text.index(end, a)]
load = [fn((A / 'perGameSettings.cpp').read_text(), 'loadPerGameSettings'), fn((T / 'common/pergamesettings.cpp').read_text(), 'loadPerGameSettings')]
asks = re.findall(r'^static bool (?:colourMemory)\(\) \{ return sys\(\).*\}$', (A / 'perGameSettings.cpp').read_text(), re.M)   # what the rows ask of the console, as the menu does
if len(asks) != 1: sys.exit('FAIL: the menu asks for the colour memory in another way')
load[0] = asks[0] + '\n' + load[0]
def variables(*texts): return 'static int ' + ', '.join(sorted(set(re.findall(r'\bperGameSettings_(?!remappedKeys)\w+', ' '.join(texts))) | {'perGameSettings_saveNo'})) + ', perGameSettings_remappedKeys[12];\n'
page = '\n'.join(fn(menu, f, False) for f in ('refusedSheetOpens', 'refusedSheetCloses', 'optionsReadOrAccepted', 'startRefused'))
nds = between(menu, '// Launch .nds directly or via nds-bootstrap', 'loadPerGameSettings(filename);', 'const char *const heldBy')
ware = between(menu, '// Launch DSiWare .nds via Unlaunch', 'loadPerGameSettings(filename);', 'std::string typeToReplace')
itself = between(title, 'if (!runTempDSiWare && ms().launchType[ms().previousUsedDevice] == Launch::ESDFlashcardLaunch) {', 'loadPerGameSettings(filename)', 'bool dsiBinariesFound')
back = between(title, '// Move .sav back to "saves" folder', 'loadPerGameSettings(filename)', '\t  }} else if')
SRC = r'''
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include "common/inifile.h"
#include "common/homeSettingsStore.h"
#include "common/saveFile.h"
#include "common/savesFolder.h"
static std::string noOpen; static int after = 0;      // reads of this file fail; `after` that many good ones
FILE *spy_fopen(const char *p, const char *m) { if (m[0] == 'r' && !noOpen.empty() && noOpen == p && after-- <= 0) { errno = EIO; return nullptr; } return std::fopen(p, m); }
int spy_ferror(FILE *f) { return std::ferror(f); }
static void put(const std::string &p, const std::string &s) { FILE *f = std::fopen(p.c_str(), "wb"); fwrite(s.data(), 1, s.size(), f); std::fclose(f); }
static std::string slurp(const std::string &p) { std::string s; FILE *f = std::fopen(p.c_str(), "rb"); if (!f) return "(none)"; int c; while ((c = getc(f)) != EOF) s += (char)c; std::fclose(f); return s; }
static int bad = 0; static void is(bool ok, const char *what) { bad += !ok; printf("%s: %s\n", ok ? "PASS" : "FAIL", what); }
#define HOME_SETTINGS_TEST 1
#define KEY_L 512
#define KEY_DOWN 128
#define KEY_SELECT 4
struct TWLSettings { enum { ENdsBootstrap = 1, EThemeSaturn = 4, EThemeHBL = 5, ETWLMFolder = 1, EGamesFolder = 2 };
    int theme = 0, secondaryDevice = 0, previousUsedDevice = 0, ignoreBlacklists = 0, fcGameLoader = 1, saveLocation = 0; };
static TWLSettings &ms() { static TWLSettings t; return t; }
struct Sys { bool isRunFromSD() { return true; } bool dsiWramAccess() { return true; } bool dsiWramMirrored() { return false; } }; static Sys &sys() { static Sys s; return s; }
static bool dsiFeatures() { return true; }
static void navLogNote(const char *) {} static void logPrint(const char *, ...) {}
static std::string replaceAll(std::string s, const std::string &a, const std::string &b) { for (size_t i = 0; (i = s.find(a, i)) != std::string::npos; i += b.size()) s.replace(i, a.size(), b); return s; }
static void RemoveTrailingSlashes(std::string &p) { while (!p.empty() && p.back() == '/') p.pop_back(); }
static bool extension(const std::string_view, const std::vector<std::string_view>) { return true; }

namespace theMenu {
#define CURPOS 0
static char pergamefilepath[256]; static bool isHomebrew[1], isModernHomebrew[1]; static char gameTid[1][5] = {"ABCE"}; static int romVersion[1];
static const char colorLutBlacklist[][4] = {"ZZZ"}, twlClockExcludeList[][4] = {"ZZZ"}, cardReadDMAExcludeList[][4] = {"ZZZ"}, asyncReadExcludeList[][4] = {"ZZZ"};
static bool blacklisted_colorLut, blacklisted_boostCpu, blacklisted_cardReadDma, blacklisted_asyncCardRead;
''' + variables(load[0]) + load[0] + r'''
// The screen and the pad. A key counts only once the page said that it is there (navShortcutTable.h FPromptShown); B always.
static std::string words; static char key; static int fade, early, wentBack; static bool fadeType, fadeSpeed, whiteScreen, displayGameIcons;
static void swiWaitForVBlank() { fade = fadeType ? (fade < 10 ? fade + 1 : 10) : (fade > 0 ? fade - 1 : 0); } static bool screenFadedOut() { return fade == 0; } static bool screenFadedIn() { return fade == 10; }
static void homePaperEnd() {} static void launchCardOver() {} static void gameOverviewLeft() {} static void checkSdEject() {} static void clearText() { words.clear(); } static void updateText(bool) {}
static void printLarge(bool, int, int, const char *s) { words += std::string(s) + "\n"; } static void printSmall(bool, int, int, const char *s) { words += std::string(s) + "\n"; }
struct Both { void clearTopScreen() {} void reloadPhotoBuffer() {} void reloadSfxData() {} }; static Both &tex() { static Both b; return b; } static Both &snd() { return tex(); }
namespace NavArb { enum { CtxDialog, ActDialogOk = 1, ActDialogCancel }; }
struct NavDialogInput { bool there = false; NavDialogInput(int) {} void shown() { there = true; early += fade != 10; } unsigned take() { return key == 'B' ? NavArb::ActDialogCancel : key == 'A' && there ? NavArb::ActDialogOk : 0; } };
static void launchRefusedBackToMenu() { ++wentBack; }
static void unlaunchRomBoot(const char *p) { throw std::string(p); }
static unsigned char startSaid; enum { StartSaidOptions = 1 };
''' + page + r'''
static int game(std::string filename, bool straightOn) { for (int once = 0; once < 1; ++once) {
''' + nds + r'''
    return perGameSettings_saveNo; } return -1; }
static int dsiWare(std::string filename) { for (int once = 0; once < 1; ++once) {
''' + ware + r'''
    return perGameSettings_saveNo; } return -1; }
struct CheatCodelist { bool romData(std::string, unsigned &, unsigned &) { return true; } bool searchCheatData(FILE *, unsigned, unsigned, long &, size_t &) { return true; } bool parseFound(FILE *, long, size_t, bool) { return true; } unsigned writeCheatsToFile(const char *) { return 0; } };
typedef unsigned u32; static long getFileSize(const char *) { return 0; }
#define mkdir(a, b) 0
''' + fn(menu, 'makeCheatData') + r'''
#undef mkdir
}
namespace theTitle {
static char pergamefilepath[256];
''' + variables(load[1], itself, back) + load[1].replace('dsiFeatures()', 'true') + r'''
static std::string getSavExtension() { return perGameSettings_saveNo ? ".sav" + std::to_string(perGameSettings_saveNo) : ".sav"; }
static int started; static std::string saveToDelete; static SaveFile::Made saveBack = SaveFile::Made::Whole;
static void fcopy(const char *a, const char *b) { put(b, slurp(a)); }
static void byItself(std::string filename) { started = -1;
''' + itself + r'''
    started = perGameSettings_saveNo; }
static void wayBack(std::string romPath, std::string filename) {
''' + back + r'''
}
}
int main() {
    const std::string file = "sd:/_nds/TWiLightMenu/gamesettings/g.nds.ini", was = "[GAMESETTINGS]\r\nSAVE_NUMBER=2\r\nWIDESCREEN=1\r\n"; put(file, was);
    using namespace theMenu;
    for (int kind = 0; kind < 2; ++kind) {
        char what[160]; auto named = [&](const char *s) { snprintf(what, sizeof(what), "%s: %s", kind ? "DSiWare" : "a game", s); return what; };
        auto start = [&](char k) { key = k; words.clear(); early = wentBack = 0; fade = 0; fadeType = false; return kind ? dsiWare("g.nds") : game("g.nds", false); };
        noOpen.clear(); is(start('B') == 2 && words.empty(), named("options that are there: it starts with save 2, without a page"));
        noOpen = file; int s = start('B'); is(s == -1, named("options that cannot be read: not started on another save by itself"));
        is(words.find("Couldn't load") != std::string::npos && words.find("save") != std::string::npos, named("it is said, and that it is about the save"));
        is(s == -1 && wentBack == 1, named("B goes back to the menu"));
        s = start('A'); is(s == 0 && !words.empty() && !early, named("A, once the page can be read, starts it all the same: a damaged settings file does not shut every game"));
        startSaid = StartSaidOptions; is(start('B') == 0 && words.empty(), named("the row has asked already: it starts, and nothing is asked twice")); startSaid = 0;
        noOpen.clear(); is(start('B') == 2 && words.empty(), named("tried again on a card that is well: it starts with save 2, without a page"));
        remove(file.c_str()); is(start('B') == 0 && words.empty(), named("a game that has no options of its own: it starts, without a page")); put(file, was);
    }
    noOpen = file; std::string booted; try { game("g.nds", true); } catch (std::string p) { booted = p; }
    is(booted.find("dsimenu.srldr") != std::string::npos && words.empty(), "straight on from Home, no menu there to ask: the menu starts"); noOpen.clear();
    put("sd:/_nds/TWiLightMenu/extras/usrcheat.dat", "x"); loadPerGameSettings("g.nds"); noOpen = file; { CheatCodelist codes; makeCheatData(codes, "sd:/roms/g.nds", false); } noOpen.clear();
    is(perGameSettings_saveNo == 2 && perGameSettings_wideScreen == 1, "the cheats, in the middle of a start: its options stay what was read");
    noOpen = file; theTitle::byItself("g.nds"); is(theTitle::started == -1, "by itself after switching on, options that cannot be read: not started, the menu opens"); noOpen.clear();
    theTitle::byItself("g.nds"); is(theTitle::started == 2, "by itself after switching on: with save 2");
    // A flashcard's own program plays g.sav beside the game; on the way back it is save 2 again, never save 1.
    ms().secondaryDevice = ms().previousUsedDevice = 1; ms().saveLocation = TWLSettings::ETWLMFolder; const std::string options = "fat:/_nds/TWiLightMenu/gamesettings/g.nds.ini", saves = "sd:/_nds/TWiLightMenu/saves/g.sav"; put(options, was);
    put("fat:/roms/g.sav", "played"); put(saves, "one"); put(saves + "2", "two"); noOpen = options; theTitle::wayBack("fat:/roms/g.nds", "g.nds"); noOpen.clear();
    is(slurp(saves) == "one" && slurp("fat:/roms/g.sav") == "played" && theTitle::saveToDelete.empty(), "a flashcard's save on its way back, options that cannot be read: save 1 is not written over");
    theTitle::wayBack("fat:/roms/g.nds", "g.nds"); is(slurp(saves) == "one" && slurp(saves + "2") == "played", "a flashcard's save on its way back: it is save 2 again");
    return bad != 0;
}
'''
failed = 0
def say(ok, what):
    global failed
    failed |= not ok; print(('PASS: ' if ok else 'FAIL: ') + what)
def build(d, src, name):
    (d / (name + '.cpp')).write_text(src); r = subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-I', str(U / 'include'), '-isystem', str(d / 'shim'), '-o', str(d / name), str(d / (name + '.cpp')), *map(str, sorted(d.glob('*.o')))], capture_output=True, text=True)
    if r.returncode: sys.exit('FAIL: does not compile: ' + name + '\n' + r.stderr[:3000])
    for p in ('sd:/_nds/TWiLightMenu/gamesettings', 'sd:/_nds/TWiLightMenu/extras', 'sd:/_nds/TWiLightMenu/saves', 'fat:/_nds/TWiLightMenu/gamesettings', 'fat:/roms'): (d / (name + '.card') / p).mkdir(parents=True)
    r = subprocess.run([str(d / name)], cwd=d / (name + '.card'), capture_output=True, text=True, timeout=30); return r.returncode, r.stdout
with tempfile.TemporaryDirectory() as t:
    d = Path(t); (d / 'shim').mkdir(); (d / 'shim/malloc.h').write_text('#include <stdlib.h>\n'); (d / 'spy.h').write_text('#include <cstdio>\nFILE *spy_fopen(const char *, const char *);\nint spy_ferror(FILE *);\n#define fopen spy_fopen\n#define ferror spy_ferror\n')
    for s, extra in (('inifile.cpp', ['-include', str(d / 'spy.h')]), ('stringtool.cpp', ['-Dvasiprintf=vasprintf']), ('homeSettingsStore.cpp', [])):
        subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-c', *extra, '-I', str(U / 'include'), '-I', str(U / 'home_guest/include'), '-isystem', str(d / 'shim'), str(U / 'source/common' / s), '-o', str(d / (s + '.o'))], check=True)
    code, out = build(d, SRC, 'test'); print(out, end=''); failed |= code != 0
    # What is not run: every other place that reads a game's options for a start asks too.
    browser, switch = (A / 'fileBrowse.cpp').read_text(), (A / 'homeSwitch.cpp').read_text()
    say(re.search(r'loadPerGameSettings\(filename\);\n\tif \(dsGame && !optionsReadOrAccepted\(\)\) menuFromTheStart\(\);', fn(menu, 'loadGameOnFlashcard')) is not None, "wiring: a flashcard's own program")
    say(browser.count('loadPerGameSettings(filename);') == browser.count('if (!optionsReadOrAccepted()) menuAgain();') == 1, 'wiring: the internet browser')
    ask = browser[browser.index('auto prepareGameLaunch = '):]; ask = ask[:ask.index('if (proceedToLaunch && hasAP) if (const int said')]
    say(0 < ask.find('startSaid = 0;') < ask.find('loadPerGameSettings(') < ask.find('optionsUnread = bnrRomType[CURPOS] == 0 && homeSettingsError()[0];') < ask.find('pageShow(pageSay(Say::NoOptions)') and 'startSaid |= StartSaidOptions; proceedToLaunch = said;' in ask, 'wiring: the row asks first, anew for every start')
    say(re.search(r'loadPerGameSettings\(name\);\n\t\tif \(homeSettingsError\(\)\[0\]\) why = "options";', switch) is not None, "wiring: Home's Switch goes through the menu")
    say(not re.search(r'^\s*loadPerGameSettings\(', title, re.M) and title.count('loadPerGameSettings(filename)') == 7, 'wiring: title looks at the answer at all seven places')
    for i, (name, old, new, says) in enumerate((
        ('a damaged settings file shuts every game', 'return refusedSheetCloses(true);', 'refusedSheetCloses(true); return false;', 'starts it all the same'),
        ('A counts before the page is seen', 'while (!screenFadedIn()) swiWaitForVBlank();', '', 'A, once the page can be read'),
        ('the menu does not look', 'if (!homeSettingsError()[0] || startSaid & StartSaidOptions) return true;', 'return true;', 'not started on another save'))):
        if SRC.count(old) != 1: say(False, 'control, not there once: ' + name); continue
        c, o = build(d, SRC.replace(old, new), 'control%d' % i); say(c and any(l.startswith('FAIL') and says in l for l in o.splitlines()), 'control caught: ' + name)
print('RESULT:', 'FAIL' if failed else 'PASS'); sys.exit(1 if failed else 0)
