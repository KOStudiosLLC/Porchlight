#!/usr/bin/env python3
"""Too many cheats (cheatsThatFit.h): what a start is given always fits the loader's room and is never nothing when one code fits; the
menu's numbers are the loader's; the list refuses the code that is one too many. With three controls that must fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; S = R / 'romsel_dsimenutheme/arm9/source'
PROG = r'''#include "cheatsThatFit.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
struct Code { uint32_t _flags, _words; };
#define NEED(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main() {
	const uint32_t patch = 208;      // the loader's largest patch in the form of a cheat: in the same room, or everything is left out
	NEED(cheatRoom(false, false) + patch <= 0x4000 && cheatRoom(true, false) + patch <= 0x2800 && cheatRoom(false, true) + patch <= 0x1C00 && cheatRoom(true, true) + patch <= 0x1C00);
	NEED(cheatRoom(false, false) == 0x3F00 && cheatRoom(true, false) == 0x2700 && cheatRoom(false, true) == 0x1B00 && cheatRoom(true, true) == 0x1B00);
	std::vector<Code> none; NEED(chosenCheatBytes(none, 8) == 4 && keepCheatsThatFit(none, 8, 0x4000) == 0);
	std::vector<Code> brim{{8, 4095}}; NEED(chosenCheatBytes(brim, 8) == 0x4000 && keepCheatsThatFit(brim, 8, 0x4000) == 0 && brim[0]._flags == 8);   // to the brim is in
	std::vector<Code> over{{8, 4096}, {8, 2}}; NEED(keepCheatsThatFit(over, 8, 0x4000) == 1 && !over[0]._flags && over[1]._flags == 8);            // a word more is out, the next stays
	srand(5);
	for (int turn = 0; turn < 20000; ++turn) {
		const uint32_t room = cheatRoom(turn & 1, turn & 2); std::vector<Code> list(rand() % 60), was;
		for (auto &c : list) c = {uint32_t(rand() % 32), uint32_t(1 + rand() % (rand() % 9 ? 60 : 1200))};
		was = list; const unsigned left = keepCheatsThatFit(list, 8, room); unsigned gone = 0, small = 0;
		for (size_t i = 0; i < list.size(); ++i) { gone += list[i]._flags != was[i]._flags; NEED((list[i]._flags | 8) == (was[i]._flags | 8) && list[i]._words == was[i]._words); small += (was[i]._flags & 8) && was[i]._words * 4 + 4 <= room; }
		NEED(gone == left && chosenCheatBytes(list, 8) <= room);
		NEED(left == 0 || chosenCheatBytes(was, 8) > room);          // nothing is left out while all fit
		NEED(!small || chosenCheatBytes(list, 8) > 4);               // never all of them
		for (size_t i = 0; i < list.size(); ++i) if (was[i]._flags != list[i]._flags) NEED(chosenCheatBytes(list, 8) + was[i]._words * 4 > room);   // what was left out has no room
	}
	return 0;
}
'''
def run(header):
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); (t / 'cheatsThatFit.h').write_text(header); (t / 'a.cpp').write_text(PROG)
        subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', str(t / 'a.cpp'), '-o', str(t / 'a')], check=True)
        r = subprocess.run([str(t / 'a')], capture_output=True, text=True); return r.returncode, r.stdout.strip()
real = (S / 'cheatsThatFit.h').read_text(); got = run(real); assert got == (0, ''), got
for name, a, b in (('the closing word forgotten', 'uint32_t words = 1;\n\tunsigned', 'uint32_t words = 0;\n\tunsigned'), ('stops at the first', '++left; }', '++left; break; }'), ('all or nothing', '<= room) words', '<= room && !left) words')):
    assert real.count(a) == 1, name; assert run(real.replace(a, b))[0] == 1, 'not caught: ' + name
cheat = (S / 'cheat.cpp').read_text(); main = (S / 'main.cpp').read_text()
write = cheat[cheat.index('unsigned CheatCodelist::writeCheatsToFile('):]; assert write.index('keepCheatsThatFit(') < write.index('fopen(')
toggle = cheat[cheat.index('== NavArb::ActCheatToggle)'):]; toggle = toggle[:toggle.index('== NavArb::ActCheatBack)')]
assert re.search(r'if \(select && chosenCheatBytes\(_data, cCheatDatItem::ESelected\) > room\) \{[^}]*&= ~cCheatDatItem::ESelected;[^}]*_data\[_before\]\._flags \|= [^}]*STR_CHEATS_NO_ROOM', toggle), 'the list lets one too many in'
assert '0x4000' not in main[main.index('static unsigned makeCheatData('):main.index('void s2RamAccess(')], 'a start still drops all of them'
# The start says once that something had no room: A goes on and writes the shorter choice down, B leaves it, Home's Switch goes through the menu for it.
part = main[main.index('static bool cheatDataMade'):]; part = part[:part.index('\n#endif')]
START = r'''#include <cstdio>
#include <string>
static int made, pages, stored; static unsigned noRoom; static bool a, straight; static bool isHomebrew[1]; static int CURPOS;
struct CheatCodelist { void onGenerate() { ++stored; noRoom = 0; } };
static unsigned makeCheatData(CheatCodelist &, const std::string &, bool) { ++made; return noRoom; }
static bool cheatsLeftOutAccepted() { ++pages; return a; }
static bool box; static int notes, white, kept; enum class NavStartWhy { Nothing, Cheats };
static bool navStartNoteShows() { return box; } static void navStartFailed(NavStartWhy w) { notes += w == NavStartWhy::Cheats; } static bool navStartNoteKeep() { ++kept; return true; }
static void refusedSheetOpens() { ++white; } static void navLogNote(const char *) {} static bool dsi = true; static bool dsiFeatures() { return dsi; }
static bool homeSwitchStraight() { return straight; }
''' + part + r'''
#define NEED(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main() {
	NEED(prepareCheats("g", false) && made == 1 && !pages && !stored);               // all fit: no page
	noRoom = 3; a = false; NEED(!prepareCheats("g", false) && pages == 1 && !stored);  // B: not started, the choice stays as it was
	a = true; NEED(prepareCheats("g", false) && pages == 2 && stored == 1);            // A: starts, the shorter choice is written down
	NEED(prepareCheats("g", false) && pages == 2 && stored == 1);                      // and it is not said again
	noRoom = 3; straight = true; NEED(prepareCheats("g", false) && pages == 2 && stored == 1); straight = false;   // no menu there: no page, nothing written
	isHomebrew[0] = true; made = 0; NEED(prepareCheats("g", false) && !made); isHomebrew[0] = false;
	NEED(!homeSwitchCheatsFit("g") && made == 1 && !prepareCheats("g", false) == !a && pages == 3 && made == 2);   // Home's Switch with too many: the menu's start, with the page
	noRoom = 0; NEED(homeSwitchCheatsFit("g") && made == 3 && prepareCheats("g", false) && made == 3);             // with room: made once, not twice
	box = true; cheatDataMade = false; pages = stored = 0; noRoom = 3;
	NEED(!prepareCheats("g", false) && !pages && stored == 1 && notes == 1 && white == 1 && !kept);   // the title box says it: not started, the shorter choice is written down
	NEED(prepareCheats("g", false) && !pages && stored == 1 && notes == 1);                           // and the next press starts it
	noRoom = 3; dsi = false; NEED(!prepareCheats("g", false) && kept == 1);                          // where the menu starts anew, the note goes along
	return 0;
}
'''
def start(src):
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); (t / 'a.cpp').write_text(src); subprocess.run(['c++', '-std=c++17', str(t / 'a.cpp'), '-o', str(t / 'a')], check=True)
        r = subprocess.run([str(t / 'a')], capture_output=True, text=True); return r.returncode, r.stdout.strip()
got = start(START); assert got == (0, ''), got
for name, a, b in (('not written down', '\tcodelist.onGenerate();\n\treturn true;', '\treturn true;'), ('the title box says it and nothing is written down', '\t\tcodelist.onGenerate();\n', ''), ('B starts it too', 'if (!cheatsLeftOutAccepted()) return false;', 'cheatsLeftOutAccepted();')):
    assert START.count(a) == 1, name; assert start(START.replace(a, b))[0] == 1, 'not caught: ' + name
calls = re.findall(r'.*[^ \w]prepareCheats\(.*', main[main.index('int dsiMenuTheme('):]); assert len(calls) == 4 and all('!prepareCheats(' in c and ('startRefused(); continue;' in c or 'menuFromTheStart();' in c) for c in calls), calls
assert 'if (!again && !homeSwitchCheatsFit(name)) return "cheats";' in (S / 'homeSwitch.cpp').read_text(), "Home's Switch drops them without a word"
print('PASS cheats that fit: 20000 lists, 5 controls caught, the list and the start both ask, the start says it once')
