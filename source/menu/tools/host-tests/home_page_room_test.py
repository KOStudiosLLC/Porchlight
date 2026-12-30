#!/usr/bin/env python3
"""The page admission rule against the guest allocator, before any lend or display."""
import desk_gate
import os, subprocess, tempfile
from pathlib import Path
m=Path(__file__).resolve().parents[2]
g=m/'universal/home_guest'
page=m/'romsel_dsimenutheme/arm9/source/homeGuest'
source=r'''
#include <cassert>
#include <cstring>
#include <cstdio>
#include "homeGuestRuntime.h"
#include "homePageRoom.h"
extern "C" uint32_t hgHeapInit(const HomeGuestRange *, uint32_t, uint32_t, uint32_t);
extern "C" uint32_t hgHeapWrittenTop(void);
int main() {
    using namespace HomePageRoom;
    unsigned tests=0;
    for (auto bytes : {Book, Settings}) for (bool loan : {false,true}) {
        for (unsigned recycled : {0u, 64*KiB, 128*KiB, bytes}) {
            const unsigned need = bytes + Keep + (loan ? 0 : Surface) - recycled;
            bool seen=false;
            for (unsigned available=8*KiB;available<=768*KiB;available+=4096) {
                const HomeGuestRange lent[] = {{0x02c00000,0x02c00000+available}};
                assert(hgHeapInit(lent, 1, lent[0].start, available)==1);
                HgHeapStats before{},after{};
                hgHeapGetStats(&before);
                const auto start=hgHeapWrittenTop();
                auto plan=[](const uint32_t *p,uint32_t n) {return hgHeapPlanFits(p,n,nullptr);};
                const bool accepted=fits(bytes,loan,recycled,plan);
                if (available < need) assert(!accepted);
                if (available >= need+24*KiB) assert(accepted);
                if (seen) assert(accepted);
                seen |= accepted;
                hgHeapGetStats(&after);
                assert(!memcmp(&before,&after,sizeof before) && hgHeapWrittenTop()==start);
                ++tests;
            }
            assert(seen);
        }
    }
    // Sufficient in total, but the settings work would straddle a protected gap.
    const HomeGuestRange split[]={{0x02c00000,0x02c40000},{0x02d00000,0x02d40000}};
    assert(hgHeapInit(split,2,split[0].start,0)==2);
    auto plan=[](const uint32_t *p,uint32_t n){return hgHeapPlanFits(p,n,nullptr);};
    assert(!fits(Settings,true,0,plan));
    assert(fits(Book,true,0,plan));
    HgHeapStats h{};hgHeapGetStats(&h);
    assert(!h.used && !h.highWater && !h.failures && !h.regionsTouched);
    printf("%u size and repeat cases plus a protected gap, allocator unchanged\n",tests);
}
'''
with tempfile.TemporaryDirectory() as t:
    d=Path(t)
    flags=['-fsanitize=address,undefined','-O1','-DHG_HEAP_HOST_TEST=1','-DHG_MENU_TWL_HEADER_MBK=0',
        '-I'+str(g/'include'),'-I'+str(g/'runtime'),'-I'+str(page)]
    (d/'room.cpp').write_text('#include <initializer_list>\n'+source)
    subprocess.run([os.environ.get('CC','cc'),*flags,'-c',str(g/'runtime/hgHeap.c'),'-o',str(d/'heap.o')],check=True)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17',*flags,str(d/'room.cpp'),str(d/'heap.o'),'-o',str(d/'room')],check=True)
    subprocess.run([str(d/'room')],timeout=15,check=True)
for filename in ('homeManual.cpp','homeSettings.cpp'):
    s=(page/filename).read_text()
    assert s.index('screen.reserve(')<s.index('new (std::nothrow)',s.index('screen.reserve('))
    body=s[s.index('screen.reserve('):]
    assert 'return ' in body.split('new (std::nothrow)')[0] and 'screen)' in body
s=(page/'homePage.cpp').read_text().split('bool Screen::take(')[1]
assert s.index('!saved')<s.index('visible = true')<s.index('topSpritesHold()')<s.index('REG_DISPCNT =')
assert s.index('topSpritesRelease()')<s.index('visible = false')
