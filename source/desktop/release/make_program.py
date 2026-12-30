#!/usr/bin/env python3
"""The download, as one folder: make_program.py <new folder> <kit folder> <official TWiLight Menu++, unpacked> <source package> [--art] [--maker <folder of the preview maker>] [--test]
Start files on top, the program in "program", what goes on the card in "kit", everybody's terms in "licences" (from the source package).
Stops when the kit may not go out (make_kit.py --check) or a licence text is missing. --test: a kit for tests only, not checked.
--art: with the part that fetches box art from a web site."""
import argparse, re, shutil, subprocess, sys
from pathlib import Path
H = Path(__file__).resolve().parent; W = H.parent; REL = H.parents[1] / 'installer'
PROGRAM = {W / 'helper': ['setup.py', 'helper.py', 'card.py'], W / 'library': ['library.py', 'identity.py', 'pack.py'], REL: ['kit.py', 'rename_font.py']}
def licences(source, kit, out):
    """Everybody's terms in one folder. A text that is missing, or an error page saved in its place, stops the download."""
    page = (source / 'LICENCES.md').read_text('utf-8'); named = re.findall('`licences/([^`]+)`', page); out.mkdir()
    for name, of in {'LICENSE.txt': source / 'LICENSE', **{n: source / 'licences' / n for n in named}}.items():
        text = of.read_bytes() if of.is_file() else b''
        if len(text) < 400 or b'opyright' not in text and b'CC0' not in text: sys.exit('make_program: %s is no licence text' % of)
        (out / name).write_bytes(text)
    for a, b in {'`licences/': '`', '`LICENSE`': '`LICENSE.txt`', '`facts/library-credits.md`': '`kit/files/library-credits.md`'}.items(): page = page.replace(a, b)
    if not (kit / 'files/library-credits.md').is_file(): sys.exit('make_program: the kit does not name the authors of its descriptions')
    (out / 'LICENCES.txt').write_text(page, 'utf-8')

def main():
    a = argparse.ArgumentParser(description=__doc__); a.add_argument('out', type=Path); a.add_argument('kit', type=Path); a.add_argument('official', type=Path); a.add_argument('source', type=Path); a.add_argument('--test', action='store_true'); a.add_argument('--art', action='store_true'); a.add_argument('--maker', type=Path); o = a.parse_args()
    if not o.test and subprocess.run([sys.executable, '-B', str(REL / 'make_kit.py'), '--check', str(o.kit), str(o.official)]).returncode: sys.exit('make_program: this kit may not go out')
    (o.out / 'program').mkdir(parents=True); licences(o.source, o.kit, o.out / 'licences')
    for d, names in PROGRAM.items():
        for n in names + (['art.py'] if o.art and d.name == 'helper' else []): shutil.copyfile(d / n, o.out / 'program' / n)
    for n in ('Start on Windows.bat', 'Start on Mac.command', 'start-on-linux.sh'):
        d = (H / n).read_bytes(); (o.out / n).write_bytes(d.replace(b'\n', b'\r\n') if n.endswith('.bat') else d); (o.out / n).chmod(0o755)
    shutil.copytree(o.kit, o.out / 'kit')
    for name in ('README.txt', 'CREDITS.txt'):
        shutil.copyfile(H / name, o.out / name)
    if o.maker: shutil.copytree(o.maker, o.out / 'program/maker', ignore=shutil.ignore_patterns('__pycache__', '.DS_Store'))
    page = (H / 'Guide.html').read_text('utf-8')                               # says nothing about previews when the maker is not in the download
    (o.out / 'Guide.html').write_text(re.sub('<!--/?maker-->', '', page) if o.maker else re.sub('<!--maker-->.*?<!--/maker-->\n', '', page, flags=re.S), 'utf-8')
    print(o.out, sum(p.stat().st_size for p in o.out.rglob('*') if p.is_file()) >> 20, 'MB')
if __name__ == '__main__': main()
