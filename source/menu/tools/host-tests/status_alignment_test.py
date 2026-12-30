#!/usr/bin/env python3
"""The status bar's layout (navStatusLayout.h): one shared axis, fixed gaps, every row of the battery's picture kept,
and no hole between clock and battery unless a hook asked for room there (common/navHooks.h)."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[2]
SRC = root / 'romsel_dsimenutheme/arm9/source'
cpp = r"""
#include <initializer_list>
#include "navStatusLayout.h"
#include <cassert>
int main(){
 using namespace StatusLayout;
 for(int nw:{8,9,10,11,12})for(int cw:{8,9,10})for(int bw:{17,18})for(int space:{2,4,7})for(int item:{0,16}){
  Grid g;g.name={0,2,51,nw};g.date={0,2,32,cw};g.time={0,2,31,cw};g.battery={0,0,bw,11};g.dateTimeGap=clockGap(space);g.place(item);
  assert(2*(g.nameY+g.name.top)+even(nw)-1==Centre2);
  assert(2*(g.clockY+g.date.top)+even(cw)-1==Centre2);
  assert(2*g.batteryY+even(g.battery.height)-1==Centre2);
  assert(g.nameX==4&&g.batteryX+bw==252);
  if(item)assert(g.batteryX-g.itemX-item==4&&g.itemX-g.timeX-31==4);else assert(g.batteryX-g.timeX-31==4);
  assert(g.timeX-g.dateX-32==(space>4?space:4));
  bool rows[11]={};for(int i=0;i<12;++i){int y=g.batterySourceY(i);assert(y>=0&&y<11);rows[y]=true;}
  for(bool seen:rows)assert(seen);
 }
}
"""
def run(d, inc):
    (d / 't.cpp').write_text(cpp); exe = d / 't'
    subprocess.run(['clang++', '-std=c++17', '-fsanitize=address,undefined', '-I' + str(inc), str(d / 't.cpp'), '-o', str(exe)], check=True)
    return subprocess.run([str(exe)], capture_output=True, text=True)
with tempfile.TemporaryDirectory() as t:
    a, b = Path(t, 'a'), Path(t, 'b'); a.mkdir(); b.mkdir()
    r = run(a, SRC); assert r.returncode == 0, r.stderr
    for old, new in (('return space>ClockGap?space:ClockGap;', 'return 2;'), ('itemX=item?batteryX-GroupGap-item:batteryX;', 'itemX=batteryX-GroupGap-16;')):
        s = (SRC / 'navStatusLayout.h').read_text(); assert s.count(old) == 1, old
        (b / 'navStatusLayout.h').write_text(s.replace(old, new)); r = run(b, b)
        assert r.returncode != 0 and 'Assertion failed' in r.stderr, 'the control passed: ' + new
print('PASS the status bar: one axis, 4 px or the theme\'s own gaps, no hole without an item, every battery row kept; 2 negative controls caught')
