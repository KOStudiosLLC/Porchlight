#!/usr/bin/env python3
"""Actual Details reading font: bounded glyph cache equals the full font."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import argparse, importlib.util, subprocess, tempfile
tmp=tempfile.TemporaryDirectory()
p=argparse.ArgumentParser();p.add_argument('--output',type=Path,default=Path(tmp.name)/'out',help='a new folder that keeps the files');a=p.parse_args()
r=Path(__file__).resolve().parents[2];q=a.output.resolve();q.mkdir(parents=True,exist_ok=False)
spec=importlib.util.spec_from_file_location('font_shims',r/'tools/host-tests/system_text_layout_test.py')
sh=importlib.util.module_from_spec(spec);spec.loader.exec_module(sh)
(q/'shim/common').mkdir(parents=True)
for name,body in [('nds.h',sh.SHIM_NDS),('common/logging.h',sh.SHIM_LOG),('common/tonccpy.h',sh.SHIM_TONC)]:
 (q/'shim'/name).write_text(body)
code=r'''
#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <new>
#define private public
#include "FontGraphic.h"
#undef private
bool themePackTakeFont(FontGraphic &,const char *) {return false;}
void themePackRecordFont(const FontGraphic &,const char *) {}
static size_t charged,peak;static bool active;
struct Loan {void *p;size_t n;} loans[16];
void *operator new[](size_t n) {
 void *p=std::malloc(n?n:1);if(!p)throw std::bad_alloc();
 if(active){for(auto &l:loans)if(!l.p){l={p,(n+15)&~size_t(7)};charged+=l.n;peak=std::max(peak,charged);return p;}assert(false);}
 return p;
}
void operator delete[](void *p)noexcept {if(!p)return;for(auto &l:loans)if(l.p==p){charged-=l.n;l={};break;}std::free(p);}
static unsigned char expected[256*192];
int main(int argc,char **argv) {
 assert(argc==2);FontGraphic full(argv[1],false);unsigned draws=0;
 for(int pass=0;pass<3;++pass){
  active=true;
  {
   FontGraphic cached(argv[1],true);
   assert(cached.useTileCache && cached.tileAmount==full.tileAmount);
   assert(cached.tileSize==28 && cached.tileAmount==976);
   assert(charged==8488); // three 8-byte-aligned newlib-sized array chunks
   for(int sweep=0;sweep<3;++sweep)for(int i=0;i<full.tileAmount;++i){
    const int index=sweep&1?full.tileAmount-1-i:i;
    std::u16string text(1,full.fontMap[index]);
    assert(cached.calcWidth(text)==full.calcWidth(text));
    memset(FontGraphic::textBuf[0],0x55,sizeof(expected));
    full.print(20,24,false,text,Alignment::left,FontPalette::regular);
    memcpy(expected,FontGraphic::textBuf[0],sizeof(expected));
    memset(FontGraphic::textBuf[0],0x55,sizeof(expected));
    cached.print(20,24,false,text,Alignment::left,FontPalette::regular);
    assert(!memcmp(expected,FontGraphic::textBuf[0],sizeof(expected)));++draws;
   }
  }
  assert(charged==0);active=false;
 }
 printf("PASS actual FontGraphic: %u glyph draws, cache eviction/reverse/reopen pixels and widths identical; cached arrays peak %zu vs full 32232 bytes\n",draws,peak);
}
'''
(q/'font.cpp').write_text(code)
def run(tag,font,caught=False):
 with (q/(tag+'-compile.log')).open('w') as f:subprocess.run(['clang++','-std=c++17','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(q/'shim'),'-I'+str(sh.GFX),'-I'+str(sh.SRC),str(q/'font.cpp'),str(font),'-o',str(q/tag)],stdout=f,stderr=subprocess.STDOUT,check=True)
 with (q/(tag+'.log')).open('w') as f:rc=subprocess.run([str(q/tag),str(r/'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr')],stdout=f,stderr=subprocess.STDOUT).returncode
 text=(q/(tag+'.log')).read_text()
 if caught:assert rc and 'Assertion failed' in text,tag+' was not caught';print('PASS: caught:',tag)
 else:assert rc==0,text;print(text.strip())
run('font',sh.GFX/'FontGraphic.cpp')
source=(sh.GFX/'FontGraphic.cpp').read_text()
for tag,old,new in [('evicted-letter-not-read','\tcacheAllocated[at] = true;\n\tindexCache[at] = index;\n\tif (file) {','\tconst bool evicting = cacheAllocated[at];\n\tcacheAllocated[at] = true;\n\tindexCache[at] = index;\n\tif (file && !evicting) {'),
 ('letter-from-the-place-before','const u8 *tile = fontTiles + (cachePos * tileSize);','const u8 *tile = fontTiles + ((cachePos ? cachePos - 1 : 0) * tileSize);')]:
 assert source.count(old)==1,(tag,source.count(old));(q/(tag+'.cpp')).write_text(source.replace(old,new));run(tag,q/(tag+'.cpp'),True)
