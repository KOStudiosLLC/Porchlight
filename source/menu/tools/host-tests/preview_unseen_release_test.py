#!/usr/bin/env python3
"""A preview let go before anything of it was on the screen has no way out: held RIGHT hung a smaller, half transparent copy of
the whole stage over the stage (24 Dec 2026). The real condition and the real coverage bookkeeping, as they stand in the source."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re, subprocess, tempfile
S = (Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source/gamePreview.cpp').read_text()
def body(sig):
    a = S.index(sig); i = S.index('{', a); d = 0
    for j in range(i, len(S)):
        d += (S[j] == '{') - (S[j] == '}')
        if not d: return S[a:j + 1]
rel = body('void gamePreviewRelease(bool animate, bool sameTitle) {')
rule = re.search(r'const unsigned seen = .*?\n\s*const bool freeze = [^;]*;', rel, re.S).group(0)
cover = re.sub(r'#ifdef CLIP_FADES.*?#endif', '', body('unsigned gamePreviewDisplayedCoverage() {'), flags=re.S)
CPP = r'''
#include <cstdio>
#include <algorithm>
typedef unsigned u32; typedef int s32;
struct T { u32 done = 0, pending = 0; bool queued = false; u32 bgSubCommitSeqDone() { return done; } u32 bgSubCommitSeqPending() { return pending; }
  bool bgSubDeferred() { return false; } bool bgSubCommitQueued() { return queued; } } t; T &tex() { return t; }
struct P { bool any() { return true; } } previewSlots;
unsigned displayedCoverage, pendingCoverage; u32 coverageTicket; bool coverageQueued, owningTopScreen, videoRestorePending; int mem, *scratch = &mem;
''' + body('void trackCoverage(unsigned amount) {') + '\n' + cover + r'''
bool goes(bool animate, bool byLayer) { ''' + rule + r''' return freeze; }
int bad; void is(const char *what, bool got, bool want) { if (got != want) { printf("%s: %d\n", what, got); bad = 1; } }
void fresh() { t = T(); displayedCoverage = pendingCoverage = 0; coverageQueued = false; owningTopScreen = true; }
int main() {
  fresh(); is("ready, waits for its sound", goes(true, false), false);
  fresh(); trackCoverage(0); t.queued = true; t.pending = 5; coverageTicket = 5; is("the stage before it still on its way", goes(true, false), false);
  fresh(); t.pending = 5; t.queued = true; trackCoverage(3); is("its first step on its way", goes(true, false), true);
  t.done = 5; t.queued = false; is("its first step up", goes(true, false), true);
  fresh(); displayedCoverage = 32; is("up whole", goes(true, false), true);
  is("not asked to move", goes(false, false), false); is("the layer takes it", goes(true, true), false);
  fresh(); t.pending = 5; trackCoverage(8); t.done = 5; t.pending = 6; t.queued = true; trackCoverage(16);
  is("a step up and the next on its way: the one that is up", gamePreviewDisplayedCoverage() == 8, true);
  t.done = 6; is("then the next", gamePreviewDisplayedCoverage() == 16, true); t.pending = 7; trackCoverage(20); t.pending = 7; trackCoverage(24);
  is("one taken back before it was up", gamePreviewDisplayedCoverage() == 16, true); fresh(); displayedCoverage = 32;
  t.pending = 9; t.queued = true; trackCoverage(0); is("the picture gone from what is on its way", goes(true, false), false);
  return bad; }
'''
def run(src):
    d = Path(tempfile.mkdtemp()); (d / 't.cpp').write_text(src)
    subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', '-o', d / 't', d / 't.cpp'], check=True)
    return subprocess.run([d / 't'], capture_output=True, text=True)
r = run(CPP); assert not r.returncode, r.stdout
old = CPP.replace(' && (coverageQueued ? pendingCoverage : seen) > 0', ''); assert old != CPP
assert run(old).returncode, 'the old condition passes: the test sees nothing'
fold = CPP.replace('displayedCoverage = pendingCoverage;\n}', '}'); lost = re.sub(r'    if \(coverageQueued && [^\n]*displayedCoverage = pendingCoverage;\n    pendingCoverage', '    pendingCoverage', CPP); assert lost != CPP
assert run(lost).returncode, 'a lost step is not noticed'
print('PASS: a preview nobody has seen has no way out; one that is up, or whose first step is on its way, goes as before; the old condition is caught')
