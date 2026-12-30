#!/usr/bin/env python3
"""The manual over a held game: after every step the moved picture is the one a whole redraw gives. The real code of homePage.cpp and homeManual.cpp."""
import desk_gate
import os
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[2]
src=root/'romsel_dsimenutheme/arm9/source/homeGuest'
page=(src/'homePage.cpp').read_text(); manual=(src/'homeManual.cpp').read_text()
def body(text,start):
    at=text.index(start); return text[at:text.index('\n}\n',at)+3]
screen=body(page,'static inline u16 *destination(')+body(page,'void Screen::row(bool top, unsigned y, const u8 *src').replace('__attribute__((target("arm"),optimize("O3")))','')+body(page,'void Screen::slide(')
at=manual.index('    void draw(int by = 0) {'); draw=manual[at:manual.index('\n    }\n',at)+7]
assert 'draw(by);' in manual
test=r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using u8=uint8_t; using u16=uint16_t; using u32=uint32_t; using std::abs;
alignas(4) static u8 memory[2][0x18000];
static uintptr_t Blocks[]={uintptr_t(memory[0]),uintptr_t(memory[1])};
static unsigned drawn;
static void armCopyMem32(void *d,const void *s,unsigned n){   // upwards, 32 bytes at a time, as the console's
    assert(!(n&31)); for(;n;n-=32){u8 t[32];memcpy(t,s,32);memcpy(d,t,32);d=(u8*)d+32;s=(const u8*)s+32;}}
struct Screen { bool open=true; void row(bool,unsigned,const u8*,const u16*); void slide(bool,unsigned,unsigned,int); };
"""+screen.replace('if (!open || y >= 192) return;','if (!open || y >= 192) return; ++drawn;')+r"""
static u8 paper[2048][256];
struct Document { u16 palette[256]; const u8 *row(unsigned y) const { assert(y<2048); return paper[y]; } };
struct Reader { Screen screen; Document document; int offset=0; static constexpr int Bar=18, Page=192-Bar+192;
"""+draw+r"""};
int main(){
    static Reader r; srand(4); for(auto &line:paper)for(u8 &c:line)c=rand(); for(int i=0;i<256;++i)r.document.palette[i]=0x8000|i*257;
    static u8 was[sizeof memory]; r.draw(); assert(drawn==366);
    for(int n=0;n<3000;++n){
        const int by=n<400?4:n<700?-4:rand()%141-70, to=std::clamp(r.offset+by,0,2048-366), d=to-r.offset;
        r.offset=to; drawn=0; r.draw(d);
        if(d==4||d==-4)assert(drawn==24);
        memcpy(was,memory,sizeof was); memset(memory[0],0x55,sizeof memory[0]); for(int y=18;y<192;++y)r.screen.row(true,y,paper[0],r.document.palette);
        r.draw(); assert(!memcmp(was,memory,sizeof was));
    }
    puts("PASS the manual's moved picture is the redrawn one, 3000 steps up and down; 24 lines drawn for a step of 4 instead of 366");
}
"""
with tempfile.TemporaryDirectory(prefix='manual-slide-') as td:
    t=Path(td)
    for name,text in (('right',test),('one line short',test.replace('end - by : from','end - by + 1 : from')),('not from below',test.replace('else for (unsigned y = end - from - step; y--;) armCopyMem32(at + (y + step) * 128, at + y * 128, 128);','else armCopyMem32(at + step * 128, at, (end - from - step) * 128);'))):
        assert name=='right' or text!=test,name
        (t/'test.cpp').write_text(text)
        subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O1','-w','-fsanitize=address,undefined',str(t/'test.cpp'),'-o',str(t/'test')],check=True)
        r=subprocess.run([str(t/'test')],capture_output=True,text=True)
        if name=='right': assert r.returncode==0,r.stderr; print(r.stdout,end='')
        else: assert r.returncode,name; print('REJECTED',name)
