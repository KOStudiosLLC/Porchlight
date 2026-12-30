#!/usr/bin/env python3
"""Settings that went, the reset, and the list of what was played.

1  "Reset settings" leaves the place of the saves alone: read from another place, every game would start as new. All else is as Setup
   leaves a new card: its five lines, so no page for language and region and none of the old pictures at the next start.
2  Each setting without a line while Porchlight is on: a card with the old value is like a new one here, and the words stay in
   the file for the other looks. B4DS_MODE is put right in the loader's own file, which the loader reads itself.
3  The lists behind "Recently played" and "Most played" are left alone after a start that did not get to its end.
Run here on a card folder with the real twlmenusettings.cpp, bootstrapsettings.cpp, inifile.cpp and playedMark.h; then with each
rule taken out: that must be caught. The start program is built from universal_original, with a settings reader of its own: the same
there, but for the loader's file. The start by boot.nds has its own: start_direct_test.py, start_menu_missing_test.py."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
T = Path(__file__).resolve().parent; R = T.parents[1]; U = R / 'universal'; A = R / 'romsel_dsimenutheme/arm9/source'
STUBS = {
 'malloc.h': '#include <stdlib.h>\n',
 'nds.h': '#pragma once\n#include <cstdint>\n#include <cstring>\n#include <cstdlib>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int64_t s64;\n'
          'enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048 };\n'
          'struct Personal { int language; }; extern Personal *PersonalData; static inline bool isDSiMode() { return true; }\n'
          'static inline char *itoa(int v, char *s, int) { snprintf(s, 8, "%x", v); return s; }\n',
 'nds/arm9/dldi.h': '#pragma once\nstruct Dldi { struct { unsigned features; } disc, ioInterface; char iface_name[16], friendlyName[48]; }; extern Dldi *io_dldi_data;\n'
                    '#define FEATURE_SLOT_NDS 1\n#define FEATURE_SLOT_GBA 2\n',
 'fat.h': '#pragma once\n#include <unistd.h>\nstatic inline int FAT_getAttr(const char *) { return 0; }\nstatic inline int FAT_setAttr(const char *, int) { return 0; }\n',
 'myDSiMode.h': '#pragma once\nstatic inline bool dsiFeatures() { return true; }\n',
 'common/dldiInternal.h': '#pragma once\n#include <nds/arm9/dldi.h>\n',
 'common/homeGuestFixed.h': '#pragma once\n#define HG_RELOC(x) ((size_t)(x))\n#define HG_GUEST_VALUE(menu, home) (menu)\n#define HG_UNWRITTEN_RETURN(v)\n',
 'common/cardMount.h': '#pragma once\nbool cardLost();\n',
 'common/systemdetails.h': '#pragma once\nstruct SystemDetails { bool isRunFromSD() { return true; } bool isRegularDS() { return false; } bool arm7SCFGLocked() { return false; } };\nstatic inline SystemDetails &sys() { static SystemDetails s; return s; }\n',
}
MAIN = r'''
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include "common/bootstrapsettings.h"
#include "common/dldiInternal.h"
#include "common/inifile.h"
#include "common/playedMark.h"
#include "common/twlmenusettings.h"
static Personal person; Personal *PersonalData = &person; static Dldi dldi; Dldi *io_dldi_data = &dldi; bool useTwlCfg = false;
BootstrapSettings::~BootstrapSettings() {}   // only declared
bool sdFound() { return true; } bool flashcardFound() { return false; } bool bothSDandFlashcard() { return false; }
bool lost = false; bool cardLost() { return lost; }
static bool deaf; FILE *spy_fopen(const char *p, const char *m) { if (deaf && m[0] == 'r' && strstr(p, "settings.ini")) { errno = EIO; return nullptr; } return std::fopen(p, m); }
static int bad; static void is(bool ok, const std::string &what) { bad += !ok; printf("%s: %s\n", ok ? "PASS" : "FAIL", what.c_str()); }
static void put(const char *p, const std::string &s) { FILE *f = std::fopen(p, "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static std::string get(const char *p) { std::string s; FILE *f = std::fopen(p, "rb"); if (!f) return "(none)"; int c; while ((c = getc(f)) != EOF) s += (char)c; fclose(f); return s; }
static const char *const S = "sd:/_nds/TWiLightMenu/settings.ini", *const B = "sd:/_nds/nds-bootstrap.ini", *const M = "sd:/_nds/TWiLightMenu/extras/played.now";
static std::string line(const char *file, const std::string &key) {
	std::string t = get(file); size_t a = t.find("\n" + key + " = "); if (a == t.npos) return "(none)";
	a += key.size() + 4; return t.substr(a, t.find_first_of("\r\n", a) - a); }
// What the programs go by, of everything here: two cards that give the same are the same.
static std::string lives(const TWLSettings &s) {
	char b[400]; snprintf(b, sizeof b, "classic %d logo %d art %d deband %d names %d played %d limited %d | saves %d theme %d sort %d hidden %d language %d set %d %d pictures %d %d %d", s.showMainMenu, s.nintendoLogoColor,
		s.showBoxArt, s.boxArtColorDeband, s.filenameDisplay, s.updateRecentlyPlayedList, s.limitedMode, s.saveLocation, s.theme, s.sortMethod, s.showHidden, s.guiLanguage, s.languageSet, s.regionSet, s.dsiSplash, s.dsiSplashAutoSkip, s.showlogo); return b; }
static std::string card(int theme, const std::string &more) { return "[SRLOADER]\r\nTHEME = " + std::to_string(theme) + "\r\n" + more + "\r\n[NDS-BOOTSTRAP]\r\nLANGUAGE = 1\r\n"; }
static std::string load(TWLSettings &s) { s.loadSettings(); return lives(s); }

int main() {
	for (const char *d : {"sd:", "sd:/_nds", "sd:/_nds/TWiLightMenu", "sd:/_nds/TWiLightMenu/extras", "sd:/roms"}) mkdir(d, 0777);
	TWLSettings none; remove(S); const std::string fresh = load(none);

	// 1 the reset
	const std::string newCard = NEW_CARD; put(S, newCard); TWLSettings setUp; const std::string set = load(setUp);
	is(set != fresh && set.find("set 1 1 pictures 0 1 0") != set.npos, "Setup's five lines count: " + set);
	for (int place = 0; place < 3; place++) {
		put(S, card(4, "SAVE_LOCATION = " + std::to_string(place) + "\r\nSORT_METHOD = 2\r\nSHOW_HIDDEN = 1\r\nLANGUAGE = 3\r\nLANGUAGE_SET = 1\r\nROM_FOLDER = sd:/roms\r\n")); put(M, "3");
		struct stat was, now; stat(S, &was);
		TWLSettings s; s.loadSettings(); const bool done = s.resetSettings(); TWLSettings after; std::string a = load(after), want = set;
		want.replace(want.find("saves 0"), 7, "saves " + std::to_string(place));
		is(done && a == want, "reset, saves in place " + std::to_string(place) + ": there still, all else as on a new card: " + a);
		is(stat(S, &now) == 0 && now.st_ino == was.st_ino && get(S) == newCard + (place ? "SAVE_LOCATION = " + std::to_string(place) + "\r\n" : ""), "  the file was never away, and holds that alone");
		is(access(M, F_OK) != 0, "  what was played is written down again");
		after.languageSet = true; after.saveSettings(); is(line(S, "SAVE_LOCATION") == std::to_string(place) && line(S, "LANGUAGE_SET") == "1", "  and the first save after it keeps the place");
	}
	{ const std::string old = card(0, "SAVE_LOCATION = 1\r\n"); put(S, old); deaf = true; TWLSettings s; s.loadSettings(); const bool r = s.resetSettings(); deaf = false; is(!r && get(S) == old, "a file that cannot be read: nobody knows the place, it is left alone"); }
	{ put(S, card(0, "ROM_PATH = sd:/roms/gba/A.gba\r\nLANGUAGE = 3\r\n")); TWLSettings s; s.loadSettings(); const bool r = s.resetSettings(); is(r && get(S) == newCard + "ROM_PATH = sd:/roms/gba/A.gba\r\n", "the game that was started last stays named: Home knows an emulator's waiting game by nothing else"); }
#ifdef START_PROGRAM
	{ const std::string old = card(0, "SAVE_LOCATION = 1\r\n"); put(S, old); lost = true; TWLSettings s; const bool r = s.resetSettings(); lost = false; is(!r && get(S) == old, "a card that was lost says \"not there\": nothing is reset"); }
#endif

	// 2 what has no line
	struct { const char *key; std::vector<std::string> old; } gone[] = {{"SHOW_MAIN_MENU", {"1"}}, {"NINTENDO_LOGO_COLOR", {"0", "2", "3"}}, {"SHOW_BOX_ART", {"0", "2"}}, {"PHOTO_BOXART_COLOR_DEBAND", {"1"}},
		{"FILENAME_DISPLAY", {"1", "2"}}, {"UPDATE_RECENTLY_PLAYED_LIST", {"0"}}, {"LIMITED_MODE", {"1", "2", "3"}}};
	remove(S); { TWLSettings s; s.loadSettings(); s.saveSettings(); }
	for (auto &g : gone) is(line(S, g.key) != "(none)", std::string("a new card's file has ") + g.key);
	put(S, card(4, "")); TWLSettings look; const std::string other = load(look);
	for (auto &g : gone) for (auto &v : g.old) {
		const std::string words = g.key + (" = " + v) + "\r\n";
		put(S, card(0, words)); TWLSettings s; const std::string a = load(s); s.sortMethod = TWLSettings::ESortMostPlayed; s.saveSettings();
		is(a == fresh && line(S, g.key) == v && line(S, "SORT_METHOD") == "2", words.substr(0, words.size() - 2) + ": as a new card, and the words stay");
		put(S, card(4, words)); TWLSettings t; const std::string b = load(t); t.saveSettings(); const bool smooth = g.key == std::string("PHOTO_BOXART_COLOR_DEBAND");      // no look does that any more: off, and written so
		is((b == other) == smooth && line(S, g.key) == (smooth ? "0" : v), smooth ? "  another look has it off too" : "  another look goes by it");
	}
	for (auto &g : gone) for (auto &v : g.old) {
		put(S, card(0, g.key + (" = " + v) + "\r\n")); TWLSettings s; s.loadSettings(); s.theme = TWLSettings::ETheme3DS; s.saveSettings(); s.saveSettings();
		TWLSettings t; const std::string b = load(t); is(line(S, g.key) == v && b != other, std::string(g.key) + " = " + v + ": Settings changes to another look: it goes by the old words again");
	}
	{ TWLSettings s; put(S, card(0, "")); s.loadSettings(); put(S, card(4, "LIMITED_MODE = 1\r\n")); s.loadSettings(); s.limitedMode = 2; s.saveSettings(); is(line(S, "LIMITED_MODE") == "2", "another look changes such a line in Settings: written"); }
	{ put(S, card(4, "SHOW_MAIN_MENU = 1\r\nLIMITED_MODE = 1\r\n")); TWLSettings s; s.loadSettings(); s.theme = TWLSettings::EThemeDSi; s.saveSettings();
	  is(!s.showMainMenu && !s.limitedMode && line(S, "SHOW_MAIN_MENU") == "1", "Settings changes to Porchlight: from that save on"); }
#ifndef START_PROGRAM
	const std::string loader = "[NDS-BOOTSTRAP]\r\nNDS_PATH = sd:/roms/a.nds\r\nB4DS_MODE = 1\r\nHOTKEY = 284\r\n"; std::string right = loader; right.replace(right.find("MODE = 1"), 8, "MODE = 0");
	struct { int theme; bool unread; } on[] = {{0, false}, {4, false}, {0, true}};
	for (auto &o : on) {
		put(S, card(o.theme, "")); put(B, loader); deaf = o.unread; ms() = TWLSettings(); ms().loadSettings(); deaf = false; BootstrapSettings b; b.loadSettings();
		if (!o.theme && !o.unread) is(!b.b4dsMode && get(B) == right, "B4DS_MODE = 1: off, in the loader's file too, and nothing else there is touched");
		else is(b.b4dsMode == 1 && get(B) == loader, o.unread ? "  settings.ini cannot be read: nobody knows the look, nothing is written" : "  another look goes by it");
	}
	ms() = TWLSettings();
#endif

	// 3 what was played: each start is a program of its own, and some do not get to their end
	auto start = [](bool dies) { int st; pid_t p = fork(); if (!p) { if (!playedMarkBegin(true)) _exit(1); put("sd:/list", get("sd:/list") + "."); if (dies) _exit(2); playedMarkEnd(true); _exit(0); } waitpid(p, &st, 0); return "wax"[WEXITSTATUS(st)]; };   // w written, a left alone, x did not end
	auto starts = [&](const char *how) { remove(M); std::string s; for (; *how; how++) s += start(*how == 'x'); return s; };
	is(starts("....") == "wwww", "every start writes it down");
	is(starts(".x....") == "wxawww", "a console switched off in the middle: left alone once, then as ever");
	is(starts("xxxxxxxxxx") == "xaxaaaaaaa", "a list that stops the menu: twice at most, and never twice running");
	is(starts("x.x....") == "xaxaaaa", "  not even if it would do now");
	{ TWLSettings s; s.resetSettings(); } is(start(false) == 'w', "  until the settings are reset");
	return bad != 0;
}
'''
def build(d, root, changes=()):
    d.mkdir(parents=True); src = {n: ((root if 'settings' in n else U) / 'source/common' / n).read_text() for n in ('twlmenusettings.cpp', 'bootstrapsettings.cpp', 'inifile.cpp', 'stringtool.cpp')}
    head = {'common/playedMark.h': (U / 'include/common/playedMark.h').read_text(), **STUBS}
    for a, b in changes:
        where = [m for m in (src, head) for n in m if a in m[n]]; assert len(where) == 1, 'the control no longer applies: ' + a
        for n in where[0]: where[0][n] = where[0][n].replace(a, b, 1)
    for n, t in head.items(): (d / 'i' / n).parent.mkdir(parents=True, exist_ok=True); (d / 'i' / n).write_text(t)
    for n, t in src.items(): (d / n).write_text(('#include <cstdio>\nFILE *spy_fopen(const char *, const char *);\n#define fopen spy_fopen\n' if n == 'inifile.cpp' else '#include <cstdio>\n#include <unistd.h>\n') + t)
    (d / 'main.cpp').write_text('#include <string>\n#include <vector>\n#define NEW_CARD "%s"\n' % NEW_CARD.replace('\n', '\\r\\n') + MAIN + """
#include <cstdint>
uint32_t homeNotesOverSettings(uint32_t note, std::string (&)[2], int &, int &) {return note;}
bool navFileOpsSettingsSaved(){return true;}
""")
    subprocess.run(['c++', '-std=c++17', '-w', '-g', '-O1', '-fsanitize=address,undefined', '-Dvasiprintf=vasprintf', *(['-DSTART_PROGRAM'] if root != U else []), '-I', str(d / 'i'), '-I', str(root / 'include'), *[str(d / n) for n in src], str(d / 'main.cpp'), '-o', str(d / 't')], check=True)
    r = subprocess.run([str(d / 't')], cwd=d, capture_output=True, text=True); return r.returncode, r.stdout + r.stderr[-1500:]
NEW_CARD = '[SRLOADER]\nLANGUAGE_SET = 1\nREGION_SET = 1\nDSI_SPLASH = 0\nDSI_SPLASH_AUTO_SKIP = 1\nSHOWLOGO = 0\n'   # FIRST in Setup's kit.py
CONTROLS = [
 ('the reset of before, the whole file', [('if (place != ESavesFolder) kept', 'if (false) kept')], 'reset, saves in place 1'),
 ('no lines of a new card', [('for (const auto &line : newCard)', 'if (false) for (const auto &line : newCard)')], 'reset, saves in place 0'),
 ('one of the old pictures is back', [('{"SHOWLOGO", 0}', '{"SHOWLOGO", 1}')], 'reset, saves in place 0'),
 ('the reset does not free the list', [('\tremove(playedMarkPath(', '\t(void)(playedMarkPath(')], 'what was played is written down again'),
 ('a file that cannot be read is reset too', [('if (old.Unread()', 'if (false'), ('if (!iniMissing(m_sFileName.c_str())) return false;', '')], 'nobody knows the place'),
 ('the old values count', [('\tif (theme != EThemeDSi) return;', '\treturn;')], 'as a new card, and the words stay'),
 ('the old words are written over', [('if (!gone || !settingsini.HasItem("SRLOADER", item)) ', '')], 'as a new card, and the words stay'),
 ('the old words go by the look of the moment', [('if (!gone || !settingsini', 'if (theme != EThemeDSi || !settingsini')], 'goes by the old words again'),
 ('what was left out stays left out', [('\tgone = false;', '')], 'another look changes such a line in Settings'),
 ('a lost card is reset too', [(' || cardLost()) return false', ') return false')], 'says "not there"'),
 ('the loader\'s own file is left as it is', [('loader.SaveIniFileModified(bootstrapinipath);', '')], 'in the loader\'s file too'),
 ('no mark', [('playedMarkSet(path, was ==', 'if (0) playedMarkSet(path, was ==')], 'left alone once'),
 ('left alone for good after one', [("was == '1' ? '2'", "was == '1' ? '3'")], 'then as ever'),
]
# In a release archive the start program and the installer are siblings of the menu.
start = R if (R / 'title/arm9/source/main.cpp').is_file() else R.parent / 'title'
ok = True; own = start / 'universal_original'
# Setup is not in this repository: where it lies beside it the two are compared, elsewhere that is said.
kit = next((p / 'REL/installer/kit.py' for p in R.parents if (p / 'REL/installer/kit.py').is_file()), None)
if (R.parent / 'installer/kit.py').is_file(): kit = R.parent / 'installer/kit.py'
if kit is None: print('NOT COMPARED here: Setup\'s own five lines (no kit.py beside this tree)')
else:
    first = re.search(r"(?m)^FIRST = b'(.*)'$", kit.read_text()); same = bool(first) and first[1].replace('\\n', '\n') == NEW_CARD
    print(('PASS' if same else 'FAIL') + ': the five lines are Setup\'s own'); ok &= same
roots = [r for r in (U, own) if (r / 'source/common/twlmenusettings.cpp').exists() and 'resetSettings()' in (r / 'source/common/twlmenusettings.cpp').read_text()]
if (own if own.exists() else U) not in roots: sys.exit('FAIL: no resetSettings()')
with tempfile.TemporaryDirectory() as t:
  for root in roots:
    t2 = Path(t) / root.name; print('==', root.name); rc, out = build(t2 / 'real', root); print(out, end=''); ok &= rc == 0
    for i, (name, change, says) in enumerate(CONTROLS):
        if (root == own and 'loader' in name) or (root != own and 'lost card' in name): continue
        rc, out = build(t2 / ('c%d' % i), root, change); hit = [l for l in out.splitlines() if l.startswith('FAIL') and says in l]
        print(('control: %s -> caught: %s' % (name, hit[0][6:120])) if hit else 'FAIL: NOT caught: ' + name); ok &= bool(hit)
# The menu asks before it reads the lists, and says so when they are written: both ways a game starts.
for f, a, b in () if U not in roots else ((A / 'fileBrowse.cpp', 'CIniFile recentlyPlayedIni(', 'timesPlayedIni.SaveIniFile('), (A / 'homeSwitch.cpp', 'CIniFile recent(', 'times.SaveIniFile(')):
    t = f.read_text(); w = t.count('playedMarkBegin(') == t.count('playedMarkEnd(') == 1 and t.index('playedMarkBegin(') < t.index(a) < t.index(b) < t.index('playedMarkEnd('); print(('PASS' if w else 'FAIL') + ': wiring: ' + f.name); ok &= w
t = (start / 'title/arm9/source/main.cpp').read_text(); w = 'settings.resetSettings();' in t and 'remove(settings.settingsinipath)' not in t; print(('PASS' if w else 'FAIL') + ': wiring: the title program resets by it'); ok &= w
if own in roots:   # the last game's save, and only then its settings
    q = t[t.index('void resetSettingsPrompt(void)'):]; q = q[:q.index('\n}\n')]; m = t[t.index('int titleMode(void)'):]; a = [q.find(x) for x in ('ms().loadSettings();', 'savesComeHome()', 'settings.resetSettings()')]
    w = -1 < a[0] < a[1] < a[2] and 'home && !cardLost() && settings.resetSettings()' in q and m.index('flashcardInit();') < m.index('resetSettingsPrompt();') and t.count('savesComeHome()') == 2; print(('PASS' if w else 'FAIL') + ': wiring: the save of the last game is brought home before the reset, or there is none'); ok &= w
print('settings_gone_test:', 'PASS' if ok else 'FAIL'); sys.exit(not ok)
