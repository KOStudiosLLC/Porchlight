#!/usr/bin/env python3
"""Real production rename layout, all 34 locales, cached and uncached NFTR."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import json
from pathlib import Path
import re
import subprocess
import tempfile
import system_text_layout_test as support
root=Path(__file__).resolve().parents[2]
arm=root/'romsel_dsimenutheme/arm9'
gfx=arm/'source/graphics'
base={m[1]:json.loads(m[2]) for m in re.finditer(r'STRING\((\w+),\s*("(?:[^"\\]|\\.)*")\)',(arm/'source/language.inl').read_text())}
rows=[]
for ini in sorted((root/'romsel_dsimenutheme/nitrofiles/languages').glob('*/language.ini')):
    values=base.copy()
    for line in ini.read_text().splitlines():
        k,sep,v=line.partition('=')
        if sep and v.strip():values[k.strip()]=v.strip().replace('\\n','\n')
    rows.append([ini.parent.name]+[values[k] for k in ('RN_TITLE','RN_RENAME','RN_EDIT','RN_CANT','RN_OPTIONS','FO_CANCEL','FO_DELETE','FO_HIDE','SELECT_MENU')]+[values[f'FO_WORD_{i}'] for i in range(48,56)]+[values['FO_WORD_9'],values['RN_FAVOURITES']])
with tempfile.TemporaryDirectory(prefix='rename-font-') as d:
    tmp=Path(d);(tmp/'shim/common').mkdir(parents=True)
    (tmp/'shim/nds.h').write_text(support.SHIM_NDS)
    (tmp/'shim/common/logging.h').write_text(support.SHIM_LOG)
    (tmp/'shim/common/tonccpy.h').write_text(support.SHIM_TONC)
    (tmp/'rename_languages.inc').write_text('static const std::vector<std::vector<std::string>> locales={\n'+',\n'.join('{'+','.join(json.dumps(v,ensure_ascii=False) for v in row)+'}' for row in rows)+'\n};\n')
    font=tmp/'rename.nftr'
    subprocess.run(['python3',str(root/'tools/build-rename-font.py'),str(font)],check=True)
    exe=tmp/'probe'
    subprocess.run(['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=undefined',
        '-I'+str(tmp),'-I'+str(tmp/'shim'),'-I'+str(arm/'include'),'-I'+str(arm/'source'),'-I'+str(gfx),
        str(Path(__file__).with_suffix('.cpp')),str(gfx/'FontGraphic.cpp'),str(gfx/'TextEntry.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),str(root),str(font)],check=True)
