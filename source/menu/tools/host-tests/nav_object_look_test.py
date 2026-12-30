#!/usr/bin/env python3
"""The POWER-tap look ("huh?") is one motion that every top-screen object
performs, comes exactly back to rest, and never fights a transition.

The owner picked it on 2026-09-22 over an overlay window ("option two was much
better ... it adds charm, personality"). This drives the REAL NavObject::State,
paint() and Look (navObjectMotion.h + navObjectLook.h, included, not modelled)
and checks:

  every kind   a tap on a folder (with and without papers), the Back arrow and
               an app plaque at rest is taken; the folder and plaque turn toward
               the POWER button (their pixels change and their yaw reaches
               Look::Yaw) and perk up; Back - pre-rendered - leans by placement
               (placeX reaches -BackLeanPx) and its picture key never changes
  rest         after the hold, the look's own springs are exactly zero and the
               object is bit-for-bit the object that was never tapped: every
               pose field equal, the paint key equal, the painted pixels equal
               (the papers, which the look carries, come exactly to rest too)
  hammering    six taps 150 ms apart and one more after a pause never restart:
               no tick moves the yaw more than the spring's own largest step,
               every tap re-arms the hold, each one twitches the other way, and
               it still comes exactly to rest
  busy         a tap during an arrival, an Enter, a Back crouch or hop, or a
               leave is refused, and the transition plays out bit-for-bit as if
               there had been no tap
  interrupted  an object that stops being at rest mid-look (the player moves
               on) drops the hold at once; its yaw never jumps and the look is
               idle before the object is gone
  quiet        quietFor() is false while a look moves, so the menu's card
               writes never land inside it
  the case     gameCase.cpp's closed case and the piece held in Details use the
               same Look (source guard: one Look, ticked once a frame, gated on
               launch/quick launch/hands/interior, added to the closed pose and
               composed into the held piece's pose, never to the tray)
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace NavObject;
static uint8_t icons[3][512], art[512]; static uint16_t pals[3][16], artPal[16];
static int hsin(int a) { return int(std::lround(std::sin((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static const Trig trig{hsin, hcos};
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

static Source sourceFor(Kind k) { Source s; s.childCount = 0; if (k != Kind::Back) { s.icon = art; s.iconPalette = artPal; } return s; }
static void attach(State &st, int n) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = n; smp.empty = n == 0; smp.unknown = false;
    for (int i = 0; i < n; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    bool done = false;
    for (Slot *slot : {&st.staging(), &st.current()}) if (!done && slot->kind == Kind::Folder) done = st.attachChildren(slot->id, slot->generation, smp);
}
static void arrive(State &st, Kind k, uint32_t id, int papers) {
    st.select(k, id, sourceFor(k), false);
    if (k == Kind::Folder) attach(st, papers);
    for (int t = 0; t < 400; ++t) st.tick(1);
}
static std::vector<uint16_t> px(GameCaseRaster::Pixels), px2(GameCaseRaster::Pixels);
static std::vector<uint8_t> al(GameCaseRaster::Pixels), al2(GameCaseRaster::Pixels);
static Batch batch;
static void render(const State &st, std::vector<uint16_t> &p, std::vector<uint8_t> &a) {
    std::fill(p.begin(), p.end(), 0); std::fill(a.begin(), a.end(), 0);
    paint(st, batch, trig, p.data(), a.data(), Rect{0, 0, Width, Height});
}
static bool samePose(const State &a, const State &b) {
    return a.presence == b.presence && a.presenceVel == b.presenceVel && a.flap == b.flap && a.flapVel == b.flapVel
        && a.travel == b.travel && a.travelVel == b.travelVel && a.turn == b.turn && a.turnVel == b.turnVel
        && a.nod == b.nod && a.nodVel == b.nodVel && a.antic == b.antic && a.react == b.react && a.land == b.land
        && a.life == b.life && a.leaving == b.leaving && a.crouch == b.crouch && a.hop == b.hop
        && a.current().kind == b.current().kind && a.current().id == b.current().id;
}
static bool papersStill(const State &st) {
    const Slot &o = st.current();
    for (int i = 0; i < Source::MaxChildren; ++i)
        if (o.sheetLiftVel[i] || o.sheetSpinVel[i] || o.sheetShiftVel[i] || o.sheetSpin[i] || o.sheetShift[i]) return false;
    return o.hopClock == 0;
}
static const char *kindName(Kind k) { return k == Kind::Folder ? "folder" : k == Kind::Back ? "Back" : "app"; }

// One kind, one scenario: tap at rest, compare against the untapped twin.
static void everyKind(Kind k, int papers) {
    State a, b; arrive(a, k, 7, papers); arrive(b, k, 7, papers);
    char name[32]; std::snprintf(name, sizeof name, "%s%s", kindName(k), k == Kind::Folder ? (papers ? " with papers" : " (empty)") : "");
    CHECK(a.lookCanAct(), "%s at rest is not allowed to look", name);
    const uint32_t keyBefore = a.paintKey();
    const bool took = a.look.press(a.lookCanAct(), Look::HoldTicks);
    CHECK(took, "%s refused a tap at rest", name);
    int minYaw = 0, minPerk = 0, minPlaceX = 0; bool pixelsMoved = false, keyMoved = false;
    for (int t = 0; t < 140; ++t) {
        a.tick(1); b.tick(1);
        minYaw = std::min(minYaw, a.look.yaw); minPerk = std::min(minPerk, a.look.perk); minPlaceX = std::min(minPlaceX, a.look.placeX());
        if (a.paintKey() != b.paintKey()) keyMoved = true;
        if (t == 12 && k != Kind::Back) {
            render(a, px, al); render(b, px2, al2);
            pixelsMoved = px != px2 || al != al2;
            // The look's yaw must enter the pose exactly as the family's own turn
            // does: moving it into `turn` must paint the identical picture.
            State c = a; c.turn += c.look.yaw; c.look.yaw = 0;
            static std::vector<uint16_t> px3(GameCaseRaster::Pixels); static std::vector<uint8_t> al3(GameCaseRaster::Pixels);
            render(c, px3, al3);
            CHECK(px == px3 && al == al3, "%s: the look's yaw does not turn the object the way `turn` does", name);
            CHECK(a.look.yaw < -600, "%s: 12 ticks in, the look has barely turned (%d)", name, a.look.yaw);
        }
    }
    CHECK(minYaw <= Look::Yaw + 12, "%s: the look never reached its yaw (%d, want %d)", name, minYaw, Look::Yaw);
    CHECK(minPerk <= -300, "%s: no perk (%d)", name, minPerk);
    if (k == Kind::Back) {
        CHECK(minPlaceX == -Look::BackLeanPx, "Back: the lean by placement reached %d, want %d", minPlaceX, -Look::BackLeanPx);
        CHECK(!keyMoved, "Back: the look changed its picture key (it must be re-placed, never re-rendered)");
    } else {
        CHECK(pixelsMoved, "%s: the look did not change a single painted pixel", name);
        CHECK(keyMoved, "%s: the look never changed the paint key (the picture would not be repainted)", name);
    }
    // Rest: the look is idle, the object is its untapped twin, bit for bit.
    CHECK(a.look.idle(), "%s: the look is not idle 140 ticks after one tap (yaw %d perk %d hold %d)", name, a.look.yaw, a.look.perk, a.look.hold);
    CHECK(samePose(a, b), "%s: the object did not come back to exactly its untapped pose", name);
    if (k == Kind::Folder && papers) {
        // The papers felt the look through the carry; they must be still again.
        // (Their idle hop timer may run a few ticks later than the twin's: the
        // disturbed papers were not "down". Compare on a tick both are still.)
        int t = 0; while (t < 600 && !(papersStill(a) && papersStill(b) && a.current().hopWait == b.current().hopWait)) { a.tick(1); b.tick(1); ++t; }
        CHECK(papersStill(a), "folder with papers: the papers never came to rest after the look");
    }
    if (samePose(a, b) && (k != Kind::Folder || !papers || (papersStill(a) && papersStill(b)))) {
        render(a, px, al); render(b, px2, al2);
        CHECK(px == px2 && al == al2, "%s: at rest after the look the painted picture differs from the untapped twin", name);
        if (k != Kind::Folder || !papers) CHECK(a.paintKey() == b.paintKey(), "%s: at rest the paint key differs from the untapped twin", name);
    }
    (void)keyBefore;
}

// Hammering: six taps 9 ticks apart, a pause, one more.
static void hammering(Kind k) {
    State a; arrive(a, k, 9, k == Kind::Folder ? 3 : 0);
    const int taps[] = {0, 9, 18, 27, 36, 45, 120};
    int tapIdx = 0, maxStep = 0, prevYaw = 0, lastSign = 0, signFlips = 0, refused = 0;
    for (int t = 0; t < 300; ++t) {
        if (tapIdx < 7 && t == taps[tapIdx]) {
            if (!a.look.press(a.lookCanAct(), Look::HoldTicks)) ++refused;
            if (tapIdx > 0 && tapIdx < 6) { if (lastSign && a.look.twitchSign != lastSign) ++signFlips; lastSign = a.look.twitchSign; }
            ++tapIdx;
        }
        a.tick(1);
        maxStep = std::max(maxStep, std::abs(a.look.yaw - prevYaw)); prevYaw = a.look.yaw;
        if (t == 45 + Look::HoldTicks - 2) CHECK(a.look.looking(), "%s: the hold did not re-arm with the last tap of the burst", kindName(k));
    }
    CHECK(refused == 0, "%s: %d taps of the burst were refused at rest", kindName(k), refused);
    CHECK(signFlips >= 4, "%s: the twitches did not alternate (flips %d)", kindName(k), signFlips);
    // The spring's largest single step from rest to Yaw + twitch is about a
    // fifth of the gap plus momentum; a restart would be a jump of the whole gap.
    CHECK(maxStep <= 520, "%s: the yaw jumped %d in one tick (a restart)", kindName(k), maxStep);
    CHECK(a.look.idle(), "%s: not at rest after the hammering and the pause", kindName(k));
}

// Busy: a tap during a transition is refused and changes nothing.
static void busy() {
    struct Case { const char *name; int papers; int kind; };
    for (int scenario = 0; scenario < 5; ++scenario) {
        State a, b;
        a.select(Kind::Folder, 3, sourceFor(Kind::Folder), false); attach(a, 3);
        b.select(Kind::Folder, 3, sourceFor(Kind::Folder), false); attach(b, 3);
        const char *name = "";
        int tapAt = 0;
        if (scenario == 0) { name = "arrival"; tapAt = 4; }
        else {
            for (int t = 0; t < 400; ++t) { a.tick(1); b.tick(1); }
            if (scenario == 1) { name = "Enter"; a.commit(Action::Enter, 3); b.commit(Action::Enter, 3); tapAt = 3; }
            if (scenario == 2) { name = "Back crouch"; a.commit(Action::Back, 0); b.commit(Action::Back, 0); tapAt = 2; }
            if (scenario == 3) { name = "leave"; a.release(); b.release(); tapAt = 2; }
            if (scenario == 4) { name = "Back hop"; a.commit(Action::Back, 0); b.commit(Action::Back, 0); tapAt = 30; }
        }
        bool refused = true, twin = true;
        for (int t = 0; t < 120; ++t) {
            if (scenario == 4 && t == 20) { a.select(Kind::Folder, 4, sourceFor(Kind::Folder), false); b.select(Kind::Folder, 4, sourceFor(Kind::Folder), false); }
            if (t == tapAt) { if (a.look.press(a.lookCanAct(), Look::HoldTicks)) refused = false; }
            a.tick(1); b.tick(1);
            if (!samePose(a, b) || a.paintKey() != b.paintKey()) twin = false;
        }
        CHECK(refused, "a tap during the %s was taken (the object must be left alone)", name);
        CHECK(twin, "a tap during the %s changed the transition", name);
    }
}

// Interrupted: the player moves on mid-look.
static void interrupted() {
    State a; arrive(a, Kind::Folder, 5, 3);
    a.look.press(a.lookCanAct(), Look::HoldTicks);
    int prev = 0, maxStep = 0, goneAt = -1, idleAt = -1;
    for (int t = 0; t < 200; ++t) {
        if (t == 10) a.select(Kind::Folder, 6, sourceFor(Kind::Folder), false);   // the next item
        a.tick(1);
        if (t >= 10) maxStep = std::max(maxStep, std::abs(a.look.yaw - prev));
        prev = a.look.yaw;
        if (t > 10 && a.look.hold) CHECK(false, "the hold survived the object stopping being at rest");
        if (idleAt < 0 && a.look.idle()) idleAt = t;
        if (goneAt < 0 && a.current().id == 6) goneAt = t;
    }
    CHECK(maxStep <= 520, "the look jumped %d when the object stopped being at rest", maxStep);
    CHECK(idleAt >= 0 && (goneAt < 0 || idleAt <= goneAt), "the look was still moving when the next object took the stage (idle %d, swap %d)", idleAt, goneAt);
}

// Lid black mid-look: release() drops the hold at once, nothing jumps, and it
// comes exactly to rest (the wake frame is the frame that went dark).
static void lidBlack() {
    State a; arrive(a, Kind::Folder, 5, 3);
    a.look.press(a.lookCanAct(), Look::FirstHoldTicks);
    for (int t = 0; t < 8; ++t) a.tick(1);
    const int yawAtBlack = a.look.yaw, perkAtBlack = a.look.perk;
    a.look.release();
    CHECK(a.look.hold == 0 && a.look.twitch == 0, "release() kept the hold (%d) or the twitch (%d)", a.look.hold, a.look.twitch);
    CHECK(a.look.yaw == yawAtBlack && a.look.perk == perkAtBlack, "release() moved the pose (yaw %d->%d)", yawAtBlack, a.look.yaw);
    int prev = a.look.yaw, maxStep = 0, idleAt = -1;
    for (int t = 0; t < 200; ++t) {
        a.tick(1);
        maxStep = std::max(maxStep, std::abs(a.look.yaw - prev)); prev = a.look.yaw;
        if (a.look.hold) CHECK(false, "the hold came back after release()");
        if (idleAt < 0 && a.look.idle()) idleAt = t;
    }
    CHECK(maxStep <= 520, "the look jumped %d after release()", maxStep);
    CHECK(idleAt >= 0 && idleAt < Look::FirstHoldTicks, "after release() the look was not idle before its hold would have ended (%d)", idleAt);
}

static void quiet() {
    State a; arrive(a, Kind::App, 2, 0);
    CHECK(a.quietFor(30), "an app at rest is not quiet");
    a.look.press(a.lookCanAct(), Look::HoldTicks);
    int loud = 0; for (int t = 0; t < 20; ++t) { a.tick(1); if (!a.quietFor(30)) ++loud; }
    CHECK(loud == 20, "quietFor() said quiet during a look (%d of 20 ticks loud)", loud);
}

int main() {
    for (int i = 0; i < 512; ++i) { art[i] = uint8_t(i * 37 + 11); for (int j = 0; j < 3; ++j) icons[j][i] = uint8_t(i * (13 + j * 7) + j); }
    for (int i = 0; i < 16; ++i) { artPal[i] = uint16_t(0x8000 | (i * 2) | (i << 5) | ((31 - i) << 10)); for (int j = 0; j < 3; ++j) pals[j][i] = uint16_t(0x8000 | ((i + j * 5) & 31) | ((i * 3 & 31) << 5)); }
    std::printf("every kind\n");
    everyKind(Kind::Folder, 0); everyKind(Kind::Folder, 3); everyKind(Kind::Back, 0); everyKind(Kind::App, 0);
    std::printf("hammering\n");
    hammering(Kind::Folder); hammering(Kind::Back); hammering(Kind::App);
    std::printf("busy\n"); busy();
    std::printf("interrupted\n"); interrupted();
    std::printf("quiet\n"); quiet();
    std::printf("lid black\n"); lidBlack();
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""


def case_guard():
    """gameCase.cpp cannot be built on the host (libnds); check its wiring."""
    src = (ARM9 / "source" / "gameCase.cpp").read_text()
    fails = []
    if "void gameCaseLookRelease() { look.release(); }" not in src:
        fails.append("gameCase.cpp must release its look through Look::release() (lid black)")
    main_src = (ARM9 / "source" / "main.cpp").read_text()
    black = re.search(r"gamePreviewLidBlack\(\);(.*?)lidBacklights\(false\);", main_src, re.S)
    if not black or "navObjectLookRelease();" not in black.group(1) or "gameCaseLookRelease();" not in black.group(1):
        fails.append("main.cpp must release both looks at lid black, before the backlights go off")
    if src.count("NavObject::Look look;") != 1:
        fails.append("gameCase.cpp must hold exactly one NavObject::Look (the same motion as every other object)")
    loop = re.search(r"for \(int i = 0; i < elapsed; \+\+i\) \{\s*look\.tick\(caseCanLook\(\)\);", src)
    if not loop:
        fails.append("the case's look must tick once per elapsed tick, first in the loop (quick launch continues past it)")
    gate = re.search(r"static bool caseCanLook\(\) \{(.*?)\n\}", src, re.S)
    need = ["paintPaused", "quickLaunch", "cartridgeLaunch.active()", "current.id[0]", "next.id[0]", "scale != 4096", "velocity != 0",
            "hands.busy()", "interior.active()", "View::Item", "interior.hinge == 4096", "interior.extraction == 4096"]
    if not gate:
        fails.append("caseCanLook() not found")
    else:
        for n in need:
            if n not in gate.group(1):
                fails.append(f"caseCanLook() does not check {n}")
    if "lookOnCase ? look.yaw : 0" not in src or "lookOnCase ? look.liftQ8() : 0" not in src:
        fails.append("the closed case's pose must take the look's yaw and perk")
    if "const bool lookOnCase = !interior.active() && !quickLaunch && !cartridgeLaunch.active();" not in src:
        fails.append("the look must stay off the opened tray, quick launch and a launch")
    if "at.pose.sinYaw=(sy*lc+cy*ls)>>12; at.pose.cosYaw=(cy*lc-sy*ls)>>12;" not in src:
        fails.append("the held piece must COMPOSE the look's yaw with its own (never overwrite it)")
    if "bool gameCaseLook(int holdTicks) { return look.press(caseCanLook(), holdTicks); }" not in src:
        fails.append("gameCaseLook() must go through Look::press with the case's own gate")
    # The player takes hold mid-look: the case (or the piece in hand) goes on from
    # where it is on screen - every take-over hands the look over first.
    for fn, call in (("void gameCaseTurn(", "if (direction) handOverLook();"), ("void gameCaseZoom(", "if (direction) handOverLook();"),
                     ("bool gameCaseTake(", "handOverLook();"), ("bool gameCaseBack(", "handOverLook();"),
                     ("void gameCasePrepareLaunch(", "handOverLook();"), ("bool gameCaseBeginQuickLaunch(", "handOverLook();")):
        at = src.find(fn)
        body = src[at:src.find("\n}", at) + 2] if at >= 0 else ""
        if call not in body:
            fails.append(f"{fn.strip('(')}) must hand the look over before it moves the case (navObjectLook.h absorbInto)")
    for reset in ("current.id[0] = next.id[0] = 0; look = NavObject::Look{};", "look = NavObject::Look{};   // a new case",
                  "{ current.id[0] = 0; look = NavObject::Look{}; }"):
        if reset not in src:
            fails.append(f"the case's look must end with the case ({reset[:40]}...)")
    return fails


NEGATIVE = [
    # (file, old, new, what must fail)
    ("navObjectLook.h", "static constexpr int Yaw = -1500;", "static constexpr int Yaw = 0;", "every kind"),
    ("navObjectMotion.h", "    bool lookCanAct() const {\n        const Slot &o = current();\n        return ",
     "    bool lookCanAct() const {\n        const Slot &o = current();\n        return true || ", "busy"),
    ("navObjectMotion.h", "st.turn + st.look.yaw + st.carry.yaw, st.nod", "st.turn + st.carry.yaw, st.nod", "every kind (pixels)"),
    ("navObjectMotion.h", "        if (!look.idle()) return false;\n", "", "quiet"),
    ("navObjectLook.h", "if (!canAct) { hold = 0; twitch = 0; }", "", "interrupted"),
    ("navObjectLook.h", "void release() { hold = 0; twitch = 0; }", "void release() { yaw = yawVel = 0; }", "lid black"),
    ("navObjectLook.h", "            hold = std::max(hold, holdTicks);\n            twitch = TwitchTicks;",
     "            hold = holdTicks; yaw = 0; yawVel = 0;\n            twitch = TwitchTicks;", "hammering (restart)"),
    ("navObjectMotion.h", "        if (current().kind != Kind::Back) { k ^= uint32_t(look.yaw + 16384)", "        { k ^= uint32_t(look.yaw + 16384)", "Back key"),
]


def run_program(arm9):
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w",
                             "-I", str(arm9 / "source"), "-I", str(arm9 / "include"), "-o", str(exe), str(cpp)],
                            capture_output=True, text=True)
        if cc.returncode:
            return 2, (cc.stdout + cc.stderr)[:4000]
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


def negative_controls():
    import shutil
    bad = 0
    for fname, old, new, what in NEGATIVE:
        with tempfile.TemporaryDirectory() as td:
            copy = pathlib.Path(td) / "arm9"
            shutil.copytree(ARM9 / "source", copy / "source", ignore=shutil.ignore_patterns("*.o", "*.d"))
            shutil.copytree(ARM9 / "include", copy / "include")
            f = copy / "source" / fname
            text = f.read_text()
            if old not in text:
                print(f"  negative control '{what}': mutation site not found in {fname}"); bad += 1; continue
            f.write_text(text.replace(old, new, 1))
            rc, out = run_program(copy)
            if rc == 0:
                print(f"  negative control '{what}': the mutated header PASSED - the test does not guard it"); bad += 1
            else:
                print(f"  negative control '{what}': fails as it must")
    return bad


def main():
    bad = negative_controls()   # every time: planted faults that nobody runs go stale without a word
    print(f"negative controls: all {len(NEGATIVE)} fail as they must" if not bad else f"FAIL: {bad} negative controls did not fail")
    if bad: sys.exit(1)
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w",
                             "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"), "-o", str(exe), str(cpp)],
                            capture_output=True, text=True)
        if cc.returncode:
            print((cc.stdout + cc.stderr)[:4000]); sys.exit("FAIL: test program did not compile")
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        print(r.stdout + r.stderr, end="")
    print("the case (source guard)")
    fails = case_guard()
    for f in fails:
        print("  FAIL:", f)
    if r.returncode or fails:
        print("FAIL")
        sys.exit(1)
    print("PASS: every top-screen object performs the one look, comes back bit for bit and never fights a transition; the case is wired to the same Look")


if __name__ == "__main__":
    main()
