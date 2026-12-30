#!/usr/bin/env python3
"""Adaptive translated viewports: actual queued fit and source navigation glue."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import json
from pathlib import Path
import subprocess
import tempfile
import sheet_text_test as corpus
import system_text_layout_test as support

per_game = (corpus.SRC / 'perGameSettings.cpp').read_text()
cheat = (corpus.SRC / 'cheat.cpp').read_text()
assert 'perGameOpYpos += 14;' in support.function(per_game, 'void remapButtons (', 'unchanged remap viewport')
for token in ('i < firstPerGameOpShown+perGameVisibleRows', 'perGameOpYpos += perGameRowPitch',
              'perGameRowPitch = 15, perGameVisibleRows = 4;', 'perGameRowPitch = 30;', 'perGameVisibleRows = 2;', 'sheetRowsNeedMoreRoom(94, 153)'):
    assert token in per_game, 'viewport wiring moved: ' + token
for token in ('i<(uint)_visibleRows && screenPos+i<list.size()', 'footerY = _visibleRows == 7 ? 150 : 160',
              'if (!sheetTextFits(*footer, 224, 18)) _visibleRows = 7;'):
    assert token in cheat, 'cheat viewport wiring moved: ' + token
updown = '\n'.join(support.function(per_game[per_game.index('int perGameRowPitch'):], 'if (action == NavArb::ActSet' + direction + ')', 'settings navigation') for direction in ('Up', 'Down'))
page = '\n'.join(support.function(cheat, 'if (action == NavArb::ActCheat' + direction + ')', 'cheat paging') for direction in ('Left', 'Right'))
scroll = support.between(cheat, '    // Scroll screen if needed', '    clearText();', 'cheat scroll limits')
values = corpus.catalogs()[1]['kk']
rows = corpus.per_game_rows(per_game)
def value(key): return key[1:] if key.startswith('@') else values.get(key, '')
cases = '\n'.join('pair(%s,%s);' % (json.dumps(value(k)+suffix, ensure_ascii=False), json.dumps(value(v)+vs, ensure_ascii=False)) for k,suffix,v,vs,kind in rows if kind=='pair')
INFO = ('CHEATS_DESELECTED_INFO','CHEATS_FOLDER_INFO')
footers = '\n'.join('footer(%s);' % json.dumps(values[k],ensure_ascii=False) for k in INFO)
footers += '\n' + '\n'.join('longer(%s);' % json.dumps(values[k],ensure_ascii=False) for k in INFO)
source = r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include "navSheetQueue.h"
// Direct NFTR fixture; prepared Home fonts are covered by theme_pack_test.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}

namespace NavArb { enum {ActSetUp,ActSetDown,ActCheatLeft,ActCheatRight}; }
struct Sound { void playSelect(){} }; Sound &snd(){static Sound s;return s;}
void revertInternetBrowserText(){} void revertDonorRomText(){}
struct CIniFile { std::string value; std::string GetString(const char *,const std::string &,const std::string &) { return value; } };
''' + support.function((corpus.SRC/'language.cpp').read_text(),'std::string getString(','translation escapes') + r'''
int main(int argc,char **argv){
    assert(argc==4);FontGraphic small(argv[1],false),large(argv[2],false),compact(argv[3],false);
    int failures=0,tried=0;
    auto text=[](const char *raw){CIniFile ini{raw};return FontGraphic::utf8to16(getString(ini,"fixture",raw));};
    auto check=[&](std::list<TextEntry> q){
        const auto orig=q;navLayoutSheetText(q,&small,&large,&compact);auto old=orig.begin();
        std::vector<unsigned char> occupied(256*192);
        for(const auto &e:q){
            auto *font=e.compact?&compact:e.large?&large:&small;
            bool bad=NavSheet::content(e.message)!=NavSheet::content(old->message)||!font->covers(e.message,e.control);
            for(size_t pos=0;pos<e.message.size();++pos)if(e.message[pos]==u'\n') {
                size_t end=pos;while(end && e.message[end-1]==u' ')--end;
                if(end && e.message[end-1]>=0xE000 && e.message[end-1]<=0xE003)bad=true;
            }
            int bottom=178;for(const auto &next:orig)if(next.y>old->y)bottom=std::min(bottom,next.y);
            memset(FontGraphic::textBuf[0],0,256*192);
            font->print(e.x,e.y,false,e.message,e.align,e.palette,false,e.control,e.scale);
            for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(FontGraphic::textBuf[0][y*256+x]){
                bad|=x<16||x>=240||y<old->y||y>=bottom||occupied[y*256+x];occupied[y*256+x]=1;
            }
            failures+=bad;++old;
        }
    };
    auto pair=[&](const char *left,const char *right){
        std::list<TextEntry> q;
        auto queue=[&](int pitch){
            // Every row the sheet shows at this pitch, in the compact font (the pointer is drawn beside the label, no text).
            q.clear();for(int y=94;y<153;y+=pitch){
                q.emplace_back(false,30,y,text(left),Alignment::left,FontPalette::dialog);q.back().compact=true;
                q.emplace_back(false,236,y,text(right),Alignment::right,FontPalette::dialog);q.back().compact=true;
            }
            q.emplace_back(false,20,153,u"Back",Alignment::left,FontPalette::dialog);
        };
        queue(15);
        if(navSheetRowsNeedMoreRoom(q,&small,&large,&compact,94,153))queue(30);
        check(q);
    };
    auto footerOf=[&](const std::u16string &words){
        std::list<TextEntry> q;
        const bool tall=!navSheetTextFits(words,&small,&large,&compact,224,18);
        for(int i=0;i<(tall?7:8);++i)q.emplace_back(false,28,60+i*12,u"Cheat entry",Alignment::left,FontPalette::dialog);
        q.emplace_back(false,0,tall?150:160,navSheetFooterText(words,&small,&large,&compact),Alignment::center,FontPalette::dialog);check(q);
    };
    auto footer=[&](const char *raw){footerOf(text(raw));};
    // No language needs two lines today, for the faces have its letters. One they lack is drawn by the console's own, which is never made
    // smaller: the same keys with as many of it at each as two lines take.
    char16_t rare=0;for(char16_t c=0xA0;c<0x530&&!rare;++c){const std::u16string one(1,c);if(small.covers(one,true)&&!small.covers(one)&&!large.covers(one)&&!compact.covers(one))rare=c;}
    if(!rare){std::puts("no letter that only the console's own face has");return 3;}
    auto longer=[&](const char *raw){
        for(int n=1;n<60;++n){
            std::u16string w;int keys=0;for(char16_t c:text(raw)){if(c>=0xE000&&c<=0xE003&&keys++){w.insert(w.end()-1,n,rare);}w+=c;}
            w.append(n,rare);
            const auto two=navSheetFooterText(w,&small,&large,&compact);const auto cut=two.find(u'\n');
            if(cut!=two.npos&&(small.calcWidth(two.substr(0,cut),true)>224||small.calcWidth(two.substr(cut+1),true)>224))break;
            if(!navSheetTextFits(w,&small,&large,&compact,224,18)){footerOf(w);++tried;}
        }
    };
''' + cases + '\n' + footers + r'''
    if(!tried){std::puts("no footer of two lines");return 3;}
    for(int count=1;count<=32;++count)for(int perGameVisibleRows:{2,4}){
        const int perGameOps=count-1;int perGameSettings_cursorPosition=0,firstPerGameOpShown=0;
        for(int direction:{NavArb::ActSetUp,NavArb::ActSetDown})for(int n=0;n<count*3;++n){
            int action=direction;
''' + updown + r'''
            failures+=perGameSettings_cursorPosition<0||perGameSettings_cursorPosition>=count
                ||firstPerGameOpShown<0||perGameSettings_cursorPosition<firstPerGameOpShown
                ||perGameSettings_cursorPosition>=firstPerGameOpShown+perGameVisibleRows;
        }
    }
    for(int count=1;count<=32;++count)for(int _visibleRows:{7,8})for(int start=0;start<count;++start){
        std::vector<int> currentList(count);int cheatWnd_cursorPosition=start,cheatWnd_screenPosition=0;
        int cheatWnd_scrollTimer=0,cheatWnd_scrollPosition=0;
        for(int action:{NavArb::ActCheatLeft,NavArb::ActCheatRight}){
''' + page + '\n' + scroll + r'''
            failures+=cheatWnd_cursorPosition<0||cheatWnd_cursorPosition>=count||cheatWnd_screenPosition<0
                ||cheatWnd_cursorPosition<cheatWnd_screenPosition||cheatWnd_cursorPosition>=cheatWnd_screenPosition+_visibleRows;
        }
    }
    std::printf("%s adaptive viewport: unchanged Kazakh words, clear ink/footer, source cursor/scroll/page glue (%d failures)\n",failures?"FAIL":"PASS",failures);
    return failures?1:0;
}
'''
with tempfile.TemporaryDirectory(prefix='sheet-viewport-') as directory:
    tmp=Path(directory);(tmp/'shim/common').mkdir(parents=True)
    for name,data in [('nds.h',support.SHIM_NDS),('common/logging.h',support.SHIM_LOG),('common/tonccpy.h',support.SHIM_TONC)]: (tmp/'shim'/name).write_text(data)
    mutants = [('real',source),('old-row-pitch',source.replace('))queue(30);','))queue(15);')),
               ('old-footer',source.replace('tall?150:160','160')),
               ('orphan-button',source.replace('navSheetFooterText(words,&small,&large,&compact)','words')),
               ('old-cursor-window',source.replace('perGameSettings_cursorPosition >= firstPerGameOpShown+perGameVisibleRows','perGameSettings_cursorPosition >= firstPerGameOpShown+4')),
               ('old-cheat-window',source.replace('cheatWnd_screenPosition + _visibleRows - 1','cheatWnd_screenPosition + 8 - 1'))]
    for name,body in mutants:
        assert name=='real' or body!=source, 'mutation did not alter source'
        (tmp/'test.cpp').write_text(body);binary=tmp/name
        cmd=['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all']
        cmd+=['-I'+str(p) for p in (tmp/'shim',corpus.GFX,corpus.SRC)]
        cmd+=[str(tmp/'test.cpp'),str(corpus.GFX/'FontGraphic.cpp'),str(corpus.GFX/'TextEntry.cpp'),'-o',str(binary)]
        subprocess.run(cmd,check=True)
        run=subprocess.run([str(binary),*map(str,corpus.FONTS)],text=True,capture_output=True)
        assert run.returncode==(0 if name=='real' else 1), run.stdout+run.stderr
        print(run.stdout.strip() if name=='real' else 'PASS negative control: '+name)
