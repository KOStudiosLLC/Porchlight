#!/usr/bin/env python3
"""Opening the lid shows the page at full brightness on the next VBlank.

customSleep() (main.cpp) used to power the backlights, load a photo, reopen the
audio stream and only then fade the page back in, one brightness step per
frame. Now the page, which is still composed in VRAM, is published at full
brightness on the first VBlank after the lid opens, before any of that work.

This compiles the REAL customSleep() and ClearBrightness() (graphics.cpp) on
the host with the lid, VBlank ISR, backlight, sound, preview, HUD and pad calls
stubbed, and runs every combination of macro mode, photo on/off, what the photo
window shows (the photo, or an object, game case or the stage), the two
brightness-control flags and whether a fade to white or black was under way
when the lid closed (64 paths). For each it checks:
  - the page lit: the first VBlank customSleep waits for after it sees the lid
    open already runs at full brightness (the lid loop itself still waits out
    the frame in which it saw the lid open), and that VBlank comes before the
    backlight call and the sound's resume, so neither can hold a dark or white
    screen up; the status bar is brought up to date after it and before the
    backlights come on, so the first frame seen is current (lane/lid-audit);
  - a fade in progress instead goes on from the level it had: no frame of the
    page lit, and the fade keeps its direction (lane/lid-audit: a launch cut to
    its game from a lit menu, and loops waiting on the fade waited for ever);
  - a screen the fade does not drive gets its own level back;
  - no photo is loaded on waking, anywhere: the photo that was showing stays, as
    on the DSi (decided 2026-09-22) - and the stage's backdrop is not rebuilt,
    and the browser is not told to re-arm its preview (the lid holds it now);
  - the sound was held (not stopped) at the close and resumed at the open, and
    the preview's lid hooks ran in their order: close, black, open;
  - the key catcher was re-synced (inside navInputLidWake) and the pad handed
    to CtxLidShut while shut;
  - the backlights go off once, at black, and come on after the page is lit,
    through the ARM7 (lidBacklights; powerOn/powerOff(PM_BACKLIGHT_*) do nothing
    on this runtime and may not be called);
  - nothing fades the lit page out again, and the brightness-control flags are
    restored as before.
It fails on the v59e30 code, whose backlight call ran with the page still faded.
Ported from builder2/batch1 7cfb3a65c (the wake half only); the fade, photo and
hold rules from lane/lid-audit.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'


def function(text, signature):
    start = text.index(signature)
    begin = text.index('{', start)
    depth = 0
    for i in range(begin, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    raise AssertionError('Unterminated function: ' + signature)


main = (SRC / 'main.cpp').read_text()
sleep = function(main, 'void customSleep()')
bar = function(main, '\nvoid lidStatusBarNow() {')   # no longer static: the kept Home calls it at a come-back (menuHome.cpp)
clear = function((SRC / 'graphics/graphics.cpp').read_text(), 'void ClearBrightness(void)')

harness = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <vector>
using u32 = uint32_t; using u16 = uint16_t;
bool controlTopBright, controlBottomBright, fadeSleep, fadeType, lid;
int screenBrightness, REG_MASTER_BRIGHT, REG_MASTER_BRIGHT_SUB;
int closedScans, awakeFrames, photoCalls, PAGENUM = 0, file_count = 3;
bool boxArtLoaded = true, showLshoulder = false, showRshoulder = false;
volatile u32 vblankCount = 0;
static u32 wakeGeneration = 0;
// 0 resync, 1 first lit VBlank, 2 backlight, 3 sound resumed, 4 backdrop reset, 5 status bar,
// -1 sound held, -2 pad to LidShut, 6 preview close, 7 preview black, 8 preview open
std::vector<int> events;
constexpr int PM_BACKLIGHT_TOP = 1, PM_BACKLIGHT_BOTTOM = 2, IRQ_VBLANK = 1, IRQ_VCOUNT = 4, KEY_LID = 128;
struct Settings { bool macroMode = false, showPhoto = false; int theme = 0, lidSleep = 1; } settings;
struct TWLSettings { static constexpr int EThemeHBL = 4; };
Settings &ms() { return settings; }
struct Config { bool renderPhoto() { return true; } } config;
Config &tc() { return config; }
void scanKeys() { if (++closedScans >= 2) lid = false; }
int keysHeld() { return lid ? KEY_LID : 0; }
bool navInputLidClosed() { return keysHeld() & KEY_LID; }
bool fadingIn;   // what the ISR's fade step does (the real one: graphics.cpp)
// The VBlank ISR's fade step (graphics.cpp) and SetBrightness, reduced.
void swiWaitForVBlank() {
    ++vblankCount;
    if (!lid) ++awakeFrames;
    if (fadeType) { if (screenBrightness > 0) --screenBrightness; }
    else if (screenBrightness < 31) ++screenBrightness;
    // graphics.cpp: SetBrightness(0) is the main engine (the bottom screen),
    // SetBrightness(1) the sub engine (the top screen, left alone in macro mode).
    if (controlBottomBright) REG_MASTER_BRIGHT = screenBrightness;
    if (controlTopBright && !ms().macroMode) REG_MASTER_BRIGHT_SUB = screenBrightness;
    if (!lid && screenBrightness == 0 && std::find(events.begin(), events.end(), 1) == events.end()) {
        // The lid loop scans the lid, then waits out that frame (awake frame 1,
        // still dark); the next VBlank - the first customSleep waits for after
        // it sees the lid open - is lit.
        assert(awakeFrames == 2);
        events.push_back(1);
    }
}
bool screenFadedIn() { return screenBrightness == 0; }
bool screenFadedOut() { return screenBrightness > 24; }
// The backlights, through the ARM7 (main.cpp lidBacklights, arm7 main.c): off at
// black, back on once the page is lit.
int backlightOffs;
void lidBacklights(bool on) {
    if (!on) { assert(lid && screenFadedOut()); ++backlightOffs; return; }
    assert(!lid);
    if (fadingIn) assert(screenBrightness == 0 && REG_MASTER_BRIGHT == 0 && (ms().macroMode || REG_MASTER_BRIGHT_SUB == 0));
    events.push_back(2);
}
void powerOff(int) { assert(!"powerOff(PM_BACKLIGHT_*) does nothing on this runtime"); }
void powerOn(int) { assert(!"powerOn(PM_BACKLIGHT_*) does nothing on this runtime"); }
void irqDisable(int) {}
void irqEnable(int) {}
void navInputLidClose() { events.push_back(-2); }
void navInputLidWake() { events.push_back(0); }   // re-syncs the key catcher (navInput.cpp)
bool loadPhotoList() { ++photoCalls; return true; }
struct Sound {
    int held = 0;
    void pauseStreamForLid() { events.push_back(-1); held = 1; }
    bool streamLidSilent() { return held && ++held > 4; }
    void resumeStreamFromLid() { if (fadingIn) assert(screenBrightness == 0 && awakeFrames == 2); events.push_back(3); held = 0; }
    void stopStream() { assert(!"the lid stops the stream"); }
    void beginStream() { assert(!"the lid restarts the stream"); }
} sound;
Sound &snd() { return sound; }
void gamePreviewLidClose() { events.push_back(6); }
void gamePreviewLidService(bool) {}
void gamePreviewLidBlack() { events.push_back(7); }
void gamePreviewLidOpen() { events.push_back(8); }
bool gamePreviewOwnsTopScreen() { return false; }
bool gameCoverActive() { return false; }
bool photoShowing = true;   // the photo window shows the photo (not an object, case or stage)
struct Texture { void drawShoulders(bool, bool) {} void resetGameCaseBackdrop() { events.push_back(4); }
                 static bool photoWindowShowsPhoto() { return photoShowing; }
                 void lidHudBlack() {} void lidHudWake() {} void prepareStatusBar(bool) {}
                 void drawBatteryImageCached() { assert(lid == false); } } texobj;
Texture &tex() { return texobj; }
struct Policy { bool eventActive = false; bool wantsVisible(unsigned, bool, u32, u32) { return false; } } statusPolicy;
void drawCurrentTime() { events.push_back(5); }
void drawCurrentDate() {}
bool navTrace() { return true; }
void navLogNote(const char *) {}
void navTraceState(const char *, int, int) { if (fadingIn) assert(REG_MASTER_BRIGHT == 0); }
// The lid ring (navLidDiag.h): 20 close, 21 black, 23 open (the shut samples are not events).
enum NavLidDiagEvent { NavLidDiagClose, NavLidDiagBlack, NavLidDiagShut, NavLidDiagOpen };
// The console that stays awake with the lid shut (LID_SLEEP=0, or it may not sleep); the one that stops is in lid_state_matrix_test.py.
typedef unsigned long long u64;
enum { LidSleepWhyRadio = 2 };
struct LidSleep { bool slept; unsigned char why, power, stops; bool cardGone; u64 again; };
void navHookLidShut() { assert(!"no radio here"); }
bool isDSiMode() { return true; }
bool sdFound() { return true; }
void checkSdEject() { assert(!"no sleep, no card page"); }
bool lidSleepTry(int, LidSleep *) { return false; }
void lidSleepLights() { assert(!"no sleep, no lights"); }
void lidSleepNote(const LidSleep *) {}
const char *lidSleepWhyText(unsigned) { return ""; }
void navLidDiagSleep(bool, unsigned, unsigned, const char *, bool) {}
void navLidDiag(NavLidDiagEvent e) { if (e != NavLidDiagShut) events.push_back(20 + e); }
'''

tests = r'''
int main() {
    int paths = 0;
    for (bool macro : {false, true}) for (bool photo : {false, true}) for (bool showing : {false, true})
    for (bool top : {false, true}) for (bool bottom : {false, true}) for (bool fading : {false, true}) {
        settings.macroMode = macro; settings.showPhoto = photo; photoShowing = showing;
        controlTopBright = top; controlBottomBright = bottom;
        fadingIn = !fading;
        // Lit, or a fade to white or black five steps in (a launch, a page turn).
        screenBrightness = fading ? 5 : 0; fadeType = !fading; fadeSleep = false; lid = true;
        REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = fading ? 5 : 0;
        closedScans = awakeFrames = photoCalls = backlightOffs = 0; events.clear();
        const u32 before = wakeGeneration;
        customSleep();
        assert(wakeGeneration == before);                        // the preview is held, not re-armed
        assert(controlTopBright == top && controlBottomBright == bottom);
        assert(photoCalls == 0);                                 // the photo that was showing stays
        assert(backlightOffs == 1);                              // the backlights went off, once, at black
        const auto at = [&](int e) { return std::find(events.begin(), events.end(), e); };
        assert(at(4) == events.end());                           // the stage's backdrop is not rebuilt
        assert(at(6) < at(-1) && at(-1) < at(-2));               // preview, sound, pad: the close
        assert(at(-2) < at(7) && at(7) < at(0));                 // black before the lid loop
        assert(at(0) < at(5));                                   // re-synced, then the bar brought up to date
        assert(at(20) == events.begin());                        // the lid ring: close before anything moves,
        assert(at(7) < at(21) && at(21) < at(23) && at(23) < at(0));   // black at black, open before the wake
        if (at(1) != events.end()) assert(at(5) < at(1));        // ...at black, before the first lit VBlank
        assert(at(5) < at(2) && at(2) < at(3) && at(3) < at(8)); // bar, backlight, sound, preview
        if (!fading) {
            assert(at(5) < at(1) && at(1) < at(2));              // the bar, then lit, then the backlight
            assert(at(1) != events.end());
            assert(!fadeSleep && fadeType && screenBrightness == 0);
            assert(REG_MASTER_BRIGHT == 0 && (macro || REG_MASTER_BRIGHT_SUB == 0));   // both lit, driven or not
            swiWaitForVBlank();                                  // and it stays lit
            assert(screenBrightness == 0);
        } else {
            assert(at(1) == events.end());                       // no frame of the page lit
            assert(!fadeSleep && !fadeType);                     // the fade keeps its direction...
            assert(screenBrightness >= 5 && screenBrightness <= 6);   // ...from the level it had
            if (!bottom) assert(REG_MASTER_BRIGHT == 5);         // an undriven screen keeps its own level
            if (!top && !macro) assert(REG_MASTER_BRIGHT_SUB == 5);
            int frames = 0; while (!screenFadedOut()) { swiWaitForVBlank(); assert(++frames < 40); }
        }
        ++paths;
    }
    assert(paths == 64);
}
'''

def run(sleep_src):
    with tempfile.TemporaryDirectory(prefix='lid-wake-') as d:
        path = Path(d)
        source = path / 'test.cpp'
        source.write_text(harness + clear + '\n' + bar + '\n' + sleep_src + '\n' + tests)
        subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-I' + str(SRC), str(source), '-o', str(path / 'test')],
                       check=True, capture_output=True)
        return subprocess.run([str(path / 'test')], capture_output=True).returncode == 0


def swap(text, a, b):
    """The same function with statements `a` and `b` (each present once) exchanged."""
    assert text.count(a) == 1 and text.count(b) == 1, (a, b)
    return text.replace(a, '\0A').replace(b, a).replace('\0A', b)


assert run(sleep), 'the lid wake paths fail'
# Negative controls: each order put back wrong must be caught.
controls = [
    ('the bar redrawn after the backlights', swap(sleep, '\tlidStatusBarNow();\n', '\tlidBacklights(true);\n')),
    ('the bar redrawn after the page is lit',
     sleep.replace('\tlidStatusBarNow();\n', '').replace('\tlidBacklights(true);\n', '\tlidStatusBarNow();\n\tlidBacklights(true);\n')),
    ('the backlights on before the page is lit',
     sleep.replace('\tlidBacklights(true);\n', '').replace('\tfadeSleep = false;\n\tif (fadingOut) {',
                                                            '\tlidBacklights(true);\n\tfadeSleep = false;\n\tif (fadingOut) {')),
    ('the sound resumed before the backlights', swap(sleep, '\tlidBacklights(true);\n', '\tsnd().resumeStreamFromLid();\n')),
]
for name, src in controls:
    if run(src):
        raise SystemExit('FAIL: negative control "%s" was not caught' % name)
print('PASS: 64 production sleep paths: the status bar is redrawn at black, the first VBlank after the lid opens is lit, then the '
      'backlights call (a no-op in the menu build) and the sound; a fade in progress goes on from its level; no photo, no backdrop rebuild, no re-arm; '
      'the sound held and resumed, never stopped; nothing fades the lit page out again; 4 negative controls caught (ASan/UBSan)')
