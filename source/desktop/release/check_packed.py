#!/usr/bin/env python3
"""Does a packed program name the person or the machine it was packed on? check_packed.py <folder with PyInstaller> <word,word,...> <program> ...   Use the same Python version it was packed with."""
import sys; sys.path.insert(0, sys.argv[1])
from PyInstaller.archive.readers import CArchiveReader, ZlibArchiveReader
import re, types, zipfile
from pathlib import Path
WORDS = sys.argv[2].lower().split(','); found = False
def names(c):
    yield c.co_filename
    for k in c.co_consts:
        if isinstance(k, types.CodeType): yield from names(k)
        elif isinstance(k, str): yield k
for f in sys.argv[3:]:
    a = CArchiveReader(f); bad = set(); n = 0; raw = 0
    for k, e in a.toc.items():
        if e[-1] == 'z':
            z = a.open_embedded_archive(k)
            for m in z.toc:
                try: c = z.extract(m)
                except Exception as x: raw += 1; continue
                if isinstance(c, types.CodeType): n += 1; bad |= {s for s in names(c) if any(w in s.lower() for w in WORDS)}
        elif e[-1] in 'bxsm': d = a.extract(k); bad |= {k + ': ' + w.decode() for w in [w.encode() for w in WORDS] if w in (d if isinstance(d, bytes) else b'')}
    for q in sorted(Path(f).parent.rglob('*')) if Path(f).with_name('_internal').is_dir() else []:   # a folder: what lies beside the program too
        if not q.is_file() or q == Path(f): continue
        parts = {q.name: q.read_bytes()}
        if q.suffix == '.zip': parts = {q.name + '/' + i: zipfile.ZipFile(q).read(i) for i in zipfile.ZipFile(q).namelist()}
        for k, d in parts.items():
            n += 1; bad |= {k + ': ' + w for w in WORDS if re.search(rb'(?<![a-z0-9])' + re.escape(w.encode()), d.lower()) and w[0] != '/' or w[0] == '/' and k.endswith('.pyc') and w.encode() in d.lower()}
    print(f, 'modules', n, 'not read', raw, 'names found', sorted(bad)[:8]); found |= bool(bad) or raw > 0
sys.exit(found)
