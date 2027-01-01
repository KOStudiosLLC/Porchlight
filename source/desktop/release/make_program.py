#!/usr/bin/env python3
"""The download, as one folder: make_program.py <new folder> <kit folder> <official TWiLight Menu++, unpacked> <source package> [--art] [--maker <folder of the preview maker>] [--test]
--maker: with the part that records previews. Its folder holds the recorders for Mac, Windows and Linux in "programs" (its recorder/build.sh makes them) and its own terms.
Start files on top, the program in "program", what goes on the card in "kit", everybody's terms in "licences" (from the source package).
Stops when the kit may not go out (make_kit.py --check) or a licence text is missing. --test: a kit for tests only, not checked.
--art: with the part that fetches box art from a web site."""
import argparse, json, re, shutil, subprocess, sys
from pathlib import Path
H = Path(__file__).resolve().parent; W = H.parent; REL = H.parents[1] / 'installer'
PROGRAM = {W / 'helper': ['setup.py', 'helper.py', 'card.py', 'manuals.py', 'labels.py', 'covers.py'], W / 'library': ['library.py', 'identity.py', 'pack.py'], REL: ['kit.py', 'rename_font.py']}
MAKER = ['dsclip.py', 'clip.py', 'player.py', 'chooser.py', 'README.md']; RECORDERS = ['dsclip-record-mac', 'dsclip-record-linux', 'dsclip-record.exe']
def licences(source, kit, out, maker=None):
    """Everybody's terms in one folder. A text that is missing, or an error page saved in its place, stops the download."""
    page = ''; texts = {'LICENSE.txt': source / 'LICENSE'}; out.mkdir()
    for d in [source] + [maker] * bool(maker): more = (d / 'LICENCES.md').read_text('utf-8'); page += '\n' * bool(page) + more; texts.update({n: d / 'licences' / n for n in re.findall('`licences/([^`]+)`', more)})
    for name, of in texts.items():
        text = of.read_bytes() if of.is_file() else b''
        if len(text) < 400 or b'opyright' not in text and b'CC0' not in text and b'public domain' not in text: sys.exit('make_program: %s is no licence text' % of)
        (out / name).write_bytes(text)
    for a, b in {'`licences/': '`', '`LICENSE`': '`LICENSE.txt`', '`facts/library-credits.md`': '`kit/files/library-credits.md`'}.items(): page = page.replace(a, b)
    if not (kit / 'files/library-credits.md').is_file(): sys.exit('make_program: the kit does not name the authors of its descriptions')
    (out / 'LICENCES.txt').write_text(page, 'utf-8')

def main():
    a = argparse.ArgumentParser(description=__doc__); a.add_argument('out', type=Path); a.add_argument('kit', type=Path); a.add_argument('official', type=Path); a.add_argument('source', type=Path); a.add_argument('--test', action='store_true'); a.add_argument('--art', action='store_true'); a.add_argument('--maker', type=Path); o = a.parse_args()
    if not o.test and subprocess.run([sys.executable, '-B', str(REL / 'make_kit.py'), '--check', str(o.kit), str(o.official)]).returncode: sys.exit('make_program: this kit may not go out')
    (o.out / 'program').mkdir(parents=True); licences(o.source, o.kit, o.out / 'licences', o.maker)
    for d, names in PROGRAM.items():
        for n in names + (['art.py'] if o.art and d.name == 'helper' else []): shutil.copyfile(d / n, o.out / 'program' / n)
    for n in ('Start on Windows.bat', 'Start on Mac.command', 'start-on-linux.sh'):
        d = (H / n).read_bytes(); (o.out / n).write_bytes(d.replace(b'\n', b'\r\n') if n.endswith('.bat') else d); (o.out / n).chmod(0o755)
    shutil.copytree(o.kit, o.out / 'kit')
    if o.maker:
        (o.out / 'program/maker/programs').mkdir(parents=True)
        for n in MAKER + ['programs/' + r for r in RECORDERS]:
            if not (o.maker / n).is_file(): sys.exit('make_program: %s is missing%s' % (o.maker / n, ': recorder/build.sh makes it' if '/' in n else ''))
            shutil.copyfile(o.maker / n, o.out / 'program/maker' / n); (o.out / 'program/maker' / n).chmod(0o755 if '/' in n else 0o644)
    version = json.loads((o.kit / 'kit.json').read_text('utf-8'))['version'].replace('-', ' ')
    for n in ('README.txt', 'CREDITS.txt', 'Guide.html'):                      # they say nothing about previews when the maker is not in the download
        page = (H / n).read_text('utf-8'); assert page.count('@VERSION@') == 1, n; page = page.replace('@VERSION@', version); (o.out / n).write_text(re.sub('<!--/?maker-->\n?', '', page) if o.maker else re.sub('<!--maker-->.*?<!--/maker-->\n', '', page, flags=re.S), 'utf-8')
    print(o.out, sum(p.stat().st_size for p in o.out.rglob('*') if p.is_file()) >> 20, 'MB')
if __name__ == '__main__': main()
