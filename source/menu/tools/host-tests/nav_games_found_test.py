#!/usr/bin/env python3
"""Which folders stand in the row of games, on real folders (include/navGamesFound.h): the walk, the row, letters, the kept file, a card that refuses."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os, random, subprocess, tempfile
root = Path(__file__).resolve().parents[2]; inc = root / 'romsel_dsimenutheme/arm9/include'
code = r'''
#include "navGamesFound.h"
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
using namespace NavGames;
struct Desk : Card {
	std::string top, in; std::vector<std::string> names; size_t at = 0; int opened = 0;
	bool open(const std::string &f) override { ++opened; if (const char *no = getenv("NOOPEN"); no && f == no) return false; in = top + f; at = 0; names.clear(); DIR *const d = opendir(in.c_str()); if (!d) return false;
		while (dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
		closedir(d); std::sort(names.begin(), names.end()); return true; }
	Got next(Item &i) override { static int n = 0; if (const char *no = getenv("NOREAD"); no && n++ == atoi(no)) return Got::Refused;
		if (at >= names.size()) return Got::End;
		const char *const name = names[at++].c_str();
		struct stat st; stat((in + "/" + name).c_str(), &st); i = {name, S_ISDIR(st.st_mode), !strncmp(name, "HIDDEN", 6), (uint32_t)st.st_size, (uint32_t)st.st_mtime}; return Got::Item; }
	void close() override {}
	const std::vector<Loose> *was = nullptr;   // the games of a row found before, for a folder that is not read now
	bool before(const std::string &f, std::vector<Loose> &to) override { if (was) for (const Loose &l : *was) if (l.path.substr(0, std::max<size_t>(1, l.path.rfind('/'))) == f) to.push_back(l); return was; }
	Is game(const std::string &f, const std::string &n) override {
		if (f == "/" && n == "BOOT.NDS") return Is::None;   // (navListing.h startsTheCard)
		for (const char *e : {".nds", ".gba", ".nes"}) if (n.size() > 4 && !strcasecmp(n.c_str() + n.size() - 4, e)) return n[0] == '.' ? Is::None : !strcasecmp(e, ".nds") ? Is::Ds : Is::Other;
		return Is::None; }
};
static bool same(const Row &a, const Row &b, bool loose) {
	if (a.base != b.base || a.not_here != b.not_here || a.folders.size() != b.folders.size() || a.opened != b.opened || a.letters.size() != b.letters.size()) return false;
	for (size_t i = 0; i < a.folders.size(); ++i) if (a.folders[i].path != b.folders[i].path || a.folders[i].games != b.folders[i].games || a.folders[i].system != b.folders[i].system) return false;
	for (size_t i = 0; i < a.letters.size(); ++i) { const Letters &x = a.letters[i], &y = b.letters[i]; if (x.from != y.from || x.to != y.to || x.first != y.first || x.count != y.count) return false; }
	if (loose) { if (a.loose.size() != b.loose.size()) return false; for (size_t i = 0; i < a.loose.size(); ++i) if (a.loose[i].path != b.loose[i].path || a.loose[i].size != b.loose[i].size || a.loose[i].time != b.loose[i].time) return false; }
	return true;
}
static std::string packed(const Row &r) { Writer w; w.begin(r); while (w.step(r)) {} return w.file(); }
// A card of which one folder is not read, after it was read whole once: argv[3] is that folder, found again with what was there before.
static int again(const char *was, const char *now, const char *folder) {
	Desk card; card.top = was; Walk w; w.begin(card); while (w.step(card)) {}
	Row r = rowOf(w); Names n; while (n.step(card, r)) {}
	setenv("NOOPEN", folder, 1); card.top = now; card.was = &r.loose; w.begin(card); while (w.step(card)) {}
	if (!asBefore(w, card, r)) { puts("as it was"); return 0; }
	Row x = rowOf(w); Names m; while (m.step(card, x)) {}
	std::vector<std::string> s; for (const Entry &e : x.folders) s.push_back(e.path + (e.system ? "*" : "") + "=" + std::to_string(e.games)); for (const Loose &l : x.loose) s.push_back(l.path);
	std::sort(s.begin(), s.end()); for (const auto &l : s) printf("%s ", l.c_str()); for (const Letters &l : x.letters) printf("[%s %d] ", lettersName(l).c_str(), l.count); puts(m.lost ? "lost" : ""); return 0;
}
int main(int argc, char **argv) {
	if (argc == 5 && !strcmp(argv[1], "again")) return again(argv[2], argv[3], argv[4]);
	if (argc > 2) { for (int i = 2; i < argc; ++i) printf("%c%s", letterOf(argv[i]), i + 1 < argc ? "" : "\n"); return 0; }
	Desk card; card.top = argv[1]; Walk w; w.begin(card); while (w.step(card)) {}
	Row r = rowOf(w); Names n; while (n.step(card, r)) {}
	for (const Entry &e : r.folders) printf("%s%s=%d ", e.path.c_str(), e.system ? "*" : "", e.games);
	if (r.letters.empty()) for (const Loose &l : r.loose) printf("%s ", l.path.c_str());
	for (const Letters &l : r.letters) printf("[%s %d] ", lettersName(l).c_str(), l.count);
	if (!w.unread.empty() || n.refused) printf("refused ");
	std::sort(r.not_here.begin(), r.not_here.end()); printf("/@%s", r.base.c_str()); for (const auto &x : r.not_here) printf(",%s", x.c_str());
	// the file: read again as a start does, a first piece, then the letters one by one; and any damage is noticed
	const std::string file = packed(r); Kept k; int bad = 0;
	if (!read(file.substr(0, wants(file, file.size())), file.size(), k) || !same(r, k.row, r.letters.empty())) ++bad;
	for (size_t i = 0; i < k.pieces.size(); ++i) {
		std::vector<Loose> of; if (!readLetter(k, i, file.substr(k.pieces[i].place, k.pieces[i].bytes), of) || (int)of.size() != r.letters[i].count) { ++bad; continue; }
		for (size_t j = 0; j < of.size(); ++j) bad += of[j].path != r.loose[r.letters[i].first + j].path;
	}
	const uint32_t first = wants(file, file.size());
	for (uint32_t i = 0; i < first; i += first > 4000 ? 7 : 1) { std::string f = file.substr(0, first); f[i] ^= 0x41; Kept x; if (i >= 12 && i < 16) continue; if (read(f, file.size(), x)) ++bad; }   // 12..15: the sum over the whole, only compared
	for (uint32_t cut : {0u, 1u, 23u, 24u, first / 2, first - 1}) { Kept x; if (read(file.substr(0, cut), file.size(), x)) ++bad; }
	{ In in{file.data() + 8, 8}; if (in.u32() != file.size() || in.u32() != sum(file.data() + 16, file.size() - 16)) ++bad; }   // the sum over everything: whether the row is another one
	// a head that is right and promises more than there is: nothing is asked for
	{ std::string f = file.substr(0, Head); const uint32_t much = 3u << 20; memcpy(&f[8], &much, 4); memcpy(&f[16], &much, 4); if (wants(f, file.size()) || wants(f, much)) ++bad; }
	if (!getenv("NOREAD") && !getenv("NOOPEN")) { Walk few; few.most = 3; few.begin(card); while (few.step(card)) {} if (few.cut != (w.places.size() > 3)) ++bad; }   // past the limit is said
	if (bad) printf("FILE BAD %d ", bad);
	printf("\n");
}
'''
pack = ['roms/nds/saves/', 'roms/nds/Place NDS saves here', 'roms/gba/Place GBA ROMs here', 'roms/dsi/saves/x.nds', '_nds/a.nds', 'BOOT.NDS', 'title/00030004/x/content/0.nds', 'hiya/a.nds']
def g(folder, n, name='Game'): return ['%s/%s %d.nds' % (folder, name, i) for i in range(n)]
heap = ['roms/nds/%s %d (USA).nds' % (w, i) for w, n in (('Apple', 20), ('Banana', 15), ('The Cat', 10), ('0559 - Dog', 41), ('7th Egg', 3), ('Zoo', 2), ('Élan', 1), ('ポケット', 2)) for i in range(n)]
CASES = [
    ('nothing', pack[:4], ''), ('only the console\'s own', ['title/a.nds', '_nds/b.nds', 'hiya/c.nds', 'sys/d.nds'], ''),
    ('games at the top only', ['A.nds', 'B.nds', '_nds/x.nds', 'Photos/a.jpg'], '/A.nds /B.nds', '/,Photos'), ('at the top and elsewhere', pack + ['A.nds'] + g('roms/nds', 1), '/A.nds /roms/nds/Game 0.nds', '/roms/nds'),
    ('at the top and one folder', ['A.nds'] + g('Games', 2), '/Games=2 /A.nds', '/'), ('at the top and folders under nds', pack + ['A.nds', 'B.nds'] + g('roms/nds/RPG', 3) + g('roms/nds', 1) + g('Mine', 2), '/roms/nds/RPG=3 /Mine=2 /A.nds /B.nds /roms/nds/Game 0.nds', '/roms/nds'),
    ('a heap at the top', pack + ['Apple %d.nds' % i for i in range(30)] + ['Zoo %d.nds' % i for i in range(20)] + g('roms/nds/New', 2) + g('roms/nds', 1, 'Zebra'), '/roms/nds/New=2 [A 30] [Z 21]', '/roms/nds'),
    ('folders under nds', pack + g('roms/nds/RPG', 3) + g('roms/nds/Puzzle', 2), '/roms/nds/Puzzle=2 /roms/nds/RPG=3', '/roms/nds'),
    ('and loose ones', pack + g('roms/nds/RPG', 3) + g('roms/nds/Puzzle', 2) + g('roms/nds', 1), '/roms/nds/Puzzle=2 /roms/nds/RPG=3 /roms/nds/Game 0.nds', '/roms/nds'),
    ('one folder only', pack + g('roms/nds/RPG', 2), '/roms/nds/RPG/Game 0.nds /roms/nds/RPG/Game 1.nds', '/roms/nds/RPG'),
    ('a folder in a folder stays inside', pack + g('roms/nds/RPG/Long', 2) + g('roms/nds/RPG', 1) + g('roms/nds/Puzzle', 2), '/roms/nds/Puzzle=2 /roms/nds/RPG=3', '/roms/nds'),
    ('more systems', pack + g('roms/nds/RPG', 1) + g('roms/nds/Puzzle', 1) + ['roms/gba/x.gba', 'roms/nes/y.nes'], '/roms/nds/Puzzle=1 /roms/nds/RPG=1 /roms/gba*=1 /roms/nes*=1', '/roms/nds'),
    ('two systems, the DS games loose', pack + g('roms/nds', 1) + ['roms/gba/x.gba'], '/roms/gba*=1 /roms/nds/Game 0.nds', '/roms/nds'),
    ('only another system', pack + ['roms/gba/x.gba'], '/roms/gba/x.gba', '/roms/gba'),
    ('a place of their own', g('Games/RPG', 1) + g('Games/Puzzle', 1), '/Games/Puzzle=1 /Games/RPG=1', '/Games'),
    ('their own beside the pack', pack + g('Games/RPG', 1) + g('Games/Puzzle', 1) + g('roms/nds/New', 2), '/Games=2 /roms/nds/New=2', '/roms/nds'),
    ('systems at the top', g('NDS', 1) + ['GBA/x.gba'], '/GBA*=1 /NDS/Game 0.nds', '/NDS'),
    ('hidden', pack + g('roms/nds/HIDDEN', 2) + g('roms/nds/RPG', 1) + g('roms/nds/New', 1) + ['roms/nds/HIDDEN x.nds'], '/roms/nds/New=1 /roms/nds/RPG=1'),
    ('forty', pack + g('roms/nds', 40), None), ('a heap', pack + heap + g('roms/nds/New', 2), '/roms/nds/New=2 [A - B 38] [C 10] [D 41] [E - Z 3] [Other 2]'),
    ('empties and others', pack + g('roms/nds/RPG', 1) + g('roms/nds/New', 1) + ['roms/nds/Notes/a.txt', 'roms/nds/Just made/'], '/roms/nds/New=1 /roms/nds/RPG=1', '/roms/nds,Notes'),
    ('nds in nds', pack + g('roms/nds/nds/RPG', 1) + g('roms/nds/New', 1), '/roms/nds/New=1 /roms/nds/nds/RPG=1', '/roms/nds,nds'),
    ('the top, games in their folders', g('RPG', 1) + g('New', 1) + ['Photos/a.jpg', 'A.nds', 'title/x/y.app'], '/New=1 /RPG=1 /A.nds', '/,Photos'),
    ('a folder that is called like a system', pack + g('roms/nds/Mini', 2) + g('roms/nds/RPG', 1) + ['roms/nds/gba/x.gba'], '/roms/nds/Mini=2 /roms/nds/RPG=1 /roms/nds/gba*=1', '/roms/nds'),
    ('very deep', ['a/b/c/d/e/f/g/h/i/x.nds'], ''), ('deep', ['a/b/c/d/x.nds'], '/a/b/c/d/x.nds'),
]
LETTERS = [('Mario Kart DS (USA).nds', 'M'), ('0559 - Mario Hoops 3 on 3 (U).nds', 'M'), ('The World Ends With You.nds', 'W'), ('A Witch\'s Tale.nds', 'W'), ('999.nds', 'A'), ('Élan.nds', 'E'), ('[Test] Zoo.nds', 'T'),
           ('ポケット.nds', '~'), ('.nds', 'N'), ('42 All-Time Classics.nds', 'A'), ('1234.nds', 'A'), ('Animal.nds', 'A'), ('Theme Park.nds', 'T'), ('Über.nds', 'U'), ('3 in 1.nds', 'A')]
def card(at, files):
    at.mkdir(parents=True)
    for f in files: p = at / f; (p if f.endswith('/') else p.parent).mkdir(parents=True, exist_ok=True); f.endswith('/') or p.write_bytes(b'x' * (len(f) % 7))
def run(exe, at, **env): return subprocess.run([exe, str(at)], capture_output=True, text=True, check=True, env=dict(os.environ, **env)).stdout.strip()
def words(s): return sorted(x.strip('/') for x in s.replace(' [', ' /[').split(' /'))   # a desk's folder comes in any order
def check(exe, tmp):
    wrong = []
    for k, (what, files, want, *at) in enumerate(CASES):
        c = Path(tmp) / f'c{k}'; card(c, files); got, _, base = run(exe, c).partition('/@'); got = got.strip()
        if at and base.strip() != at[0]: wrong.append((what, 'the row is', base, at[0]))
        if want is None: ok = got.count('.nds') == 40 and '[' not in got
        else:
            ok = words(got) == words(want)
            ok = ok and ('*' not in got or got.rfind('*') > max([got.find(x) for x in want.split(' ') if '=' in x and '*' not in x] or [-1]))   # the systems stand behind
        rank = [2 if '*' in x else x.rpartition('/')[0] != base.split(',')[0].rstrip('/ ') for x in got.replace(' [', '\n[').replace(' /', '\n/').split('\n') if '=' in x]
        ok = ok and rank == sorted(rank)   # the row's own folders, the person's elsewhere, the systems
        if not ok or 'BAD' in base: wrong.append((what, got, want))
    got = subprocess.run([exe, '-', *[a for a, _ in LETTERS]], capture_output=True, text=True, check=True).stdout.strip()
    if got != ''.join(b for _, b in LETTERS): wrong.append(('letters', got, ''.join(b for _, b in LETTERS)))
    c = Path(tmp) / 'no'; card(c, pack + g('roms/nds/RPG', 3) + g('roms/nds/New', 3))
    for env in [dict(NOREAD=str(k)) for k in range(0, 24)] + [dict(NOOPEN=f) for f in ('/', '/roms', '/roms/nds', '/roms/nds/New', '/roms/gba')]:
        got = run(exe, c, **env)
        if 'refused' not in got or 'BAD' in got: wrong.append(('a refused read is said', env, got))
    base = pack + g('roms/nds/RPG', 3) + g('roms/nds/RPG/Long', 2) + g('roms/nds/New', 1) + ['roms/gba/x.gba'] + g('roms/nds', 2, 'Loose') + g('Mine', 2)
    a = Path(tmp) / 'was'; card(a, base); b = Path(tmp) / 'now'; card(b, base + g('roms/nds/Puzzle', 1))   # one folder came to it
    whole = '/Mine=2 /roms/gba*=1 /roms/nds/Loose 0.nds /roms/nds/Loose 1.nds /roms/nds/New=1 %s/roms/nds/RPG=5'
    for folder, want in [('/Nothing', whole % '/roms/nds/Puzzle=1 '), ('/roms/nds/RPG', whole % '/roms/nds/Puzzle=1 '), ('/roms/nds/RPG/Long', whole % '/roms/nds/Puzzle=1 '), ('/roms/gba', whole % '/roms/nds/Puzzle=1 '),
                         ('/Mine', whole % '/roms/nds/Puzzle=1 '), ('/roms/nds', whole % ''), ('/roms', whole % ''), ('/', 'as it was')]:
        got = subprocess.run([exe, 'again', str(a), str(b), folder], capture_output=True, text=True, check=True).stdout.strip()
        if got != want: wrong.append(('a folder that is not read keeps what it had', folder, got, want))
    return wrong
def big(exe, tmp):
    r = random.Random(3); c = Path(tmp) / 'big'; names = {'roms/nds/%s%s %d (USA) (En,Fr).nds' % (chr(65 + r.randrange(26)), 'abcdefgh'[r.randrange(8)] * 9, i) for i in range(2000)}
    card(c, pack + sorted(names)); got = run(exe, c); n = [int(x.split(']')[0].split(' ')[-1]) for x in got.split('[')[1:]]; assert sum(n) == 2000 and 'BAD' not in got, got[:300]; return len(n)
CONTROLS = [(None, None), ('&& !p.belowDs', ''), ('(p.filled || passage(p.name.c_str(), !base) || systemOf(p.name.c_str()))', 'true'), ('p.parent == base && (opened[i] || ', 'p.parent == base && (false || '), ('{ open(0); nothing(0); return r; }', '{ open(0); return r; }'), ('if (weight(of) > weight(base)) base = of;', ''), ('std::stable_partition(r.folders', 'if (false) std::stable_partition(r.folders'),
    ('if (top) for (const char *no', 'if (false) for (const char *no'), ("name[0] == '_'", 'false'), ('for (const char *no : {"saves", ', 'for (const char *no : {"savesx", '),
    ('v.size() == 1 && !w.places[at].games', 'v.size() == 1 && false'), ('v.size() == 1 && !w.places[at].games', 'v.size() == 1'), ('v.size() == 1 && !w.places[at].games', 'v.size() == 1 && (!at || !w.places[at].games)'), ('if (passage(p.name.c_str(), !of)) { self(self, c); continue; }', ''),
    ('if (i.hidden) return true;', ''), ('\t\topen(of);', '\t\tif (of) open(of);'), ('places[places[i].parent].below += places[i].below;', ''), ('(system ? systems : r.folders)', '(system ? r.folders : systems)'),
    ('<= (size_t)Page) { doing = Done; return; }', '< 30) { doing = Done; return; }'), ('if (d >= 3 && d <= 4', 'if (d == 9'), ('is != Other && r.letters', 'r.letters'), ('if (got == Card::Got::Refused) unread.push_back(at);', ''), ('{ unread.push_back(at); ++at; if (done()) sum(); }', '{ ++at; if (done()) sum(); }'),
    ('h.u32() != sum(head.data() + Head, first - Head)', 'h.u32() == 0'), ('const uint32_t place = o.s.size();', 'const uint32_t place = o.s.size() - first;'),
    ('size == fileSize && ', ''), ('if (lacks <= 0) continue;', 'continue;'), ('if (w.places[is].games < n)', 'if (false)'), ('if (!e.system) p.ds += lacks;', 'p.ds += lacks;'), ('r.loose.insert(r.loose.end(), was.begin(), was.end());', ''), ('>= most) { cut = true; return true; }', '>= most) return true;'),
    ('if (a.letter != b.letter) return a.letter > b.letter;', ''), ('h = sum(o.s.data() + summed, n, h)', 'h = sum(o.s.data() + summed, n)')]
head = (inc / 'navGamesFound.h').read_text()
for a, b in CONTROLS:
    with tempfile.TemporaryDirectory() as t:
        t = Path(t).resolve(); assert a is None or head.count(a) == 1, (a, head.count(a) if a else 0)
        (t / 'navGamesFound.h').write_text(head.replace(a, b) if a else head); (t / 't.cpp').write_text(code)
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable', '-Wno-unused-parameter', '-Wno-unused-but-set-variable', '-fsanitize=address,undefined', '-I', str(t), '-I', str(inc), '-o', str(t / 't'), str(t / 't.cpp')], check=True)
        wrong = check(str(t / 't'), t / 'cards'); assert bool(wrong) == bool(a), (a, wrong); print('PASS caught:' if a else f'PASS {len(CASES)} cards, {len(LETTERS)} letters, 2,000 games in {big(str(t / "t"), t)} letters', a or '', wrong[0][0] if wrong else '')
