#!/usr/bin/env python3
"""The download for people who copy files to the card by hand: make_card_zip.py <Python download, unpacked> <official TWiLight Menu++, unpacked> <new .zip>
"SD card" in it holds what a card has after Setup put Porchlight on it: the official TWiLight Menu++ with our files in it, made by Setup's own install().
Not in it, because a copy would write over a person's own: settings, pictures taken in games, paused games. The menu and the loader make those files themselves.
The loader's empty work files are in it (nothing of a person's is ever in them): without them the first game of a new card waits for half a minute.
The official "roms" and "title" are not in it either: a Mac that replaces a folder instead of merging it would take the person's games along.
Setup's list and the official files it keeps are in it. So Setup knows such a card, brings it up to date and takes Porchlight off again.
Everything is checked against Setup before the zip gets its name."""
import json, os, shutil, sys, tempfile, time, zipfile
from pathlib import Path
CARD = 'SD card'; TAKEN = ('_nds', 'BOOT.NDS')

def tree(d): return {p.relative_to(d).as_posix(): p for p in sorted(Path(d).rglob('*')) if p.is_file() and not p.name.startswith('.')}
def official_part(official, card):
    card.mkdir(parents=True)
    for n in TAKEN: (shutil.copytree if (official / n).is_dir() else shutil.copyfile)(official / n, card / n)
def make_card(kit, down, official, card):
    official_part(official, card); kit.install(card, down / 'kit', lambda text: None)
    for n in [kit.PHOTOS, *kit.PAUSED, kit.SETTINGS]: (card / n).unlink()
    l = kit.read_list(card); l['work'].pop(kit.PHOTOS)      # what this card's owner has already is not ours; what only Porchlight ever writes is
    l.update(created_settings=False, places=sorted(kit.PLAYED)); kit.write_list(card, l)
def check(kit, down, official, card):
    k = kit.read_kit(down / 'kit'); have = tree(card); new = kit.finished(card, k, None); theirs = {n: p for n, p in tree(official).items() if n.split('/')[0] in TAKEN}
    work = [n for n in kit.WORK if n != kit.PHOTOS]; assert all(not any(have[n].read_bytes()[4:]) and have[n].stat().st_size == kit.WORK[n] for n in work)
    assert kit.look(card, down / 'kit')['state'] == 'ours', kit.look(card, down / 'kit')
    assert all(have[n].read_bytes() == d for n, d in new.items()), 'not what Setup writes'
    assert all(have[n].read_bytes() == p.read_bytes() for n, p in theirs.items() if n not in new), 'not the official files'
    more = set(have) - set(new) - set(theirs) - {kit.LIST} - set(work); assert all(n.startswith(kit.KEPT) and have[n].read_bytes() == theirs[n[len(kit.KEPT):]].read_bytes() for n in more), more
    assert kit.undo(card, lambda text: None) == [] and {n: kit.sum_of(p) for n, p in tree(card).items()} == {n: kit.sum_of(p) for n, p in theirs.items()}, 'Setup does not get back to the official menu'
    return len(new)

def main():
    if len(sys.argv) != 4: sys.exit(__doc__)
    down, official, out = map(Path, sys.argv[1:]); H = Path(__file__).resolve().parent
    if out.exists(): sys.exit('make_card_zip: %s is there already' % out)
    sys.path.insert(0, str(down / 'program')); import kit
    k = kit.read_kit(down / 'kit'); when = time.gmtime(int(os.environ.get('SOURCE_DATE_EPOCH') or time.time()))[:6]
    with tempfile.TemporaryDirectory(dir=out.parent) as t:
        top = Path(t) / 'zip'; make_card(kit, down, official, top / CARD)
        page = (H / 'README-card.txt').read_text('utf-8').replace('@VERSION@', k['version'].replace('-', ' ')).replace('@OFFICIAL@', k['official']['name'])
        (top / 'README.txt').write_bytes(page.replace('\n', '\r\n').encode())
        credit = (down / 'CREDITS.txt').read_text('utf-8').replace('kit/files/library-credits.md', 'licences/library-credits.md') + '\nThis zip also holds %s itself, unchanged where Porchlight has no file\nof its own. Its source and credits: https://github.com/DS-Homebrew/TWiLightMenu\n' % k['official']['name']
        (top / 'CREDITS.txt').write_bytes(credit.encode()); shutil.copytree(down / 'licences', top / 'licences'); shutil.copyfile(down / 'kit/files/library-credits.md', top / 'licences/library-credits.md')
        part = Path(t) / 'part.zip'
        with zipfile.ZipFile(part, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for p in sorted(top.rglob('*')):
                if p.name.startswith('.'): continue
                n = p.relative_to(top).as_posix() + '/' * p.is_dir(); i = zipfile.ZipInfo(n, when); i.create_system = 3; i.external_attr = (0o40755 << 16 | 16) if p.is_dir() else 0o100644 << 16; i.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(i, b'' if p.is_dir() else p.read_bytes())
        with zipfile.ZipFile(part) as z: z.extractall(Path(t) / 'again')
        n = check(kit, down, official, Path(t) / 'again' / CARD); part.rename(out)
    print('PASS %s: %d files as Setup writes them, %.1f MB; Setup knows the card and takes Porchlight off again' % (out.name, n, out.stat().st_size / 1e6))
if __name__ == '__main__': main()
