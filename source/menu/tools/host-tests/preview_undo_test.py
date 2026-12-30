#!/usr/bin/env python3
"""A preview let go on its way in goes evenly into the stage from the strength it had: never stronger than it stood on the screen, over
the stage to its end, sooner the less of it was there, and in more pictures than before. The real gamePreviewExitTick(); a plain mix takes
a refresh, one with a change of size three, as on a console. And the plain mix gives the dots PreviewMotion::mix() gives."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
R = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
S = (R / 'gamePreview.cpp').read_text(); H = (R / 'previewMotion.h').read_text()
def body(sig):
    a = S.index(sig); i = S.index('{', a); d = 0
    for j in range(i, len(S)):
        d += (S[j] == '{') - (S[j] == '}')
        if not d: return S[a:j + 1]
def program(motion, tick): return r'''
#include <cstdio>
#include <cstdlib>
#include <vector>
''' + motion.replace('#pragma once', '').replace('inline void fade(', 'inline void realFade(') + r'''
typedef unsigned u32; typedef int s32; typedef unsigned short u16;
u32 vblankCount, exitStartVb, exitLastVb, exitHoldEnd; bool exitActive, owningTopScreen, reloadDate, reloadTime, shouldersRendered, boxArtLoaded, exitPlain, exitUnmixed;
bool launchHeld, launchFrozen, launchReturning; unsigned exitFrom, exitHeld, covered; u16 a, b, c, *exitPlate = &a, *scratch = &b; bool ended; std::vector<unsigned> shown;
void gamePreviewAdvanceLaunch() {} void releaseExitPlate() {} bool gameCaseReadAhead() { return false; } void trackCoverage(unsigned n) { covered = n; }
struct T { void drawTopImage(u16 *p) { ended = p == &a; } u16 *bgSubShadow() { return &c; } void cancelBgSubCommit() {} void queueBgSubCommit() {} } t; T &tex() { return t; }
void blendPresentation(const u16 *, const u16 *, unsigned amount, bool) { shown.push_back(32 - amount); vblankCount += 3; }
namespace PreviewMotion { void fade(u16 *o, const u16 *g, const u16 *p, unsigned n) { if (o != &c || g != &a || p != &b) n = 99; shown.push_back(exitHeld * n / 32); vblankCount += 1; } }
''' + tick + r'''
int run(bool plain, unsigned from, unsigned held = 0, int copies = 0) { exitHeld = held ? held : from; vblankCount = 100; exitHoldEnd = 0; exitPlain = exitUnmixed = plain; exitFrom = from; exitActive = owningTopScreen = true; ended = false; shown.clear();
  exitStartVb = vblankCount; vblankCount += copies; exitLastVb = vblankCount; for (int i = 0; exitActive && i < 60; ++i) { ++vblankCount; gamePreviewExitTick(false); } return vblankCount - 100; }
u16 g[49152], p[49152], o[49152];
int main() { int bad = 0, before = 0; const int whole = run(false, 32); const size_t steps = shown.size(); if (!ended || whole < 9) { puts("the usual way out changed"); bad = 1; }
  for (unsigned from = 0; from <= 32; ++from) { const int t = run(true, from); unsigned last = from + 1;
    for (unsigned s : shown) { if (s >= last && s) { printf("from %u: %u after %u\n", from, s, last); bad = 1; } last = s; }
    if (!ended || exitActive || owningTopScreen || covered) { printf("from %u: not over\n", from); bad = 1; }
    if (t > whole || t < before || (from == 32 && shown.size() <= steps) || (from >= 10 && shown.empty())) { printf("from %u: %d refreshes, %d before, whole %d, %zu pictures\n", from, t, before, whole, shown.size()); bad = 1; }
    before = t; if (!(from % 8)) { printf("from %u: %d refreshes,", from, t); for (unsigned s : shown) printf(" %u", s); puts(""); } }
  for (unsigned held = 1; held <= 32; ++held) for (unsigned from = 0; from <= held; ++from) { run(true, from, held); unsigned last = from;
    for (unsigned s : shown) { if (s > last) { printf("%u on the screen, %u mixed: %u after the press\n", from, held, s); bad = 1; } last = s; } }
  for (unsigned from = 10; from <= 32; ++from) for (int copies = 0; copies < 12; ++copies) { run(true, from, 0, copies); unsigned last = from;
    if (shown.empty() || shown[0] * 4 < from) { printf("from %u, %d refreshes of copies: cut\n", from, copies); bad = 1; }
    for (unsigned s : shown) { if (s >= last) { printf("from %u, %d refreshes of copies: %u after %u\n", from, copies, s, last); bad = 1; } last = s; } }
  printf("with a change of size: %d refreshes, %zu pictures\n", whole, steps);
  for (int i = 0; i < 49152; ++i) { g[i] = rand(); p[i] = rand(); }
  for (unsigned n = 0; n <= 32; ++n) { PreviewMotion::realFade(o, g, p, n); for (int i = 0; i < 49152; ++i) if (o[i] != PreviewMotion::mix(g[i], p[i], n)) { printf("strength %u dot %d: %04x\n", n, i, o[i]); return 1; } }
  return bad; }
'''
KEEP = r'''
#include <cstdio>
#include <algorithm>
typedef unsigned u32; typedef unsigned short u16; bool press; unsigned introBaseCoverage, exitBaseCoverage = 32, introKept, queued, covered = 99; u32 coverageTicket; u16 c;
struct T { u16 *bgSubShadow() { return &c; } void cancelBgSubCommit() {} void queueBgSubCommit() { ++queued; } } t; T &tex() { return t; }
bool navInputPending() { return press; } void trackCoverage(unsigned n) { covered = n; } u32 navTrace() { return 0; } u32 navTicks() { return 0; } u32 navTicksToUs(u32) { return 0; } void navLogNote(const char *) {}
namespace PreviewMotion { int columns; void compose(u16 *, const u16 *, const u16 *, unsigned, bool, int) {} }
''' + body('static void blendPresentation(').replace('__attribute__((target("arm")))', '') + r'''
int main() { u16 a, b; int bad = 0;
  press = true; blendPresentation(&a, &b, 14, true); bad |= queued != 0 || introKept != 14 || covered != 99;
  press = false; blendPresentation(&a, &b, 20, true); bad |= queued != 1 || introKept || covered != 20;
  press = true; blendPresentation(&a, &b, 32, true); bad |= queued != 2 || introKept || covered != 32;
  blendPresentation(&a, &b, 8, false); bad |= queued != 3 || introKept || covered != 24; return bad; }
'''
TICK = body('void gamePreviewExitTick(bool deferFrame) {')
def run(motion=H, tick=TICK):
    d = Path(tempfile.mkdtemp()); (d / 't.cpp').write_text(program(motion, tick))
    subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', '-I', R, '-o', d / 't', d / 't.cpp'], check=True)
    return subprocess.run([d / 't'], capture_output=True, text=True)
# Two rules the program above does not run: a clip that has played does not switch this way out off for the next one, and a preview let
# go before its first mix keeps what stands on the screen.
assert 'stageMade = false;' in body('bool captureOutgoing() {') and '&& !stageMade &&' in S
assert 'if (state != StIntro || dissolveStep) wholeCopy(scratch, ThemeTextures::bgSubStands()' in S and 'dissolveStep++ == 0' in S
r = run(); print(r.stdout.strip()); assert not r.returncode
for part, old, new in ((TICK, 'exitUnmixed && exitFrom > 9', 'false'), (TICK, '(PreviewMotion::ExitFrames * exitFrom + 31) / 32', '18u'), (TICK, '32 * left / exitHeld', 'std::min(32u, 32 * left / std::max(1u, exitFrom))'), (H, '(high | high >> 16) << 16', '(low | low >> 16) << 16')):
    assert old in part, old; bad = part.replace(old, new)
    assert (run(tick=bad) if part is TICK else run(motion=bad)).returncode, 'not caught: ' + new
def keep(src):
    d = Path(tempfile.mkdtemp()); (d / 'k.cpp').write_text(src); subprocess.run(['c++', '-std=c++17', '-I', R, '-o', d / 'k', d / 'k.cpp'], check=True); return subprocess.run([d / 'k']).returncode
assert not keep(KEEP), 'a step mixed while a press came is shown'
assert keep(KEEP.replace('amount < 32 && navInputPending()', 'false')), 'the old way is not caught'
assert 'exitHeld = introKept ? introKept :' in S and 'introKept = 0;' in body('bool captureOutgoing() {')
print('PASS: a preview let go on its way in is gone evenly and sooner; the usual way out as before; the dots are the mix\'s own; five controls fail')
