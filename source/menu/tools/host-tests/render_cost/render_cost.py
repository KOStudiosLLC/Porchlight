#!/usr/bin/env python3
"""What each top-screen 3D picture costs the DSi's ARM9, stage by stage, and
what a change to the renderer saves - with the pictures checked identical on
the ARM build itself.

Builds render_cost/driver.cpp (render_model.h: the product's raster, shadow and
object code through the transcribed gameCase.cpp / navObjectScene.cpp /
ThemeTextures.cpp bodies) with devkitARM and the ROM's raster flags, runs each
pose below in armsim.py instruction by instruction, and reports:
  cpu      cycles with every memory access free (ITCM/DTCM/cache-hit speed):
           the figure case_raster_cost.py has always reported;
  133/67   milliseconds with the ARM946E-S memory system (armsim_mem.py: data
           and instruction caches, the write buffer, main RAM at the DS bus
           timings, calibrated against the console's own compose timings), at
           the menu's 133 MHz and at 67 MHz (Home, under nds-bootstrap's lock);
  stages   where the cycles go (render_model.h's RENDER_PHASE marks).
With --before REV the same poses are run on REV's romsel_dsimenutheme/arm9
sources (this tree's driver and model; git archive, nothing checked out) and
the change is printed, and every pose's pictures - the arena and the composed
screen, after the timed frame - must be byte-identical between the two ARM
builds, or the run fails. --after REV prices REV's sources in place of this
tree's, so --before C~1 --after C is commit C's own change. --budget FILE
fails the run if any pose costs more CPU cycles than FILE allows (the guard
run-render-budget.sh; render_budget.txt).

    python3 tools/host-tests/render_cost/render_cost.py [--before REV [--after REV]] [--only TEXT] [--jobs N] [--no-mem] [--fields 1|2]
                                                         [--budget FILE [--budget-control 0.9]]

Needs devkitARM (/opt/devkitpro/devkitARM). Estimates, not measurements: the
console's own navTrace lines are the truth (see the lane's RESULT).
"""
import argparse, concurrent.futures, os, pathlib, struct, subprocess, sys, tempfile, time

HERE = pathlib.Path(__file__).resolve().parent
HOST_TESTS = HERE.parent
ROOT = HOST_TESTS.parents[1]
sys.path.insert(0, str(HOST_TESTS / "case_raster" / "armsim"))
sys.path.insert(0, str(HERE))
import armsim  # noqa: E402
import armsim_mem  # noqa: E402

CXX = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-g++"
FILT = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-c++filt"
FLAGS = ["-O2", "-march=armv5te", "-mtune=arm946e-s", "-marm", "-fomit-frame-pointer", "-ffast-math",
         "-fno-rtti", "-fno-exceptions", "-std=gnu++17", "-fpermissive", "-DARM9",
         "-nostartfiles", "-nostdlib", "-Wl,--no-warn-rwx-segments", "-w"]
STACK = 0x02600000
PHASES = {0: "other", 1: "ground", 2: "build", 3: "raster", 4: "traycache", 5: "halo", 6: "compose", 7: "clear",
          8: "clips", 9: "objpaint", 10: "objcompose", 11: "objtick"}
OPS = ["End", "Fields", "CaseInit", "CaseSet", "CaseTick", "CaseTake", "CaseBack", "CaseChoose", "CaseInput", "CaseQuick",
       "CasePrepare", "CaseReady", "CaseFrame", "ObjInit", "ObjSelect", "ObjAttach", "ObjEnter", "ObjBack", "ObjRelease",
       "ObjMotion", "ObjTick", "Art", "Digest"]
SET = dict(scale=0, details=1, zoom=2, contents=3, fallback=4, yaw=5, automatic=6, wanted=7, age=8)
FOLDER, BACK, APP = 1, 2, 3


def case(*sets):
    return [("CaseInit",)] + [("CaseSet", SET[k], v) for k, v in sets]


# name: (setup, timed). The timed commands are one display frame: its ticks and its picture.
def scenarios():
    s = {}
    for yaw, label in [(-2000, "rest, 22 deg"), (4096, "turning, 45 deg"), (6007, "turning, 66 deg"), (14381, "back, 158 deg")]:
        s[f"case browse: {label}"] = (case(("scale", 4096), ("automatic", 0), ("yaw", yaw)) + [("CaseFrame",)],
                                      [("CaseSet", SET["yaw"], yaw + 64), ("CaseFrame",)])
    s["case browse: auto presentation"] = (case(("scale", 4096)) + [("CaseTick", 120), ("CaseFrame",)], [("CaseTick", 1), ("CaseFrame",)])
    s["case Details: closed, zoomed 1.5x"] = (case(("scale", 4096), ("details", 1), ("automatic", 0), ("zoom", 6144), ("yaw", 3004)) + [("CaseFrame",)],
                                               [("CaseSet", SET["yaw"], 3068), ("CaseFrame",)])
    opening = case(("scale", 4096), ("details", 1)) + [("CaseTick", 2), ("CaseTake",)]
    s["case Details: opening (lid half open)"] = (opening + [("CaseTick", 5), ("CaseFrame",)], [("CaseTick", 1), ("CaseFrame",)])
    s["case Details: open tray, halo (cached)"] = (opening + [("CaseTick", 60), ("CaseFrame",)], [("CaseTick", 1), ("CaseFrame",)])
    manual = opening + [("CaseTick", 40), ("CaseChoose", 0), ("CaseTake",)]
    s["case Details: manual coming out"] = (manual + [("CaseTick", 6), ("CaseFrame",)], [("CaseTick", 1), ("CaseFrame",)])
    s["case Details: manual in hand, turning"] = (manual + [("CaseTick", 40), ("CaseInput", 1, 1, 0), ("CaseTick", 10), ("CaseFrame",)],
                                                   [("CaseInput", 1, 0, 0), ("CaseTick", 1), ("CaseFrame",)])
    card = opening + [("CaseTick", 40), ("CaseChoose", 1), ("CaseTake",)]
    s["case Details: card in hand, zoomed in"] = (card + [("CaseTick", 40), ("CaseInput", 0, 0, 1), ("CaseTick", 40), ("CaseFrame",)],
                                                   [("CaseInput", 1, 1, 1), ("CaseTick", 1), ("CaseFrame",)])
    s["case Details: closing"] = (opening + [("CaseTick", 60), ("CaseBack",), ("CaseTick", 4), ("CaseFrame",)], [("CaseTick", 1), ("CaseFrame",)])
    obj = lambda kind, *more: [("ObjInit",), ("ObjSelect", kind)] + list(more)
    # Motion alone up to the pose (ObjMotion paints nothing), then one untimed
    # paint (it sets up the previous rectangle and the ground layer), then the
    # timed frame. A "2 frames" pose times two ticks: an idle repaints every
    # second tick, so that is one paint's cost over two display frames.
    folder = lambda *more: obj(FOLDER, ("ObjMotion", 1), ("ObjAttach",), *more)
    s["folder: idle (2 frames)"] = (folder(("ObjMotion", 149), ("ObjTick", 1)), [("ObjTick", 2)])
    s["folder: arriving"] = (folder(("ObjMotion", 7), ("ObjTick", 1)), [("ObjTick", 1)])
    s["folder: Enter, opening"] = (folder(("ObjMotion", 150), ("ObjEnter",), ("ObjMotion", 4), ("ObjTick", 1)), [("ObjTick", 1)])
    s["folder: Enter, open (2 frames)"] = (folder(("ObjMotion", 150), ("ObjEnter",), ("ObjMotion", 29), ("ObjTick", 1)), [("ObjTick", 2)])
    s["folder: Back, crouch"] = (folder(("ObjMotion", 150), ("ObjBack",), ("ObjMotion", 2), ("ObjTick", 1)), [("ObjTick", 1)])
    s["folder: Back, hop"] = (folder(("ObjMotion", 150), ("ObjBack",), ("ObjMotion", 8), ("ObjRelease",), ("ObjMotion", 7), ("ObjTick", 1)),
                              [("ObjTick", 1)])
    s["plaque: idle (2 frames)"] = (obj(APP, ("ObjMotion", 149), ("ObjTick", 1)), [("ObjTick", 2)])
    s["arrow: idle (2 frames)"] = (obj(BACK, ("ObjMotion", 149), ("ObjTick", 1)), [("ObjTick", 2)])
    return s


def export(rev, dest):
    blob = subprocess.run(["git", "-C", str(ROOT), "archive", rev, "romsel_dsimenutheme/arm9/source", "romsel_dsimenutheme/arm9/include"],
                          capture_output=True, check=True).stdout
    subprocess.run(["tar", "-x", "-C", str(dest)], input=blob, check=True)
    return dest / "romsel_dsimenutheme" / "arm9"


def build(src, elf):
    r = subprocess.run([CXX, *FLAGS, f"-I{src / 'source'}", f"-I{src / 'include'}", f"-I{HOST_TESTS}", "-T", str(HERE / "link.ld"),
                        str(HERE / "driver.cpp"), "-lgcc", "-o", str(elf)], capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr[-4000:]); sys.exit(f"FAIL: ARM build against {src}")
    return elf


def cmds_blob(cmds):
    out = b""
    for c in cmds:
        args = list(c[1:]) + [0, 0, 0]
        out += struct.pack("<4i", OPS.index(c[0]), *args[:3])
    return out + struct.pack("<4i", 0, 0, 0, 0)


def fresh(elf_path, mode):
    elf = armsim.ELF(elf_path)
    if mode == "cpu":
        sim = armsim.Sim(elf)
    else:
        sim = armsim_mem.Sim(elf)
        sim.enable_memory(clock=133 if mode == "mem133" else 67)
    sim.phase_addr = elf.symbol("rasterPhase")
    return elf, sim


CMDS = 0x02680000


def go(sim, elf, cmds):
    sim.write(CMDS, cmds_blob(cmds)); sim.call(elf.symbol("run"), [CMDS], STACK)


def snapshot(elf_path):
    """The image after its static constructors and makeArt(): every run starts here."""
    elf, sim = fresh(elf_path, "cpu")
    for nm, addr, data in elf.sections:
        if nm == ".init_array":
            for (fp,) in struct.iter_unpack("<I", data):
                sim.call(fp, [], STACK)
    go(sim, elf, [("Art",)])
    return bytes(sim.mem)


def run_one(elf_path, image, setup, timed, mode, fields):
    elf, sim = fresh(elf_path, mode)
    sim.mem[:] = image
    go(sim, elf, [("Fields", fields)] + setup)
    sim.cycles = sim.instructions = 0; sim.by_func.clear(); sim.by_phase.clear()
    if mode != "cpu": sim.reset_memory_stats()
    go(sim, elf, timed)
    result = dict(cycles=sim.cycles, instructions=sim.instructions, phases={k: v[1] for k, v in sim.by_phase.items()},
                  funcs={k: v[1] for k, v in sim.by_func.items()})
    if mode != "cpu": result["memory"] = dict(sim.st)
    go(sim, elf, [("Digest",)])
    result["digest"] = struct.unpack("<4I", sim.read(elf.symbol("digest"), 16))
    return result


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--before", help="git revision to compare with")
    ap.add_argument("--after", help="price this git revision's sources instead of this tree's (with --before: one commit's own change)")
    ap.add_argument("--only", action="append", help="poses whose name contains this (repeatable)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--no-mem", action="store_true", help="CPU cycles only (fast)")
    ap.add_argument("--fields", type=int, default=1, help="de-band fields composed: 1 (the test DSi) or 2")
    ap.add_argument("--funcs", type=int, default=0, help="print the top N functions per pose")
    ap.add_argument("--budget", help="file of 'cycles<TAB>pose' lines: fail if any pose costs this tree more CPU cycles")
    ap.add_argument("--budget-control", type=float, default=0.0,
                    help="with --budget: the budgets scaled by this factor (e.g. 0.9) must be exceeded, proving the check bites")
    args = ap.parse_args()
    if not pathlib.Path(CXX).exists():
        if args.budget: print(f"FAIL: devkitARM not found at {CXX}; the budget needs the ROM's own compiler"); return 1
        print("SKIP: devkitARM not installed"); return 0
    poses = {k: v for k, v in scenarios().items() if not args.only or any(o in k for o in args.only)}
    modes = ["cpu"] if args.no_mem else ["cpu", "mem133", "mem67"]
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        if args.after:
            a = td / "after"; a.mkdir()
            builds = [(args.after, build(export(args.after, a), td / "now.elf"))]
        else:
            builds = [("this tree", build(ROOT / "romsel_dsimenutheme" / "arm9", td / "now.elf"))]
        now = builds[0][0]
        if args.before:
            b = td / "before"; b.mkdir()
            builds.append((args.before, build(export(args.before, b), td / "before.elf")))
        t0 = time.time()
        jobs = {}
        with concurrent.futures.ProcessPoolExecutor(max_workers=args.jobs) as ex:
            images = {label: ex.submit(snapshot, str(elf)) for label, elf in builds}
            images = {label: f.result() for label, f in images.items()}
            for name, (setup, timed) in poses.items():
                for label, elf in builds:
                    for mode in modes:
                        jobs[(name, label, mode)] = ex.submit(run_one, str(elf), images[label], setup, timed, mode, args.fields)
            res = {k: f.result() for k, f in jobs.items()}
    ok = True
    hdr = f"{'pose':<40} {'build':<10} {'cpu cyc':>9} {'ms@133':>7} {'mem@133':>8} {'mem@67':>7}   stages (cpu cycles)"
    print(hdr); print("-" * len(hdr))
    for name in poses:
        for label, _ in builds:
            r = res[(name, label, "cpu")]
            m133 = res.get((name, label, "mem133")); m67 = res.get((name, label, "mem67"))
            st = "  ".join(f"{PHASES.get(k, k)} {v}" for k, v in sorted(r["phases"].items(), key=lambda kv: -kv[1]) if v)
            print(f"{name[:40]:<40} {label[:10]:<10} {r['cycles']:9d} {r['cycles'] / 133.056e3:7.2f} "
                  f"{(m133['cycles'] / 133.056e3 if m133 else 0):8.2f} {(m67['cycles'] / 67.028e3 if m67 else 0):7.2f}   {st}")
            if args.funcs:
                for fn, c in sorted(r["funcs"].items(), key=lambda kv: -kv[1])[:args.funcs]:
                    dem = subprocess.run([FILT, fn], capture_output=True, text=True).stdout.strip()
                    print(f"{'':>12}{c:9d}  {dem[:100]}")
        if len(builds) == 2:
            a, b = res[(name, now, "cpu")], res[(name, builds[1][0], "cpu")]
            line = f"{'':<40} {'change':<10} {a['cycles'] - b['cycles']:+9d} ({(a['cycles'] - b['cycles']) / b['cycles'] * 100:+.1f}%)"
            if "mem133" in modes:
                ma, mb = res[(name, now, "mem133")], res[(name, builds[1][0], "mem133")]
                line += f"  with memory {(ma['cycles'] - mb['cycles']) / 133.056e3:+.2f} ms ({(ma['cycles'] - mb['cycles']) / mb['cycles'] * 100:+.1f}%)"
            same = all(res[(name, now, m)]["digest"] == res[(name, builds[1][0], m)]["digest"] for m in modes)
            line += "  pictures " + ("identical" if same else "DIFFER")
            ok &= same
            print(line)
    print(f"\n{len(poses)} poses, {len(builds)} builds, modes {', '.join(modes)}, {args.fields} field(s): {time.time() - t0:.0f} s")
    if len(builds) == 2:
        print("ARM pictures identical at every pose" if ok else "FAIL: an ARM picture differs between the two builds")
    if args.budget:
        ok &= check_budget(args, poses, lambda name: res[(name, now, "cpu")]["cycles"])
    return 0 if ok else 1


def check_budget(args, poses, cycles):
    budget = {}
    for line in open(args.budget):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("#"): continue
        c, name = line.split("\t", 1); budget[name] = int(c)
    ok = True
    for name in poses:
        if name not in budget: print(f"FAIL budget: '{name}' has no budget in {args.budget}"); ok = False; continue
        c, b = cycles(name), budget[name]
        print(f"{'OVER' if c > b else 'ok':4} {name[:40]:<40} {c:9d} of {b:9d} cycles ({c * 100 / b:5.1f}%)")
        if c > b: ok = False
    for name in budget:
        if name not in poses and not args.only: print(f"FAIL budget: '{name}' is not a pose"); ok = False
    if args.budget_control:
        caught = sum(1 for n in poses if n in budget and cycles(n) > budget[n] * args.budget_control)
        if not caught: print(f"FAIL budget control: budgets x{args.budget_control} pass every pose - the check does not bite"); ok = False
        else: print(f"control: budgets x{args.budget_control} are exceeded by {caught} of {len(poses)} poses, as they must be")
    print(("PASS" if ok else "FAIL") + f" render budget: {len(poses)} poses against {args.budget}")
    return ok


if __name__ == "__main__":
    sys.exit(main())
