#!/usr/bin/env python3
"""The look for updates with the lid shut, on a console that really sleeps.

The menu's own customSleep() (main.cpp) with updates built in, and the two real functions that decide (porchUpdatesLid(),
porchUpdatesLidDue(), porchUpdates.twl.cpp) on the lid's rig, with a console that stops, one that is refused its sleep and one that
stays awake. On a day a look is due the updates program is started once, ten seconds after the screens went black, and a start that
came to nothing leaves a console that sleeps, and its music. On any other day, or with a sheet open, the console sleeps at once; also
when the card did not take the note of the last look, which would be due for ever.

Planted faults: the loop as the join had it (asleep before the ten seconds were over: never a look), a console kept awake on every
day, one that never sleeps after a start that came to nothing, one that sleeps a picture too early, a menu that stays silent, and a
card on lock that keeps the console awake at every shutting of the lid.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import sys
sys.dont_write_bytecode = True   # no __pycache__ in the tree
from lid_harness import SRC, build_and_run, function, rig_source

porch = (SRC / 'porchlight/porchUpdates.twl.cpp').read_text()

BEFORE = r'''
#define PORCH_UPDATES 1
#include <cstdint>
#include <ctime>
typedef uint32_t u32;
struct PorchWifi { u32 tried = 0; bool save(); };
static PorchWifi atLid; static bool noNotes = false, lock = false;
bool PorchWifi::save() { return !lock; }
static bool due = false, pageRests = true; static int started = 0; static long startedAt = -1;
static const char *lidDue(PorchWifi &) { return due ? "quiet" : nullptr; }
static void porchNote(const char *) {}
#define note porchNote
static int porchUpdatesRests() { return pageRests; }
static void launchUpdates(const char *);
bool lidDarkTillLit = false;
''' + function(porch, 'const char *porchUpdatesLid(int pictures) {') + '\n' + function(porch, 'int porchUpdatesLidDue(void) {') + '\n#undef note\n'

SCENARIOS = r'''
static void launchUpdates(const char *how) { if (std::string(how) != "quiet") abort(); ++started; startedAt = (long)vblankCount; snd().stopStream(); }   // it did not start: it comes back
static int bad = 0;
static void say(const char *what, bool ok) { if (!ok) { printf("FAIL %s\n", what); ++bad; } }
// The lid shuts for so many refreshes. Returns how long the console was stopped.
static long shut(long refreshes, bool isDue, bool rests) {
    resetAll(); run(80); due = isDue; pageRests = rests; started = 0; startedAt = -1; stopsMade = 0;
    lid(refreshes); run(1); run(30);
    return sleptVb;
}
int main() {
    const bool stops = realSleep == 1;
    long s = shut(5000, true, true);
    say("a look is due: the program is started once", started == 1);
    say("a look is due: ten seconds after black, no later than two more", startedAt - (long)closedAt >= 600 && startedAt - (long)closedAt <= 720);
    if (stops) say("a look is due: after a start that came to nothing the console sleeps", s > 4000 && stopsMade == 1);
    say("a look is due: after a start that came to nothing the music plays on", sc.stream_is_playing && stream_lid_state == STREAM_LID_RUNNING);
    s = shut(5000, false, true);
    say("none is due: nothing is started", started == 0);
    if (stops) say("none is due: the console sleeps at once", s > 4700 && stopsMade == 1);
    s = shut(5000, true, false);
    say("a sheet is open: nothing is started", started == 0);
    if (stops) say("a sheet is open: the console sleeps at once", s > 4700 && stopsMade == 1);
    s = shut(400, true, true);
    say("open again within ten seconds: nothing is started, no stop", started == 0 && stopsMade == 0);
    s = shut(5000, true, true);
    say("shut a second time: once more", started == 1);
    lock = true; s = shut(5000, true, true);
    say("the card is on lock: nothing is started", started == 0);
    s = shut(5000, true, true);
    if (stops) say("the card is on lock, shut again: the console sleeps at once", s > 4700 && stopsMade == 1);
    if (!bad) printf("PASS\n");
    return bad != 0;
}
'''

LOOP = '\t\tif (awake > 0) awake--; else\n'
FAULTS = {
    'asleep before the ten seconds were over': [(LOOP, '')],
    'awake on every day': [('rests && porchUpdatesLidDue() ? 10 * 60 + 1 : 0', '10 * 60 + 1')],
    'never asleep after a start that came to nothing': [(LOOP, '\t\tif (awake > 0) {} else\n')],
    'silent after a start that came to nothing': [('\t\t\tsnd().beginStream();    // it had', '\t\t\t// it had')],
    'asleep a picture too early': [('? 10 * 60 + 1 : 0', '? 10 * 60 : 0')],
}


PORCH_FAULTS = {'a card on lock is asked every time': ('noNotes = true; ', '')}


def go(sleep, mut=None, before=None):
    cpp, c = rig_source({'main.cpp': mut} if mut else None, real_sleep=sleep)
    return build_and_run((before or BEFORE) + cpp + '\n' + SCENARIOS, c, label='lid-updates')


for sleep, name in ((1, 'a console that sleeps'), (2, 'one that is refused its sleep'), (0, 'one that stays awake')):
    ok, out = go(sleep)
    print(name + ':', out.strip()[-1500:])
    assert ok, name
for name, mut in FAULTS.items():
    ok, out = go(1, mut)
    assert not ok and 'FAIL ' in out and 'build failed' not in out, 'not found: ' + name + '\n' + out[-1500:]
    print('found:', name, '-', out.strip().splitlines()[0])
for name, (old, new) in PORCH_FAULTS.items():
    assert BEFORE.count(old) == 1, old
    ok, out = go(1, before=BEFORE.replace(old, new))
    assert not ok and 'FAIL ' in out and 'build failed' not in out, 'not found: ' + name + '\n' + out[-1500:]
    print('found:', name, '-', out.strip().splitlines()[0])
print('PASS: the look for updates with the lid shut')
