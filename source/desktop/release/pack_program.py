#!/usr/bin/env python3
"""The download for people without Python: pack_program.py <download folder of make_program.py> <folder with PyInstaller> <new folder>
Run on the system it is for. The Python files in "program" are replaced by one program with everything in it; the rest is copied.
On a Mac they stay beside it: the program is for Apple's own processors, an Intel Mac takes the Python files. Use a Python made for old
systems too (python.org's or uv's, not Homebrew's), or the program only starts on this Mac's own macOS and newer."""
import importlib.metadata, os, re, shutil, subprocess, sys, sysconfig, tempfile
from pathlib import Path
down, tools, out = (Path(a).resolve() for a in sys.argv[1:4]); src = down / 'program'
WITH_MAKER = (src / 'maker').is_dir(); MANUALS = (src / 'manuals.py').is_file(); RECORDER = {'win32': 'dsclip-record.exe', 'darwin': 'dsclip-record-mac'}.get(sys.platform, 'dsclip-record-linux')      # only the one for this system goes in
MAC = sys.platform == 'darwin'   # one file there: macOS asks about every library of a downloaded folder by itself
if out.exists(): sys.exit('%s is there already' % out)
def terms(name):
    """The licence text of a package that goes into the program."""
    d = next((d for d in importlib.metadata.distributions(path=[str(tools)]) if d.metadata['Name'].lower() == name.lower()), None)
    found = {}
    for f in d.files if d else []:                                             # pypdfium2 has a folder of them, one for each part of PDFium
        if f.name.upper().startswith(('LICEN', 'COPYING')) or '.dist-info/licenses/' in f.as_posix(): found.setdefault(Path(d.locate_file(f)).read_bytes(), f.as_posix().split('/licenses/')[-1])
    if not found: sys.exit('pack_program: no licence text of %s' % name)
    return b'\n\n'.join(b'==== %s\n\n' % n.encode() * (len(found) > 1) + t for t, n in found.items())
python = next((p for p in (Path(sys.base_prefix) / 'LICENSE.txt', Path(sysconfig.get_path('stdlib')) / 'LICENSE.txt') if p.is_file()), None) or sys.exit('pack_program: no licence text of Python')
LICENCES = {'Python': ('Python and the libraries it brings', 'the Python Software Foundation and others', python.read_bytes()), 'PyInstaller': ('PyInstaller, the part that starts the program', 'the PyInstaller team', terms('pyinstaller')),
            **({n: (what, who, terms(n)) for n, what, who in [('numpy', 'NumPy and the libraries it brings', 'the NumPy developers and others'), ('Pillow', 'Pillow and the libraries it brings, FreeType among them', 'Jeffrey A. Clark and contributors, the FreeType project and others')] * (WITH_MAKER or MANUALS)
               + [('lz4', 'lz4 for Python and LZ4', 'Jonathan Underwood, Yann Collet and others')] * WITH_MAKER + [('pypdfium2', 'pypdfium2 and PDFium, with the libraries it brings', 'the pypdfium2 team, the PDFium authors and others')] * MANUALS})}
with tempfile.TemporaryDirectory() as t:
    cmd = [sys.executable, '-m', 'PyInstaller', '--noconfirm', '--onefile' if MAC else '--onedir', '--console', '--name', 'porchlight', '--paths', str(src), '--distpath', t + '/dist', '--workpath', t + '/work', '--specpath', t, '--log-level', 'WARN',
           '--exclude-module', 'tkinter', '--exclude-module', 'pytest']
    identity = os.environ.get('PORCHLIGHT_DEVELOPER_ID')
    if MAC and identity:
        if not re.fullmatch(r'[0-9A-Fa-f]{40}', identity): sys.exit('Use the certificate SHA-1 identifier for PORCHLIGHT_DEVELOPER_ID')
        cmd += ['--codesign-identity', identity]  # Sign the embedded libraries as well as the launcher.
    if os.name == 'posix': cmd += ['--exclude-module', sysconfig._get_sysconfigdata_name()]   # how this Python was built: names its folder here, and nothing asks for it
    for x in ('art', 'rename_font'): cmd += ['--hidden-import', x] if (src / (x + '.py')).exists() else []
    art = (src / 'art.py').exists()
    if WITH_MAKER:
        for f in sorted((src / 'maker').glob('*.py')): cmd += ['--add-data', '%s%smaker' % (f, os.pathsep)]
        cmd += ['--add-binary', '%s%smaker/programs' % (src / 'maker/programs' / RECORDER, os.pathsep), '--exclude-module', 'PIL._avif']      # nobody's picture here is an AVIF: 4 MB less
        cmd += ['--paths', str(src / 'maker'), '--hidden-import', 'dsclip', '--hidden-import', 'PIL.PngImagePlugin']        # read for what they import: they run as files, which PyInstaller does not look into
    elif not MANUALS: cmd += ['--exclude-module', 'numpy'] + ['--exclude-module', 'PIL'] * (not art)
    if MANUALS: cmd += [x for n in ('manuals', 'labels', 'covers', 'PIL.ImageDraw', 'PIL.ImageFont', 'PIL.ImageOps', 'PIL.PngImagePlugin', 'PIL.JpegImagePlugin') for x in ('--hidden-import', n)] + ['--collect-all', 'pypdfium2', '--collect-all', 'pypdfium2_raw']      # a PDF's pages
    if not art: cmd += ['--exclude-module', '_ssl', '--exclude-module', '_hashlib']          # nothing there goes to the web: no OpenSSL
    r = subprocess.run(cmd + [str(src / 'setup.py')], env=dict(os.environ, PYTHONPATH=str(tools), PYINSTALLER_CONFIG_DIR=t + '/config'))
    if r.returncode: sys.exit('PyInstaller ended with %d' % r.returncode)
    if WITH_MAKER:
        r = subprocess.run([str(Path(t) / 'dist' / ('porchlight' if MAC else 'porchlight/porchlight' + '.exe' * (os.name == 'nt'))), '--make-preview', '--help'], capture_output=True, encoding='utf-8', errors='replace')
        if r.returncode or '--still' not in r.stdout: sys.exit('pack_program: the packed preview maker does not start\n' + r.stderr[-600:])
    if sys.platform == 'linux':                                                # what the program asks of the system's own library: 2.28 is from 2018
        new = max((int(n) for p in (Path(t) / 'dist/porchlight').rglob('*') if p.is_file() for n in re.findall(rb'GLIBC_2[.](\d+)', p.read_bytes())), default=0)
        if new > 28: sys.exit('pack_program: this Python asks for glibc 2.%d, older Linux systems do not have it. Use one of python-build-standalone (uv)' % new)
    shutil.copytree(down, out, ignore=lambda d, n: ['program'] if Path(d) == down and not MAC else [])
    if MAC: shutil.copy2(Path(t) / 'dist/porchlight', out / 'program')
    if MAC and WITH_MAKER:
        for n in ('dsclip-record-linux', 'dsclip-record.exe'): (out / 'program/maker/programs' / n).unlink()
    if not MAC: shutil.copytree(Path(t) / 'dist/porchlight', out / 'program', symlinks=True)
    guide = out / 'Guide.html'; text, n = re.subn('<!--python-->.*?<!--/python-->\n', '<li>On a Mac with an Intel processor: Python 3.9 or newer, a free program from python.org.</li>\n' if MAC else '', guide.read_text('utf-8'), flags=re.S)
    if n != 1: sys.exit('pack_program: the guide does not name Python where it should')
    guide.write_text(text, 'utf-8')                                            # what is packed needs none
    page = out / 'licences/LICENCES.txt'; page.write_text(page.read_text('utf-8').rstrip() + ''.join('\n| %s | %s | `%s.txt` |' % (what, who, n) for n, (what, who, _) in LICENCES.items()) + '\n', 'utf-8')
    for n, (_, _, text) in LICENCES.items(): (out / 'licences' / (n + '.txt')).write_bytes(text)
print(out, sum(p.stat().st_size for p in (out / 'program').rglob('*') if p.is_file()) >> 20, 'MB of program')
