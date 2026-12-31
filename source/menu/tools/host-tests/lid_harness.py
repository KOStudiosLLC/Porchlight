"""Shared pieces of the lid tests (lid_*_test.py): the REAL menu code they compile.

Every lid test builds the console's own functions on the host, cut out of the
tree's sources by name, with only the hardware around them stubbed. This module
does the cutting, writes the few header shims the cut code needs, and builds
with the address and undefined-behaviour sanitisers. It needs nothing outside
the tree (no git, no ../ds): the tests must run in an exported tree.

A negative control is the same build with one piece of the real source mutated
back to the old behaviour; `mutate()` fails loudly if the text it expects to
replace is not there, so a control can never silently test nothing.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True   # no __pycache__ in the tree
sys.path.insert(0, str(Path(__file__).resolve().parent))
import hud_layer_host  # noqa: E402  the real HUD layer (navHudLayer.cpp, navHudTick.itcm.cpp)

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
INC = ROOT / 'romsel_dsimenutheme/arm9/include'
UNI = ROOT / 'universal/include'


def read(rel):
    return (SRC / rel).read_text()


def function(text, signature):
    """The whole function whose definition starts with `signature`."""
    start = text.index(signature)
    begin = text.index('{', start)
    depth = 0
    for i in range(begin, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    raise AssertionError('Unterminated function: ' + signature)


def between(text, first, last):
    """From `first` up to and including `last` (both must be present once)."""
    assert text.count(first) == 1, 'not exactly one: ' + first
    a = text.index(first)
    b = text.index(last, a)
    return text[a:b + len(last)]


def mutate(text, old, new, count=1):
    """Replace exactly `count` occurrences of `old`; fail loudly otherwise."""
    found = text.count(old)
    if found != count:
        raise AssertionError('mutation target found %d times, expected %d: %r' % (found, count, old[:80]))
    return text.replace(old, new)


def line_of(text, line):
    """One whole source line, which must be there exactly once."""
    assert text.split('\n').count(line) == 1, 'not exactly one line: ' + line
    return line + '\n'


def regular_menu_rate(sfx):
    """gameSfx.cpp's own line that says, in the regular menu, which of the two rates counts (the stream's)."""
    return line_of(sfx, '#define HG_SFX_RATE(menu, home) (menu)')


# Header shims for code that includes <nds.h> / maxmod for types only.
SHIMS = {
    'nds.h': '#pragma once\n#include <stdlib.h>\n#include <stdbool.h>\n#include "nds/ndstypes.h"\n',
    'nds/ndstypes.h': (ROOT / 'tools/host-tests/shim/nds/ndstypes.h').read_text(),
    'mm_types.h': '#pragma once\n#include <stdint.h>\ntypedef uint32_t mm_word; typedef void *mm_addr;\n'
                  'typedef enum { MM_STREAM_8BIT_MONO = 0, MM_STREAM_8BIT_STEREO = 1, MM_STREAM_16BIT_MONO = 2,'
                  ' MM_STREAM_16BIT_STEREO = 3 } mm_stream_formats;\n',
    'maxmod9.h': '#pragma once\n#include "mm_types.h"\n',
}


def write_shims(d):
    for name, body in SHIMS.items():
        p = Path(d) / 'shim' / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(body)
    return Path(d) / 'shim'


SAN = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']


def build_and_run(cpp, c_sources=(), extra=(), label='lid', runs=((),)):
    """Compile `cpp` (C++17) plus C sources (C11), link, run once per argument list
    in `runs`. Returns (ok, output): ok only if every run passed."""
    with tempfile.TemporaryDirectory(prefix=label + '-') as d:
        d = Path(d)
        shim = write_shims(d)
        inc = ['-I', str(shim), '-I', str(SRC), '-I', str(INC), '-I', str(UNI)]
        objs = []
        for i, csrc in enumerate(c_sources):
            cp = d / ('c%d.c' % i)
            cp.write_text(csrc)
            o = d / ('c%d.o' % i)
            r = subprocess.run(['clang', '-std=c11', '-c', *SAN, '-w', *inc, str(cp), '-o', str(o)],
                               capture_output=True, text=True)
            if r.returncode:
                return False, 'C build failed:\n' + r.stderr
            objs.append(str(o))
        cp = d / 'test.cpp'
        cp.write_text(cpp)
        exe = d / 'test'
        r = subprocess.run(['clang++', '-std=c++17', *SAN, '-Wno-unused-parameter', *extra, *inc,
                            str(cp), *objs, '-o', str(exe)], capture_output=True, text=True)
        if r.returncode:
            return False, 'C++ build failed:\n' + r.stderr
        out, ok = '', True
        for args in runs:
            r = subprocess.run([str(exe), *[str(a) for a in args]], capture_output=True, text=True)
            out += r.stdout + r.stderr
            if r.returncode:
                ok = False
                break
        return ok, out


# ---------------------------------------------------------------------------
# The menu rig: the REAL customSleep() and everything it calls that decides what
# the player sees and hears, around a VBlank model and a browse-loop model.
#
# Real (cut from the tree, byte for byte, mutations aside):
#   main.cpp       customSleep(), lidStatusBarNow() and their statics;
#                  bgOperations()'s line for the status bar
#   graphics.cpp   ClearBrightness(), SetBrightness() (its register store aimed at
#                  the rig's registers), screenFadedIn/Out(), the VBlank fade step
#   streamingaudio.c  the whole mixer; sound.cpp the SoundControl lid methods;
#                  gameSfx.cpp the latency arithmetic
#   gamePreview.cpp   the State enum, the lid state and the whole lid block, and
#                  gamePreviewTick()'s lid gate
#   ThemeTextures.cpp lidHudBlack()/lidHudWake(); navReveal.h's Motion
#                  and VisibilityPolicy
#   navInput.cpp   navInputLidWake(); navInput.h's NavDpad
# Transcribed (each line asserted present in the source, so drift fails loudly):
#   bgOperations()'s lid check; drawVolumeHud()'s policy, motion and publish;
#   gamePreviewTick()'s anchor and frame choice and the ease-in/exit ages;
#   navInputVBlank()'s d-pad sample; gameCaseTick()'s clock (the halo's phase);
#   the browse loop's pad read, its masks and its any-key release.
# ---------------------------------------------------------------------------
GRAPHICS = SRC / 'graphics/graphics.cpp'
TT = SRC / 'graphics/ThemeTextures.cpp'


def _need(text, snippet, where):
    if snippet not in text:
        raise AssertionError('the rig transcribes a line %s no longer has: %r' % (where, snippet))
    return snippet


def rig_parts(mut=None):
    """The real code the rig compiles, after `mut` = {file: [(old, new), ...]}."""
    mut = mut or {}

    def src(rel):
        text = (SRC / rel).read_text()
        for old, new in mut.get(rel, []):
            text = mutate(text, old, new)
        return text

    main = src('main.cpp')
    graphics = src('graphics/graphics.cpp')
    sound = src('sound.cpp')
    sfx = src('gameSfx.cpp')
    gp = src('gamePreview.cpp')
    tt = src('graphics/ThemeTextures.cpp')
    nav = src('navInput.cpp')
    case = src('gameCase.cpp')
    fb = src('fileBrowse.cpp')
    arm7 = (ROOT / 'romsel_dsimenutheme/arm7/source/main.c').read_text()
    for old, new in mut.get('arm7/main.c', []):
        arm7 = mutate(arm7, old, new)
    stream = (SRC / 'streamingaudio.c').read_text()
    for old, new in mut.get('streamingaudio.c', []):
        stream = mutate(stream, old, new)

    p = {}
    p['main_statics'] = main[main.index('// The browser re-arms its selected entry'):main.index('// The lid. Closing it holds the menu')]
    p['custom_sleep'] = function(main, 'void customSleep() {')
    bg = function(main, 'void bgOperations(bool waitFrame, bool yieldToNavInput) {')
    _need(bg, 'if (navInputLidClosed() && ms().sleepMode) {\n\t\tcustomSleep();\n\t}', 'bgOperations()')
    p['bg_bar'] = _need(bg, '\tif (!barWaits) tex().prepareStatusBar(gamePreviewOwnsTopScreen() || gameCoverActive());', 'bgOperations()').replace('if (!barWaits) ', '')   # (it waits in Home alone)
    p['clear'] = function(graphics, 'void ClearBrightness(void) {')
    setb = function(graphics, 'void SetBrightness(u8 screen, s8 bright) {')
    p['setb'] = mutate(setb, '*(vu16*)HG_GUEST_VALUE((0x0400006C + (0x1000 * screen)), (screen ? &REG_MASTER_BRIGHT_SUB : &REG_MASTER_BRIGHT)) = bright + mode;',
                       '(screen ? REG_MASTER_BRIGHT_SUB : REG_MASTER_BRIGHT) = bright + mode;')
    p['faded'] = function(graphics, 'bool screenFadedIn(void)') + '\n' + function(graphics, 'bool screenFadedOut(void)')
    p['fade'] = between(graphics, '\tif (fadeType) {\n\t\tif (!fadeDelay) {',
                        '\t\tSetBrightness(1, fadeDark ? -screenBrightness : screenBrightness);')
    p['sound_lid'] = (between(sound, '// ---- The lid ----', function(sound, 'u64 SoundControl::streamLidHeldSamples() {'))
                      + '\n' + function(sound, 'bool SoundControl::streamLidHeard() {')
                      + '\n' + function(sound, 'u32 SoundControl::streamLidPauseDuration()')
                      + '\n' + function(sound, 'int SoundControl::streamLidState()'))
    p['latency'] = regular_menu_rate(sfx) + '\n'.join(function(sfx, sig) for sig in (
        'u32 gameSfxStreamRate(void) {', 'u32 gameSfxSoundTimer(void) {', 'u32 gameSfxLatencyVblanks(void) {'))
    p['preview_enum'] = gp[gp.index('enum State {'):gp.index('};', gp.index('enum State {')) + 2]
    p['preview_vars'] = between(gp, '// The lid (customSleep, main.cpp): see gamePreviewLidClose() below.',
                                "bool videoClockIsClip = false; // videoStartVb was taken from the clip's audible zero")
    p['preview_lid'] = between(gp, '// ---- The lid (customSleep, main.cpp) ----', 'bool gamePreviewLidHolding() { return lidHeld; }')
    tick = function(gp, 'void gamePreviewTick(void) {')
    p['preview_gate'] = _need(tick, 'if (lidHeld && (lidFrozen || lidWoken) && !(lidWoken && lidReleaseWithSound())) return;', 'gamePreviewTick()')
    _need(tick, 'lastTickVb = vblankCount;', 'gamePreviewTick()')
    _need(gp, 'videoStartVb = gameSfxStartVblank() + gameSfxLatencyVblanks();', 'gamePreview.cpp')
    _need(gp, 'const u32 elapsed = vblankCount - videoStartVb;', 'gamePreview.cpp')
    _need(gp, 'const u32 wantSeq = (elapsed * (u32)videoFps) / 60;', 'gamePreview.cpp')
    _need(gp, 'const u32 age = vblankCount - introStartVb;', 'gamePreview.cpp')
    _need(gp, 'const u32 age = vblankCount - exitStartVb;', 'gamePreview.cpp')
    hud_at = tt.index('// ---- The lid (HUD spec 4.6, customSleep in main.cpp) ----')
    wake = function(tt, 'void ThemeTextures::lidHudWake() {')
    p['hud_lid'] = tt[hud_at:tt.index(wake) + len(wake)]
    # The top screen's pills are the HUD layer's (navHudLayer.h): the rig runs the
    # real layer (hud_layer_host.py) fed the way the menu feeds it - the console's
    # volume events from navInput.cpp's real block, and prepareStatusBar()'s
    # real lines that tell the core where the status shows and what changed.
    p['vol_seed'] = _need(tt, 'hudEvLevel(&e, HUD_EV_VOLUME, raw, HUD_VOLUME_MAX, 0)->flags = HUD_EVF_QUIET;', 'drawVolumeHud()')
    p['bar_core'] = between(tt, '    static unsigned generation=~0u;\n    if(generation!=hudLayerGeneration())', 'hudLayerPost(*hudEvState(&e,HUD_EV_BAR,0));}')
    p['nav_console'] = (between(nav, '// ==== BEGIN console events', '// ==== END console events ====')
                        + '\n' + function(nav, 'static void brightnessHandler() {')
                        + '\n' + function(nav, 'void navConsoleEventsEnable(bool volumeChip) {')
                        + '\n' + function(nav, 'bool navConsoleEventTake(NavConsoleEvent &out) {'))
    _need(nav, 'postConsoleEvents(raw);', 'navInputVBlank()')
    p['nav_judge'] = (function(nav, 'static unsigned judge(unsigned keys, uint32_t events) {').replace(
                          'static unsigned judge(unsigned keys, uint32_t events) {', 'static unsigned judge(unsigned keys, uint32_t events = 0) {')
                      + '\n' + function(nav, 'static unsigned readPad() {')
                      + '\n' + function(nav, 'void navArbiterOwn(unsigned ctx) {')
                      + '\n' + function(nav, 'void navArbiterConditions(uint32_t cond) {')
                      + '\n' + function(nav, 'unsigned navArbiterTake() {')
                      + '\n' + function(nav, 'unsigned navArbiterRing() {'))
    p['nav_lid'] = function(nav, 'bool navInputLidClosed() {') + '\n' + between(nav, 'static unsigned lidOwner = NavArb::CtxDialog;', function(nav, 'void navInputLidWake() {'))
    _need(nav, 'const unsigned keys = judge(raw, takeConsoleEvents());', 'navInputVBlank()')
    _need(nav, 'if (active) {\n        const bool waiting = dpad.pending();\n        sampleArrows(keys);', 'navInputVBlank()')
    _need(case, 'halo(points,20+sinLerp(caseClock*200)/512', 'gameCase.cpp')
    _need(case, 'at.pose.lift+=sinLerp(caseClock*160)/12;', 'gameCase.cpp')
    tick = function(case, 'void gameCaseTick() {')
    import re
    step = re.search(r'caseClock\s*[+]?=[^;]*;', tick)   # whatever gameCaseTick() does to the clock
    if not step:
        raise AssertionError('gameCaseTick() no longer moves caseClock')
    p['case_clock'] = (_need(tick, 'const int elapsed = std::min<u32>(3, vblankCount - lastVb); lastVb = vblankCount;', 'gameCaseTick()')
                       + '\n' + step.group(0))
    # The browse loop's own pass, from its pad read to the break that leads to the
    # release: whatever it masks out of `pressed`/`held` there, the rig masks too.
    scan = fb.index('held = keysDownRepeat();', fb.index('navArbiterConditions(navArbiterBrowseConditions());'))
    brk = fb.index('if (held || navSelectMenuRequested', scan)
    lines = [l.strip() for l in fb[scan:brk].splitlines()]
    p['browse_lid_mask'] = '\n'.join('        ' + l for l in lines if l in ('pressed &= ~KEY_LID;', 'held &= ~KEY_LID;'))
    p['arm7_lid'] = arm7[arm7.index('#define LID_REQ_OFF 1'):arm7.index(function(arm7, 'static void lidBacklightService(void) {')) + len(function(arm7, 'static void lidBacklightService(void) {'))]
    handler = function(arm7, 'static void menuValue32Handler(u32 value, void* data) {')
    p['arm7_cases'] = handler[handler.index('\t\tcase 0x4344494C:'):handler.index('\t\tdefault:')]
    _need(arm7, 'lidBacklightService();\n', 'the ARM7 main loop')
    p['stream_c'] = stream
    return p


RIG = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include "streamingaudio.h"
#include "navInput.h"
#include "common/brightnessReport.h"
#include "navArbiterWiring.h"
#include "navReveal.h"
extern volatile s16 *play_stream_buf;
extern volatile s16 *fill_stream_buf;
extern volatile s32 streaming_buf_ptr;
extern "C" u32 themeAudioTicks(void) { return 0; }
#define CHECK(name, cond) do { if (!(cond)) { printf("FAILED %s (line %d, vb %u)\n", name, __LINE__, (unsigned)vblankCount); exit(1); } } while (0)

// ---- the console around the code ------------------------------------------------
volatile u32 vblankCount = 1000;
void navThingsBrightness() {}   // navThings.h has its own test
void navThingsVolumeEnd() {}
void startAirLeave() {}   // the start's own sound (startAir.h) fades out by itself, not looked at here
static bool homePaperFade(int, int) { return false; }   // homePaper.c: no start out of a colour here
static bool launchCardMoves() { return false; }          // launchCard.cpp: no start on its way here
static bool launchStillOn() { return false; }            // launchStill.cpp: nor a picture standing over one
u16 REG_MASTER_BRIGHT = 0, REG_MASTER_BRIGHT_SUB = 0, REG_KEYINPUT = 0x3FF;   // KEYINPUT is active low
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_R = 256, KEY_L = 512, KEY_LID = 1 << 12 };   // this SDK's bits (navInput.cpp pins them)
enum { PM_BACKLIGHT_BOTTOM = 4, PM_BACKLIGHT_TOP = 8, IRQ_VBLANK = 1, IRQ_VCOUNT = 4 };
static int enterCriticalSection() { return 0; }
static void leaveCriticalSection(int) {}
struct TWLSettings { enum { EThemeDSi = 0, ETheme3DS = 1, EThemeSaturn = 4, EThemeHBL = 5 }; };
struct Settings { bool macroMode = false, sleepMode = true, showPhoto = true; int theme = 0, lidSleep = 1, consoleModel = 2; } settingsObj;
Settings &ms() { return settingsObj; }
struct Config { bool dark = false; bool darkLoading() { return dark; } bool renderPhoto() { return true; } } configObj;
Config &tc() { return configObj; }
bool fadeType = true, fadeSleep = false, fadeSpeed = true, navFastFade = false, controlTopBright = true, controlBottomBright = true;
bool invertedColors = false, noWhiteFade = false;
int fadeDelay = 0, screenBrightness = 0;
static bool trace = false;
bool navTrace() { return trace; }
void navTraceState(const char *, ...) {}
void navLogNote(const char *) {}
// The lid ring (navLidDiag.h, NAV_TRACE only; lid_diag_ring_test.py tests it).
enum NavLidDiagEvent { NavLidDiagClose, NavLidDiagBlack, NavLidDiagShut, NavLidDiagOpen };
static void navLidDiag(NavLidDiagEvent) {}
static std::vector<std::string> events;
static void note(const char *e) { events.push_back(e); }
static int eventAt(const char *e) { for (size_t i = 0; i < events.size(); ++i) if (events[i] == e) return (int)i; return -1; }
static int countOf(const char *e) { int n = 0; for (auto &x : events) n += x == e; return n; }
// The backlights are the power chip's control register, bits 2 (bottom) and 3
// (top), which only the ARM7 can write (SPI). libnds9's powerOn()/powerOff() -
// what v59e31's customSleep called - touch the ARM9's POWCNT alone and do
// nothing for these bits (system.o, disassembled): modelled exactly so.
enum { PM_CONTROL_REG = 0 };
static u8 pmicCtl = 0x0D;   // sound on, both backlights on
static u8 pmicBeforeLid = 0;
static bool backlightTopOn() { return pmicCtl & 8; }
static bool backlightBottomOn() { return pmicCtl & 4; }
void powerOff(int) {}
void powerOn(int) {}
// The ARM7 (arm7 main.c): its FIFO_USER_02 handler and the lid's backlight
// service, cut from the source; SPI reads and writes go to the register above.
enum { FIFO_USER_02 = 2 };
static int readPowerManagement(int reg) { return reg == PM_CONTROL_REG ? pmicCtl : 0; }
static void writePowerManagement(int reg, int v) { if (reg == PM_CONTROL_REG) { pmicCtl = (u8)v; note(v & 12 ? "power chip: backlights on" : "power chip: backlights off"); } }
static bool arm7Rebooted = false;
static int powerFor = 0; enum { POWER_FOR_GAME = 1, POWER_FOR_MENU = 2 };   // whose the POWER button is: nothing of the lid's
%%ARM7_LID%%
static void arm7MenuValue(u32 value) {
	switch (value) {
%%ARM7_CASES%%
		default: arm7Rebooted = true; break;   // ReturntoDSiMenu()
	}
}
static std::vector<u32> fifoToArm7;
void fifoSendValue32(int ch, u32 v) { if (ch == FIFO_USER_02) fifoToArm7.push_back(v); }
static void arm7VBlank() {   // the FIFO IRQ, then the main loop's once-a-vblank housekeeping
    for (u32 v : fifoToArm7) arm7MenuValue(v);
    fifoToArm7.clear();
    lidBacklightService();
}
void irqDisable(int) {}
void irqEnable(int) {}
// The lid and the pad. keysHeld() is what scanKeys() last saw.
static long lidOpensAt = -1;         // vblank the hinge opens
static unsigned padHeld = 0, keysSeen = 0, keysDownNow = 0;   // libnds: keysDown() is what went down since the last scanKeys()
static long lidSeenOpenAt = -1;      // the vblank a scan first found the hinge open
static long sleptVb = 0;             // refreshes this processor missed: its clock stands still with the console, the RTC's does not
static bool rigLid = false;   // the hinge (the rig's own name: navInput.cpp has a lidShut of its own)
void scanKeys() { if (rigLid && lidOpensAt >= 0 && (long)vblankCount >= lidOpensAt) { rigLid = false; lidSeenOpenAt = (long)vblankCount; }
                  const unsigned now = (rigLid ? KEY_LID : 0) | padHeld; keysDownNow = now & ~keysSeen;
                  keysSeen = now; REG_KEYINPUT = (u16)(~padHeld & 0x3FF); }
unsigned keysDown() { return keysDownNow; }
unsigned keysHeld() { return keysSeen; }
unsigned keysCurrent() { return (rigLid ? KEY_LID : 0) | padHeld; }
// navInput.cpp, as the VBlank handler and the lid run it: the real arbiter
// wiring, judge(), readPad(), navArbiterOwn() and the lid block; the raw read is
// the rig's pad, the catcher a recorder.
static int resyncs = 0;
struct CatcherRec { unsigned resync(unsigned) { ++resyncs; note("catcher resync"); return 0; } void answersBeside(unsigned, uint32_t) {} } catcher;
unsigned navKeyCatcherResync(bool) { ++resyncs; note("catcher resync"); return 0; }   // the OLD lid path (v59e31)
static NavArbiterWiring wiring;
static NavDpad dpad;
static volatile bool active = true;
// keysCurrent(): the pad now, the hinge included (the ARM7 relays it every 4 ms).
static unsigned sampleKeysForTrace() {
    const bool shut = rigLid && !(lidOpensAt >= 0 && (long)vblankCount >= lidOpensAt);
    return (shut ? (unsigned)KEY_LID : 0u) | padHeld;
}
// The volume level (the ARM7's poll, read as navInput.cpp reads it).
struct SysObj { unsigned raw = 20; unsigned volumeStatus() { return raw; } int volumeEndPresses() { return 0; } bool i2cBricked() { return false; } } sysObj;
SysObj &sys() { return sysObj; }
bool dsiFeatures() { return true; }
enum { FIFO_USER_04 = 4 };
static void fifoSetValue32Handler(int, void (*)(u32, void *), void *) {}
static u32 fifoGetValue32(int) { return 0; }
// navInput.cpp's console events, the real block: the volume level seen changing
// at VBlank, the arbiter deciding (no pill with the lid shut), the queue the HUD
// layer's VBlank step drains.
#include "navConsoleEvents.h"
%%NAV_CONSOLE%%
%%NAV_JUDGE%%
%%NAV_LID%%

// ---- the audio: maxmod's buffer and the speaker -----------------------------------
#define GAMESFX_ASSUMED_RAW_RATE 16000
#define GAMESFX_VBLANK_HALFCLKS 280095u
static u32 outRate = 0;
struct Stream { u32 sampling_rate = 32000; mm_word format = MM_STREAM_16BIT_MONO; mm_word buffer_length = 0x1000; };
struct SoundControl {
    FILE *stream_source = (FILE *)1; bool stream_is_playing = true; Stream stream;
    bool serviced = true;   // themeStreamReady: the VBlank handler runs mmStreamUpdate()
    u32 getStreamRate() { return stream.sampling_rate; }
    u32 getStreamBufferLength() { return stream.buffer_length; }
    bool streamIsPlaying() { return stream_is_playing; }
    void pauseStreamForLid(); bool streamLidSilent(); void resumeStreamFromLid();
    u32 streamLidResumeVblank(); u32 streamLidPauseDuration(); u64 streamLidHeldSamples(); bool streamLidHeard(); int streamLidState();
    u32 streamTimerN();
    void stopStream();   // the OLD lid path, for the negative controls only
    void beginStream() { stream_is_playing = true; note("beginStream"); }
};
static SoundControl sc;
SoundControl &snd() { return sc; }
u32 gameSfxLatencyVblanks(void);
u32 gameSfxSoundTimer(void);
// The speaker plays 280095/N samples a vblank, N being what the linked maxmod
// programs (calico rounds: N = (16756991 + rate/2) / rate - 524 at 32 kHz, 1047 at
// 16 kHz), and the manual stream's update asks for exactly what was played since.
static u32 rigRate = 32000;
static u32 rigN() { return (16756991u + rigRate / 2) / rigRate; }
static double PerVb = 280095.0 / 524.0;
static u32 perVbAcc = 0;
static int samplesThisVb() { perVbAcc += 280095u; const int n = (int)(perVbAcc / rigN()); perVbAcc %= rigN(); return n; }
// Everything handed to maxmod, checked as it goes (a night's sleep is ~10^9
// samples): the last RING kept for the speaker (4096 behind) and the pop check.
static const long RING = 16384;
static s16 ringV[RING]; static long ringM[RING], ringC[RING];
static long totalSamples = 0;
static long musicTaken = 0, clipTaken = 0;
static long heardIndex() { return totalSamples - 4096; }   // the speaker, 4096 behind
static long heardClip() { const long h = heardIndex(); return h >= 0 && h >= totalSamples - RING ? ringC[h % RING] : -1; }
static long heardMusic() { const long h = heardIndex(); return h >= 0 && h >= totalSamples - RING ? ringM[h % RING] : -1; }
static s16 musicS(long k) { return (s16)lround(9000.0 * sin(2 * M_PI * k * 220.0 / 32000.0)); }
static s16 clipS(long j) { return (s16)lround(9000.0 * sin(2 * M_PI * j * 330.0 / 32000.0 + 1.0)); }
// The checks, kept up as samples arrive.
static long nextMusic = -1; static bool musicOnceOk = true;   // every music sample once, in order
static int maxStep = 0; static s16 prevV = 0;                 // the largest step between two samples
static bool edgesQuiet = true; static int checkAfter = 0;     // no edge between mix and silence at full level
static s16 idealAt(long i) {   // what the mix would have played there: the clip at full gain, else the music
    const long c = ringC[i % RING], m = ringM[i % RING];
    return c >= 0 ? clipS(c) : m >= 0 ? musicS(m) : 0;
}
static bool quietAt(long j) { const int want = std::abs(idealAt(j)); return want <= 2000 || std::abs(ringV[j % RING]) * 4 <= want; }
static void hand(s16 v, long m, long c) {
    const long i = totalSamples++;
    ringV[i % RING] = v; ringM[i % RING] = m; ringC[i % RING] = c;
    if (i > 0) maxStep = std::max(maxStep, std::abs(v - prevV));
    prevV = v;
    if (m >= 0) { if (nextMusic >= 0 && m != nextMusic) musicOnceOk = false; nextMusic = m + 1; }
    if (checkAfter > 0) { if (!quietAt(i)) edgesQuiet = false; --checkAfter; }
    if (i > 0) {
        const bool here = m >= 0, before = ringM[(i - 1) % RING] >= 0;
        if (before && !here) for (long j = std::max(0L, i - 8); j < i; ++j) if (!quietAt(j)) edgesQuiet = false;   // a stop
        if (!before && here) { if (!quietAt(i)) edgesQuiet = false; checkAfter = 7; }                              // a start
    }
}
static long clipFilled = 0;
static bool clipOn = false;
static void clipTopUp() {
    if (!clipOn) return;
    for (;;) {
        s32 next = gamesfx_fill_ptr + 1; if (next >= GAMESFX_BUF_LENGTH) next = 0;
        if (next == gamesfx_play_ptr) break;
        gamesfx_buf[gamesfx_fill_ptr] = clipS(clipFilled++);
        gamesfx_fill_ptr = next;
    }
}
static void mixerVBlank() {
    const int len = samplesThisVb();
    if (!sc.stream_is_playing || !sc.serviced) {
        // A stopped stream is a stopped channel: the speaker falls silent at once.
        for (int i = 0; i < len; ++i) hand(0, -1, -1);
        return;
    }
    s16 buf[1200];
    const s32 m0 = streaming_buf_ptr; const u32 c0 = gamesfx_stat_consumed;
    on_stream_request(len, buf, MM_STREAM_16BIT_MONO);
    const long mUsed = (streaming_buf_ptr - m0 + STREAMING_BUF_LENGTH) % STREAMING_BUF_LENGTH;
    const long cUsed = (long)(gamesfx_stat_consumed - c0);
    for (int i = 0; i < len; ++i) hand(buf[i], i < mUsed ? musicTaken + i : -1, i < cUsed ? clipTaken + i : -1);
    musicTaken += mUsed; clipTaken += cUsed;
    clipTopUp();
}

// ---- the preview (gamePreview.cpp's own state) --------------------------------------
namespace {
%%PREVIEW_ENUM%%
State state = StOff;
bool launchFrozen = false, exitActive = false, introStarted = false;
u32 introStartVb = 0, introLastVb = 0, exitStartVb = 0, exitLastVb = 0, statLogVb = 0, lastVblank = 0;
u32 videoStartVb = 0, videoLastWrapVb = 0;
volatile bool videoWrapLatched = false; volatile u32 videoWrapVb = 0;
int videoCurFrame = 0, videoFps = 12, videoFrameCount = 240;
%%PREVIEW_VARS%%
}
static bool clipSettling = false, previewReleased = false, clipUnloaded = false;
bool gameSfxAudible() { return clipOn && gamesfx_first_mix_vblank; }
u32 gameSfxStartVblank() { return gamesfx_first_mix_vblank; }
void gamePreviewTick(void);
%%PREVIEW_LID%%
static u32 introAge = 0, exitAge = 0;
struct TickRec { u32 vb; int frame; u32 introAge, exitAge; u32 clock; };
static std::vector<TickRec> ticks;   // every preview tick that ran past the lid gate
void gamePreviewTick(void) {
    if (launchFrozen) return;
    %%PREVIEW_GATE%%
    lastTickVb = vblankCount;
    clipSettling = clipOn && !gamesfx_first_mix_vblank;   // gameSfxSettling(): found, not yet heard
    if (state == StVideoPlay) {
        if (videoStartVb == 0) {
            if (gameSfxAudible()) { videoStartVb = gameSfxStartVblank() + gameSfxLatencyVblanks(); videoClockIsClip = true; }
            else if (!clipSettling) { videoStartVb = vblankCount; videoClockIsClip = false; }
            else return;
        }
        if (vblankCount < videoStartVb) return;
        const u32 elapsed = vblankCount - videoStartVb;
        const u32 wantSeq = (elapsed * (u32)videoFps) / 60;
        videoCurFrame = (int)(wantSeq % (u32)videoFrameCount);
    } else if (state == StIntro && introStarted) {
        introAge = vblankCount - introStartVb;
    }
    if (exitActive) exitAge = vblankCount - exitStartVb;
    ticks.push_back({vblankCount, videoCurFrame, introAge, exitAge, videoStartVb ? vblankCount - videoStartVb : 0});
}
bool gamePreviewOwnsTopScreen() { return state != StOff || exitActive; }
bool gameCoverActive() { return false; }
// The OLD lid path's release, for the negative controls: what stopStream() did.
void gamePreviewRelease(bool = false) { previewReleased = true; state = StOff; videoStartVb = 0; videoCurFrame = 0; }
void gameSfxUnload() { clipUnloaded = true; clipOn = false; resetGameSfxMixer(); }
void SoundControl::stopStream() { if (!stream_source || !stream_is_playing) return;
                                  gamePreviewRelease(); gameSfxUnload(); stream_is_playing = false; note("stopStream"); }

// ---- the top screen's HUD and status bar -------------------------------------------
namespace {
NavReveal::Motion volumeReveal;             // macro mode's bar indicator (lidHudBlack/Wake)
NavReveal::VisibilityPolicy volumePolicy;
bool volumePolicySeeded = true;
}
// The HUD layer, the real one (hud_layer_host.py): the pills' places, holds and
// the lid rules are its core's; the rig reads the display off its OAM.
#define HUD_LAYER_HOST_HAS_CRITICAL 1
%%LAYER%%
// What ThemeTextures.cpp hands the layer: a picture is always ready here, and the
// menu's bar lands at the next VBlank (no restore to wait for in this rig).
static bool barTold = true; static volatile uint8_t barLandRequest = 0;
int hudStatusVBlank() { int r = 0; if (barLandRequest) { barLandRequest = 0; r |= HudHookLand; } return r; }
bool hudVolumeVBlank() { return true; }
static bool pillVisible = false, volHudOnScreen = false, statusPieceShown = false;   // what the display shows
static long rtcSeconds() { return ((long)vblankCount + sleptVb) / 60; }   // the RTC: runs through the sleep
static long barPending = -1, barShown = -1;                  // the status bar's clock, composed / on screen
static bool photoLoaded = false; static int backdropResets = 0;
int PAGENUM = 0, file_count = 3; bool boxArtLoaded = true, showLshoulder = false, showRshoulder = false;
struct ThemeTextures {
    void lidHudBlack(); void lidHudWake();
    void drawVolumeHudBg() {}
    int getVolumeLevel() { return 3; }
    void prepareStatusBar(bool overPreview, bool forRestore = false) {
        // What the HUD core is told, by the real lines (ThemeTextures.cpp). The bar,
        // baked with the clock, goes out at the next vblank.
%%BAR_CORE%%
        if (!inBar) return;
        barPending = rtcSeconds();
    }
    void drawBatteryImageCached() { note("battery"); }
    void resetGameCaseBackdrop() { ++backdropResets; }
    void drawShoulders(bool, bool) {}
    static bool photoWindowShowsPhoto() { return true; }
} texObj;
ThemeTextures &tex() { return texObj; }
bool loadPhotoList() { photoLoaded = true; note("photo"); return true; }
void drawCurrentTime() { note("clock"); }
void drawCurrentDate() {}
%%HUD_LID%%
// drawVolumeHud()'s part that talks to the core (transcribed): the level noted
// quietly whenever the layer (re)starts. Its picture is the layer's business.
static unsigned volGeneration = ~0u;
static void volumeHudTick() {
    if (ms().macroMode) return;
    const int raw = (int)sys().volumeStatus();
    if (raw < 0 || raw > 31) return;
    if (volGeneration != hudLayerGeneration()) { volGeneration = hudLayerGeneration(); HudEvent e; %%VOL_SEED%% hudLayerPost(e); }
}

// ---- the VBlank handler ----------------------------------------------------------------
bool gamePreviewOwnsTopScreen();
void SetBrightness(u8 screen, s8 bright);
// What each vblank put on the screens: the page's brightness, the backlights,
// the HUD's transients and the status bar's clock against the RTC.
struct VbRec { u32 vb; int sub, main;   // brightness LEVEL (0 = lit), mode bits dropped
                int subMode, mainMode;   // the mode bits: 1 = toward white, 2 = toward black
                bool topLight, bottomLight, pill, statusPiece; long bar, clock; bool previewOwns; };
static std::vector<VbRec> recs;
static long actAt = -1; static void (*act)() = nullptr;   // something that happens at a given vblank (in the dark, say)
static void vblank() {
    ++vblankCount;
    if (act && (long)vblankCount == actAt) act();
    { const unsigned raw = sampleKeysForTrace(); const unsigned keys = judge(raw, takeConsoleEvents());   // navInputVBlank
      postConsoleEvents(raw);
      if (active) dpad.sample(keys, vblankCount); }
    if (barPending >= 0) { barShown = barPending; barPending = -1; }                      // flushBgSubCommit
    hudLayerVBlank();                                                                     // the HUD layer's step
    pillVisible = volHudOnScreen = hostSprite(NAV_SPRITE_VOLUME_OAM).shown;
    statusPieceShown = hostSprite(NAV_SPRITE_STATUS_OAM).shown;
    mixerVBlank();                                                                        // themeAudioVBlank
%%FADE%%
    arm7VBlank();
    recs.push_back({vblankCount, REG_MASTER_BRIGHT_SUB & 31, REG_MASTER_BRIGHT & 31,
                    (REG_MASTER_BRIGHT_SUB >> 14) & 3, (REG_MASTER_BRIGHT >> 14) & 3, backlightTopOn(), backlightBottomOn(),
                    pillVisible, statusPieceShown, barShown, rtcSeconds(), gamePreviewOwnsTopScreen()});
}
void swiWaitForVBlank() { vblank(); }
%%SETB%%
%%FADED%%
%%CLEAR%%
void gamePreviewLidClose(); void gamePreviewLidService(bool); void gamePreviewLidBlack(); void gamePreviewLidOpen();
%%MAIN_STATICS%%
// The console's real sleep (common/lidSleep.h; its two halves are lid_sleep_test.py's), three ways:
// 0 it stays awake with the lid shut (LID_SLEEP=0, or it may not), 1 it stops, 2 it is refused with the screens already off.
#define ARM9
#include "common/lidSleep.h"
#undef ARM9
static int realSleep = %%REAL_SLEEP%%, stopsMade = 0;
static bool lightBeforePage = false;
bool isDSiMode() { return true; }
bool sdFound() { return true; }
void checkSdEject() { note("card page"); }
static void radioLetGo_() { note("radio let go"); }   // in place of the empty place in common/navHooks.h
#define navHookLidShut radioLetGo_
static void navLidDiagSleep(bool, unsigned, unsigned, const char *, bool) {}
const char *lidSleepWhyText(unsigned) { return ""; }
void lidSleepNote(const LidSleep *) { note("sleep note"); }
void lidSleepLights() {
    if (recs.empty() || recs.back().main > 24) lightBeforePage = true;   // the page is on the screens before their light is
    pmicCtl = pmicBeforeLid;
}
bool lidSleepTry(int setting, LidSleep *sleep) {
    if (!realSleep || !setting || sleep->why) return false;   // (a refusal of this kind is not asked again)
    vblank(); vblank();             // the question, the answer, the screens off
    if (realSleep == 2) { for (int i = 0; i < 6; ++i) vblank(); sleep->why = LidSleepWhyLight; return false; }
    pmicCtl &= (u8)~0x0D;           // lights and amplifier
    const long opens = std::max(lidOpensAt, (long)vblankCount);
    while (act && actAt >= 0 && actAt <= opens) { void (*f)() = act; act = nullptr; f(); }   // what happens to a shut console meanwhile
    sleep->stops = opens > (long)vblankCount; stopsMade += sleep->stops;
    sleptVb += opens - (long)vblankCount; lidOpensAt = (long)vblankCount; rigLid = false;
    for (int i = 0; i < 6; ++i) vblank();   // open for a tenth of a second, all still dark
    lidSeenOpenAt = (long)vblankCount;
    sleep->slept = true;
    return true;
}
%%CUSTOM_SLEEP%%

// ---- one frame of the browse loop: bgOperations() and the preview's tick ---------------
static std::vector<int> frameAt; static std::vector<long> vbOfFrame;
// gameCaseTick()'s clock (gameCase.cpp): the halo's pulse and the aligning card's bob.
namespace caseModel { u32 lastVb = 0, caseClock = 0; void tick() { if (lastVb == vblankCount) return; %%CASE_CLOCK%% } }
static bool browseLoop = true;   // the browse loop owns this frame (a dialog's loop does not release the preview)
static void frame() {
    // The browse loop's pass (fileBrowse.cpp): it reads the pad, masks what is
    // not its to read, and a key still in `held` breaks out to the release
    // (releasePresentation(): the preview and the clip go) - so a lid read as
    // a key let go of the preview before bgOperations() could hold it.
    scanKeys();
    if (browseLoop) {
        unsigned pressed = keysDown(), held = pressed;
%%BROWSE_LID_MASK%%
        (void)pressed;
        if (held) { gamePreviewRelease(true); gameSfxUnload(); }
    }
    if (navInputLidClosed() && ms().sleepMode) {
		customSleep();
	}
%%BG_BAR%%
    volumeHudTick();
    caseModel::tick();
    gamePreviewTick();
    frameAt.push_back(videoCurFrame); vbOfFrame.push_back(vblankCount);
    vblank();
}
%%SOUND_LID%%
%%LATENCY%%

// ---- set-ups -----------------------------------------------------------------------------
static void resetAll() {
    totalSamples = 0; musicTaken = clipTaken = 0; events.clear(); perVbAcc = 0;
    nextMusic = -1; musicOnceOk = true; maxStep = 0; prevV = 0; edgesQuiet = true; checkAfter = 0;
    recs.clear(); ticks.clear(); introAge = exitAge = 0;
    frameAt.clear(); vbOfFrame.clear();
    if (!play_stream_buf) alloc_streaming_buf();
    resetStreamSettings();
    for (int k = 0; k < STREAMING_BUF_LENGTH; ++k) { play_stream_buf[k] = musicS(k); fill_stream_buf[k] = 0; }
    static s16 ring[GAMESFX_BUF_LENGTH]; gamesfx_buf = ring;
    resetGameSfxMixer(); clipOn = false; clipFilled = 0; clipSettling = false;
    sc = SoundControl{}; sc.stream.sampling_rate = rigRate; PerVb = 280095.0 / rigN();
    state = StOff; launchFrozen = exitActive = introStarted = false; videoStartVb = 0; videoCurFrame = 0;
    lidHeld = lidFrozen = lidWoken = lidAudioSynced = false; lastTickVb = 0; videoClockIsClip = false;
    previewReleased = clipUnloaded = false;
    volumeReveal = {}; volumePolicy = {}; sysObj.raw = 20; volumePolicy.previous = 21; volumePolicy.previousGesture = 20;
    volHudOnScreen = pillVisible = statusPieceShown = false;
    barTold = true; barLandRequest = 0; volGeneration = ~0u;
    fadeType = true; screenBrightness = 0; fadeSleep = false; fadeSpeed = true; controlTopBright = controlBottomBright = true;
    REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
    lightBeforePage = false; sleptVb = 0;
    rigLid = false; lidOpensAt = -1; padHeld = 0; keysSeen = keysDownNow = 0; browseLoop = true; active = true; dpad.reset(0, vblankCount);
    scanKeys(); navArbiterOwn(NavArb::CtxBrowse);
    photoLoaded = false; backdropResets = 0; barPending = barShown = -1;
    pmicCtl = 0x0D; fifoToArm7.clear(); arm7Rebooted = false; lidBacklightRequest = 0; lidBacklightsOff = false; lidBacklightsSaved = 0;
    act = nullptr; actAt = -1; caseModel::lastVb = vblankCount; caseModel::caseClock = 0;
    settingsObj = Settings{};
    lastVolume = -1; consoleHead = consoleCount = 0; navConsoleEventsEnable(true);
    hudLayerInit(); hudLayerPending(HudPendVolume);   // videoSetup(); the volume pill's resting picture
    scanKeys();
}
static void startClip() { clipOn = true; clipTopUp(); gamesfx_gain_fp = gamesfx_gain_target = 256 << GAMESFX_GAIN_FP; gamesfx_gain_step = 1; }
static void playVideo() { state = StVideoPlay; videoStartVb = 0; }
static void run(int frames) { for (int i = 0; i < frames; ++i) frame(); }
// Close the lid now; it opens `shutFor` vblanks later (the hinge, not the menu).
static u32 closedAt = 0;
// The hinge shuts now; the next frame's scan sees it. It opens `shutFor` vblanks later.
static void lid(long shutFor) { rigLid = true; closedAt = vblankCount; lidOpensAt = (long)vblankCount + shutFor; lidSeenOpenAt = -1; pmicBeforeLid = pmicCtl; }
// The records from the vblank the lid opened on.
static size_t recAt(long vb) { for (size_t i = 0; i < recs.size(); ++i) if ((long)recs[i].vb >= vb) return i; return recs.size(); }
'''


# customSleep() as integration/v59e31 had it (9593f85dd): the "before" of every lid
# test's control. Kept here as text so the tests need no git history.
OLD_CUSTOM_SLEEP = r'''void customSleep() {
	bool topControlBak = controlTopBright;
	bool botControlBak = controlBottomBright;
	controlTopBright = true;
	controlBottomBright = true;

	snd().stopStream();
	fadeSleep = true;
	fadeType = false;
	while (!screenFadedOut()) {
		swiWaitForVBlank();
	}
	if (!ms().macroMode) {
		powerOff(PM_BACKLIGHT_TOP);
	}
	powerOff(PM_BACKLIGHT_BOTTOM);
	irqDisable(IRQ_VBLANK & IRQ_VCOUNT);
	while (keysHeld() & KEY_LID) {
		scanKeys();
		swiWaitForVBlank();
	}
	irqEnable(IRQ_VBLANK & IRQ_VCOUNT);
	// V57k. This loop scans the pad itself, and the VBlank handler keeps running
	// throughout (the irqDisable above is a long-standing upstream no-op:
	// IRQ_VBLANK & IRQ_VCOUNT is BIT(0) & BIT(2), which is 0). Without this, an A
	// or B pressed with the lid shut would be banked and acted on the instant the
	// lid opened. A press nobody could see does nothing.
	navKeyCatcherResync();
	// The composed page survived sleep. Publish full brightness on the next
	// VBlank, before backlights, photo I/O or reopening the audio stream.
	// ClearBrightness also sets fadeType, so the ISR cannot fade it out again.
	fadeSleep = false;
	ClearBrightness();
	if (!ms().macroMode) {
		powerOn(PM_BACKLIGHT_TOP);
	}
	powerOn(PM_BACKLIGHT_BOTTOM);
	// A new photo only where the photo is what the screen shows. Over an
	// object, a game case or the stage's own backdrop it painted "No photo."
	// (or the user's photo) across them right after the page lit up, and they
	// do not repaint on their own: the placeholder stays hidden while a 3D
	// object is shown (the owner, 2026-09-18).
	if (!ms().macroMode && ms().showPhoto && tc().renderPhoto() && tex().photoWindowShowsPhoto()) {
		srand(time(NULL));
		if (loadPhotoList()) {
			extern bool boxArtLoaded;
			extern bool showLshoulder;
			extern bool showRshoulder;
			extern int file_count;

			boxArtLoaded = false;
			showLshoulder = (PAGENUM != 0);
			showRshoulder = (file_count > 40 + PAGENUM * 40);
			if (ms().theme != TWLSettings::EThemeHBL) {
				tex().drawShoulders(showLshoulder, showRshoulder);
			}
		}
	}
	snd().beginStream();
    // stopStream releases the title preview and audio. Tell the browser to
    // restart its selected entry even though the cursor has not moved.
    ++wakeGeneration;
    tex().resetGameCaseBackdrop();
    if (navTrace()) navTraceState("menu.wake", REG_MASTER_BRIGHT, REG_MASTER_BRIGHT_SUB);
	controlTopBright = topControlBak;
	controlBottomBright = botControlBak;
}'''


def rig_source(mut=None, old_sleep=False, real_sleep=0):
    p = rig_parts(mut)
    if old_sleep:
        p['custom_sleep'] = OLD_CUSTOM_SLEEP
    cpp = RIG
    for key, val in (('REAL_SLEEP', str(real_sleep)), ('ARM7_LID', p['arm7_lid']), ('ARM7_CASES', p['arm7_cases']), ('CASE_CLOCK', p['case_clock']), ('BROWSE_LID_MASK', p['browse_lid_mask']), ('NAV_JUDGE', p['nav_judge']), ('NAV_LID', p['nav_lid']), ('PREVIEW_ENUM', p['preview_enum']),
                     ('PREVIEW_VARS', p['preview_vars']), ('PREVIEW_LID', p['preview_lid']),
                     ('PREVIEW_GATE', p['preview_gate']), ('HUD_LID', p['hud_lid']), ('VOL_SEED', p['vol_seed']),
                     ('BAR_CORE', p['bar_core']), ('NAV_CONSOLE', p['nav_console']), ('LAYER', hud_layer_host.layer_source()),
                     ('FADE', p['fade']), ('SETB', p['setb']), ('FADED', p['faded']), ('CLEAR', p['clear']),
                     ('MAIN_STATICS', p['main_statics']), ('CUSTOM_SLEEP', p['custom_sleep']),
                     ('BG_BAR', p['bg_bar']), ('SOUND_LID', p['sound_lid']), ('LATENCY', p['latency'])):
        cpp = cpp.replace('%%' + key + '%%', val)
    assert '%%' not in cpp, 'unfilled rig slot'
    return cpp, [p['stream_c']]


def run_rig(scenarios, mut=None, label='lid-rig', old_sleep=False, runs=((),), real_sleep=0):
    cpp, c = rig_source(mut, old_sleep, real_sleep)
    return build_and_run(cpp + '\n' + scenarios, c, label=label, runs=runs)
