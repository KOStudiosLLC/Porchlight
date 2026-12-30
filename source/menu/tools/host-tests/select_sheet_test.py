#!/usr/bin/env python3
"""SELECT's real model, arbiter observer, OBJ painter and all-language text.

The repository guard uses the shipped Default font, with rejecting
mutations enabled. Pass --fonts-root for captured stock small.nftr and Persona
small-dsi.nftr in sd-default/ and persona/. No host font metrics are substituted.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse,json,os,re,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'romsel_dsimenutheme/arm9/source'
TEST=Path(__file__).resolve().parent/'select_sheet'

def main():
 p=argparse.ArgumentParser();p.add_argument('--fonts-root',type=Path);p.add_argument('--negative',action=argparse.BooleanOptionalAction,default=True);a=p.parse_args()
 compiler=os.environ.get('CXX','clang++')
 with tempfile.TemporaryDirectory(prefix='select-sheet-host-') as tmp:
  t=Path(tmp);(t/'common').mkdir()
  (t/'nds.h').write_text('#pragma once\n#include <stdint.h>\n#include <stdio.h>\ntypedef uint8_t u8;typedef int8_t s8;typedef uint16_t u16;typedef int16_t s16;typedef uint32_t u32;typedef int32_t s32;typedef uint64_t u64;typedef int64_t s64;typedef unsigned int uint;\n#define ITCM_CODE\n')
  (t/'common/logging.h').write_text('#pragma once\n#define logPrint(...) ((void)0)\n')
  (t/'common/tonccpy.h').write_text('#pragma once\n#include <cstring>\n#define tonccpy std::memcpy\n#define toncset std::memset\n')
  view=(SRC/'navSelectSheetView.cpp').read_text()
  begin=view.index('void navSelectViewSample(');end=view.index('\n}',begin)+2
  (t/'sample_fixture.inc').write_text(view[begin:end]+'\n')
  def decode(v):
   v=v.replace('\\n',' ')
   for k,n in [('A',0),('B',1),('X',2),('Y',3),('x',2),('y',3)]:v=v.replace('\\'+k,chr(0xe000+n))
   return v
  defaults={k:decode(json.loads(v)) for k,v in re.findall(r'STRING\((\w+),\s*("(?:[^"\\]|\\.)*")\)',(SRC/'language.inl').read_text())}
  pages=[];home_pages=[]
  library=(SRC/'navLibrary.cpp').read_text()
  assert 'std::string hint = kept ? "" : STR_HOME_PREFERENCES_TRANSIENT;' in library
  assert 'navSelectViewText("Preferences",hint,' in library
  def hint_value(lines,locale):
   entries=[v.strip() for line in lines for k,eq,v in [line.partition('=')] if eq and k.strip()=='HOME_PREFERENCES_TRANSIENT']
   assert len(entries)==1 and entries[0], 'missing/duplicate transient hint: '+locale
   assert locale=='en' or entries[0]!=defaults['HOME_PREFERENCES_TRANSIENT'], 'English fallback: '+locale
   return decode(entries[0])
  for ini in sorted((ROOT/'romsel_dsimenutheme/nitrofiles/languages').glob('*/language.ini')):
   d=defaults.copy()
   lines=ini.read_text().splitlines()
   hint=hint_value(lines,ini.parent.name)
   home_pages.append([ini.parent.name,'Preferences',hint,['Start screen','Show in folders','Preview','Preview sound']])
   for line in ini.read_text().splitlines():
    k,eq,v=line.partition('=')
    if eq and v.strip():d[k.strip()]=decode(v.strip())
   for slot in ['SWITCH_TO_MICRO_SD','SWITCH_TO_SD','SWITCH_TO_SLOT_1','NO_SLOT_1','LAUNCH_SLOT_1']:
    for system in ['LEAVE_TO_SYSTEM_MENU','3DS_HOME_MENU']:
     words=[d[k] for k in [system,'TWLMENU_SETTINGS',slot,'OPEN_MANUAL']]+['']
     pages.append([ini.parent.name,d['SELECT_MENU'],'\ue002 '+d['FO_NEW_FOLDER'],words])
  # Exercise the deliberately long-header branch even when today's translations fit one line.
  pages.append(['fixture_long_header','SELECT menu preferences','\ue002 New folder settings',['Leave to System Menu','DSi Menu','TWLMenu++ Settings','Launch Slot-1 card','Open Manual']])
  q=lambda x:json.dumps(x,ensure_ascii=False)
  h='struct PageData {const char *lang,*title,*hint,*words[5];};\nconst PageData pages[]={\n'
  h+=''.join('{'+','.join(map(q,row[:3]))+',{'+','.join(map(q,row[3]))+'}},\n' for row in pages)+'};\n'
  h+='const PageData homePages[]={\n'
  h+=''.join('{'+','.join(map(q,row[:3]))+',{'+','.join(map(q,row[3]))+'}},\n' for row in home_pages)+'};\n'
  (t/'fixtures.hpp').write_text(h)
  # Data negatives must reject before the normal language loader could fall back.
  for bad,locale in [([], 'fr'),(['HOME_PREFERENCES_TRANSIENT='+defaults['HOME_PREFERENCES_TRANSIENT']],'fr')]:
   try:hint_value(bad,locale)
   except AssertionError:print('REJECTED missing/English catalog hint',locale,flush=True)
   else:raise AssertionError('missing/English hint silently accepted')
  compact=ROOT/'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr'
  fonts=[ROOT/'7zfile/_nds/TWiLightMenu/extras/fonts/Default/small.nftr']
  if a.fonts_root:fonts += [a.fonts_root/'sd-default/small.nftr',a.fonts_root/'persona/small-dsi.nftr']
  for font in fonts:
   if not font.is_file():raise SystemExit('Required real font missing: '+str(font))
   print('FONT',font,flush=True)
  flags=['-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(t),'-I'+str(SRC),'-I'+str(SRC/'graphics'),'-I'+str(ROOT/'universal/include')]
  def run(kind,macro=None,font_cpp=None):
   binary=t/kind
   cmd=[compiler,*flags,str(TEST/(kind+'.cpp')),'-o',str(binary)]
   if kind=='layout':cmd.append(str(font_cpp or SRC/'graphics/FontGraphic.cpp'))
   if macro:cmd.append('-D'+macro)
   built=subprocess.run(cmd,capture_output=True,text=True)
   if built.returncode:raise AssertionError(built.stdout+built.stderr)
   params=[[str(f),str(compact)] for f in fonts] if kind=='layout' else [[]]
   for args in params:
    r=subprocess.run([str(binary),*args],text=True,capture_output=True)
    if macro or font_cpp:
     if r.returncode==0:raise AssertionError('Negative accepted '+str(macro or font_cpp))
     print('REJECTED',macro or 'missing-glyph',r.returncode,r.stderr.splitlines()[0] if r.stderr else r.stdout[:100],flush=True)
    else:
     if r.returncode:raise AssertionError(r.stdout+r.stderr)
     print(r.stdout.strip(),flush=True)
  run('motion');run('input_sample');run('layout')
  if a.negative:
   run('motion','NEGATE_LATE');run('motion','NEGATE_GRID');run('motion','NEGATE_ICON_COPY');run('layout','NEGATE_HEADER_GRID')
   bad=t/'FontGraphic-negative.cpp';code=(SRC/'graphics/FontGraphic.cpp').read_text();needle='if (!has(c)) return false;';assert needle in code;bad.write_text(code.replace(needle,'if (false && !has(c)) return false;',1));run('layout',font_cpp=bad)
   bad_metrics=t/'navSelectSheetMetrics.h';code=(SRC/'navSelectSheetMetrics.h').read_text();assert 'if(us>16715)++bgOver;' in code;bad_metrics.write_text(code.replace('if(us>16715)++bgOver;','if(false)++bgOver;'));run('motion','NEGATE_BUDGET');bad_metrics.unlink()
 print('PASS SELECT sheet host guards'+(' and six rejecting mutations' if a.negative else ''),flush=True)
if __name__=='__main__':main()
