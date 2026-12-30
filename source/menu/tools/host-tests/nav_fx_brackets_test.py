#!/usr/bin/env python3
"""No ( or ) beside the tile in any beat; every other mark and every sound exactly as with the brackets switched on."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]
CODE = r'''
#include <cstdio>
#include "navFx.h"
using namespace NavFx;
int main() {
    for (int b = 0; b <= int(Beat::DialogRefuse); ++b) for (int dir : {-1, 1}) for (unsigned delay : {0u, 1u, 5u}) {
        Scene s; s.fire(Beat(b), 128, 148, dir, delay);
        for (int t = 0; t < 60; ++t) {
            s.tick(); std::printf("%d %d %u %d snd%d", b, dir, delay, t, int(s.takeSound()));
            Scene one = s;                       // each running effect by itself, brackets named
            for (auto &e : s.live) if (e.script != NavFxScript::Count) {
                for (auto &o : one.live) o.script = NavFxScript::Count;
                one.live[0] = e; Oam out[MaxOam]; const int n = one.oam(out);
                for (int i = 0; i < n; ++i) std::printf(" %c%u,%u,%u", bracket(e.script) ? 'B' : 'M', out[i].attr0, out[i].attr1, out[i].attr2);
            }
            std::puts("");
        }
    }
}
'''
def trace(td, on):
    exe = pathlib.Path(td) / ('t%s' % on); src = pathlib.Path(td) / 't.cpp'; src.write_text(CODE)
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Werror', *([] if on is None else ['-DNAV_FX_BRACKETS=%d' % on]), '-I' + str(ROOT / 'romsel_dsimenutheme/arm9/source'),
                    '-I' + str(ROOT / 'universal/include'), str(src), '-o', str(exe)], check=True)
    return [l.split() for l in subprocess.check_output([str(exe)], text=True).splitlines()]
with tempfile.TemporaryDirectory(prefix='fx-brackets-') as td:
    new, old = trace(td, None), trace(td, 1)
count = lambda t, k: sum(w[0] == k for l in t for w in l[4:])
assert count(old, 'B') > 0, 'the control must show brackets'
assert count(new, 'B') == 0, 'a bracket is still drawn'
assert [sorted(w for w in l if w[0] != 'B') for l in new] == [sorted(w for w in l if w[0] != 'B') for l in old], 'another mark or a sound changed'
print('PASS nav_fx_brackets: %d bracket sprites before, 0 now; %d other marks and all sounds unchanged' % (count(old, 'B'), count(new, 'M')))
