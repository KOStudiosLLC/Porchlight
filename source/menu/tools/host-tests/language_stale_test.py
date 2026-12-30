#!/usr/bin/env python3
"""A translated line may not stay behind when its English line gets another meaning: the reader of that language would be told the
old thing, while a line that is not there simply shows the English one. For every text that some language translates, the file
language-english.tsv beside this one holds the English it was translated from. Capitals, signs and line breaks do not count.

red? Say which it is, for each key that is named (APP/KEY, * at the end of KEY stands for more):
  language_stale_test.py --out APP/KEY    another meaning: takes the line out of every language, English is shown there
  language_stale_test.py --same APP/KEY   the translations still say the right thing, or were all made anew: takes the new English down
Also red: the old product name in a line, but for the texts that speak of TWiLight Menu++ itself (OWN)."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import fnmatch, pathlib, re, shutil, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / 'romsel_dsimenutheme').is_dir() or (p / 'retail').is_dir())
APPS = [('menu', 'romsel_dsimenutheme', 'language.ini'), ('settings', 'settings', 'language.ini'), ('manual', 'manual', 'language.ini'), ('in-game', 'retail', 'in_game_menu.ini')]
OWN = set('UPDATETWLMENU DESCRIPTION_UPDATETWLMENU DSIMENUPPLOGO DESCRIPTION_DSIMENUPPLOGO_1 DESCRIPTION_SPLASH_JINGLE_LENGTH DESCRIPTION_ROCKET_ROBZ_LOGO DESCRIPTION_ROCKET_ROBZ_LOGO_MACRO'.split())
OLD = re.compile(r'TWiLight Menu|TWLMenu\+\+'); LINE = re.compile(r'\s*(\w+)\s*=(.*)')


def plain(s): return re.sub(r'[^0-9a-z%+]', '', re.sub(r'\\n', '', s).lower())


def rows(path):
    """(line, key or None, text) for every line; the in-game menu has sections, RESET_GAME is in two of them"""
    section = ''; sections = path.name != 'language.ini'
    for line in path.read_bytes().decode('utf-8').splitlines(keepends=True):
        head = re.match(r'\s*\[(\w+)\]', line); m = LINE.match(line)
        if head: section = head[1] + '/' if sections else ''
        yield (line, section + m[1], m[2].strip()) if m and not head else (line, None, '')


def read(root):
    english, there = {}, {}
    for app, folder, name in APPS:
        base = root / folder / 'nitrofiles/languages'
        if not base.is_dir(): continue
        for inl in (root / folder / 'arm9/source/language.inl', root / 'universal/include' / app / 'language.inl'):   # Settings' list is shared with Home
            if not inl.exists(): continue
            for m in re.finditer(r'(?m)^\s*STRING\((\w+),\s*"((?:[^"\\]|\\.)*)"\)', inl.read_text('utf-8')):
                english[app + '/' + m[1]] = m[2].replace('\\\\', '\\').replace('\\"', '"')
        for path in sorted(base.glob('*/' + name)):
            for _, key, text in rows(path):
                if not key: continue
                if path.parent.name == 'en': english[app + '/' + key] = text
                else: there.setdefault(app + '/' + key, {})[path.parent.name] = text
    return english, there


def down(record): return dict(l.split('\t', 1) for l in record.read_text('utf-8').splitlines() if '\t' in l and not l.startswith('#'))


def write(record, known):
    record.write_text('# the English each translated text was made from; written by language_stale_test.py\n' + ''.join('%s\t%s\n' % kv for kv in sorted(known.items())), 'utf-8')


def check(root, record):
    english, there = read(root); known = down(record); bad = []
    for key, languages in sorted(there.items()):
        if key not in english: continue                      # nobody asks for it any more
        if key not in known: bad.append('%s: translated (%s), but its English is not taken down' % (key, ' '.join(languages)))
        elif plain(known[key]) != plain(english[key]): bad.append('%s: the English changed, %d translations stay behind (%s)\n      was  %s\n      is   %s' % (key, len(languages), ' '.join(languages), known[key], english[key]))
        old = [l for l, text in languages.items() if OLD.search(text)]
        if old and key.split('/')[-1] not in OWN: bad.append('%s: the old product name (%s)' % (key, ' '.join(old)))
    return bad


def take_out(root, wanted):
    n = 0
    for app, folder, name in APPS:
        for path in sorted((root / folder / 'nitrofiles/languages').glob('*/' + name)):
            if path.parent.name == 'en': continue
            all_ = list(rows(path)); keep = [l for l, key, _ in all_ if not (key and any(fnmatch.fnmatchcase(app + '/' + key, w) for w in wanted))]
            if len(keep) != len(all_): path.write_bytes(''.join(keep).encode('utf-8')); n += len(all_) - len(keep)
    return n


def main():
    record = HERE / 'language-english.tsv'; a = sys.argv[1:]
    if a and a[0] in ('--out', '--same'):
        if len(a) < 2: sys.exit(__doc__)
        english, there = read(ROOT); hit = [k for k in there if k in english and any(fnmatch.fnmatchcase(k, w) for w in a[1:])]
        for w in a[1:]:
            if not any(fnmatch.fnmatchcase(k, w) for k in hit): sys.exit('FAIL: no translated text is called ' + w)
        known = down(record) if record.exists() else {}
        if a[0] == '--out': print('taken out:', take_out(ROOT, a[1:]), 'lines'); [known.pop(k, None) for k in hit]
        else: known.update({k: english[k] for k in hit})
        write(record, known); print(len(hit), 'texts'); return 0
    bad = check(ROOT, record)
    for b in bad: print('  FAIL', b)
    if bad: print('FAIL: %d; what to do stands at the top of this file' % len(bad)); return 1
    # the check itself must be able to go red, on a copy
    english, there = read(ROOT); key = max((k for k in there if k in english and '/' in k), key=lambda k: len(there[k])); app, name = key.split('/', 1); caught = 0
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td); known = down(record)
        for what, change in (('another meaning', {key: english[key] + ' and more'}), ('never taken down', {key: None}), ('only a sign', {key: english[key].upper() + '!'})):
            k = {**known, **change}; write(td / 'r.tsv', {a: b for a, b in k.items() if b is not None})
            red = bool(check(ROOT, td / 'r.tsv')); right = red == (what != 'only a sign'); caught += right
            print('  control "%s": %s' % (what, 'right' if right else 'WRONG'))
        folder, file = next((f, n) for x, f, n in APPS if x == app); lang = sorted(there[key])[0]
        for x, f, n in APPS:
            if (ROOT / f / 'nitrofiles/languages').is_dir(): shutil.copytree(ROOT / f / 'nitrofiles/languages', td / 'tree' / f / 'nitrofiles/languages')
            if (ROOT / f / 'arm9/source/language.inl').exists(): (td / 'tree' / f / 'arm9/source').mkdir(parents=True); shutil.copy(ROOT / f / 'arm9/source/language.inl', td / 'tree' / f / 'arm9/source')
        path = td / 'tree' / folder / 'nitrofiles/languages' / lang / file; kept = path.read_bytes()
        path.write_bytes(''.join(l if k != name else re.sub('=.*', '=TWiLight Menu++', l) for l, k, _ in rows(path)).encode())
        right = any('old product name' in b for b in check(td / 'tree', record)); caught += right; print('  control "the old name": %s' % ('right' if right else 'WRONG')); path.write_bytes(kept)
        n = take_out(td / 'tree', [key]); right = n == len(there[key]) and key not in read(td / 'tree')[1]; caught += right; print('  control "taken out": %s' % ('right' if right else 'WRONG'))
    if caught != 5: print('FAIL: the check does not see what it should'); return 1
    print('PASS: %d translated texts, none behind its English' % len([k for k in there if k in english])); return 0


if __name__ == '__main__': sys.exit(main())
