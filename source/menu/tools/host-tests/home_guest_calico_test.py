#!/usr/bin/env python3
"""The vendored Calico files are upstream byte for byte outside their guest blocks.

A Home guest links Calico in guest mode (universal/home_guest/README.md). Two
upstream files are carried in universal/home_guest/calico with local changes,
each change inside a marked block:

    // ---- home-guest note begin ----        the file's own note (dropped)
    ...
    // ---- home-guest note end ----
    #if CALICO_GUEST_MODE // home-guest      the guest's code (dropped)
    ...
    #else // home-guest                      upstream's code (kept)
    ...
    #endif // home-guest

This test drops the note and the guest part of every block, keeps the #else
part, and requires the sha256 of what is left to equal the file at upstream
devkitPro/calico 81b75e3 (calico 1.2.0-1, the archive the menu links). COPYING
must be upstream's verbatim, and every file under calico/source must be listed
here (a new vendored file needs its upstream hash).

Negative controls: one changed byte in upstream text, in the kept #else part
and in COPYING must each fail, and so must a block with its #else marker
removed. A changed byte in the guest part must not (that is what the blocks are
for). Needs python3 only.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CALICO = ROOT / 'universal' / 'home_guest' / 'calico'
UPSTREAM = '81b75e314d57ed1784545e28554e567f26f572f1'
# sha256 of each file at upstream 81b75e3.
VENDORED = {
    'source/nds/irq_handler.32.s': '6cbb26f59761aae141a328f66fc196bca05771ae9cf3ca74991fdd8cb4da7c97',
    'source/system/newlib_syscalls.c': 'e2ba51243b4b5aa1cd4be7ea581c9a07514b53c52a1cf1f3beb3a3d4c2995ad4',
}
VERBATIM = {
    'COPYING': '7da59a8c1cf34798793829576e33849a1dc640f8b093baa21ad80c92bef0289e',
}
NOTE_BEGIN = '// ---- home-guest note begin ----'
NOTE_END = '// ---- home-guest note end ----'
IF, ELSE, ENDIF = '#if CALICO_GUEST_MODE // home-guest', '#else // home-guest', '#endif // home-guest'


def fail(msg):
    print('FAIL home_guest_calico_test: ' + msg)
    sys.exit(1)


def reduce(text):
    """(upstream text, problems, block count): the note and each block's guest
    part dropped, the #else part kept. Marker lines must be exact and in order."""
    lines = text.splitlines(keepends=True)
    out, problems, state, blocks = [], [], 'upstream', 0
    for n, line in enumerate(lines, 1):
        s = line.rstrip('\r\n')
        if s == NOTE_BEGIN:
            if n != 1:
                problems.append('line %d: the note does not start the file' % n)
            state = 'note'
        elif s == NOTE_END:
            if state != 'note':
                problems.append('line %d: note end without its begin' % n)
            state = 'upstream'
        elif state == 'note':
            continue
        elif s == IF:
            if state != 'upstream':
                problems.append('line %d: a home-guest block opens inside another' % n)
            state = 'guest'
            blocks += 1
        elif s == ELSE:
            if state != 'guest':
                problems.append('line %d: #else // home-guest outside a block' % n)
            state = 'else'
        elif s == ENDIF:
            if state != 'else':
                problems.append('line %d: #endif // home-guest without its #else // home-guest' % n)
            state = 'upstream'
        elif 'home-guest' in s and s.lstrip().startswith('#'):
            problems.append('line %d: a home-guest marker in no known form: %s' % (n, s.strip()))
        elif state != 'guest':
            out.append(line)
    if state != 'upstream':
        problems.append('the file ends inside a %s' % ('note' if state == 'note' else 'home-guest block'))
    return ''.join(out), problems, blocks


def check(files):
    """files: relative path -> bytes. Returns the failures."""
    fails = []
    for rel, want in sorted(VENDORED.items()):
        if rel not in files:
            fails.append('%s: missing' % rel)
            continue
        try:
            text = files[rel].decode('utf-8')
        except UnicodeDecodeError:
            fails.append('%s: not UTF-8' % rel)
            continue
        if not text.startswith(NOTE_BEGIN):
            fails.append('%s: no home-guest note at the top (where it came from, what changed, the license)' % rel)
        up, problems, _ = reduce(text)
        fails += ['%s: %s' % (rel, p) for p in problems]
        got = hashlib.sha256(up.encode('utf-8')).hexdigest()
        if got != want:
            fails.append('%s: outside its home-guest blocks it is not upstream %s (sha256 %s, expected %s)'
                         % (rel, UPSTREAM[:7], got, want))
    for rel, want in sorted(VERBATIM.items()):
        got = hashlib.sha256(files.get(rel, b'')).hexdigest()
        if got != want:
            fails.append('%s: not upstream %s verbatim (sha256 %s, expected %s)' % (rel, UPSTREAM[:7], got, want))
    for rel in sorted(files):
        if rel.startswith('source/') and rel not in VENDORED:
            fails.append('%s: a vendored Calico file this test has no upstream hash for; add it to VENDORED' % rel)
    return fails


def load():
    files = {}
    for p in sorted(CALICO.rglob('*')):
        rel = str(p.relative_to(CALICO))
        if p.is_file() and (rel.startswith('source/') or rel in VERBATIM):
            files[rel] = p.read_bytes()
    return files


def flip(data, at):
    b = bytearray(data)
    b[at] = ord('#') if b[at] != ord('#') else ord('@')
    return bytes(b)


def offset_of(data, marker_line):
    """The byte offset of the first non-blank character on the first non-blank,
    non-marker line after the first exact marker_line."""
    lines = data.decode('utf-8').splitlines(keepends=True)
    for k, line in enumerate(lines):
        if line.rstrip('\r\n') == marker_line:
            j = k + 1
            while lines[j].strip() == '' or 'home-guest' in lines[j]:
                j += 1
            start = sum(len(x.encode('utf-8')) for x in lines[:j])
            return start + len(lines[j]) - len(lines[j].lstrip())
    raise KeyError(marker_line)


def main():
    files = load()
    fails = check(files)
    if fails:
        for f in fails:
            print('  ' + f)
        fail('%d problem(s) in the vendored Calico files' % len(fails))
    blocks = {rel: reduce(files[rel].decode('utf-8'))[2] for rel in VENDORED}
    print('vendored Calico: %s equal upstream %s outside their home-guest blocks; COPYING verbatim; '
          'no other file under calico/source' % (
              ', '.join('%s (%d block%s)' % (rel, n, '' if n == 1 else 's') for rel, n in sorted(blocks.items())),
              UPSTREAM[:7]))

    controls = []
    for rel in sorted(VENDORED):
        data = files[rel]
        controls.append(('%s: one byte changed in upstream text' % rel, rel, flip(data, offset_of(data, NOTE_END))))
        controls.append(('%s: one byte changed in the kept #else part' % rel, rel, flip(data, offset_of(data, ELSE))))
        text = data.decode('utf-8')
        controls.append(('%s: a block with its #else marker removed' % rel, rel,
                         text.replace(ELSE + '\n', '', 1).encode('utf-8')))
    controls.append(('COPYING: one byte changed', 'COPYING', flip(files['COPYING'], len(files['COPYING']) // 2)))
    caught = 0
    for name, rel, data in controls:
        if data == files[rel]:
            fail('control "%s" changed nothing; update it' % name)
        cfails = check(dict(files, **{rel: data}))
        if not cfails:
            fail('negative control not caught: %s' % name)
        print('negative control caught: %s: %s' % (name, cfails[0][:140]))
        caught += 1
    for rel in sorted(VENDORED):
        data = files[rel]
        guest = flip(data, offset_of(data, IF))
        cfails = check(dict(files, **{rel: guest}))
        if cfails:
            fail('a byte changed in the guest part of %s failed the check: %s' % (rel, cfails[0]))
        print('positive control: a byte changed in the guest part of %s still passes' % rel)
    print('PASS home_guest_calico_test: the vendored Calico files are upstream %s outside their home-guest blocks; '
          '%d of %d negative controls caught' % (UPSTREAM[:7], caught, len(controls)))


if __name__ == '__main__':
    main()
