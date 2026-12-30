#!/usr/bin/env python3
"""A POWER tap changes nothing but the reply, in every state the top screen
can be in (the POWER-tap state matrix, EDGE-CASES.md).

The owner asked (2026-09-22) whether "huh?" holds up with the box open, the
card out and being turned and zoomed, the manual out, games with no box, no
card, no manual, and non-games. The tap never goes through the pad; it reaches
the menu only as powerReplyService(), which asks the object on the stage
(navObjectLook) and then the case (gameCaseLook) to look, and shows its
sprites. So the proof is: run the real state machines through every reachable
state, tap at every tick, and compare with the same run untapped.

  the case     the REAL gameCase.cpp compiled on the host (case_power_tap/:
               platform stubs only; every motion, interior, item, handling and
               launch header is the product's) through: arriving and turning
               by itself, leaving, the next game's case replacing it, a game with no case
               art, Details (turning and zooming the closed case, Auto,
               opening, choosing, taking the card out, turning and zooming it,
               putting it back, the manual, closing, leaving), with a full
               case, a card-only case, a manual-only case (the card is the
               built-in label) and no contents at all, the Game Card launch
               (committed and cancelled), quick launch (committed and
               cancelled), and a preview taking the top screen. A tap at every
               tick, and bursts of six taps 150 ms apart, must leave every
               player-set and menu-set value (Details, what is open, what is in
               hand, its turn and zoom, the case's own turn and zoom, Auto, the
               launch, quick launch, loading) EXACTLY as the untapped run has
               it, on every tick; the look may only start where the case is at
               rest, and never while the player turns or zooms it, the lid or a
               piece moves, or a launch runs; the picture must be the untapped
               one again once the look is over; and a look never carries over
               to another case.
  the objects  the folder (empty, with papers), Back and an app plaque through
               NavObject::State - arriving, resting, Enter, Back's crouch,
               charge and hop, leaving, a retarget, release, reset - with a tap
               at every tick: the selection, what is committed and every
               transition are exactly the untapped run's, and the picture is
               again the untapped one within 40 frames of the look ending.
  the glue     navPowerReply.cpp reads no keys and writes no browser state: it
               calls only the reply's own things (a source guard).
  negative     --negative: a tap that closes the case, a look that fights the
               player's turn, and a look that survives a case change must each
               fail.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import multiprocessing
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
INC = ROOT / "romsel_dsimenutheme" / "arm9" / "include"
UNI = ROOT / "universal" / "include"
NITRO = ROOT / "romsel_dsimenutheme" / "nitrofiles"
KIT = HERE / "case_power_tap"
STRIDE = int(os.environ.get("TAP_STRIDE", "2"))


# ----------------------------------------------------------------------------- the case
def write_assets(sd):
    root = sd / "_nds" / "TWiLightMenu"
    (root / "caseart").mkdir(parents=True, exist_ok=True)
    (root / "caseinside").mkdir(parents=True, exist_ok=True)

    def caseart(tid, flags=7):
        h = bytearray(32); h[0:4] = b"TWCB"; h[4] = 1; h[5] = flags; h[8:12] = tid.encode(); h[12] = 128; h[13] = 128; h[14] = 16
        px = b"".join(struct.pack("<H", 0x8000 | ((i * 7) & 31) | (((i >> 7) & 31) << 5) | (((i >> 3) & 31) << 10)) for i in range(128 * 128 * 2 + 16 * 128))
        (root / "caseart" / f"{tid}.bin").write_bytes(bytes(h) + px)

    def inside(tid, flags, pages=4):
        h = bytearray(32); h[0:4] = b"TWBI"; h[4] = 1; h[5] = flags; h[8:12] = tid.encode(); h[12] = 128; h[13] = 128; h[14] = pages
        px = b"".join(struct.pack("<H", 0x8000 | ((i * 3) & 31) | (((i >> 7) & 31) << 5) | (((i >> 5) & 31) << 10)) for i in range(3 * 128 * 128))
        (root / "caseinside" / f"{tid}.bin").write_bytes(bytes(h) + px)

    caseart("ABCE"); inside("ABCE", 3)      # a full case: cover, back, spine; manual and Game Card
    caseart("CRDE"); inside("CRDE", 2)      # Game Card only, no manual
    caseart("MANE"); inside("MANE", 1)      # manual only: the card is the built-in label
    # NOCE: no case art (the row's own cover goes on the case) and no contents


def build_case(work, game_case_text=None):
    d = work / "case"
    if d.exists():
        shutil.rmtree(d)
    shutil.copytree(KIT / "stubs", d)
    shutil.copy(KIT / "harness.cpp", d / "harness.cpp")
    (d / "gameCase.cpp").write_text(game_case_text if game_case_text is not None else (SRC / "gameCase.cpp").read_text())
    exe = d / "harness"
    r = subprocess.run(["c++", "-std=c++17", "-O2", "-w", "-DMENU_POWER_TAP_REPLY=1", "-I", str(d), "-I", str(SRC), "-I", str(INC),
                        "-I", str(UNI), "-o", str(exe), str(d / "harness.cpp")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("the case harness does not build:\n" + r.stderr[:4000])
    return exe


def run_case(args):
    exe, sd, scenario, taps = args
    out = subprocess.run([str(exe), str(sd), str(NITRO), scenario, taps], capture_output=True, text=True, check=True).stdout
    u, v, pre = [], [], []
    for line in out.splitlines():
        {"U": u, "V": v, "P": pre}[line[0]].append(line)
    return u, v, pre


def parse_u(line):
    return dict(kv.split("=", 1) for kv in line.split()[2:])


def without_turn(u):
    """The state with the object's own turn taken out: the case's yaw, the piece
    in hand's yaw, what the open lid and a launch captured of them, and the lid's
    starting lift. A player who takes hold of a case mid-look goes on from where
    it is on screen (navObjectLook.h absorbInto), so exactly these may differ
    from the untapped run from that moment on - nothing else, ever."""
    d = dict(u)
    d.pop("yaw", None); d.pop("closedYaw", None)
    held = d.get("held", "0/0").split("/"); d["held"] = held[1]
    o = d.get("origin", "").split("/")
    if len(o) == 7: d["origin"] = "/".join([o[0], o[1], o[3], o[5], o[6]])
    l = d.get("launch", "").split("/")
    if len(l) == 7: d["launch"] = "/".join([l[0], l[1], l[3], l[4], l[5], l[6]])
    return d


def parse_v(line):
    f = dict(kv.split("=", 1) for kv in line.split()[2:])
    yaw, perk, hold, twitch = map(int, f["look"].split("/"))
    return yaw, perk, hold, twitch, f["pixels"], f["alpha"], f["shown"] == "1"


def case_at_rest(u):
    """Where the case may look (the rule, from the player's side): a case fully
    on stage, no case waiting, no launch or quick launch, the player's hands off
    it, and - in Details - closed, or a piece held fully out of an open case."""
    hands = list(map(int, u["hands"].split("/")))
    interior = list(map(int, u["interior"].split("/")))
    launch = int(u["launch"].split("/")[0])
    quick = int(u["quick"].split("/")[0])
    if u["preview"] != "0" or u["paused"] != "0" or quick or launch != 0 or not u["cur"] or u["next"] or int(u["scale"]) != 4096 or int(u["vel"]) != 0:
        return False
    if hands[0] or hands[2]:
        return False
    view, _, _, hinge, extraction = interior[:5]
    if view == 0 and hinge == 0 and extraction == 0:
        return True
    return view == 2 and hinge == 4096 and extraction == 4096


def check_case(exe, sd, fails, verbose=True, scenarios=None):
    listing = subprocess.run([str(exe), str(sd), str(NITRO), "list", "-"], capture_output=True, text=True, check=True).stdout.split("\n")
    names = [(l.split()[0], int(l.split()[1])) for l in listing if l.strip()]
    if scenarios:
        names = [n for n in names if n[0] in scenarios]
    cells = looked = refused = 0
    with multiprocessing.Pool() as pool:
        for name, ticks in names:
            base_u, base_v, base_p = run_case((exe, sd, name, "-"))
            jobs = [(exe, sd, name, str(t)) for t in range(0, ticks - 1, STRIDE)]
            jobs += [(exe, sd, name, ",".join(str(t + 9 * i) for i in range(6)) + f",{t + 120}") for t in range(0, ticks - 130, 37)]
            results = pool.map(run_case, jobs)
            bad = 0
            kinds = {}
            for (_, _, _, taps), (u, v, _pre) in zip(jobs, results):
                first = int(taps.split(",")[0])
                cells += 1
                # 1. every player-set and menu-set value, every tick - except that a
                #    player who takes hold mid-look goes on from where the case is on
                #    screen: from that tick the turn may differ, by exactly the look
                #    that was on screen (no jump), and the look is gone
                handover = None
                for t, (a, b) in enumerate(zip(base_u, u)):
                    if a == b:
                        continue
                    ua, ub = parse_u(a), parse_u(b)
                    if without_turn(ua) != without_turn(ub):
                        if kinds.setdefault("state", 0) < 3:
                            fails.append(f"case {name}: a tap at {taps} changed the state at tick {t}:\n    untapped {a[:260]}\n    tapped   {b[:260]}")
                        kinds["state"] += 1; bad += 1
                        break
                    if handover is None:
                        handover = t
                        was = parse_v(v[t - 1])[0] if t else 0
                        dyaw = (int(ub["yaw"]) - int(ua["yaw"])) % 32768
                        dheld = int(ub["held"].split("/")[0]) - int(ua["held"].split("/")[0])
                        seamless = was != 0 and (dyaw == was % 32768 or dheld == was) and parse_v(v[t])[0] == 0
                        # On A the body captures the angle before the first spring step.
                        # Check the body itself, not just the legacy case origin.
                        taken = int(parse_u(v[t])["takenYaw"])
                        if t and taken >= 0 and parse_u(u[t-1])["origin"].startswith("0/") and ub["origin"].startswith("1/"):
                            expected = (int(parse_u(u[t-1])["yaw"]) + was) % 32768
                            seamless = was != 0 and taken == expected and parse_v(v[t])[0] == 0
                        if not seamless:
                            if kinds.setdefault("jump", 0) < 3:
                                fails.append(f"case {name}: tapped at {taps}, the turn changed at tick {t} without a seamless hand-over (look was {was}, case moved {dyaw}, piece {dheld})")
                            kinds["jump"] += 1; bad += 1
                            break
                # 1a. what the lid, quick launch and a launch capture of the case is
                #     the case as it is on screen (the look included): no jump
                for t in range(max(first, 1), len(u)):
                    a, b = parse_u(u[t - 1]), parse_u(u[t])
                    look_before = parse_v(v[t - 1])[0]
                    if look_before == 0:
                        continue
                    shown = (int(a["yaw"]) + look_before) % 32768
                    if a["origin"].split("/")[0] == "0" and b["origin"].split("/")[0] == "1":
                        got = int(b["origin"].split("/")[2]) % 32768
                        if got != shown:
                            if kinds.setdefault("capture", 0) < 3:
                                fails.append(f"case {name}: tapped at {taps}, the lid opened at tick {t} from a turn of {got}, not the {shown} on screen")
                            kinds["capture"] += 1; bad += 1
                    if a["quick"].split("/")[0] == "0" and b["quick"].split("/")[0] == "1":
                        got = int(b["closedYaw"]) % 32768
                        if got != shown:
                            if kinds.setdefault("capture", 0) < 3:
                                fails.append(f"case {name}: tapped at {taps}, quick launch began at tick {t} from {got}, not the {shown} on screen")
                            kinds["capture"] += 1; bad += 1
                    if a["launch"].split("/")[0] == "0" and b["launch"].split("/")[0] != "0" and a["interior"].split("/")[0] == "2":
                        held_shown = int(a["held"].split("/")[0]) + look_before
                        got = int(b["launch"].split("/")[2])
                        if (got - held_shown) % 32768:
                            if kinds.setdefault("capture", 0) < 3:
                                fails.append(f"case {name}: tapped at {taps}, the card left for the slot at tick {t} from {got}, not the {held_shown} on screen")
                            kinds["capture"] += 1; bad += 1
                # 1b. while the player's hands are on it, no look turns it
                for t in range(first, len(u)):
                    hands = parse_u(u[t])["hands"].split("/")
                    if (hands[0] != "0" or hands[2] != "0") and parse_v(v[t])[0] != 0:
                        if kinds.setdefault("fight", 0) < 3:
                            fails.append(f"case {name}: tapped at {taps}, the look turns the case at tick {t} while the player's hands are on it")
                        kinds["fight"] += 1; bad += 1
                        break
                # 2. the look starts only where the case is at rest
                vt = parse_v(v[first])
                rest = case_at_rest(parse_u(base_p[first]))   # what the tap finds: after this tick's input, before the tick
                started = vt[2] > 0
                if started and not rest:
                    if kinds.setdefault("busy", 0) < 3:
                        fails.append(f"case {name}: a tap at {first} started a look while the case was not at rest: {base_p[first][:200]}")
                    kinds["busy"] += 1; bad += 1
                if rest and not started and "," not in taps:
                    if kinds.setdefault("rest", 0) < 3:
                        fails.append(f"case {name}: a tap at {first} on a case at rest did not look")
                    kinds["rest"] += 1; bad += 1
                looked += started; refused += not started
                # 3. the look never carries over to another case
                for t in range(first + 1, len(u)):
                    if parse_u(u[t])["cur"] != parse_u(u[t - 1])["cur"]:
                        lv = parse_v(v[t])
                        if lv[:4] != (0, 0, 0, 0):
                            if kinds.setdefault("carry", 0) < 3:
                                fails.append(f"case {name}: the look (tapped at {first}) carried over to the next case at tick {t}: {lv[:4]}")
                            kinds["carry"] += 1; bad += 1
                        break
                # 4. once the look is over, the picture is the untapped one (unless
                #    the player took the case mid-look: then it is where they took it)
                last_busy = max((t for t in range(first, len(v)) if parse_v(v[t])[:4] != (0, 0, 0, 0)), default=first)
                for t in range(last_busy + 1, len(v) if handover is None else 0):
                    a_, b_ = parse_v(v[t]), parse_v(base_v[t])
                    if a_[6] != b_[6] or (a_[6] and a_[4:6] != b_[4:6]):   # compared where the arena is on screen
                        if kinds.setdefault("picture", 0) < 3:
                            fails.append(f"case {name}: tapped at {first}, the picture at tick {t} is not the untapped one ({last_busy + 1} was the first tick after the look)")
                        kinds["picture"] += 1; bad += 1
                        break
            if verbose:
                print(f"case {name}: {len(jobs)} tapped runs x {ticks} ticks: {'ok' if not bad else f'{bad} problems {kinds}'}")
    return cells, looked, refused


# ----------------------------------------------------------------------------- the objects
OBJECTS = r"""
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
using namespace NavObject;
static uint8_t art[512], paper[512]; static uint16_t artPal[16], paperPal[16];
static int hsin(int a) { return int(std::lround(std::sin((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static const Trig trig{hsin, hcos};
static Source src(Kind k) { Source s; if (k != Kind::Back) { s.icon = art; s.iconPalette = artPal; } return s; }
static void attach(State &st, int n) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = n; smp.empty = n == 0; smp.unknown = false;
    for (int i = 0; i < n; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        std::memcpy(smp.children[i].icon, paper, 512); std::memcpy(smp.children[i].palette, paperPal, 32); }
    for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder && st.attachChildren(slot->id, slot->generation, smp)) break;
}
// What the browser set, and every transition: the selection, what is wanted,
// staged, committed, leaving, and every spring that is not the look or the
// papers riding it.
static std::string userState(const State &s) {
    char b[512];
    std::snprintf(b, sizeof b, "cur=%d/%u/%u want=%d/%u stage=%d/%u committed=%d leaving=%d crouch=%d hop=%d charge=%d presence=%d/%d travel=%d/%d/%d flap=%d/%d turn=%d/%d peek=%d nod=%d/%d backStrip=%d backFrame=%d",
        int(s.current().kind), s.current().id, s.current().generation, int(s.wantedKind), s.wantedId, int(s.staging().kind), s.staging().id,
        int(s.current().committed), int(s.leaving), s.crouch, s.hop, s.charge, s.presence, s.presenceVel, s.travel, s.travelVel, s.travelTarget,
        s.flapTarget, s.flapVel, s.turn, s.turnVel, s.peek, s.nod, s.nodVel,
#if NAV_BACK_ARROW_PRERENDER
        int(s.backStrip), int(s.backFrame)
#else
        0, 0
#endif
    );
    return b;
}
struct Ev { int tick; const char *what; };
struct Scenario { const char *name; Kind kind; int papers; int ticks; std::vector<Ev> evs; };
static void apply(State &s, const Ev &e, Kind kind, int papers) {
    const std::string w = e.what;
    if (w == "select") { s.select(kind, 7, src(kind), false); if (kind == Kind::Folder) attach(s, papers); }
    else if (w == "enter") s.commit(Action::Enter, s.current().id);
    else if (w == "back") s.commit(Action::Back, 0);
    else if (w == "retarget") s.select(kind == Kind::App ? Kind::Folder : Kind::App, 11, src(kind == Kind::App ? Kind::Folder : Kind::App), false);
    else if (w == "release") s.release();
    else if (w == "reset") s.reset();
}
static std::vector<uint16_t> px(GameCaseRaster::Pixels); static std::vector<uint8_t> al(GameCaseRaster::Pixels);
static Batch batch;
static uint32_t picture(const State &s) {
    std::fill(px.begin(), px.end(), 0); std::fill(al.begin(), al.end(), 0);
    paint(s, batch, trig, px.data(), al.data(), Rect{0, 0, Width, Height});
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < px.size(); ++i) { h ^= al[i] ? px[i] : 0; h *= 16777619u; h ^= al[i]; h *= 16777619u; }
    return h;
}
int main(int argc, char **argv) {
    const int stride = argc > 1 ? std::atoi(argv[1]) : 2;
    for (int i = 0; i < 512; ++i) { art[i] = uint8_t(i * 37 + 11); paper[i] = uint8_t(i * 13 + 5); }
    for (int i = 0; i < 16; ++i) { artPal[i] = uint16_t(0x8000 | i * 2 | (31 - i * 2) << 5); paperPal[i] = uint16_t(0x8000 | (i * 2) << 10 | i); }
    const std::vector<Scenario> all = {
        {"folder: arrive, rest, Enter", Kind::Folder, 3, 560, {{0, "select"}, {400, "enter"}}},
        {"folder (empty): arrive, rest, Enter", Kind::Folder, 0, 460, {{0, "select"}, {400, "enter"}}},
        {"folder: rest, retarget to another row", Kind::Folder, 3, 460, {{0, "select"}, {400, "retarget"}}},
        {"folder: rest, released (a game is selected)", Kind::Folder, 2, 460, {{0, "select"}, {400, "release"}}},
        {"Back: arrive, rest, B (crouch, charge, hop)", Kind::Back, 0, 520, {{0, "select"}, {400, "back"}}},
        {"app plaque: arrive, rest, retarget", Kind::App, 0, 560, {{0, "select"}, {400, "retarget"}}},
        {"app plaque: rest, reset (another owner takes the screen)", Kind::App, 0, 560, {{0, "select"}, {400, "reset"}}},
    };
    int failures = 0, runs = 0, looked = 0, worstSettle = 0;
    constexpr int Settle = 90;
    for (const Scenario &sc : all) {
        std::vector<std::string> baseU; std::vector<uint32_t> basePic;
        {
            State *s = new State;
            for (int t = 0; t < sc.ticks; ++t) {
                for (const Ev &e : sc.evs) if (e.tick == t) apply(*s, e, sc.kind, sc.papers);
                s->tick(1); baseU.push_back(userState(*s)); basePic.push_back(picture(*s));
            }
            delete s;
        }
        int bad = 0;
        auto tapsFor = [&](int k) { std::vector<std::vector<int>> v = {{k}}; if (k % 30 == 0) { std::vector<int> b; for (int i = 0; i < 6; ++i) b.push_back(k + 9 * i); b.push_back(k + 120); v.push_back(b); } return v; };
        for (int k = 0; k < sc.ticks - 1; k += stride) for (const std::vector<int> &taps : tapsFor(k)) {
            ++runs;
            State *s = new State; size_t ti = 0; int lastLook = -1; bool took = false;
            for (int t = 0; t < sc.ticks; ++t) {
                for (const Ev &e : sc.evs) if (e.tick == t) apply(*s, e, sc.kind, sc.papers);
                while (ti < taps.size() && taps[ti] == t) { took |= s->look.press(s->lookCanAct(), 30); ++ti; }
                s->tick(1);
                if (!s->look.idle()) lastLook = t;
                if (userState(*s) != baseU[t]) {
                    if (bad < 3) std::printf("  FAIL: %s: taps from %d changed the state at tick %d\n    untapped %s\n    tapped   %s\n", sc.name, taps[0], t, baseU[t].c_str(), userState(*s).c_str());
                    ++bad; break;
                }
            }
            looked += took;
            // the picture is the untapped one again once the look is over: within
            // Settle frames (the papers the look carried settle, and their idle
            // hop timer realigns); a run that ends sooner is not judged on it
            if (!bad && lastLook >= 0 && sc.ticks - lastLook > Settle + 5) {
                State *r = new State; size_t tj = 0; int agree = -1;
                for (int t = 0; t < sc.ticks; ++t) {
                    for (const Ev &e : sc.evs) if (e.tick == t) apply(*r, e, sc.kind, sc.papers);
                    while (tj < taps.size() && taps[tj] == t) { r->look.press(r->lookCanAct(), 30); ++tj; }
                    r->tick(1);
                    if (t > lastLook) { if (picture(*r) == basePic[t]) { if (agree < 0) agree = t; } else agree = -1; }
                }
                if (agree < 0 || agree - lastLook > Settle) {
                    if (bad < 3) std::printf("  FAIL: %s: taps from %d: the picture is not the untapped one again within %d frames of the look (look ended %d, agreed from %d)\n", sc.name, taps[0], Settle, lastLook, agree);
                    ++bad;
                } else worstSettle = std::max(worstSettle, agree - lastLook);
                delete r;
            }
            delete s;
        }
        std::printf("objects %s: %s\n", sc.name, bad ? "PROBLEMS" : "ok");
        failures += bad;
    }
    std::printf("objects: %d tapped runs, %d looked; the picture was the untapped one again at most %d frames after a look\n", runs, looked, worstSettle);
    return failures ? 1 : 0;
}
"""


def check_objects(work, fails, header_dir=None, verbose=True):
    d = work / "objects"
    d.mkdir(exist_ok=True)
    (d / "t.cpp").write_text(OBJECTS)
    exe = d / "t"
    inc = [str(header_dir)] if header_dir else []
    r = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w", *sum((["-I", p] for p in inc), []), "-I", str(SRC), "-I", str(INC),
                        "-o", str(exe), str(d / "t.cpp")], capture_output=True, text=True)
    if r.returncode:
        fails.append("the object program does not build:\n" + r.stderr[:3000]); return
    r = subprocess.run([str(exe), str(max(STRIDE, 3))], capture_output=True, text=True)
    if verbose:
        print("\n".join(l for l in r.stdout.splitlines() if not l.startswith("  FAIL")))
    for l in r.stdout.splitlines():
        if l.startswith("  FAIL"):
            fails.append(l.strip())
    if r.returncode and not any(f.startswith("FAIL: ") for f in fails):
        fails.append("the object program reported problems")


# ----------------------------------------------------------------------------- the glue
ALLOWED_CALLS = {
    # the reply's own model and art
    "tick", "tap", "takeSound", "view", "cancel", "holdFor", "anchorFor", "palette", "stageTone", "oamFor", "cloudTiles",
    "powerTapArm9Receive", "powerTapArm9Take", "powerTapMsgKind", "tapsToAnswer", "play", "compose", "firstEver", "anchorNow", "preparePalette", "onPxi",
    # the objects' look, where the object stands, who owns the top screen, a committed launch
    "navObjectLook", "gameCaseLook", "gameCaseStageBounds", "gameCaseOwnerKey", "gamePreviewOwnsTopScreen", "gameCaseLaunchCommitted",
    "ownerKey", "leave",
    # a dead-end screen: a tap resets as it always did, once no button is held
    # (launch_keys_up_test's rule for every reboot; checked below: only there)
    "fifoSendValue32", "launchWaitForKeysUp",
    # the first-press flag (memory; written by the quiet history save)
    "navHistoryReplySeen", "navHistoryMarkReplySeen",
    # sound, the colours, the log; the top screen's sprite layer is the HUD layer's
    # (navHudLayer.h): the reply only hands it OAM words and says a picture waits
    "playReply", "homeSoundReply", "homeMenuStayed", "snd", "tex", "replyStageBackground", "bottomBackdropCorner", "hudLayerOamSet", "hudLayerPending",
    "pxiSetHandler", "tonccpy", "navTrace", "navLogNote", "snprintf", "ms", "min", "sizeof",
    # declarations and control flow the scan sees as calls
    "if", "for", "while", "return", "static_assert", "defined", "PowerTapArm9", "View", "Theme", "Picture", "Oam", "volatile",
    # this file's own entry points (their definitions)
    "powerReplyService", "powerReplyVBlank", "powerReplyCancel", "powerReplyActive", "powerReplyLeaving", "powerReplyDeadEnd",
    # Home after a Close: a tap its own key sample saw, as the message the ARM7 would have sent (powerTapReply.h: bits only)
    "powerReplyTapped", "powerTapMsg",
    # the second of two taps: the page of the paused games is to open. It only notes that (tap_page_problems); fileBrowse.cpp opens it
    "quickSwapMenuTap",
}
NOT_A_TAPS = ("scanKeys", "keysDown", "keysHeld", "navInput", "CURPOS", "PAGENUM", "applaunch =", "fileBrowse", "dbox", "gameCaseTake",
              "gameCaseBack", "gameCaseTurn", "gameCaseZoom", "navObjectCommit", "navObjectSelect", "navObjectRelease", "navObjectReset")


def tap_page_problems(reply, page):
    """The page of the paused games and a tap: asked only behind the answer for a menu that is leaving, and the function it is asked by
    calls nothing but can() (does a game wait at all?) and sets this page's own notes."""
    reply, page = (re.sub(r"//.*", "", t) for t in (reply, page))
    out = []
    asked, stops = reply.find("quickSwapMenuTap("), reply.find("if (committed) {")
    if reply.count("quickSwapMenuTap(") != 1 or not 0 <= stops < asked or "return;" not in reply[stops:reply.find("\n    }\n", stops)]:
        out.append("a tap opens the page of the paused games while the menu is leaving (it must be asked after `if (committed)` has returned)")
    at = page.find("bool quickSwapMenuTap(")
    if at < 0:
        return out + ["quickSwapMenuTap() is not in quickSwapPage.cpp"]
    body = page[page.index("{", at):page.index("\n}\n", at)]
    calls = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", body)) - {"if", "can"}
    sets = set(re.findall(r"\b([A-Za-z_]\w*(?:\.\w+|\[[^\]]*\])*)\s*(?:[-+|&^*/]|<<|>>)?=(?!=)", body)) - {"keysDue", "before", "one", "fromRow", "wants", "wantVb"}
    if calls or sets or "++" in body or "--" in body or any(b in body for b in NOT_A_TAPS):
        out.append(f"quickSwapMenuTap() does more than note the tap: calls {sorted(calls)}, sets {sorted(sets)}")
    return out


def check_glue(fails):
    src = (SRC / "navPowerReply.cpp").read_text()
    code = re.sub(r"//.*", "", src)
    code = re.sub(r'"(\\.|[^"\\])*"', '""', code)
    body = code[code.index("#if MENU_POWER_TAP_REPLY"):]
    calls = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", body))
    unknown = sorted(c for c in calls - ALLOWED_CALLS if not c[0].isupper() and c not in ("u8", "u32", "uint32_t", "int"))
    if unknown:
        fails.append(f"navPowerReply.cpp calls something outside the reply: {unknown}")
    page = (SRC / "quickSwapPage.cpp").read_text()
    fails += tap_page_problems(src, page)
    first = "    if (up || wants || opens) { if (up && !handed) keysDue = keysDue | Tap; return true; }\n    if (!can()) return false;\n"
    ask = "    if (taps && age < 120 && quickSwapMenuTap(taps, tapArrived)) {"
    for what, r, p in (
            ("the page's tap reads the pad", src, page.replace(first, first + "    scanKeys();\n", 1)),
            ("the page's tap moves the browser's cursor", src, page.replace(first, first + "    CURPOS = 0;\n", 1)),
            ("the page's tap opens the page itself", src, page.replace(first, first + "    quickSwapRun();\n", 1)),
            ("the page is asked before a start is", src.replace(ask, "    if (false) {", 1).replace("    if (committed) {", ask + " return; }\n    if (committed) {", 1), page)):
        if (r, p) == (src, page) or not tap_page_problems(r, p):
            fails.append(f"planted fault not caught: {what}")
        else:
            print(f"glue: planted fault caught: {what}")
    for bad in NOT_A_TAPS:
        if bad in body:
            fails.append(f"navPowerReply.cpp touches {bad}: a tap must not read keys or change browser or object state")
    if "const bool committed = leaving || applaunch || applaunchprep || gameCaseLaunchCommitted();" not in body:
        fails.append("taps after a launch is committed, or while a way out fades, must not be answered (HUD spec 4.6)")
    dead = body[body.index("void powerReplyDeadEnd() {"):] if "void powerReplyDeadEnd() {" in body else ""
    if body.count("fifoSendValue32(") != 1 or "fifoSendValue32(FIFO_USER_02, 1);" not in dead[:dead.find("\n}") + 2]:
        fails.append("the reply may reset the console only on a dead-end screen (powerReplyDeadEnd)")
    if body.count("launchWaitForKeysUp(") != 1 or not (0 <= dead.find("launchWaitForKeysUp();") < dead.find("fifoSendValue32(FIFO_USER_02, 1);")):
        fails.append("the dead-end reset must wait for the buttons first, and nothing else in the reply may wait")
    for bad in ("vramSetBank", "oamUpdate", "oamSet(", "oamInit", "oamSub", "DISPLAY_SPR_ACTIVE", "REG_DISPCNT", "OAM_SUB"):
        if bad in body:
            fails.append(f"navPowerReply.cpp touches {bad}: bank I, OAM's commit and the display-sprite flag are the HUD layer's (navHudLayer.h)")
    if re.search(r"for \(uint32_t i = 0; i < taps", body) or "if (taps) {" not in body:
        fails.append("taps that piled up must be one tap: one look, one pop (a look pressed several times in one pass perks several times)")
    scene = (SRC / "navObjectScene.cpp").read_text()
    look_fn = scene[scene.index("bool navObjectLook(int holdTicks) {"):]
    look_fn = look_fn[:look_fn.index("\n}\n")]
    if "vblankCount - ownedVb <= 4" not in look_fn or "drawn && state.lookCanAct()" not in look_fn:
        fails.append("an object may look only while it is being drawn (navObjectLook's ownedVb check)")
    if scene.count("ownedVb = vblankCount") != 1 or "if (owned) ownedVb = vblankCount;" not in scene:
        fails.append("ownedVb must be set only where navObjectTick() owns the arena")
    browse = (SRC / "fileBrowse.cpp").read_text()
    for fn in ("void launchDsClassicMenu(void) {", "static void leaveToPage(", "void exitToSystemMenu(void) {",
               "void launchGba(void) {", "void launchPictochat(", "void launchDownloadPlay(", "void launchInternetBrowser("):
        at = browse.find(fn)
        seg = browse[at:browse.find("\n}\n", at)] if at >= 0 else ""
        if "leaveToPage(" in seg:   # Settings and the manual go through the one way out to a page
            at = browse.index("static void leaveToPage(")
            seg = browse[at:browse.index("\n}\n", at)]
        if "powerReplyLeaving();" not in seg:
            fails.append(f"{fn.split('(')[0]} does not silence the reply as the menu leaves")
    for fn in ("void launchSettings(void) {", "void launchManual(void) {"):
        # only a card that needs a check keeps the menu open instead (navCardLooksOnly)
        body = browse[browse.index(fn) + len(fn):].replace("\n\tif (navCardLooksOnly()) return;", "", 1)
        if not body.startswith("\n\tleaveToPage("):
            fails.append(f"{fn.split('(')[0]} does not leave through leaveToPage()")


def main():
    negative = "--negative" in sys.argv
    fails = []
    with tempfile.TemporaryDirectory() as td:
        work = pathlib.Path(td)
        sd = work / "sd"
        write_assets(sd)
        exe = build_case(work)
        cells, looked, refused = check_case(exe, sd, fails)
        print(f"case: {cells} tapped runs; the look started in {looked}, the case was busy in {refused}")
        check_objects(work, fails)
        check_glue(fails)
        for f in fails:
            print("  FAIL:", f)
        if fails:
            print("FAIL"); return 1
        print("glue: navPowerReply.cpp reads no keys and changes no browser, object or case state")
        # The planted faults run only when asked for (--negative); that each still has its place in today's code is asked every time.
        gc = (SRC / "gameCase.cpp").read_text()
        look_line = "bool gameCaseLook(int holdTicks) { return look.press(caseCanLook(), holdTicks); }"
        mutations = [
            ("the tap closes the case", gc.replace(look_line, "bool gameCaseLook(int holdTicks) { if (interior.active()) interior.back(); return look.press(caseCanLook(), holdTicks); }"),
             ["details-full-case"]),
            ("the look fights the player's turn", gc.replace("    if (direction) handOverLook();\n    automatic = false;", "    automatic = false;"), ["details-full-case"]),
            ("the lid opens from under the look", gc.replace("    handOverLook();\n    caseHurry(0);\n    if(!interior.active()) {", "    caseHurry(0);\n    if(!interior.active()) {"), ["details-full-case"]),
            ("a paused case looks", gc.replace("    if (paintPaused) return false;\n", ""), ["details-paused"]),
            ("the look survives a case change", gc.replace("look = NavObject::Look{};   // a new case: nothing of the old look carries over\n", ""),
             ["browse-next-game"]),
            ("the tap resets the player's zoom", gc.replace(look_line, "bool gameCaseLook(int holdTicks) { body.zoom.x = 1; return look.press(caseCanLook(), holdTicks); }"),
             ["details-full-case"]),
        ]
        gone = [what for what, text, _ in mutations if text == gc]
        if gone:
            print(f"FAIL: planted faults without a place in gameCase.cpp: {gone}"); return 1
        if negative:
            caught = 0
            for what, text, only in mutations:
                mexe = build_case(work, text)
                mf = []
                check_case(mexe, sd, mf, verbose=False, scenarios=only)
                if mf:
                    caught += 1; print(f"  negative control '{what}': caught ({mf[0].splitlines()[0][:110]})")
                else:
                    print(f"  negative control '{what}': NOT CAUGHT")
            if caught != len(mutations):
                print("FAIL: a negative control was not caught"); return 1
            print(f"negative controls: all {caught} caught")
    print(f"PASS: a POWER tap changes nothing but the reply - {cells} tapped runs of the real case and every object transition; "
          f"the look only where the object is at rest, never against the player, never carried to another case")
    return 0


if __name__ == "__main__":
    sys.exit(main())
