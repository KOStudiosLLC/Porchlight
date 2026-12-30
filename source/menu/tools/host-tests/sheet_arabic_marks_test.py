#!/usr/bin/env python3
"""Focused actual-renderer Arabic mark and scene guard; no locale matrix."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import argparse, os, subprocess, sys, tempfile
import sheet_text_test as corpus
import system_text_layout_test as support
ROOT=Path(__file__).resolve().parents[2]
GFX=ROOT/'romsel_dsimenutheme/arm9/source/graphics'
SRC=GFX.parent
values=corpus.catalogs()[1]['ar']
def value(key): return values[key].replace('\\n','\n')
options=argparse.ArgumentParser()
options.add_argument('--capture',type=Path)
options.add_argument('--negative-controls',action='store_true')
args=options.parse_args()
env=dict(os.environ)
if args.capture:
    args.capture.mkdir(parents=True,exist_ok=True)
    env['ARABIC_MARK_CAPTURE']=str(args.capture.resolve())
with tempfile.TemporaryDirectory(prefix='sheet-arabic-',dir=os.environ.get('TMPDIR')) as directory:
    tmp=Path(directory); (tmp/'shim/common').mkdir(parents=True)
    for name,data in [('nds.h',support.SHIM_NDS),('common/logging.h',support.SHIM_LOG),('common/tonccpy.h',support.SHIM_TONC)]:
        (tmp/'shim'/name).write_text(data)
    flags=['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer']
    flags+=['-I'+str(p) for p in (tmp/'shim',GFX,SRC)]
    def compile_test(source,binary):
        subprocess.run([*flags,str(Path(__file__).with_suffix('.cpp')),str(source),'-o',str(binary)],check=True)
    binary=tmp/'test'
    compile_test(GFX/'FontGraphic.cpp',binary)
    fonts=[ROOT/'7zfile/_nds/TWiLightMenu/extras/fonts/Default'/n for n in ('small.nftr','large.nftr')]
    fonts.append(ROOT/'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr')
    test_args=[*map(str,fonts),value('INSERT_SLOT2_RAM_CART'),value('NOW_COPYING_DATA'),value('DONOT_TURNOFF_POWER')]
    result=subprocess.run([str(binary),*test_args],env=env)
    if args.negative_controls and result.returncode==0:
        original=(GFX/'FontGraphic.cpp').read_text()
        mutations={
            'remove-shadda':('if (!face || base >= text.size()) return nullptr;', 'if (mark == 0x0651 || !face || base >= text.size()) return nullptr;'),
            'remove-kasratan':('if (!face || base >= text.size()) return nullptr;', 'if (mark == 0x064D || !face || base >= text.size()) return nullptr;'),
            'erase-mark-ink':('if (marked.hasMarks && markBase < marked.marks.size() && marked.marks[markBase]) {', 'if (false && marked.hasMarks && markBase < marked.marks.size() && marked.marks[markBase]) {'),
            'break-lam-alef':("if (it > text.begin() && *(it - 1) == u'ل') {", "if (!marked.hasMarks && it > text.begin() && *(it - 1) == u'ل') {"),
            'positive-mark-advance':('return width;\n\t}\n\n\tuint x = 0;', 'return width+1;\n\t}\n\n\tuint x = 0;'),
            'ignore-mark-height':('return tileHeight + above + below;', 'return tileHeight;'),
            'detach-mark':('fontWidths[index*3] + glyph->left + col', 'fontWidths[index*3] + glyph->left + col + 8'),
            'adjacent-only-joining':('text = marked.glyphs;\n\t}\n\n\t// If RTL', 'text = logicalText;\n\t}\n\n\t// If RTL'),
        }
        for name,(old,new) in mutations.items():
            if original.count(old)!=1: raise AssertionError(f'{name}: expected one mutation anchor')
            source=tmp/(name+'.cpp');source.write_text(original.replace(old,new,1))
            negative=tmp/(name+'-test');compile_test(source,negative)
            run=subprocess.run([str(negative),*test_args],env={k:v for k,v in env.items() if k!='ARABIC_MARK_CAPTURE'},capture_output=True,text=True)
            findings=[line for line in run.stdout.splitlines() if line.startswith('FAIL ')]
            if run.returncode!=1 or not findings: raise AssertionError(f'{name}: oracle did not reject cleanly: exit={run.returncode}\n{run.stdout}\n{run.stderr}')
            print(f'NEGATIVE {name}: caught ({len(findings)} focused findings; first={findings[0]})',flush=True)
if args.capture and result.returncode==0:
    from PIL import Image
    for pgm in sorted(args.capture.glob('*.pgm')):
        with Image.open(pgm) as original:
            original.save(pgm.with_suffix('.png'))
            original.resize((original.width*3,original.height*3),Image.Resampling.NEAREST).save(pgm.with_name(pgm.stem+'-3x.png'))
if result.returncode==0:
    print('PASS sheet_arabic_marks_test',flush=True)
sys.exit(result.returncode)
