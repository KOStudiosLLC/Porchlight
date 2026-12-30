#!/usr/bin/env python3
"""The key that ends the start's scene is not a move in the row (fileBrowse.cpp, the first page's fade-in).

The row's arrows are taken from the moment the row can be seen, also while its tiles still fall. With the start's scene over
it nobody sees a row, and any key ends that scene: an arrow or L/R pressed for that moved the row one tile, or to its end.
Run here: the two pieces of the first page's fade-in as they stand in fileBrowse.cpp and navInputEnable() as it stands in
navInput.cpp, on the real queue (navInput.h NavDpad), refresh by refresh. The scene, the fade and the falling tiles are models."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; A = R / 'romsel_dsimenutheme/arm9/source'
F = (A / 'fileBrowse.cpp').read_text(); N = (A / 'navInput.cpp').read_text()
def one(text, start, end):
    assert text.count(start) == 1, 'not there once: ' + start
    a = text.index(start); return text[a:text.index(end, a) + len(end)]
opens = one(F, '\t\t\tdropDown = true;\n\t\t\t// The row can be seen from here on', '\t\t\tbgOperations(true);\n')
waits = one(F, '\t\t\twhile (!screenFadedIn() || !dropDownLanded(CURPOS)) {', '\n\t\t\t// An arrow waits already')
enable = one(N, 'void navInputEnable(bool enabled, bool heldIsStale) {', '\n}\n')
SRC = r'''
#include <cstdint>
#include <cstdio>
#include <vector>
typedef uint32_t u32;
#define KEY_A 1u
#define KEY_B 2u
#define KEY_SELECT 4u
#define KEY_START 8u
#define KEY_RIGHT 16u
#define KEY_LEFT 32u
#define KEY_UP 64u
#define KEY_DOWN 128u
#define KEY_R 256u
#define KEY_L 512u
#define KEY_X 1024u
#define KEY_Y 2048u
#define KEY_TOUCH 16384u
#define KEY_LID 4096u
#include "navInput.h"
struct TWLSettings { enum { EThemeDSi = 0 }; int theme = EThemeDSi; };
static TWLSettings &ms() { static TWLSettings t; return t; }
static NavDpad dpad; static volatile bool active = false;
volatile u32 vblankCount = 0;
static bool startPictureUp, laid, dropDown, switchLaunch = false; static int bright, landed, CURPOS = 0, sceneEnds;
struct Press { unsigned key; int from, to; }; static std::vector<Press> presses;      // in refreshes
static unsigned pad() { unsigned k = 0; for (const Press &p : presses) if ((int)vblankCount >= p.from && (int)vblankCount < p.to) k |= p.key; return k; }
static unsigned readPad() { return pad(); }
static int enterCriticalSection() { return 0; } static void leaveCriticalSection(int) {}
''' + enable + r'''
static void swiWaitForVBlank() {        // startPictureShow() first, then the pad, then the fade
    ++vblankCount;
    if (laid) { laid = startPictureUp = false; }
    else if (startPictureUp && (pad() || (int)vblankCount >= sceneEnds)) laid = true;
    if (active) dpad.sample(pad(), vblankCount);
    if (!startPictureUp) { if (bright) --bright; if (dropDown) ++landed; }
}
struct Sound { void loadOn() {} }; static Sound &snd() { static Sound s; return s; }   // the start's sound goes on loading in that wait: nothing to the row
static void bgOperations(bool) { swiWaitForVBlank(); }
static bool screenFadedIn() { return !bright; } static bool dropDownLanded(int) { return landed >= 45; }
static int seen = 0;
static std::vector<unsigned> start(bool scene, std::vector<Press> p, int ends = 130) {
    dpad = NavDpad(); active = laid = dropDown = false; vblankCount = 0; bright = 17; landed = 0; startPictureUp = scene; sceneEnds = ends; presses = p;
''' + opens + waits + r'''
    std::vector<unsigned> got; navInputEnable(true);       // the browse loop's own, every pass
    for (int i = 0; i < 60; ++i) { swiWaitForVBlank(); while (unsigned k = dpad.pop(vblankCount)) got.push_back(k); }
    return got;
}
static int bad = 0;
static void is(const char *what, std::vector<unsigned> got, std::vector<unsigned> want) {
    const bool ok = got == want; bad += !ok; ++seen;
    printf("%s: %s", ok ? "PASS" : "FAIL", what); if (!ok) { printf(" (moves:"); for (unsigned k : got) printf(" %x", k); printf(")"); } puts("");
}
int main() {
    typedef std::vector<unsigned> V;
    is("no scene: an arrow pressed while the tiles fall moves once", start(false, {{KEY_RIGHT, 20, 26}}), V{KEY_RIGHT});
#ifdef START_PICTURE
    const struct { unsigned key; const char *name; } all[] = {{KEY_RIGHT, "Right"}, {KEY_LEFT, "Left"}, {KEY_UP, "Up"}, {KEY_DOWN, "Down"}, {KEY_L, "L"}, {KEY_R, "R"}};
    char what[120];
    for (auto &k : all) for (int from = 1; from < 60; from += 7) for (int held : {1, 2, 3, 8, 40, 200}) {
        const V got = start(true, {{k.key, from, from + held}});
        if (!got.empty() || (from == 1 && held == 8)) { snprintf(what, sizeof(what), "%s ends the scene (pressed at %d, for %d): the row does not move", k.name, from, held); is(what, got, V{}); }
    }
    is("the scene ends by itself: the row does not move", start(true, {}), V{});
    is("Right ends the scene and is pressed again while the tiles fall: one tile", start(true, {{KEY_RIGHT, 20, 26}, {KEY_RIGHT, 40, 46}}), V{KEY_RIGHT});
    is("A ends the scene, Right while the tiles fall: one tile", start(true, {{KEY_A, 20, 26}, {KEY_RIGHT, 40, 46}}), V{KEY_RIGHT});
    is("the scene ends by itself, Left while the tiles fall: one tile", start(true, {{KEY_LEFT, 150, 156}}), V{KEY_LEFT});
#endif
    return bad != 0;
}
'''
def run(src, defs, show=True):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 't.cpp').write_text(src)
        subprocess.run(['c++', '-std=c++17', '-w', *defs, '-I', str(A), '-I', str(R / 'universal/include'), '-o', d + '/t', d + '/t.cpp'], check=True)
        r = subprocess.run([d + '/t'], capture_output=True, text=True)
    if show: print(r.stdout, end='')
    return r.returncode, r.stdout
failed = run(SRC, ['-DSTART_PICTURE'])[0] | run(SRC, [])[0]
for name, old, new, says in (
    ('the queue opens under the scene', '\t\t\tif (!startPictureUp)   // the start', '\t\t\t   // the start', 'FAIL: Right ends the scene'),
    ('the key that ended the scene is not old', 'navInputEnable(true, true);', 'navInputEnable(true);', 'FAIL: Right ends the scene'),
    ('the queue stays shut until the tiles lie', 'if (!startPictureUp && ms().theme == TWLSettings::EThemeDSi) navInputEnable(true, true);', '', 'FAIL: A ends the scene, Right'),
):
    if SRC.count(old) != 1: print('FAIL: control, not there once: ' + name); failed = 1; continue
    code, out = run(SRC.replace(old, new), ['-DSTART_PICTURE'], False)
    caught = code and says in out; failed |= not caught
    print(('PASS' if caught else 'FAIL') + ': control caught: ' + name)
print('RESULT:', 'FAIL' if failed else 'PASS'); sys.exit(1 if failed else 0)
