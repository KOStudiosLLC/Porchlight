#!/usr/bin/env python3
"""Where the menu begins on a card it has shown nothing of yet (source/navFirstFolder.h), on real folders; and the empty "roms" beside loose games."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os, subprocess, tempfile
root = Path(__file__).resolve().parents[2]; inc = [str(root / 'romsel_dsimenutheme/arm9/source'), str(root / 'romsel_dsimenutheme/arm9/include')]
code = r'''
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
// A card that will not say: NOOPEN=<folder> is not opened, NOREAD=<n> is the entry that is not read.
static DIR *cardOpen(const char *p) { const char *no = getenv("NOOPEN"); if (no && !strcmp(no, p)) { errno = EIO; return nullptr; } return opendir(p); }
static dirent *cardRead(DIR *d) { static int n = 0; const char *no = getenv("NOREAD"); if (no && n++ == atoi(no)) { errno = EIO; return nullptr; } return readdir(d); }
#define opendir cardOpen
#define readdir cardRead
#include "navFirstFolder.h"
#include <cstdio>
struct E { std::string name; bool isDirectory; };
int main(int argc, char **argv) {
	if (argc > 3) { std::vector<E> rows; for (int i = 3; i < argc; ++i) { std::string n = argv[i]; const bool d = n.back() == '/'; if (d) n.pop_back(); rows.push_back({n, d}); }
		const bool out = NavFirstFolder::withoutEmptyRoms(argv[1], rows); printf("%d", out); for (const E &e : rows) printf(" %s", e.name.c_str()); return 0; }
	printf("%s", NavFirstFolder::find(argv[1]).c_str());
}
'''
pack = ['roms/nds/saves/', 'roms/nds/Place NDS ROMs here', 'roms/gba/Place GBA ROMs here', 'roms/dsi/saves/', '_nds/TWiLightMenu/dsimenu.srldr', '_nds/a.nds', 'BOOT.NDS', 'title/00030004/x.app']
nds = [f'roms/nds/Game {i}.nds' for i in range(7)]; many = [f'roms/nds/G{i}.NDS' for i in range(300)]
CASES = [('an empty card', pack, 'roms/nds/'), ('no folders of the pack', ['photo/a.txt'], ''), ('seven games', pack + nds, 'roms/nds/'), ('two tools at the top', pack + nds + ['dumpTool.nds', 'GodMode9i.dsi'], 'roms/nds/'),
    ('loose games', pack + ['A.nds', 'B.nds'], ''), ('more loose than sorted', pack + nds[:1] + ['A.nds', 'B.nds'], ''), ('three hundred', pack + many, 'roms/nds/'), ('three hundred and tools', pack + many + ['A.nds', 'B.nds'], 'roms/nds/'),
    ('nds and gba', pack + nds + ['roms/gba/x.gba'], 'roms/nds/'), ('only gba', pack + ['roms/gba/x.gba'], 'roms/gba/'), ('gba and nes, no nds', pack + ['roms/gba/x.gba', 'roms/nes/y.nes'], 'roms/'),
    ('by kind', pack + ['roms/nds/RPG/a.nds', 'roms/nds/Puzzle/b.nds'], 'roms/nds/'), ('all in one kind', pack + ['roms/nds/RPG/a.nds', 'roms/nds/RPG/b.nds'], 'roms/nds/RPG/'), ('a few kinds beside games', pack + nds + ['roms/nds/RPG/a.nds'], 'roms/nds/'),
    ('a folder of their own', ['Games/a.nds', 'BOOT.NDS'], 'Games/'), ('two of their own', ['Games/a.nds', 'Homebrew/b.nds'], ''), ('own folder and the pack', pack + ['Games/a.nds'], 'Games/'), ('NDS in capitals', ['Roms/NDS/a.nds'], 'Roms/NDS/'),
    ('Mac litter', pack + ['roms/nds/._a.nds', 'roms/gba/._b.gba', '.Trashes/c.nds', 'roms/gba/x.gba'], 'roms/gba/'), ('a read-me and pictures', pack + ['README.md', 'photo.png', 'x.argv'] + nds, 'roms/nds/'), ('a read-me beside their folder', ['README.md', 'Games/a.nds'], 'Games/'), ('only saves', pack + ['roms/nds/saves/a.nds'], 'roms/nds/'),
    ('very deep', ['a/b/c/d/e/f/g/x.nds'], '')]
ROWS = [('empty roms beside games', pack, ['roms/', 'A.nds'], '1 A.nds'), ('games in it', pack + nds, ['roms/', 'A.nds'], '0 roms A.nds'), ('nothing beside it', pack, ['roms/', 'Games/'], '0 roms Games'), ('another empty folder', pack, ['Homebrew/', 'roms/', 'A.nds'], '1 Homebrew A.nds')]
REFUSED = [('one folder of three is not read', ['Aaa/x.txt', 'Games/a.nds', 'Zzz/y.txt'], 'sd:/Aaa/', 'Games/'), ('gba is not read, nds holds the games', pack + nds, 'sd:/roms/gba/', 'roms/nds/'),
    ('roms is not read, nothing else', pack, 'sd:/roms/', ''), ('nds is not read', pack + nds, 'sd:/roms/nds/', '')]
def card(at, files):
    for f in files: p = at / f; (p if f.endswith('/') else p.parent).mkdir(parents=True, exist_ok=True); f.endswith('/') or p.write_bytes(b'')
def check(exe, tmp):
    wrong = []
    for k, (what, files, want) in enumerate(CASES):
        c = Path(tmp) / f'c{k}'; top = c / 'sd:'; card(top, files); got = subprocess.run([exe, 'sd:/'], cwd=c, capture_output=True, text=True, check=True).stdout
        if got != 'sd:/' + want: wrong.append((what, got, want))
    for k, (what, files, rows, want) in enumerate(ROWS):
        c = Path(tmp) / f'r{k}'; card(c / 'sd:', files)
        for top in ('sd:/', 'sd:'):
            got = subprocess.run([exe, top, '-', *rows], cwd=c, capture_output=True, text=True, check=True).stdout
            if got != want: wrong.append((what, got, want))
        got = subprocess.run([exe, 'sd:/Games', '-', *rows], cwd=c, capture_output=True, text=True, check=True).stdout
        if got[0] != '0': wrong.append((what, 'deeper', got))
    for k, (what, files, no, want) in enumerate(REFUSED):
        c = Path(tmp) / f'n{k}'; card(c / 'sd:', files); got = subprocess.run([exe, 'sd:/'], cwd=c, capture_output=True, text=True, check=True, env=dict(os.environ, NOOPEN=no)).stdout
        if got != 'sd:/' + want: wrong.append((what, got, want))
    c = Path(tmp) / 'one'; card(c / 'sd:', pack + nds[:1])      # a game in roms, and one entry or folder the card refuses: "roms" is never taken for empty
    for no in [dict(NOREAD=str(k)) for k in range(20)] + [dict(NOOPEN='sd:/roms/' + f) for f in ('', 'nds/')]:
        got = subprocess.run([exe, 'sd:/', '-', 'roms/', 'A.nds'], cwd=c, capture_output=True, text=True, check=True, env=dict(os.environ, **no)).stdout
        if got != '0 roms A.nds': wrong.append(('a refused read', no, got))
    return wrong
head = (root / 'romsel_dsimenutheme/arm9/source/navFirstFolder.h').read_text()
CONTROLS = [(None, None), ('here.games + 1, Levels - level, walk) > here.games) next = f', '1, Levels - level, walk) > 0) next = f'), ('if (ways > 1) next.clear();', ''), ('if (!ways && !level && !walk.refused)', 'if (false)'), ('!level && !walk.refused', '!level'), (' || walk.refused) return false', ') return false'), ('walk.refused |= errno != 0; ', ''), ('else walk.refused = true;', ''), ("if (e->d_name[0] == '.' || ", 'if ((e->d_name[0] == \'.\' && (!e->d_name[1] || e->d_name[1] == \'.\')) || '), ('NavListing::isMegaDriveName(name)', 'false'), ('if (!games || ', 'if ((!games && false) || ')]
for n, (a, b) in enumerate(CONTROLS):
    with tempfile.TemporaryDirectory() as t:
        t = Path(t).resolve(); assert a is None or head.count(a) == 1, a
        (t / 'navFirstFolder.h').write_text(head.replace(a, b) if a else head); (t / 't.cpp').write_text(code)
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-I', str(t), *[x for i in inc for x in ('-I', i)], '-o', str(t / 't'), str(t / 't.cpp')], check=True)
        wrong = check(str(t / 't'), t); assert bool(wrong) == bool(a), (a, wrong); print('PASS caught:' if a else f'PASS {len(CASES)} cards, {len(ROWS)} rows', a or '', wrong[0][0] if wrong else '')
s = (root / 'romsel_dsimenutheme/arm9/source/fileBrowse.cpp').read_text(); assert s.count('NavFirstFolder::withoutEmptyRoms(') == 2, 'the scan and the scan ahead'
