#!/usr/bin/env python3
"""A measured gap keeps both full Kazakh columns in their own letters; the former gap must make them smaller or cut them.
The name is made of Kazakh letters until the two need all but one to three of the row's dots."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import json
from pathlib import Path
import subprocess
import tempfile
import sheet_text_test as corpus
import system_text_layout_test as support

GFX = corpus.GFX
values = corpus.catalogs()[1]['kk']
label, value = values['RUN_IN'] + ':', values['DEFAULT']
assert '\\' not in label + value, 'extend the fixture for runtime escapes'
source = r'''
#include <cstdio>
#include <cstring>
#include <vector>
#include "navSheetQueue.h"
// Direct NFTR fixture; prepared Home fonts are covered by theme_pack_test.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}

int main(int argc,char **argv) {
    if(argc!=4)return 2;
    FontGraphic small(argv[1],false),large(argv[2],false),compact(argv[3],false);
    int failures=0;
    std::string name;
    const auto dots=[&](const std::string &s){return small.calcWidth(FontGraphic::utf8to16(s))+small.calcWidth(FontGraphic::utf8to16(VALUE));};
    for(int wide=0;wide<40&&name.empty();++wide)for(int thin=0;thin<8;++thin) {
        std::string s;for(int i=0;i<wide;++i)s+="қ";for(int i=0;i<thin;++i)s+="і";s+=":";
        if(const int n=dots(s);n>=205&&n<=207){name=s;break;}
    }
    if(name.empty()){std::puts("no name of the right length");return 3;}
    for(int y:{98,140}) {
        std::list<TextEntry> q;
        auto add=[&](int x,int Y,const char *s,Alignment a=Alignment::left){q.emplace_back(false,x,Y,FontGraphic::utf8to16(s),a,FontPalette::dialog);};
        add(16,y,">");
        add(24,y,name.c_str());
        add(232,y,VALUE,Alignment::right);
        if(y==98){add(24,112,"Next row");add(232,112,"9",Alignment::right);}
        add(0,160,"Back",Alignment::center);
        const auto original=q;
        navLayoutSheetText(q,&small,&large,&compact);
        auto before=original.begin();std::vector<unsigned char> occupied(256*192);
        for(const auto &entry:q) {
            if(entry.message!=before->message||(y==140&&(entry.scale!=before->scale||entry.compact!=before->compact))){std::puts("FAIL full column text changed");++failures;}
            auto *font=entry.compact?&compact:entry.large?&large:&small;
            if(!font->covers(entry.message,entry.control)){std::puts("FAIL missing glyph");++failures;}
            int bottom=178;
            for(const auto &next:original)if(next.y>=before->y+6)bottom=std::min(bottom,next.y);
            memset(FontGraphic::textBuf[0],0,256*192);
            font->print(entry.x,entry.y,false,entry.message,entry.align,entry.palette,false,entry.control,entry.scale);
            bool bad=false,ink=false;
            for(int Y=0;Y<192;++Y)for(int X=0;X<256;++X)if(FontGraphic::textBuf[0][Y*256+X]) {
                ink=true;bad|=X<16||X>=240||Y<before->y||Y>=bottom||occupied[Y*256+X];
                occupied[Y*256+X]=1;
            }
            if(bad||!ink){std::puts("FAIL ink bounds, overlap or disappearance");++failures;}
            ++before;
        }
    }
    if(!failures)std::puts("PASS real Kazakh Run in / Default at both row heights: full text, glyphs, ink and footer clear");
    return failures?1:0;
}
'''.replace('LABEL', json.dumps(label, ensure_ascii=False)).replace('VALUE', json.dumps(value, ensure_ascii=False))

with tempfile.TemporaryDirectory(prefix='sheet-pair-clearance-') as directory:
    tmp = Path(directory)
    (tmp / 'shim/common').mkdir(parents=True)
    for name, data in [('nds.h', support.SHIM_NDS), ('common/logging.h', support.SHIM_LOG), ('common/tonccpy.h', support.SHIM_TONC)]:
        (tmp / 'shim' / name).write_text(data)
    (tmp / 'test.cpp').write_text(source)
    layout = (GFX / 'navSheetQueue.h').read_text()
    needle = 'if (l+r > room && l+r+1 <= right.anchor-left.anchor)'
    assert layout.count(needle) == 1, 'gap correction moved; update the failure control'
    for name, body in [('real', layout), ('former-gap', layout.replace(needle, 'if (false)'))]:
        (tmp / 'navSheetQueue.h').write_text(body)
        binary = tmp / name
        cmd = ['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
        cmd += ['-I' + str(p) for p in (tmp, tmp / 'shim', GFX, corpus.SRC)]
        cmd += [str(tmp / 'test.cpp'), str(GFX / 'FontGraphic.cpp'), str(GFX / 'TextEntry.cpp'), '-o', str(binary)]
        subprocess.run(cmd, check=True)
        result = subprocess.run([str(binary), *map(str, corpus.FONTS)], text=True, capture_output=True)
        if name == 'real':
            print(result.stdout, end='')
            assert result.returncode == 0, result.stdout + result.stderr
        else:
            assert result.returncode == 1 and 'FAIL full column text changed' in result.stdout, result.stdout + result.stderr
            print('PASS negative control: former four-pixel gap loses column text')
