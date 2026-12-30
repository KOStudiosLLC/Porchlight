#!/usr/bin/env python3
"""Drive the real app sampler with clean, stale, sleeping and missing pen data."""
import desk_gate
import os
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[2]
src=root/'romsel_dsimenutheme/arm9/source'
nav=(src/'navInput.cpp').read_text()
at=nav.index('HomePage::Input HomePage::sample(bool reset) {')
body=nav[at:nav.index('\n}',at)+2]
page=(src/'homeGuest/homePage.cpp').read_text()
take=page[page.index('bool Screen::take('):]
assert take.index('navArbiterEnter(')<take.index('visible = true;')
assert take.index('navArbiterEnter(previous, conditions)')<take.index('visible = false;')
sleep=page[page.index('if (menuHomeLidShut())'):page.index('Input read()')]
assert sleep.index('navInputLidClose()')<sleep.index('menuHomeLidSleep();')<sleep.index('navInputLidWake();')<sleep.index('resetInput = true;')
for name in ('homeManual.cpp','homeSettings.cpp','homePage.cpp'):
    program=(src/'homeGuest'/name).read_text()
    assert not any(k in program for k in ('touchRead(', 'scanKeys(', 'keysDown(', 'keysHeld(')),name
test=r'''
#include <cassert>
#include <cstdio>
#include "common/settingsInput.h"
#include "homePage.h"
using namespace NavArb;
constexpr auto KEY_TOUCH=KTouch;
static unsigned owner,scans,touches,physical,pressed,repeated;
static bool valid=true;
unsigned navArbiterContext(){return owner;}
void scanKeys(){++scans;}
unsigned keysHeld(){return physical;}
unsigned keysDown(){return pressed;}
unsigned keysDownRepeat(){return repeated;}
bool touchRead(touchPosition *p){++touches; p->px=192; p->py=175; return valid;}
''' + body + r'''
int main() {
    owner=CtxBrowse;
    assert(!HomePage::sample(false).held && !scans);
    for (unsigned ctx : {CtxSettingsApp,CtxManualApp}) {
        owner=ctx;
        for (unsigned held=1; held<=KTouch; held*=2) if (held&Physical) {
            // Every key is stale through all repeats on a page change or wake.
            physical=pressed=repeated=held;
            auto a=HomePage::sample(true); assert(!a.down && !a.held && !a.repeat && a.reset);
            for (unsigned n=0;n<80;++n) {
                a=HomePage::sample(false);
                assert(!a.reset&&!a.held&&!a.down&&!a.repeat);
            }
            // A different press during the hold remains live.
            const unsigned other=held==KB?KA:KB;
            physical|=other; pressed=other; repeated=physical;
            a=HomePage::sample(false); assert(a.held==other && a.down==other && a.repeat==other);
            physical=pressed=repeated=0; HomePage::sample(false);
            physical=pressed=repeated=held;
            a=HomePage::sample(false); assert(a.held==held && a.down==held && a.repeat==held);
            if (held==KTouch) assert(a.pen.px==192 && a.pen.py==175);
        }
        valid=false;
        physical=pressed=repeated=KTouch|KB;
        auto p=HomePage::sample(false); assert(p.held==KB && p.down==KB && p.repeat==KB);
        valid=true;
    }
    assert(touches==4);
    printf("%u single scans across both owners, four pen samples, repeats, invalid pen and wake passed\n",scans);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    (d/'nds.h').write_text('#pragma once\n#include <cstdint>\n#include <initializer_list>\n'
        'using u8=uint8_t; using u16=uint16_t; using u32=uint32_t; struct touchPosition {unsigned px,py;};\n')
    (d/'pad.cpp').write_text(test)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-fsanitize=address,undefined',
        '-DHOME_GUEST_HW','-I'+str(d),'-I'+str(root/'universal/include'),'-I'+str(src/'homeGuest'),
        str(d/'pad.cpp'),'-o',str(d/'pad')],check=True)
    subprocess.run([str(d/'pad')],check=True,timeout=15)
