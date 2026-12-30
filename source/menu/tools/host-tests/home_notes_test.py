#!/usr/bin/env python3
"""Notes from Home (common/homeNotes.h): power cuts, a pulled card, old notes against newer choices, on the loader's own record writer.
--bootstrap: the loader's source folder, as for home_settings_store_test.py; without it the copy in loader-headers/ (not in git: retail/common/include of the loader). Copies with one rule broken must fail. No ARM compiler or emulator."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse, os, pathlib, subprocess, sys, tempfile
p = argparse.ArgumentParser(); root = pathlib.Path(__file__).resolve().parents[2]
p.add_argument('--bootstrap', type=pathlib.Path, default=root / 'loader-headers'); a = p.parse_args()
if not (a.bootstrap / 'retail/common/include/home_settings_service.h').exists(): sys.exit('FAIL: no loader source in ' + str(a.bootstrap))
SOURCE = 'universal/source/common/homeNotes.cpp'; TEST = 'tools/host-tests/home_notes_test.cpp'
text = (root / SOURCE).read_text()
broken = {
    'an old note counts again': ('        if (n.number <= seen) continue;\n', '', 2),
    'notes in the order of their places': ('std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.number < b.number; });', '', 1),
    'a game played again stays gone': ('n.value[FieldGone] && pathOf(', 'pathOf(', 1),
    '"Show in folders" is not in the note': ('browseAll = n.value[FieldBrowse]; ', '', 1),
    'emptied before both files are saved': ('    if (notes.back().number > seen) return;\n', '', 1),
}
def run(source, folder):
    t = pathlib.Path(folder)
    for name, body in ((SOURCE, source), (TEST, (root / TEST).read_text())):
        (t / name).parent.mkdir(parents=True, exist_ok=True); (t / name).write_text(body)
    subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++17', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
        '-I', root / 'universal/include', '-I', root / 'universal/home_guest/include', '-I', a.bootstrap.resolve() / 'retail/common/include',
        t / TEST, '-o', t / 'test'], check=True)
    return subprocess.run([t / 'test'], cwd=t, capture_output=True, text=True, timeout=60)
with tempfile.TemporaryDirectory(prefix='home-notes-') as t:
    r = run(text, t)
    if r.returncode: sys.exit('FAIL: ' + (r.stderr or r.stdout))
    print(r.stdout.strip())
for name, (old, new, times) in broken.items():
    if text.count(old) != times: sys.exit('FAIL: this rule is no longer found: ' + name)
    with tempfile.TemporaryDirectory(prefix='home-notes-') as t:
        r = run(text.replace(old, new), t)
        if r.returncode == 0 or 'ssertion' not in r.stderr: sys.exit('FAIL: not caught: ' + name)
        print('caught:', name)
print('PASS: notes from Home, %d broken rules caught' % len(broken))
