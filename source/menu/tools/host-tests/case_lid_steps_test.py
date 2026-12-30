#!/usr/bin/env python3
"""The card and the manual never make their way in one jump: at three clock steps a picture (all a console manages)
no picture may bring more than 40 % of an object's way, in no more pictures than before + 1; and a change
of mind at any step still arrives. The spring they had (53 %) is the control. Taken from the case at rest, a piece is first
pressed into its bed (Motion::press), rises as softly, and is there no later than without that."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
SRC = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
CPP = r'''
#include "gameCaseInterior.h"
#include <cstdio>
#include <cstdlib>
using M = GameCaseInterior::Motion; using F = void (*)(int &, int &, int);
int bad;
void way(const char *n, F f, int from, int most, int pictures) {
  int p = from, v = 0, was = from, big = 0, k = 0; const int to = 4096 - from;
  while (p != to && k < 99) { for (int i = 0; i < 3; ++i) f(p, v, to); big = std::max(big, std::abs(p - was)); was = p; ++k; }
  printf("%s: %d pictures, largest step %d %%\n", n, k, big * 100 / 4096);
  if (big * 100 > most * 4096 || k > pictures) bad = 1;
  for (int at = 0; at < 24; ++at) { p = from, v = 0, k = 0; for (int i = 0; i < at; ++i) f(p, v, to); while (p != from && k < 60) { f(p, v, from); ++k; if (p < 0 || p > 4096) bad = 1; } if (p != from) bad = 1; }
}
int main(int c, char **) {
  if (c > 1) { way("control", M::spring, 0, 40, 7); return bad; }
  for (int from : {0, 4096}) { way("card, manual", M::softSpring, from, 40, 7); }
  way("pressed first", M::swiftSpring, 0, 40, 7);
  const auto out = [](bool press, int most) { M m; m.setAvailable(3); m.take(); for (int i = 0; i < 99; ++i) m.tick(); m.take(); if (press) m.press(); int n = 0; while (m.extraction < most && n < 99) { m.tick(); ++n; } return n; };
  for (int most : {3970, 4055, 4096}) { const int a = out(false, most), b = out(true, most); printf("%d of 4096: after %d refreshes, pressed first %d\n", most, a, b); if (b > a) bad = 1; }
  // It comes to rest gently: at two steps a picture each of the last steps is smaller than the one before, and the very last under 1 %.
  { M m; m.setAvailable(3); m.take(); for (int i = 0; i < 99; ++i) m.tick(); m.take(); m.press(); int was = 0, step = 4096, small = 0; for (int k = 0; k < 30 && m.extraction < 4096; ++k) { m.tick(); m.tick(); const int now = m.extraction - was; was = m.extraction; if (was > 3000) { if (now >= step) bad = 1; step = now; small += now < 123; } } printf("comes to rest: %d steps under 3 %%, the last %d of 4096\n", small, step); if (small < 2 || step > 40) bad = 1; }
  { M m; m.setAvailable(3); m.take(); for (int i = 0; i < 99; ++i) m.tick(); m.take(); m.press(); m.tick(); if (m.extraction != 1) bad = 1; m.back(); m.tick(); m.tick(); if (m.extraction || m.view != GameCaseInterior::View::Open) bad = 1; }   // B while it is still pressed
  M m; m.setAvailable(3); m.take(); int n = 0; while (m.hinge != 4096 && n < 99) { m.tick(); ++n; } m.take(); while (m.extraction != 4096 && n < 99) { m.tick(); ++n; }
  m.back(); m.back(); while (m.active() && n < 199) { if (m.extraction && m.hinge != 4096) bad = 1; m.tick(); ++n; }
  if (m.active()) bad = 1;
  return bad; }
'''
d = Path(tempfile.mkdtemp()); (d / 't.cpp').write_text(CPP)
subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', '-I', SRC, '-o', d / 't', d / 't.cpp'], check=True)
r = subprocess.run([d / 't'], capture_output=True, text=True); print(r.stdout, end=''); assert not r.returncode
assert subprocess.run([d / 't', 'old'], capture_output=True).returncode, 'the old spring passes: the test sees nothing'
print('PASS: card and manual start softly and arrive from any change of mind; the old spring is caught')
