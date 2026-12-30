#!/usr/bin/env python3
"""The facts file (include/navFacts.h) under sanitizers, over a file made here to the layout, with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import struct, subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]
INC = ROOT / 'romsel_dsimenutheme/arm9/include'
def h(t):
    v = 2166136261
    for b in t.encode(): v = (v ^ b) * 16777619 & 0xFFFFFFFF
    return v
def make():
    rec = lambda t, y, d, s: '\0'.join([t, 'Maker', y, 'Action', d, s]).encode()
    rows = [('A%03d' % i, 'game %d' % i, rec('Game %d' % i, '2006', 'Text é %d' % i, 'Wikipedia' if i % 2 else '')) for i in range(700)]
    pool, ids, names = b'', [], []
    for i, n, r in rows + [('', 'スーパープリンセスピーチ', rec('Peach', '2005', '', ''))]:
        if i: ids.append((int.from_bytes(i.encode(), 'big'), len(pool)))
        names.append((h(n), len(pool))); pool += struct.pack('<H', len(r)) + r
    names.sort(); tops = [t[::64] for t in (ids, names)]; a = 32 + 4 * sum(map(len, tops)); b = a + 8 * len(ids); c = b + 8 * len(names)
    return b'TWFACTS1' + struct.pack('<6I', len(ids), len(names), a, b, c, c + len(pool)) + b''.join(struct.pack('<I', k) for t in tops for k, _ in t) + b''.join(struct.pack('<2I', *r) for t in (ids, names) for r in t) + pool
flags = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-Wno-unused-function']
variants = [('real', None, None), ('next-block', 'word(i * 4) <= key', 'word(i * 4) < key'), ('cut-file-trusted', ' || word(28) != size', ''),
    ('record-place-trusted', 'at > size - records - 2 || ', ''), ('capitals-matter', 'NavGameIdentity::words(title)', 'std::vector<std::string>{std::string(title)}')]
with tempfile.TemporaryDirectory(prefix='facts-') as tmp:
    pack = Path(tmp) / 'library.pack'; pack.write_bytes(make())
    for name, old, new in variants:
        work = Path(tmp) / name; work.mkdir(); text = (INC / 'navFacts.h').read_text()
        if old: assert text.count(old) == 1, (name, text.count(old)); text = text.replace(old, new)
        (work / 'navFacts.h').write_text(text)
        test = (ROOT / 'tools/host-tests/nav_facts_test.cpp').read_text()
        if name == 'record-place-trusted': test = test.replace('return false; if (n) memcpy', 'assert(!"a read past the end"); if (n) memcpy')
        (work / 'test.cpp').write_text(test)
        subprocess.run(['c++', *flags, '-I' + str(work), '-I' + str(INC), str(work / 'test.cpp'), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check'), str(pack)], capture_output=True, text=True)
        if not old: print(r.stdout, end=''); assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and ('ssertion' in r.stderr or 'Sanitizer' in r.stderr), (name, r.stdout, r.stderr); print('PASS caught negative control:', name)
