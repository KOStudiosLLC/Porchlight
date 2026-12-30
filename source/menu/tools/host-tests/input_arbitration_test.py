#!/usr/bin/env python3
"""The shortcut registry and its arbiter: build, run, and prove the test can fail.

  python3 tools/host-tests/input_arbitration_test.py [--only NAME] [--jobs N] [--keep] [--verbose]

Every shortcut in the menu, Home and games is one row of
universal/include/common/navShortcutTable.h; universal/include/common/
navInputArbiter.h decides what each press means (the laws L1-L10) and checks
the whole table for collisions. The design is in
ds/agent-coordination-20260916/input-arbitration (DESIGN.md, COLLISIONS.md);
nothing here reads it, so this runs in an exported tree on its own.

1. The test: tools/host-tests/input_arbitration_test.cpp against the real
   headers, with -Wall -Wextra -Werror and the address and undefined-behaviour
   sanitizers (clang++; g++ without them if clang++ is missing). It drives every
   row in every context under every combination of the conditions its rows
   mention, then replays the same scripts the way the menu wires the arbiter
   (its own samplers masked by the arbiter's claims) and requires the same
   decisions. It must print "0 failures" and exit 0.
2. A device-shaped compile: the same headers for the DSi's ARM9 (ARM946E-S,
   Thumb, -Os, no exceptions, no RTTI, no cites), reporting code and data size.
   Skipped, and said so, if this clang cannot target ARM.
3. Negative controls: each breaks ONE rule in a scratch copy of the header or
   the table (most of them are the menu's own old behaviour), rebuilds, and
   must make the named families FAIL. A control that still passes fails this
   run. N1-N29 break a law; W1-W7 break the wiring the menu relies on.

Writes only into a temporary directory. Exit 0 only if everything passed.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
COMMON = ROOT / "universal" / "include" / "common"
SOURCES = {
    "navInputArbiter.h": COMMON / "navInputArbiter.h",
    "navShortcutTable.h": COMMON / "navShortcutTable.h",
    "input_arbitration_test.cpp": HERE / "input_arbitration_test.cpp",
}

APP_START = '    T::P(ActAppStart, KStart, T::Ma, PrioAction, T::PH, NAVARB_CITE("manual main.cpp:434")),'

# name, file, old text (must occur exactly once), new text, tags that must FAIL, what it models
CONTROLS = [
    ("D1-modal-legacy-delivery", "navShortcutTable.h",
     "0, 0, src, weight, flags, cite};", "0, 0, src, weight, (uint8_t)(flags | Legacy), cite};",
     ["C"], "dialogs must deliver registry intents, not legacy raw edges"),
    ("D2-confirm-live-while-opening", "navShortcutTable.h",
     "return Row{a, Press, prio, key, 0, ctx, needs, unless, 0, 0, src, weight, flags, cite};",
     "return Row{a, Press, prio, key, 0, ctx, needs & ~FPromptShown, unless, 0, 0, src, weight, flags, cite};",
     ["C-modal-early-tap"], "a dialog's confirm is live before its buttons are shown: an A tapped during the opening confirms"),
    ("N1-no-chord-window", "navInputArbiter.h",
     "if ((live & ~k & ~chordKeys_) == 0) { pendKey_ = k; pendAt_ = now_; claimed_ |= k; continue; }",
     "if (false) { pendKey_ = k; pendAt_ = now_; claimed_ |= k; continue; }",
     ["F4", "C-lock-hold"], "shoulders act on the press: no chord can form"),
    ("N2-lock-on-formation", "navInputArbiter.h",
     "if (rows_[row].kind == Chord) { emit_(row, rows_[row].keys, SrcPhysical); chordDone_ = true; }",
     "if (rows_[row].kind == Chord || rows_[row].kind == ChordHold) { emit_(row, rows_[row].keys, SrcPhysical); chordDone_ = true; }",
     ["C-lock-quick", "F4"], "the old lock: L+R toggles it the moment the chord forms"),
    ("N3-third-key-ignored", "navInputArbiter.h",
     "if (chordRow_ >= 0) { swallowed += popcount(down); poisonAll_(live); return; }",
     "if (false) { swallowed += popcount(down); poisonAll_(live); return; }",
     ["F5"], "a key pressed during a formed chord is taken as itself"),
    ("N4-modifier-on-press", "navInputArbiter.h",
     "modAt_ = now_; modUsed_ = false;\n            d &= ~modKey_;",
     "modAt_ = now_; emit_(find_(Tap, modKey_, 0, SrcPhysical), modKey_, SrcPhysical); modUsed_ = true;\n            d &= ~modKey_;",
     ["C-select-details", "C-select-home", "F2", "F10"],
     "the old Details and Home: SELECT acts on its press (gameOverview.cpp, home_themed.c)"),
    ("N5-no-tap-limit", "navInputArbiter.h",
     "if (!modUsed_ && now_ - modAt_ <= TapMax)",
     "if (!modUsed_)",
     ["C-select-long", "F2"], "the old Browse: a SELECT held any length opens the menu on release"),
    ("N6-stale-keys-live", "navInputArbiter.h",
     "prev_ = stale_ = held & Physical;",
     "prev_ = stale_ = 0; (void)held;",
     ["F7"], "a key held into a new screen acts there"),
    ("N7-computer-completes-chord", "navInputArbiter.h",
     "if (phys || busy()) { refusedRemote += popcount(remote); return; }",
     "if (pendKey_ && chordFor_(pendKey_ | (remote & chordKeys_)) >= 0) { form_(chordFor_(pendKey_ | (remote & chordKeys_))); return; }\n"
     "        if (phys || busy()) { refusedRemote += popcount(remote); return; }",
     ["F8"], "a computer's press completes the owner's chord"),
    ("N8-drop-pending", "navInputArbiter.h",
     "if (!partnerOnly) flushPend_();",
     "if (!partnerOnly) pendKey_ = 0;",
     ["C-page-rollover", "F6"], "the old shoulders: another key inside the window drops the page"),
    ("N9-A-hold-lift", "navShortcutTable.h", APP_START,
     APP_START + '\n    Row{ActLift, Hold, PrioAction, KA, 0, ctxBit(CtxBrowse), FLibrary, 0, 24, 0, SrcPhysical, Normal, 0, "neg: A-hold lifts"},',
     ["LINT", "F13"], "a lift on a held A: every A in Browse would wait for its release"),
    ("N10-duplicate-trigger", "navShortcutTable.h", APP_START,
     APP_START + '\n    T::P(ActCaseAuto, KX, T::Br, PrioAction, T::PH, NAVARB_CITE("neg: a second X in Browse"), FLibrary),',
     ["LINT"], "two shortcuts answer X in Browse"),
    ("N11-menu-row-in-game", "navShortcutTable.h",
     "T::Tp(ActSelectMenu, KSelect, T::Br | T::Rc,",
     "T::Tp(ActSelectMenu, KSelect, T::Br | T::Rc | T::Gm,",
     ["LINT", "F9"], "a menu shortcut reaches inside a game"),
    ("N12-short-lock-hold", "navShortcutTable.h",
     "T::CH(ActHookHold, KL | KR, T::Br | T::Rc, Arbiter::ConsequentialHold, Consequential,",
     "T::CH(ActHookHold, KL | KR, T::Br | T::Rc, 5, Consequential,",
     ["LINT", "C-lock-hold"], "a consequential toggle without a real hold"),
    ("N13-late-partner-acts", "navInputArbiter.h",
     "++swallowed; poisonAll_(live); return;   // too late to be a chord (L4)",
     "lateKey_ = 0;",
     ["C-lock-late", "F4"], "a shoulder after the window pages too (page, then page back)"),
    ("N14-both-fire", "navInputArbiter.h",
     "            candRow[cands] = (uint8_t)row; candBit[cands] = (uint8_t)popcount(k - 1); ++cands;\n",
     "            deliverPress_(k, false); continue;\n",
     ["C-same-frame"], "same-frame presses all act (navigate and act in one sample)"),
    ("N15-stale-intents-kept", "navInputArbiter.h",
     "if (out.gen == gen_ || (out.flags & CrossesView)) return true;",
     "return true;",
     ["F15"], "an A decided on the old page acts on the new one"),
    ("N16-computer-may-lock", "navShortcutTable.h",
     "return Row{a, ChordHold, PrioAction, keys, 0, ctx, needs, unless, frames, 0, PH, weight, 0, cite};",
     "return Row{a, ChordHold, PrioAction, keys, 0, ctx, needs, unless, frames, 0, PR, weight, 0, cite};",
     ["LINT"], "a computer allowed on the lock"),
    ("N17-power-hold-row", "navShortcutTable.h", APP_START,
     APP_START + '\n    T::Ev(ActPowerReply, EPowerHold, 0, T::PowerMenu, NAVARB_CITE("neg: POWER hold")),',
     ["LINT"], "POWER hold used by a shortcut (the engine never reads it either: F11 stays green)"),
    ("N18-delete-before-shown", "navShortcutTable.h",
     "FPromptShown | FCanDelete, FReadOnly, 0, Destructive),",
     "FCanDelete, FReadOnly, 0, Destructive),",
     ["LINT", "C-delete"], "the old prompt: an A held through its intro deletes"),
    ("N19-new-game-hotkey-collides", "navShortcutTable.h",
     "T::Ex(ActGameScreenSwap, KL | KR | KUp | KX, T::Gm, 60, Exception, Normal,",
     "T::Ex(ActGameScreenSwap, KL | KR, T::Gm, 60, Exception, Normal,",
     ["LINT"], "a game hotkey inside two others, not named"),
    ("N20-stale-exception", "navShortcutTable.h",
     "T::Ex(ActGamePreciseDown, KSelect | KDown, T::Gm, 0, Exception, Normal,",
     "T::Ex(ActGamePreciseDown, KSelect | KDown | KR, T::Gm, 0, Exception, Normal,",
     ["LINT"], "a named exception that no longer matches anything"),
    ("N21-select-press-in-details", "navShortcutTable.h", APP_START,
     APP_START + '\n    T::P(ActCoverInspect, KSelect, T::De, PrioAction, T::PH, NAVARB_CITE("neg: SELECT on press")),',
     ["LINT"], "the old Details row: SELECT as a press where SELECT is a modifier"),
    ("N22-repeat-under-modifier", "navInputArbiter.h",
     "            repKey_ = 0; repRow_ = -1;                       // no repeats under a modifier\n",
     "",
     ["C-repeat-select"], "an arrow keeps repeating while SELECT is held for brightness"),
    ("N23-power-flushes", "navInputArbiter.h",
     "emit_(eventFor_(EPowerTap, 0), EPowerTap, SrcHardware);",
     "if (pendKey_) flushPend_(); emit_(eventFor_(EPowerTap, 0), EPowerTap, SrcHardware);",
     ["F11"], "a POWER tap lets a waiting shoulder page first"),
    ("N24-no-tap-grace", "navInputArbiter.h",
     "static constexpr uint32_t TapGrace = 2;",
     "static constexpr uint32_t TapGrace = 0;",
     ["C-select-late-report"], "the old SELECT loop: a brightness report that lags SELECT's release opens the menu"),
    ("N25-volume-before-pad", "navInputArbiter.h",
     ["        if (events & EPowerTap) power_(phys, live);   // outranks everything in progress\n",
      "        if (events & LevelEvents) levels_(events & LevelEvents, phys);\n        if (!poison_) timers_(live);"],
     ["        if (events & EPowerTap) power_(phys, live);   // outranks everything in progress\n"
      "        if (events & LevelEvents) levels_(events & LevelEvents, phys);\n",
      "        if (!poison_) timers_(live);"],
     ["C-select-same-frame"], "the first draft's order: a volume event read before a SELECT pressed in the same frame"),
    ("N26-repeats-pile-up", "navInputArbiter.h",
     "if (queuedRow_(repRow_)) ++coalesced;\n            else emit_(repRow_, repKey_, SrcPhysical);",
     "emit_(repRow_, repKey_, SrcPhysical);",
     ["C-repeat-stall"], "the first draft: a held arrow's repeats queue up behind a stalled main loop"),
    ("N27-lock-after-unlink", "navInputArbiter.h",
     "        if (chordRow_ >= 0 && !rowLive(rows_[chordRow_], ctx_, cond_)) {\n",
     "        if (false) {\n",
     ["C-link-drops"], "the computer unlinks half way through the ring, and the lock still lands"),
    ("N28-opposites-do-not-cancel", "navInputArbiter.h",
     "        for (uint32_t pair : Opposites) if ((candKeys & pair) == pair) cancelled |= pair;\n",
     "",
     ["C-same-frame"], "L and R pressed together with no computer linked page forward (the lowest bit wins a tie)"),
    ("N29-grace-ends-before-the-report", "navInputArbiter.h",
     ["            } else if (down) presses_(down, live);\n", "        if (!poison_) timers_(live);\n        remote_(remote, phys);"],
     ["            } else if (down) presses_(down, live);\n            if (!poison_) timers_(live);\n", "        remote_(remote, phys);"],
     ["C-select-late-report"], "the tap's timer runs before the frame's brightness report: a report on the grace's last frame opens the menu"),
    # The wiring the menu relies on (navInputArbiter.h, WIRED MODE).
    ("W1-modifier-claims-nothing", "navInputArbiter.h",
     "            claimed_ |= modKey_ | live;                      // everything held is under it now\n",
     "",
     ["W"], "SELECT goes down but the samplers still see it and the arrow it now holds (the arrow keeps repeating)"),
    ("W2-same-frame-losers-arrive", "navInputArbiter.h",
     "            claimed_ |= candKeys & ~bestKey & Physical;      // the others never arrive at all\n",
     "            (void)candKeys;\n",
     ["W"], "L7 decided one press, but the key catcher still delivers the others"),
    ("W3-waiting-shoulder-unclaimed", "navInputArbiter.h",
     "pendKey_ = k; pendAt_ = now_; claimed_ |= k; continue;",
     "pendKey_ = k; pendAt_ = now_; continue;",
     ["W"], "a shoulder waiting for its partner also reaches the D-pad queue: page now, and again later"),
    ("W4-legacy-ignored", "navInputArbiter.h",
     "const bool legacy = wired_ && (rows_[row].flags & Legacy);",
     "const bool legacy = false;",
     ["W"], "the arbiter takes every press for itself: A, B and the arrows reach a queue nothing reads yet"),
    ("W6-modifier-claims-forgotten", "navInputArbiter.h",
     "            modClaimed_ |= modKey_ | live;\n",
     "",
     ["W"], "the keys held when SELECT goes down are claimed, but not as the modifier's: the menu would let them through"),
    ("W7-events-to-the-main-loop", "navInputArbiter.h",
     "        if (wired_ && r.kind == Event) {\n",
     "        if (false) {\n",
     ["W"], "a volume or brightness pill queued for the main loop, where nothing reads it"),
    ("W5-claims-dropped-at-a-new-screen", "navInputArbiter.h",
     "        ctx_ = (uint8_t)ctx; cond_ = cond; ++gen_; now_ = frame;\n",
     "        ctx_ = (uint8_t)ctx; cond_ = cond; ++gen_; now_ = frame; claimed_ = 0;\n",
     ["W"], "the X of SELECT+X is handed back while held, to the dialog it opened"),
]


def compiler():
    for cxx in ("clang++", "g++"):
        if shutil.which(cxx):
            return cxx
    raise SystemExit("FAIL: no C++ compiler (clang++ or g++) on PATH")


def build(cxx, src_dir, out):
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "-fno-omit-frame-pointer"]
    if cxx == "clang++":
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
    cmd = [cxx, *flags, "-I", str(src_dir), str(src_dir / "input_arbitration_test.cpp"), "-o", str(out)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode == 0, p.stderr


def run(binary):
    p = subprocess.run([str(binary)], capture_output=True, text=True, timeout=900)
    return p.returncode, p.stdout + p.stderr


def device_size(src_dir, scratch):
    probe = scratch / "arm9_probe.cpp"
    probe.write_text(
        '#define NAVARB_NO_CITES 1\n#include "navShortcutTable.h"\n'
        'NavArb::Arbiter g_arb;\n'
        'extern "C" void arb_init() { g_arb.init(NavArb::kShortcuts, NavArb::kShortcutCount); g_arb.setWired(true); }\n'
        'extern "C" void arb_step(unsigned h, unsigned e, unsigned r, unsigned f) { g_arb.step(h, e, r, f); }\n'
        'extern "C" int arb_take(NavArb::Intent *o) { return g_arb.take(*o); }\n'
        'extern "C" int arb_take_nav(NavArb::Intent *o) { return g_arb.takeNav(*o); }\n'
        'extern "C" unsigned arb_claimed() { return g_arb.claimed(); }\n'
        'extern "C" void arb_ctx(unsigned c, unsigned k, unsigned h, unsigned f) { g_arb.setContext(c, k, h, f); }\n'
        'extern "C" unsigned arb_ring() { return g_arb.ring(); }\n')
    obj = scratch / "arm9_probe.o"
    if not shutil.which("clang++"):
        return "SKIP: no clang++ for the ARM9 compile"
    p = subprocess.run(["clang++", "--target=armv5te-none-eabi", "-mcpu=arm946e-s", "-mthumb", "-std=c++17", "-Os",
                        "-fno-exceptions", "-fno-rtti", "-ffreestanding", "-nostdinc++", "-Wall", "-Wextra", "-Werror",
                        "-I", str(src_dir), "-c", str(probe), "-o", str(obj)], capture_output=True, text=True)
    if p.returncode:
        first = (p.stderr.strip().splitlines() or ["no message"])[0]
        return "SKIP: this clang cannot build for ARM946E-S (" + first + ")"
    d = obj.read_bytes()
    shoff = struct.unpack_from("<I", d, 0x20)[0]
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x2E)
    secs = [struct.unpack_from("<IIIIIIIIII", d, shoff + i * shentsize) for i in range(shnum)]
    stro = secs[shstrndx][4]
    totals = {}
    for s in secs:
        end = d.index(b"\0", stro + s[0])
        name = d[stro + s[0]:end].decode()
        for kind in ("text", "rodata", "data", "bss"):
            if name == "." + kind or name.startswith("." + kind + "."):
                totals[kind] = totals.get(kind, 0) + s[5]
    return ("PASS: ARM946E-S Thumb -Os: code %d bytes, table %d bytes, state %d bytes"
            % (totals.get("text", 0), totals.get("rodata", 0), totals.get("data", 0) + totals.get("bss", 0)))


def stage(dest):
    dest.mkdir(parents=True, exist_ok=True)
    for name, path in SOURCES.items():
        if not path.is_file():
            raise SystemExit("FAIL: %s is missing" % path.relative_to(ROOT))
        shutil.copy(path, dest / name)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", help="run only this negative control")
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1), help="controls built at once")
    ap.add_argument("--keep", action="store_true", help="keep the scratch directory")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()
    cxx = compiler()
    scratch = Path(tempfile.mkdtemp(prefix="input-arb-"))
    ok = True
    try:
        real = scratch / "real"
        stage(real)
        if not args.only:
            good, err = build(cxx, real, real / "test")
            if not good:
                print(err)
                raise SystemExit("FAIL: the test does not build")
            code, out = run(real / "test")
            if args.verbose or code:
                print(out)
            else:
                print("\n".join(l for l in out.splitlines() if l.startswith(("PASS:", "input arbitration:"))))
            print("\n".join(l for l in out.splitlines() if l.startswith("SUMMARY:")))
            if code != 0 or not re.search(r"^SUMMARY: \d+ checks, 0 failures$", out, re.M):
                print("FAIL: the test failed on the real header and table")
                ok = False
            else:
                print("PASS: the real header and table (%s)" % cxx)
            print(device_size(real, scratch))

        chosen = [c for c in CONTROLS if not args.only or c[0] == args.only]
        if args.only and not chosen:
            raise SystemExit("FAIL: no negative control named %s" % args.only)

        def control(spec):
            """One broken copy: (caught, report lines)."""
            name, fname, old, new, tags, what = spec
            work = scratch / name
            stage(work)
            text = (work / fname).read_text()
            olds = old if isinstance(old, list) else [old]
            news = new if isinstance(new, list) else [new]
            for o, nw in zip(olds, news):
                n = text.count(o)
                if n != 1:
                    return False, ["FAIL: %s: the mutation's text occurs %d times in %s (must be once)" % (name, n, fname)]
                text = text.replace(o, nw)
            (work / fname).write_text(text)
            good, err = build(cxx, work, work / "test")
            if not good:
                return False, ["FAIL: %s does not build:\n%s" % (name, err[:2000])]
            code, out = run(work / "test")
            failed_tags = set(re.findall(r"^FAIL: \[([A-Za-z0-9-]+)\]", out, re.M))
            missing = [t for t in tags if t not in failed_tags]
            if code == 0 or missing:
                lines = ["FAIL: %s (%s) was not caught: exit %d, failing families %s, expected %s"
                         % (name, what, code, sorted(failed_tags) or "none", tags)]
                if args.verbose:
                    lines.append(out)
                return False, lines
            return True, ["PASS: %s caught by %s  (%s)" % (name, ", ".join(sorted(failed_tags)), what)]

        # Each control builds and runs on its own copy; they run side by side
        # and report in order.
        with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            results = list(pool.map(control, chosen))
        caught = 0
        for good, lines in results:
            caught += good
            print("\n".join(lines))
        print("negative controls: %d of %d caught" % (caught, len(chosen)))
        if caught != len(chosen):
            ok = False
    finally:
        if args.keep:
            print("scratch kept at", scratch)
        else:
            shutil.rmtree(scratch, ignore_errors=True)
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
