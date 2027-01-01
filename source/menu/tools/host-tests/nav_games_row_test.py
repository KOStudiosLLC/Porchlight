#!/usr/bin/env python3
"""What stands in the row of games and in a letter, on real folders: fileBrowse.cpp's navGamesAdd/Dress/Listing/Own as they are,
fed by the finding (include/navGamesFound.h) as a start reads it back from its file."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re, subprocess, sys, tempfile
sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[2]; arm9 = root / 'romsel_dsimenutheme/arm9'
fb = (arm9 / 'source/fileBrowse.cpp').read_text(); found = (root / 'tools/host-tests/nav_games_found_test.py').read_text()
def braced(at):
    i = fb.index('{', at); d, e = 1, i + 1
    while d: d += (fb[e] == '{') - (fb[e] == '}'); e += 1
    return fb[at:e]
def function(sig): m = re.search('^' + re.escape(sig), fb, re.M); assert m, sig; return braced(m.start())
parts = [function(s) for s in ('static bool navEntryHere(', 'static void navGamesAdd(', 'static void navGamesDress(', 'static bool navGamesListing(', 'static std::vector<DirEntry> navGamesOwn(', 'static std::vector<std::string> navFileOpsRow(', 'static std::vector<std::string> navRowOrder(', 'static std::vector<std::string> navFileOpsOrder(')]
entry = re.search(r'^struct DirEntry \{.*?^\};', (arm9 / 'source/dirEntry.h').read_text(), re.M | re.S)[0]
desk = re.search(r'struct Desk : Card \{.*?\n\};\n', found, re.S)[0]
code = r'''
#include "navGamesFound.h"
#include "navFolderOrder.h"
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <iterator>
#include <sys/stat.h>
typedef uint32_t u32; typedef uint8_t u8;
namespace NavBeside { constexpr u8 Ask = 0xFF; }
''' + entry + r'''
using namespace NavGames;
''' + desk + r'''
struct Settings { int sortMethod = 0; } settings; Settings &ms() { return settings; } int navRowSort() { return settings.sortMethod; }
std::vector<std::string> byHand; bool dirInfoIniFound, backFound; int file_count, fileStartPos, counted;
struct { bool has(const std::string &) { return !byHand.empty(); } bool get(const std::string &, std::vector<std::string> &to) { to = byHand; return !byHand.empty(); } bool put = false; bool aside(const std::string &) { return put; } } navOrderStore;
bool navOrderIsAside(const char *folder) { return navOrderStore.aside(folder); }
static void recalculateBoxesCount() { ++counted; }
namespace NavUndo { static void stands(std::vector<DirEntry> &) {} }   // "Deleted" at the row's end: empty here (nav_undo_test.py)
namespace NavListing { static bool sortTakesPositions(int m) { return m == 1; } template <class E> static void sortRow(std::vector<E> &e, int) { std::reverse(e.begin(), e.end()); } }
static void navGroupOrder(std::vector<DirEntry> &) {}
template <class E> static void navApplySortInputs(const char *, int, std::vector<E> &) {}
static void byName(std::vector<DirEntry> &e) {
	std::stable_sort(e.begin(), e.end(), [](const DirEntry &a, const DirEntry &b) { return a.isDirectory != b.isDirectory ? a.isDirectory : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
	size_t at = 0; for (const std::string &n : byHand) for (size_t i = at; i < e.size(); ++i) if (e[i].name == n) { std::rotate(e.begin() + at, e.begin() + i, e.begin() + i + 1); ++at; break; }
}
static bool navOrderListing(const char *, std::vector<DirEntry> &e) { byName(e); return !byHand.empty(); }
namespace NavFileOps { static std::string join(const std::string &a, const std::string &b) { return a + (a.back() == '/' ? "" : "/") + b; } static bool samePath(const std::string &a, const std::string &b) { return a == b; } }
namespace NavGames {   // navGames.h over the file as it was read back
	enum class At { Folder, Row, Letter }; Kept kept; std::string bytes; int which = -1; bool refuse = false;
	static At at() { return which >= 0 ? At::Letter : At::Row; } static int letter() { return which; } static void goLetter(int l) { which = l; }
	static bool grouped() {return false;} static int grouping() {return 0;} static bool none() { return kept.row.empty(); } static const Row &row() { return kept.row; } static std::string device() { return "sd:"; } static std::string home() { return "sd:" + kept.row.base; }
	static std::string pathOf(int l) { return "games:/" + lettersName(kept.row.letters[l]); }
	static int letterByPath(const std::string &p) { for (size_t i = 0; i < kept.row.letters.size(); ++i) if (p == pathOf(i)) return i; return -1; }
	static bool letterGames(int l, std::vector<Loose> &to) { return !refuse && readLetter(kept, l, bytes.substr(kept.pieces[l].place, kept.pieces[l].bytes), to); }
	static bool gone(const std::string &p) { return p.find("Gone") != p.npos; }
	static std::string shownInRow(const std::string &n) { for (const Entry &e : kept.row.folders) if (e.system && Names::file(e.path) == n) return systemOf(n.c_str()); return n; }
}
''' + '\n'.join(parts) + r'''
static void show(const std::vector<DirEntry> &e) { for (const DirEntry &x : e) printf("%s%s%s|", x.name.c_str(), x.isDirectory ? "/" : "", x.fullPath.empty() ? "" : ("=" + x.fullPath).c_str()); printf("%d,%d,%d\n", file_count, fileStartPos, (int)backFound); }
static bool mended() {   // a letter after something was written
	Row r; r.opened = {"/n"}; r.letters = {{'A', 'C', 0, 2}};
	std::vector<Loose> in = {{"/n/Apple.nds", 1, 1}, {"/n/Cat.nds", 1, 1}};
	const auto are = [&](const char *want) { std::string s; for (const Loose &l : in) s += Names::file(l.path) + "|"; return s == want; };
	mend(in, r, 0, "/n/apple.NDS", nullptr); if (!are("Cat.nds|")) return false;
	for (const char *p : {"/n/The Bee.nds", "/n/Zoo.nds", "/n/RPG/B.nds", "/n/0123 - Cow.nds", "/n/the bee.nds"}) { const Loose l{p, 1, 1}; mend(in, r, 0, p, &l); }
	return are("the bee.nds|Cat.nds|0123 - Cow.nds|");
}
int main(int, char **argv) {
	if (!mended()) return 4;
	if (*argv[2]) for (std::string s = argv[2], n; !s.empty();) { const size_t c = s.find(','); n = s.substr(0, c); s = c == s.npos ? "" : s.substr(c + 1); byHand.push_back(n); }
	Desk card; card.top = argv[1]; Walk w; w.begin(card); while (w.step(card)) {}
	Row r = rowOf(w); Names n; while (n.step(card, r)) {}
	Writer file; file.begin(r); while (file.step(r)) {} bytes = file.file(); if (!read(bytes.substr(0, wants(bytes, bytes.size())), bytes.size(), kept)) return 1;
	std::vector<DirEntry> row; backFound = true;
	if (!navGamesListing(row)) {   // then its folder is read, as any folder
		card.open(kept.row.base); Item i; int k = 0;
		while (card.next(i) == Card::Got::Item) if (!i.hidden && (i.folder || card.game("", i.name) != Card::Is::None)) row.push_back({i.name, i.folder, k++, false});
		byName(row); if (kept.row.base != "/") row.insert(row.begin(), {"..", true, 0, false});   // as navReadFolder puts it
		navGamesDress(row);
	}
	show(row);
	std::vector<DirEntry> own = navGamesOwn(row); printf("own %d:", (int)own.size()); show(own);
	const auto laid = [&](const std::vector<std::string> &n) { for (const std::string &x : n) printf("%s|", x.c_str()); puts(""); };
	if (!byHand.empty()) { printf("kept: "); laid(navFileOpsOrder(home(), row)); std::reverse(row.begin(), row.end()); printf("moved: "); laid(navRowOrder(home(), row)); std::reverse(row.begin(), row.end()); }
	navOrderStore.put = true; if (!navFileOpsOrder(home(), row).empty()) return 5;   // one put aside takes nothing from the screen
	navOrderStore.put = false;
	for (size_t l = 0; l < kept.row.letters.size(); ++l) { which = l; std::vector<DirEntry> in; if (!navGamesListing(in)) return 2; printf("%s:", pathOf(l).c_str()); show(in); }
	if (which >= 0) { which = 0; settings.sortMethod = 1; std::vector<DirEntry> in; navGamesListing(in); printf("played:"); show(in);
		refuse = true; if (navGamesListing(in) || which != -1) return 3; }   // a letter the card does not give: the row
}
'''
pack = ['roms/nds/saves/', 'roms/gba/Place GBA ROMs here', 'roms/dsi/saves/x.nds', '_nds/a.nds', 'title/00030004/x/content/0.nds']
heap = ['roms/nds/%s %02d.nds' % (w, i) for w, n in (('Apple', 20), ('Banana', 15), ('The Cat', 10)) for i in range(n)]
CASES = [
    ('folders and games', pack + ['roms/nds/RPG/a.nds', 'roms/nds/New/b.nds', 'roms/nds/Z.nds', 'roms/nds/Notes/a.txt', 'roms/nds/Just made/'], '', ['Just made/|New/|RPG/|Z.nds|4,3,0', 'own 4:Just made/|New/|RPG/|Z.nds|4,3,0']),
    ('other systems behind the folders, before the games', pack + ['roms/nds/RPG/a.nds', 'roms/nds/New/b.nds', 'roms/nds/Z.nds', 'roms/gba/x.gba', 'roms/nes/y.nes'], '',
     ['New/|RPG/|gba/=sd:/roms/gba|nes/=sd:/roms/nes|Z.nds|5,4,0', 'own 3:New/|RPG/|Z.nds|5,4,0']),
    ('a system in the row\'s own folder', pack + ['roms/nds/gba/x.gba', 'roms/nds/RPG/a.nds', 'roms/nds/New/b.nds'], '', ['New/|RPG/|gba/|3,3,0', 'own 3:New/|RPG/|gba/|3,3,0']),
    ('an order by hand stays, the folders before the games', pack + ['roms/nds/gba/x.gba', 'roms/nds/RPG/a.nds', 'roms/nds/New/b.nds', 'roms/nds/A.nds', 'roms/nds/Z.nds'], 'Z.nds,RPG,gba', ['RPG/|gba/|New/|Z.nds|A.nds|5,3,0', 'own 5:RPG/|gba/|New/|Z.nds|A.nds|5,3,0', 'kept: RPG|gba|New|Z.nds|A.nds|', 'moved: A.nds|Z.nds|New|gba|RPG|']),
    ('an order by hand of a folder whose games stand in letters', pack + heap + ['roms/nds/New/a.nds', 'roms/nds/RPG/a.nds', 'Else/b.nds'], 'RPG,Banana 03.nds,Apple 07.nds,New',
     ['RPG/|New/|Else/=sd:/Else|A - B/=games:/A - B|C/=games:/C|5,5,0', 'own 2:RPG/|New/|5,5,0', 'kept: RPG|New|Banana 03.nds|Apple 07.nds|', 'moved: New|RPG|Banana 03.nds|Apple 07.nds|', 'LETTERS']),
    ('their own beside the pack, one just taken away', pack + ['Games/a.nds', 'Gone/a.nds', 'roms/nds/New/b.nds', 'roms/nds/x.nds'], '', ['New/|Games/=sd:/Games|x.nds|3,2,0', 'own 2:New/|x.nds|3,2,0']),
    ('games in two opened folders, one just taken away', ['NDS/a.nds', 'NDS/Gone.nds', 'roms/nds/b.nds', 'roms/nds/c.nds', 'roms/nds/d.nds'], '', ['b.nds|c.nds|d.nds|a.nds=sd:/NDS/a.nds|4,0,0', 'own 3:b.nds|c.nds|d.nds|4,0,0']),
    ('a folder that shows only what lies elsewhere has no way up in it', ['roms/gba/x.gba', 'roms/nes/y.nes', 'roms/nds/'], '', ['gba/|nes/|2,2,0', 'own 2:gba/|nes/|2,2,0']),
    ('the top of the card', ['A.nds', 'RPG/b.nds', 'New/c.nds', 'Photos/a.jpg', '_nds/x/y.nds', 'title/a/b.app'], '', ['New/|RPG/|A.nds|3,2,0', 'own 3:New/|RPG/|A.nds|3,2,0']),
    ('games at the top beside the row\'s own folder', pack + ['A.nds', 'roms/nds/RPG/a.nds', 'roms/nds/New/b.nds', 'roms/nds/Z.nds'], '', ['New/|RPG/|Z.nds|A.nds=sd:/A.nds|4,2,0', 'own 3:New/|RPG/|Z.nds|4,2,0']),
    ('games at the top beside one folder', ['A.nds', 'Games/b.nds', 'Games/c.nds'], '', ['Games/|A.nds|2,1,0', 'own 2:Games/|A.nds|2,1,0']),
    ('a heap at the top', pack + ['Apple %02d.nds' % i for i in range(30)] + ['Zoo %02d.nds' % i for i in range(20)] + ['roms/nds/New/a.nds', 'roms/nds/Yak.nds'], '', ['New/|A - Y/=games:/A - Y|Z/=games:/Z|3,3,0', 'own 1:New/|3,3,0', 'LETTERS']),
    ('games at the top only', ['A.nds', 'Photos/a.jpg', '_nds/x/y.nds'], '', ['A.nds|1,0,0', 'own 1:A.nds|1,0,0']),
    ('none', pack, '', ['0,0,0', 'own 0:0,0,0']),
    ('letters', pack + heap + ['roms/nds/New/a.nds', 'roms/gba/x.gba'], '', ['New/|gba/=sd:/roms/gba|A - B/=games:/A - B|C/=games:/C|4,4,0', 'own 1:New/|4,4,0',
     'games:/A - B:' + ''.join(h[9:] + '|' for h in heap[:35]) + '35,0,0', 'games:/C:' + ''.join(h[9:] + '|' for h in heap[35:]) + '10,0,0', 'played:' + ''.join(h[9:] + '|' for h in reversed(heap[:35])) + '35,0,0']),
]
def check(exe, tmp, what=CASES):
    wrong = []
    for k, (name, files, hand, want) in enumerate(what):
        c = Path(tmp) / f'c{k}'; c.mkdir(parents=True)
        for f in files: p = c / f; (p if f.endswith('/') else p.parent).mkdir(parents=True, exist_ok=True); f.endswith('/') or p.write_bytes(b'x')
        r = subprocess.run([exe, str(c), hand], capture_output=True, text=True); got = r.stdout.splitlines()
        if want[-1:] == ['LETTERS']: want = want[:-1]; got = got[:len(want)]
        if r.returncode or got != want: wrong.append((name, r.returncode, [g for g in got if g not in want] or got, r.stderr[-300:]))
    return wrong
CONTROLS = [(None, None), ('elsewhere(e.path) && !NavGames::gone(e.path)', 'elsewhere(e.path)'), ('elsewhere(l.path) && !NavGames::gone(l.path)', 'elsewhere(l.path)'), ('if (NavGames::grouped() || home + name != whole)', 'if (true)'), ('NavGames::passedBy(e.name.c_str(), top)', 'false'),
    ('!strcasecmp(no.c_str(), e.name.c_str())', 'false'), ('if (!navOrderStore.has(NavGames::home()) || navOrderIsAside(NavGames::home().c_str()))', ''), ('fileStartPos = entries.size();', 'fileStartPos = 0;'),
    ('if (!many) for (const NavGames::Loose &l', 'if (false) for (const NavGames::Loose &l'), ('if (here) {', 'if (true) {'), ('names = navFileOpsRow(navGamesOwn(row)), kept;', 'names = navFileOpsRow(row), kept;'), ('navOrderStore.get(folder, kept);', ''), ('navOrderStore.aside(folder) ? std::vector<std::string>() : ', ''), ('{ NavGames::goLetter(-1); return false; }', 'return false;')]
with tempfile.TemporaryDirectory() as t:
    t = Path(t).resolve()
    for n, (a, b) in enumerate(CONTROLS):
        assert a is None or code.count(a) == 1, (a, code.count(a) if a else 0)
        (t / 't.cpp').write_text(code.replace(a, b) if a else code)
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Wno-unused-function', '-Wno-unused-variable', '-Wno-unused-but-set-variable', '-fsanitize=address,undefined', '-I', str(arm9 / 'include'), '-o', str(t / 't'), str(t / 't.cpp')], check=True)
        wrong = check(str(t / 't'), t / f'cards{n}'); assert bool(wrong) == bool(a), (a, wrong)
        print('PASS caught: ' + a + ' <- ' + wrong[0][0] if a else f'PASS {len(CASES)} cards')
