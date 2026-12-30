#!/usr/bin/env python3
"""The POWER-tap reply ("huh?", navPowerReply.h) is the reply the owner
approved, drawn with the real tiles, on the real OAM words.

The owner picked option 2 on 2026-09-22. This compiles the REAL
navPowerReply.h + navPowerReplyArt.h (included, not modelled) and checks:

  approved     the four scenes of the option clip (a first press ever, a normal
               press, hammering: six taps 150 ms apart and one more, a press
               while a folder opens) tick for tick against the clip's own
               timeline (opt_huh.Huh._simulate, transcribed below): which frame
               of the "?" or the thought, where, the pop ticks, the glint step,
               and every sound with its frame and pitch
  additions    the two things this lane added and nothing else: a further tap
               shows the shake arcs for 4 frames around the hopped "?", and a
               tap before the "?" has popped does not steal the "hm?"
  sound rule   no two reply sounds ever start within 8 frames, over a sweep of
               random tap trains; the later one is the one dropped
  first press  the thought shows once, only when the object took the look (a
               busy object gets the "?" alone and the flag is NOT consumed);
               taps during the thought extend it; a tap after it has gone
               brings the "?" back with its pop
  palette      the rule gives the approved clip's colours on Cinnamoroll
               (ink 7,8,12; shade 22,24,30; pink key) and the expected ones on
               Persona 5 (red key, by Home's own rule) and the stock white theme
  art          navPowerReplyArt.h is exactly what build_art.py makes of the
               authored grids, and every frame drawn through its OAM words and
               1D tiles (as the sub engine reads them, 128-byte units) is the
               grid itself, pixel for pixel - the glint included
  negative     every time: mutates the header in ways that matter and requires
               every mutation to fail
"""
import os
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import json
import pathlib
import random
import re
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
TOOLS = ROOT / "tools" / "power-reply"
sys.path.insert(0, str(TOOLS))
import build_art  # noqa: E402

DRIVER = r"""
#include "navPowerReply.h"
#include "navSpriteBudget.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using namespace PowerReply;
using namespace NavReplyArt;
static const char *nameOf(const Frame *f) {
    if (!f) return "-";
    if (f == &QRest) return "QRest"; if (f == &QSmall) return "QSmall"; if (f == &TicksPop) return "TicksPop";
    if (f == &TicksShake) return "TicksShake"; if (f == &Cloud) return "Cloud"; if (f == &CloudSmall) return "CloudSmall";
    return "?";
}
static const char *soundName(Sound s) { return s == Sound::Question ? "Question" : s == Sound::Hm ? "Hm" : s == Sound::Plip ? "Plip" : "-"; }
// The sub engine's view of the reply: 16 KB of OBJ memory, the window at unit 96
// (12 KB), OAM entries drawn front (index 0) to back, 4bpp tiles in 1D order.
static uint8_t objMem[16384];
static const int WindowUnit = NAV_SPRITE_REPLY_BYTE / NAV_SPRITE_UNIT;   // navSpriteBudget.h
static const int SizeW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
static const int SizeH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
static void upload(const View &v) {
    uint32_t block[64 * 8];
    if (v.main) {
        if (v.main == &Cloud) cloudTiles(v.glint, block);
        else std::memcpy(block, Tiles + v.main->firstTile * 8, v.main->tileCount * 32);
        std::memcpy(objMem + (WindowUnit + MainUnit) * 128, block, v.main->tileCount * 32);
    }
    if (v.marks) std::memcpy(objMem + (WindowUnit + MarksUnit) * 128, Tiles + v.marks->firstTile * 8, v.marks->tileCount * 32);
}
static void draw(const Oam o[OamCount], uint8_t *screen) {
    std::memset(screen, 0, 256 * 192);
    for (int i = OamCount - 1; i >= 0; --i) {   // back to front: entry 0 ends on top
        if (o[i].attr0 & 0x0200) continue;
        const int shape = o[i].attr0 >> 14, size = o[i].attr1 >> 14;
        const int w = SizeW[shape][size], h = SizeH[shape][size];
        int y = o[i].attr0 & 255; if (y >= 192) y -= 256;
        int x = o[i].attr1 & 511; if (x >= 256) x -= 512;
        const int base = (o[i].attr2 & 1023) * 128;
        for (int py = 0; py < h; ++py) for (int px = 0; px < w; ++px) {
            const int tile = (py >> 3) * (w >> 3) + (px >> 3);
            const uint8_t b = objMem[base + tile * 32 + (py & 7) * 4 + (px & 7) / 2];
            const int c = (px & 1) ? b >> 4 : b & 15;
            const int sx = x + px, sy = y + py;
            if (c && sx >= 0 && sx < 256 && sy >= 0 && sy < 192) screen[sy * 256 + sx] = uint8_t(c);
        }
    }
}
int main(int argc, char **argv) {
    const std::string mode = argv[1];
    if (mode == "palette") {   // palette <r16> <g16> <b16> <backdrop hex>
        Theme th; th.stage.r = uint16_t(atoi(argv[2])); th.stage.g = uint16_t(atoi(argv[3])); th.stage.b = uint16_t(atoi(argv[4]));
        th.homeBackdrop = uint16_t(strtoul(argv[5], 0, 16));
        uint16_t p[16]; palette(th, p);
        for (int i = 0; i < 16; ++i) std::printf("%04x%c", p[i], i == 15 ? '\n' : ' ');
        return 0;
    }
    if (mode == "late") {      // late <taps> <age> -> the taps answered
        std::printf("%u\n", tapsToAnswer(uint32_t(atoi(argv[2])), uint32_t(atoi(argv[3]))));
        return 0;
    }
    if (mode == "casebox") {   // casebox <x0> <x1> <sizeQ12> -> the anchor
        int x1 = 0, y0 = 0; caseTurnBox(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), x1, y0);
        const Anchor a = anchorFor(x1, y0);
        std::printf("%d %d %d %d\n", a.qx, a.qy, a.cx, a.cy);
        return 0;
    }
    if (mode == "tone") {      // tone <256x192 RGB555 file> [field index]
        std::vector<uint16_t> px(256 * 192);
        FILE *f = std::fopen(argv[2], "rb"); if (!f) return 3;
        if (argc > 3) std::fseek(f, long(atoi(argv[3])) * 256 * 192 * 2, SEEK_SET);
        if (std::fread(px.data(), 2, px.size(), f) != px.size()) return 3; std::fclose(f);
        const Tone t = stageTone(px.data());
        std::printf("%d %d %d\n", t.r, t.g, t.b);
        return 0;
    }
    // scene <frames> <firstEver> <x1> <y0> <taps f:looked,...> [screens.bin]
    const int frames = atoi(argv[2]); bool firstEver = atoi(argv[3]) != 0;
    const Anchor at = anchorFor(atoi(argv[4]), atoi(argv[5]));
    std::vector<std::pair<int, int>> taps;
    std::vector<int> leaves;
    for (char *s = argv[6]; *s;) {
        if (*s == 'L') { leaves.push_back(strtol(s + 1, &s, 10)); if (*s == ',') ++s; continue; }
        const int f = strtol(s, &s, 10); int looked = 1; if (*s == ':') looked = strtol(s + 1, &s, 10); taps.push_back({f, looked}); if (*s == ',') ++s;
    }
    FILE *scr = argc > 7 ? std::fopen(argv[7], "wb") : nullptr;
    std::printf("{\"anchor\":[%d,%d,%d,%d]}\n", at.qx, at.qy, at.cx, at.cy);
    Reply r; std::vector<uint8_t> screen(256 * 192);
    for (int f = 0; f < frames; ++f) {
        r.tick();
        int consumed = 0, hold = -1;
        for (auto &tp : taps) if (tp.first == f) { hold = r.holdFor(firstEver); if (r.tap(firstEver, tp.second != 0, at)) { consumed = 1; firstEver = false; } }
        for (int lf : leaves) if (lf == f) r.leave();
        int rate = 0; const Sound s = r.takeSound(rate);
        const View v = r.view();
        std::printf("{\"f\":%d,\"main\":\"%s\",\"mx\":%d,\"my\":%d,\"marks\":\"%s\",\"kx\":%d,\"ky\":%d,\"glint\":%d,\"sound\":\"%s\",\"rate\":%d,\"consumed\":%d,\"hold\":%d,\"active\":%d}\n",
                    f, nameOf(v.main), v.mainX, v.mainY, nameOf(v.marks), v.marksX, v.marksY, v.glint, soundName(s), s == Sound::None ? 0 : rate, consumed, hold, r.active ? 1 : 0);
        if (scr) { Oam o[OamCount]; oamFor(v, WindowUnit, 0, NAV_SPRITE_REPLY_PALETTE, o); upload(v); draw(o, screen.data()); std::fwrite(screen.data(), 1, screen.size(), scr); }
    }
    if (scr) std::fclose(scr);
    return 0;
}
"""

# --------------------------------------------------------------------------- the approved clip
# opt_huh.py (ds/agent-coordination-20260916/hud-system/nothing-paused/src), Huh._simulate
# and build.py's option-2 sound mixing, transcribed. Frame f of the clip; a press at
# clip frame p is taken at f = p + 1 (the glance tick).
HOLD, HOLD_FIRST = 30, 70
CLIP_PITCHES = [1.0, 1.06, 0.97, 1.09, 1.02, 0.95, 1.05, 1.0]


def clip_simulate(presses, first_ever, horizon):
    out = {}
    pops, hms, clouds = [], [], []
    ep = None
    first_left = first_ever
    for f in range(horizon):
        for p in presses:
            if f != p + 1:
                continue
            if ep is None:
                ep = {'start': f, 'last': f, 'first': first_left, 'hops': []}
                first_left = False
                pops.append(f + 2)
                hms.append((f + 2, 0))
                if ep['first']:
                    clouds.append(f + 20)
            else:
                ep['last'] = f
                ep['hops'].append(f)
                hms.append((f, len(ep['hops'])))
        if ep is None:
            out[f] = None
            continue
        end_hold = ep['last'] + (HOLD_FIRST if ep['first'] else HOLD)
        if ep['first']:
            end_hold = max(end_hold, ep['start'] + 20 + 50)
        st = {'q': None, 'ticks': False, 'cloud': None}
        q0 = ep['start'] + 2
        if f >= q0:
            k = f - q0
            frame, dy = 'rest', 0
            if k == 0:
                frame = 'small'
            elif k <= 2:
                dy = -2
            elif k <= 4:
                dy = -1
            for h in ep['hops']:
                kk = f - h
                if 0 <= kk < 6:
                    dy = min(dy, (-2, -2, -1, -1, 0, 0)[kk])
            if f >= end_hold:
                frame = 'small' if f == end_hold else None
            show_q = True
            if ep['first']:
                c0, c1 = ep['start'] + 20, end_hold - 4
                if c0 - 1 <= f <= c1:
                    show_q = False
                    kc = f - c0
                    if f == c0 - 1 or f == c1:
                        st['cloud'] = ('small', 0, 0)
                    else:
                        st['cloud'] = ('rest', -1 if 1 <= kc <= 2 else 0, kc)
                elif c1 < f:
                    show_q = False
            if show_q and frame is not None:
                st['q'] = (frame, dy)
            st['ticks'] = 0 <= k < 4
        out[f] = st
        if f > end_hold:
            ep = None
            out[f] = None
    sounds = {}
    last = -99
    for k, i in sorted(hms):
        if k - last < 8:
            continue
        sounds[k] = ('Question', 1024) if i == 0 else ('Hm', round(1024 * CLIP_PITCHES[i % 8]))
        last = k
    for k in clouds:
        sounds.setdefault(k, ('Plip', 1024))
    return out, sounds


def clip_view(st, anchor, cloud):
    """The clip's render() as frame names and places."""
    ax, ay = anchor
    v = {'main': '-', 'mx': 0, 'my': 0, 'marks': '-', 'kx': 0, 'ky': 0, 'glint': -1}
    if st is None:
        return v
    if st['q'] is not None:
        frame, dy = st['q']
        name, (w, h) = ('QSmall', (12, 13)) if frame == 'small' else ('QRest', (16, 21))
        v.update(main=name, mx=ax + (16 - w) // 2, my=ay + (21 - h) + dy)
    # the clip's marks round the "?" (three dashes over it, arcs beside it) are out: the "?" stands alone
    if st['cloud'] is not None:
        kind, dy, kc = st['cloud']
        cx, cy = cloud
        if kind == 'small':
            v.update(main='CloudSmall', mx=cx + 2, my=cy + 12)
        else:
            g = kc - 8
            v.update(main='Cloud', mx=cx, my=cy + dy, glint=g if 0 <= g < 34 else -1)
    return v


SCENES = [
    ('a', 'first press ever', 190, [36], True, True),
    ('b', 'a normal press', 150, [36], False, True),
    ('c', 'hammering', 300, [36, 45, 54, 63, 72, 81, 156], False, True),
    ('d', 'a press while a folder opens', 180, [40], False, False),
]
# The Action RPGs folder of the clip at rest (objcells at b4285850d, tick 398:
# arena (49,22)-(147,114)): its box's right edge and top on screen. The clip put
# the "?" at (x1 - 3, max(24, y0 - 12)) and the thought at (x1 - 11, max(22, y0 - 17)).
CLIP_X1, CLIP_Y0 = 179, 42
CLIP_ANCHOR = [176, 30, 168, 25]


# --------------------------------------------------------------------------- plumbing
def compile_driver(workdir, header_dir):
    src = workdir / "driver.cpp"
    src.write_text(DRIVER)
    exe = workdir / "driver"
    r = subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", "-I", str(header_dir), "-I", str(ARM9 / "source"), "-I", str(ROOT / "universal" / "include"),
                        "-o", str(exe), str(src)], capture_output=True, text=True)
    if r.returncode:
        return None, r.stderr
    return exe, ""


def run_scene(exe, frames, first, taps, x1=CLIP_X1, y0=CLIP_Y0, screens=None, leaves=()):
    spec = ",".join([f"{f}:{1 if looked else 0}" for f, looked in taps] + [f"L{f}" for f in leaves])
    args = [str(exe), "scene", str(frames), "1" if first else "0", str(x1), str(y0), spec]
    if screens:
        args.append(str(screens))
    out = subprocess.run(args, capture_output=True, text=True, check=True).stdout.splitlines()
    head = json.loads(out[0])
    return head["anchor"], [json.loads(l) for l in out[1:]]


class Checks:
    def __init__(self):
        self.failures = []

    def check(self, ok, what):
        if not ok:
            self.failures.append(what)
        return ok


def grid_index(rows):
    return [[build_art.LEGEND.index(ch) for ch in r] for r in rows]


GRIDS = {
    "QRest": build_art.Q_REST, "QSmall": build_art.Q_SMALL, "TicksPop": build_art.TICKS_POP,
    "TicksShake": build_art.TICKS_SHAKE, "Cloud": build_art.cloud_rest(), "CloudSmall": build_art.CLOUD_SMALL,
}


def grid_screen(row):
    """What the view should look like: the authored grids placed by hand."""
    scr = bytearray(256 * 192)

    def put(name, x, y, glint=-1):
        idx = grid_index(GRIDS[name])
        if name == "Cloud" and glint >= 0:
            glass = build_art.glass_rows()
            for r, (gy, a, b) in enumerate(glass):
                gx = build_art.GLINT_X0 + glint - (gy - glass[0][0])
                if a <= gx <= b:
                    idx[gy][gx] = build_art.LEGEND.index("h")
        for gy, line in enumerate(idx):
            for gx, c in enumerate(line):
                sx, sy = x + gx, y + gy
                if c and 0 <= sx < 256 and 0 <= sy < 192 and not scr[sy * 256 + sx]:
                    scr[sy * 256 + sx] = c

    if row["marks"] != "-":
        put(row["marks"], row["kx"], row["ky"])
    if row["main"] != "-":
        put(row["main"], row["mx"], row["my"], row["glint"])
    return bytes(scr)


# --------------------------------------------------------------------------- the checks
def run_checks(exe, c, verbose=True):
    def say(msg):
        if verbose:
            print(msg)

    # approved: the four scenes
    for sid, title, n, presses, first, looks in SCENES:
        taps = [(p + 1, looks) for p in presses]
        anchor, rows = run_scene(exe, n, first, taps)
        c.check(anchor == CLIP_ANCHOR, f"scene {sid}: anchor {anchor} is not the clip's {CLIP_ANCHOR}")
        ref, ref_sounds = clip_simulate(presses, first, n)
        a = (anchor[0], anchor[1]); cl = (anchor[2], anchor[3])
        bad = 0
        for row in rows:
            f = row["f"]
            want = clip_view(ref[f], a, cl)
            got = {k: row[k] for k in ("main", "mx", "my", "marks", "kx", "ky", "glint")}
            if got != want:
                if bad < 3:
                    c.check(False, f"scene {sid} f{f}: {got} != clip {want}")
                bad += 1
            snd = (row["sound"], row["rate"]) if row["sound"] != "-" else None
            if snd != ref_sounds.get(f):
                c.check(False, f"scene {sid} f{f}: sound {snd} != clip {ref_sounds.get(f)}")
        c.check(bad == 0, f"scene {sid}: {bad} frames differ from the approved clip")
        # no marks round the "?", and a further tap is still answered: the "?" hops on the tap's own frame
        c.check(all(row["marks"] == "-" for row in rows), f"scene {sid}: marks round the ?")
        for t in [p + 1 for p in presses[1:]]:
            if rows[t - 1]["active"] and rows[t - 1]["main"] == "QRest" and rows[t]["main"] == "QRest":
                c.check(rows[t]["my"] < anchor[1], f"scene {sid}: the tap at f{t} does not hop the ?")
        say(f"approved scene {sid} ({title}): {n} frames match the clip")

    # the anchor keeps the reply off the status bar and on the screen
    for x1, y0 in [(250, 5), (10, 30), (140, 200), (256, 0)]:
        anchor, _ = run_scene(exe, 1, False, [], x1=x1, y0=y0)
        qx, qy, cx, cy = anchor
        c.check(qy - 5 >= 20 and cy - 1 >= 20, f"anchor for box ({x1},{y0}) reaches the status bar: {anchor}")
        c.check(qx - 4 >= 0 and qx + 20 <= 256 and cx >= 0 and cx + 40 <= 256, f"anchor for box ({x1},{y0}) leaves the screen: {anchor}")
    say("anchor: the clip's places; never over the status bar or off screen")

    # the turning case: the same place whether the tap finds it edge-on or facing us
    # (its boxes over a turn, measured with replyscene: edge-on (118,139), facing (61,195))
    def casebox(x0, x1, size):
        return list(map(int, subprocess.run([str(exe), "casebox", str(x0), str(x1), str(size)], capture_output=True, text=True, check=True).stdout.split()))
    edge, face = casebox(118, 139, 4096), casebox(61, 195, 4096)
    c.check(all(abs(a - b) <= 2 for a, b in zip(edge, face)), f"the case's reply moves with its turn: edge-on {edge}, facing {face}")
    c.check(face[0] >= 195 - 3, f"the case's reply would sit on its cover: {face}")
    zoomed = casebox(40, 216, 6144)
    c.check(zoomed[0] > face[0] and zoomed[1] <= face[1], f"the zoomed case's reply does not move out with it: {zoomed} vs {face}")
    say("the turning case: one place for the reply through the whole turn, and out of the way when zoomed")

    # the top screen changes owner under the reply: it pops away now, on its own small frame
    _, rows = run_scene(exe, 80, False, [(10, True)], leaves=[25])
    shown = [(r["f"], r["main"]) for r in rows if r["main"] != "-"]
    c.check(shown and shown[-1] == (26, "QSmall") and not [x for x in shown if x[0] > 26], f"a '?' told to leave at 25 did not pop away on its small frame at 26: {shown[-3:]}")
    _, rows = run_scene(exe, 80, False, [(10, True)], leaves=[10])
    shown = [(r["f"], r["main"]) for r in rows if r["main"] != "-"]
    heard = [r["sound"] for r in rows if r["sound"] != "-"]
    c.check([m for _, m in shown][:1] == ["QSmall"] and shown[-1][1] == "QSmall" and heard == ["Question"],
            f"a reply told to leave before it popped must still pop (and be heard), then leave: {shown} {heard}")
    _, rows = run_scene(exe, 200, True, [(10, True)], leaves=[45])
    after = [(r["f"], r["main"]) for r in rows if r["f"] > 45 and r["main"] != "-"]
    c.check(after and after[0] == (46, "CloudSmall") and len(after) == 1, f"the thought told to leave did not pop away on its small frame: {after[:3]}")
    c.check(not any(r["active"] for r in rows[52:]), "the thought's reply outlived its leave")
    say("leaving: the '?' and the thought pop away on their own small frames when the screen changes owner; never silent")

    # a tap the menu was too busy to answer at once: answered up to a second late, then dropped
    def late(taps, age):
        return int(subprocess.run([str(exe), "late", str(taps), str(age)], capture_output=True, text=True, check=True).stdout)
    c.check(late(1, 0) == 1 and late(3, 60) == 3 and late(2, 61) == 0, "late taps: not answered up to 60 frames, or answered later")
    say("late taps: answered up to a second late, dropped after that")

    # a tap before the pop never steals the "hm?"
    _, rows = run_scene(exe, 60, False, [(10, True), (11, True)])
    q = [r for r in rows if r["sound"] == "Question"]
    c.check(len(q) == 1 and q[0]["f"] == 12, "a tap before the pop stole the question sound")
    c.check(not [r for r in rows if r["sound"] == "Hm"], "a tap before the pop played its own hm")
    say("a tap before the pop leaves the \"hm?\" alone")

    # sound rule: never two within 8 frames; the later one dropped
    rng = random.Random(7)
    for trial in range(200):
        taps, f = [], rng.randint(5, 20)
        for _ in range(rng.randint(1, 12)):
            taps.append((f, rng.random() < 0.8))
            f += rng.choice([1, 2, 3, 5, 7, 8, 9, 12, 20, 31, 40])
        first = rng.random() < 0.3
        _, rows = run_scene(exe, f + 120, first, taps)
        started = [r["f"] for r in rows if r["sound"] != "-"]
        gaps = [b - a for a, b in zip(started, started[1:])]
        if not c.check(all(g >= 8 for g in gaps), f"sound rule broken: starts {started} (taps {taps})"):
            break
    say("sound rule: 200 random tap trains, no two reply sounds within 8 frames")

    # first press: only when the object looked; flag kept when busy
    _, rows = run_scene(exe, 120, True, [(10, False)])
    c.check(not any(r["consumed"] for r in rows), "a busy object's tap consumed the first-press flag")
    c.check(not any(r["main"] in ("Cloud", "CloudSmall") for r in rows), "the thought showed without the object looking")
    c.check(rows[10]["hold"] == 70, "the first tap asked the object for the short hold")
    _, rows = run_scene(exe, 200, True, [(10, False), (60, True)])
    c.check(sum(r["consumed"] for r in rows) == 1 and rows[60]["consumed"] == 1, "the flag was not consumed by the first tap the object took")
    c.check(any(r["main"] == "Cloud" for r in rows[60:]), "the thought did not show on the first looked tap")
    _, rows = run_scene(exe, 260, True, [(10, True), (40, True)])
    leave = max(r["f"] for r in rows if r["main"] in ("Cloud", "CloudSmall"))
    c.check(leave == 40 + 70 - 4, f"a tap during the thought did not extend it (left at f{leave})")
    c.check(rows[40]["hold"] == 70, "a tap during the thought asked for the short hold")
    # the thought leaves at t 66 and the episode would end at t 70: a tap at t 68 (f 78)
    _, rows = run_scene(exe, 260, True, [(10, True), (78, True)])
    c.check(rows[77]["main"] == "-", "the blank frames after the thought are not blank")
    back = [r for r in rows if r["f"] >= 78 and r["main"] in ("QSmall", "QRest")]
    c.check(bool(back) and back[0]["f"] == 78 and back[0]["main"] == "QSmall", "a tap after the thought did not bring the \"?\" back with its pop")
    c.check(rows[78]["hold"] == 30, "a tap after the thought asked for the long hold")
    c.check(max(r["f"] for r in rows if r["active"]) == 78 + 30, "the \"?\" after the thought does not hold 30 frames")
    say("first press: once, only while the object looks; extends; hands back to the \"?\"")

    # palette: the stage tones (1/16 steps) of the three themes' object stages,
    # measured from the product-true stage plates (shadow-floor lane,
    # work/stage-<theme>.bin, both de-band fields), and each theme's bottom
    # background's top-left pixel (Home's `flat`)
    themes = {
        "cinnamoroll": ([(418, 450, 465), (417, 448, 463)], 0x7FFF,
                        {1: (7, 8, 12), 2: (31, 31, 31), 3: (22, 24, 30), 4: (31, 12, 25), 5: (28, 28, 28), 6: (5, 6, 9), 7: (31, 31, 31)}),
        "persona": ([(243, 239, 239), (246, 242, 242)], 0x801A, {1: (5, 5, 8), 3: (25, 24, 29), 4: (31, 0, 0)}),
        "white": ([(444, 444, 444), (442, 442, 442)], 0xEB5A, {1: (8, 8, 11), 3: (25, 25, 30), 4: (31, 12, 25)}),
    }
    for name, (tones, backdrop, want) in themes.items():
        for tone in tones:
            out = subprocess.run([str(exe), "palette", *map(str, tone), f"{backdrop:04x}"], capture_output=True, text=True, check=True).stdout.split()
            pal = [int(x, 16) for x in out]
            for i, rgb in want.items():
                got = (pal[i] & 31, (pal[i] >> 5) & 31, (pal[i] >> 10) & 31)
                # Cinnamoroll is the approved palette: exact on both de-band fields.
                # Elsewhere the two fields may sit either side of a rounding step.
                slack = 0 if name == "cinnamoroll" or i == 4 else 1
                c.check(all(abs(a - b) <= slack for a, b in zip(got, rgb)), f"palette {name} (tone {tone})[{i}] = {got}, want {rgb}")
    plates = pathlib.Path(os.environ.get("SHADOW_PLATES", "no-plates"))
    if plates.exists():
        for name, (tones, _, _) in themes.items():
            for field, tone in enumerate(tones):
                out = subprocess.run([str(exe), "tone", str(plates / f"stage-{name}.bin"), str(field)], capture_output=True, text=True, check=True).stdout.split()
                c.check(tuple(map(int, out)) == tone, f"stageTone({name} field {field}) = {out}, the test says {tone}")
    say("palette: the approved Cinnamoroll colours; Persona's red key; white; the same for both de-band fields")

    # the sprite budget: one division of the top screen's sprite layer, checked
    # at compile time in C and C++; a place that overlaps must not compile
    budget = (ARM9 / "source" / "navSpriteBudget.h").read_text()
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        def compiles(text, lang):
            (td / "navSpriteBudget.h").write_text(text)
            src = td / ("b.c" if lang == "c" else "b.cpp")
            src.write_text('#include "navSpriteBudget.h"\nint main(void) { return 0; }\n')
            cmd = ["cc", "-std=c11"] if lang == "c" else ["c++", "-std=gnu++17"]
            return subprocess.run(cmd + ["-Werror", "-I", str(td), "-o", str(td / "b"), str(src)], capture_output=True).returncode == 0
        c.check(compiles(budget, "c") and compiles(budget, "c++"), "navSpriteBudget.h does not compile in C and C++")
        # HUD step 2 is the layout (the status piece as 16-colour tiles with its own
        # palette, the notice at 2-5 KB); the division before it still checks out.
        c.check("#define NAV_SPRITE_HUD_STEP2 1" in budget, "navSpriteBudget.h is not on HUD step 2's layout")
        before = budget.replace("#define NAV_SPRITE_HUD_STEP2 1", "#define NAV_SPRITE_HUD_STEP2 0")
        c.check(compiles(before, "c") and compiles(before, "c++"), "navSpriteBudget.h's division before HUD step 2 no longer holds")
        c.check(not compiles(budget.replace(
            "#define NAV_SPRITE_STATUS_BYTES   (2 * 1024)", "#define NAV_SPRITE_STATUS_BYTES   (4 * 1024)"), "c++"),
            "navSpriteBudget.h lets a step-2 status piece run into the notice lane")
        for what, old_, new_ in [("the reply over the volume HUD", "#define NAV_SPRITE_REPLY_BYTE     (12 * 1024)", "#define NAV_SPRITE_REPLY_BYTE     (11 * 1024)"),
                                 ("the status piece on the reply's palette", "#define NAV_SPRITE_STATUS_PALETTE 13", "#define NAV_SPRITE_STATUS_PALETTE 14"),
                                 ("the status piece on the notice's palette", "#define NAV_SPRITE_STATUS_PALETTE 13", "#define NAV_SPRITE_STATUS_PALETTE 15"),
                                 ("the reply on the notice's OAM", "#define NAV_SPRITE_REPLY_OAM      8", "#define NAV_SPRITE_REPLY_OAM      6"),
                                 ("the reply on the notice's palette", "#define NAV_SPRITE_REPLY_PALETTE  14", "#define NAV_SPRITE_REPLY_PALETTE  15"),
                                 ("the notice over the volume pill", "#define NAV_SPRITE_NOTICE_BYTES   (3 * 1024)", "#define NAV_SPRITE_NOTICE_BYTES   (7 * 1024)")]:
            c.check(old_ in budget and not compiles(budget.replace(old_, new_), "c++") and not compiles(budget.replace(old_, new_), "c"),
                    f"navSpriteBudget.h lets through {what}")
    say("sprite budget: status, volume, reply and the notice (HUD step 2) inside bank I, OAM and the palettes, no two overlapping; seven overlaps refuse to compile")

    # art: header == grids, and every view through OAM + 1D tiles == the grids
    with tempfile.TemporaryDirectory() as td:
        scr = pathlib.Path(td) / "s.bin"
        for sid, title, n, presses, first, looks in SCENES:
            _, rows = run_scene(exe, n, first, [(p + 1, looks) for p in presses], screens=scr)
            data = scr.read_bytes()
            bad = 0
            for row in rows:
                f = row["f"]
                if data[f * 49152:(f + 1) * 49152] != grid_screen(row):
                    bad += 1
            c.check(bad == 0, f"scene {sid}: {bad} frames drawn through OAM and tiles differ from the grids")
    say("art: every frame of every scene, drawn through its OAM words and 1D tiles, is the authored grid")


def main():
    r = subprocess.run([sys.executable, str(TOOLS / "build_art.py"), "--check"], capture_output=True, text=True)
    print(r.stdout.strip() or r.stderr.strip())
    if r.returncode:
        print("FAIL")
        return 1
    global TMP_EXE
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        exe, err = compile_driver(td, ARM9 / "source")
        if not exe:
            print(err)
            print("FAIL: driver does not compile")
            return 1
        TMP_EXE = exe
        c = Checks()
        run_checks(exe, c)
        for f in c.failures:
            print("  FAIL:", f)
        if c.failures:
            print("FAIL")
            return 1
        print("PASS")
        # negative controls, every time: each mutation must make the checks fail
        header = (ARM9 / "source" / "navPowerReply.h").read_text()
        mutations = [
            ("the pop one tick late", "constexpr int PopAt = 2;", "constexpr int PopAt = 3;"),
            ("a shorter hold", "constexpr int HoldTicks = 30;", "constexpr int HoldTicks = 28;"),
            ("no sound rule", "if (anySound && clock - lastSound < uint32_t(SoundGap)) return;", ""),
            ("busy consumes the flag", "first = firstEver && objectLooked;", "first = firstEver;"),
            ("a tap restarts the pop", "if (first && cloudGone && qFrom == PopAt) qFrom = t;", "qFrom = t;"),
            ("the glint runs the other way", "const int y = GlassTop + r, x = GlintX0 + step - r;", "const int y = GlassTop + r, x = GlintX0 + step + r - 10;"),
            ("the hop a pixel short", "constexpr int8_t Hop[6] = {-2, -2, -1, -1, 0, 0};", "constexpr int8_t Hop[6] = {-1, -2, -1, -1, 0, 0};"),
            ("the marks back", "#define POWER_REPLY_MARKS 0", "#define POWER_REPLY_MARKS 1"),
            ("a tap without a hop", "        hop = t;\n", ""),
            ("the ? in the marks' unit", "windowUnit + MainUnit", "windowUnit + MarksUnit"),
            ("a warmer shade", "ShadeDepth[3] = {6, 6, 1}", "ShadeDepth[3] = {6, 5, 1}"),
            ("the thought 1 px lower", "a.cy = std::max(BarBottom + 3, y0 - 17);", "a.cy = std::max(BarBottom + 3, y0 - 16);"),
        ]
        failed_as_required = 0
        for what, old, new in mutations:
            if old not in header:
                print(f"  negative control '{what}': pattern not found")
                return 1
            mdir = td / "mut"
            if mdir.exists():
                shutil.rmtree(mdir)
            mdir.mkdir()
            (mdir / "navPowerReply.h").write_text(header.replace(old, new, 1))
            shutil.copy(ARM9 / "source" / "navPowerReplyArt.h", mdir / "navPowerReplyArt.h")
            mexe, err = compile_driver(mdir, mdir)
            if not mexe:
                print(f"  negative control '{what}': does not compile")
                return 1
            TMP_EXE = mexe
            mc = Checks()
            run_checks(mexe, mc, verbose=False)
            if mc.failures:
                failed_as_required += 1
                print(f"  negative control '{what}': fails as required ({mc.failures[0][:90]})")
            else:
                print(f"  negative control '{what}': STILL PASSES")
        TMP_EXE = exe
        if failed_as_required != len(mutations):
            print("FAIL: a negative control passed")
            return 1
        print(f"negative controls: all {len(mutations)} fail as they must")
        return 0


TMP_EXE = None
if __name__ == "__main__":
    sys.exit(main())
