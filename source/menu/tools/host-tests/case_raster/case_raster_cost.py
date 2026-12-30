#!/usr/bin/env python3
"""What the case rasteriser costs on the ARM9, before and after a change.

Builds armsim/driver.cpp - gameCase.cpp's drawExterior/drawInterior glue
around this tree's raster headers - with devkitARM and the ROM's own flags
(-O2 -march=armv5te -mtune=arm946e-s, ARM state as the raster is), runs it
instruction by instruction in armsim.py at the poses below, and counts every
instruction and cycle (ARM946E-S model, see armsim.py). The simulator is
checked at every pose: a second copy of the driver, identical except that
Scene::draw's face sort is a stable insertion sort, is run in the simulator
and on the host and must match byte for byte. (Scene::draw uses std::sort,
which is not stable: libstdc++ on the console and libc++ on the host order
faces of exactly equal depth differently, which moves a handful of pixels
in the open tray. The copy takes the C++ library out of the comparison;
the costs are always the unmodified code's.)

    python3 tools/host-tests/case_raster/case_raster_cost.py --before <git-rev>

Phases: 'shadow' is the ground shadow (stageGround.h through
Scene::groundShadow: the case's, and the piece in hand's when one is out);
'faces' is Scene::draw (the depth clear, the face sort and every triangle);
'setup' is the rest of the frame (clearing coverage, building and projecting
the faces). The console's own counter for all three together is the `raster=`
figure in preview.log's `case: draw mean=...` line (gameCase.cpp); its
`shadow=` figure is the ground's share.
"""
import argparse, pathlib, shutil, struct, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
LOCAL = ROOT.parent
sys.path.insert(0, str(HERE / "armsim"))
import armsim  # noqa: E402

CXX_ARM = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-g++"
ARM_FLAGS = ["-O2", "-march=armv5te", "-mtune=arm946e-s", "-marm", "-fomit-frame-pointer", "-ffast-math",
             "-fno-rtti", "-fno-exceptions", "-std=gnu++17", "-fpermissive", "-DARM9",
             "-nostartfiles", "-nostdlib", "-Wl,--no-warn-rwx-segments"]
CLOCK = 133.056e6


STABLE = ("std::sort(faces,faces+count,[](const Face&a,const Face&b){return a.depth>b.depth;});",
          "for(int i=1;i<count;++i){Face f=faces[i];int k=i;while(k&&faces[k-1].depth<f.depth){faces[k]=faces[k-1];--k;}faces[k]=f;}")
# Since lane/case-putback-fix (38f0855ca) Scene::draw itself keeps faces of equal
# depth in build order, so the ARM and host builds already agree on it and it is
# left as it is. An older revision (--before) still gets STABLE.
ORDERED = "std::sort(faces,faces+count,[](const Face&a,const Face&b){return a.depth>b.depth||(a.depth==b.depth&&a.order<b.order);});"


# The headers that include the raster headers by name: each must sit beside
# the copy it is built with (found anywhere else, it would pull in a second
# copy - "redefinition of Width"). gameCaseItem.h includes
# "gameCaseInteriorRaster.h"; the ground (stageGround.h, with the light it
# reads) includes "gameCaseRaster.h".
BESIDE = ["gameCaseItem.h", "stageGround.h", "stageLight.h"]


def stable_copy(tree, dest):
    """The tree's two raster headers with the face sort made stable, and the
    headers that include them beside them (BESIDE)."""
    dest.mkdir(parents=True, exist_ok=True)
    for nm in ["gameCaseRaster.h", "gameCaseInteriorRaster.h"]:
        text = (pathlib.Path(tree) / nm).read_text()
        if nm == "gameCaseInteriorRaster.h":
            if STABLE[0] in text:
                text = text.replace(STABLE[0], STABLE[1])
            elif ORDERED not in text:
                sys.exit("FAIL: Scene::draw's sort changed; update STABLE/ORDERED in case_raster_cost.py")
        (dest / nm).write_text(text)
    for nm in BESIDE:
        own = pathlib.Path(tree) / nm
        shutil.copyfile(own if own.exists() else SRC / nm, dest / nm)
    return dest


def build(tree, out, name):
    inc = [f"-I{tree}", f"-I{HERE}", f"-I{SRC}"]
    elf = out / f"{name}.elf"
    r = subprocess.run([CXX_ARM, *ARM_FLAGS, *inc, "-T", str(HERE / "armsim" / "link.ld"),
                        str(HERE / "armsim" / "driver.cpp"), "-lgcc", "-o", str(elf)], capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr); sys.exit(f"FAIL: ARM build of {name}")
    host = out / f"{name}-host"
    r = subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", *inc, f"-I{HERE / 'armsim'}",
                        str(HERE / "armsim" / "host_frame.cpp"), "-o", str(host)], capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr); sys.exit(f"FAIL: host build of {name}")
    return elf, host


POSES = [
    # name, yaw, tilt, lift, scale, interior, hinge, extraction, which, itemYaw, itemZoom
    ("rest: front, 22 deg, full size", -2000, -420, 2048, 4096, 0, 0, 0, 1, 0, 4096),
    ("turning: front, 45 deg", 4096, -420, 2048, 4096, 0, 0, 0, 1, 0, 4096),
    ("turning: front, 66 deg", 6007, -420, 2048, 4096, 0, 0, 0, 1, 0, 4096),
    ("turning: back, 158 deg (22 deg)", 14381, -420, 2048, 4096, 0, 0, 0, 1, 0, 4096),
    ("turning: back, 135 deg (45 deg)", 12288, -420, 2048, 4096, 0, 0, 0, 1, 0, 4096),
    ("zoomed in 1.5x, 33 deg", 3004, -420, 2048, 6144, 0, 0, 0, 1, 0, 4096),
    ("Details: opening, lid half open", -2000, -420, 2048, 4096, 1, 2048, 0, 1, 0, 4096),
    ("Details: open tray", -2000, -420, 2048, 4096, 1, 4096, 0, 1, 0, 4096),
    ("Details: manual in hand, 40 deg", -2000, -420, 2048, 4096, 1, 4096, 4096, 0, 3641, 4096),
    ("Details: card zoomed, 320 deg", -2000, -420, 2048, 4096, 1, 4096, 4096, 1, 29127, 6144),
]


def sin_table():
    text = (HERE / "nds_trig_host.h").read_text()
    body = text[text.index("NDS_SIN_LUT[129] = {") + len("NDS_SIN_LUT[129] = {"):]
    return [int(v) for v in body[:body.index("}")].replace("\n", " ").split(",") if v.strip()]


LUT = None


def sin_lerp(a):
    """libnds sinLerp, as nds_trig_host.h reproduces it."""
    global LUT
    LUT = LUT or sin_table()
    a = ((a + 32768) & 0xFFFF) - 32768      # int16 truncation at the call
    a &= 0x7FFF
    def lut(index):
        i = index >> 6; i7 = i & 0x7F; q = i & 0x1FF
        if (i & 0x180) == 0: return LUT[i7]
        if not (i & 0x100): return LUT[128 - i7]
        if q < 384: return -LUT[i7]
        return -LUT[128 - i7]
    lo, hi = lut(a), lut(a + 64)
    v = (lo + (((hi - lo) * (a & 63)) >> 6)) >> 3
    return ((v + 32768) & 0xFFFF) - 32768


def auto_poses(every):
    """gameCase.cpp's automatic presentation loop (flags 7: front, back and
    spine art), one tick per frame after the entrance has settled."""
    scale, velocity, yaw, zoom, age = 0, 0, -2000, 4096, 0
    period = 540
    def tick():
        nonlocal scale, velocity, yaw, zoom, age
        velocity += int((4096 - scale) * 5 / 32) - int(velocity * 5 / 8)
        scale = max(0, min(4352, scale + velocity))
        if abs(4096 - scale) < 16 and abs(velocity) < 8: scale, velocity = 4096, 0
        zoom += (4096 - zoom) if abs(4096 - zoom) < 8 else int((4096 - zoom) / 8)
        age += 1
        phase = age % period
        target = -2000 + phase * 32768 // period - int(sin_lerp(phase * 65536 // period) * 1800 / 4096)
        delta = ((target - yaw + 16384) & 32767) - 16384
        yaw = (yaw + int(delta / 4)) & 32767
    for _ in range(150): tick()
    out = []
    for i in range(period):
        tick()
        if i % every == 0:
            tilt = -420 + int(sin_lerp(age * 36) / 56)
            lift = 2048 + int(sin_lerp(age * 36) / 8)
            out.append((f"auto #{i}", yaw, tilt, lift, scale * zoom // 4096, 0, 0, 0, 1, 0, 4096))
    return out


def load_art(art_dir, inside_dir):
    cover = pathlib.Path(art_dir, "AMCE.bin").read_bytes()[32:32 + (128 * 128 * 2 + 16 * 128) * 2]
    inside = pathlib.Path(inside_dir, "AMCE.bin").read_bytes()[32:32 + 3 * 128 * 128 * 2]
    return cover, inside


def run_pose(elf_path, host, pose, cover, inside, art_dir, inside_dir, tmp, compare=True):
    name, yaw, tilt, lift, scale, interior, hinge, extraction, which, item_yaw, item_zoom = pose
    elf = armsim.ELF(elf_path)
    sim = armsim.Sim(elf)
    sim.phase_addr = elf.symbol("rasterPhase")
    # static constructors (the scene's default member initialisers)
    for nm, addr, data in elf.sections:
        if nm == ".init_array":
            for (fp,) in struct.iter_unpack("<I", data):
                sim.call(fp, [], 0x021F0000)
    COVER, INSIDE, PLASTIC, FRAME, ALPHA, JOB = 0x02100000, 0x02120000, 0x02140000, 0x02160000, 0x02170000, 0x02180000
    sim.write(COVER, cover); sim.write(INSIDE, inside)
    sim.call(elf.symbol("makePlastic"), [PLASTIC], 0x021F0000)    # the tree's own grain
    out = tmp / "host.bin"
    if compare:
        subprocess.run([str(host), str(out), str(yaw), str(tilt), str(lift), str(scale), str(interior), str(hinge),
                        str(extraction), str(which), str(item_yaw), str(item_zoom),
                        str(pathlib.Path(art_dir, "AMCE.bin")), str(pathlib.Path(inside_dir, "AMCE.bin"))], check=True)
    job = struct.pack("<10i", yaw, tilt, lift, scale, interior, hinge, extraction, which, item_yaw, item_zoom)
    job += struct.pack("<9I", COVER, COVER + 32768, COVER + 65536, INSIDE, INSIDE + 32768, INSIDE + 65536, PLASTIC, FRAME, ALPHA)
    job += struct.pack("<i", 0)
    sim.write(JOB, job)
    sim.cycles = sim.instructions = 0; sim.by_func.clear(); sim.by_phase.clear()
    sim.call(elf.symbol("caseFrame"), [JOB], 0x021F0000)
    if not compare:
        return sim, None
    got = sim.read(FRAME, 192 * 152 * 2) + sim.read(ALPHA, 192 * 152)
    return sim, got == out.read_bytes()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--before", help="git revision to compare with")
    ap.add_argument("--art", default=str(LOCAL / "ds" / "stage-caseart"))
    ap.add_argument("--inside", default=str(LOCAL / "ds" / "stage-caseinside"))
    ap.add_argument("--poses", type=int, default=len(POSES), help="first N poses only")
    ap.add_argument("--auto", type=int, default=0, metavar="K",
                    help="instead: every K-th frame of the automatic presentation loop (540 frames)")
    args = ap.parse_args()
    poses = auto_poses(args.auto) if args.auto else POSES[:args.poses]
    if not pathlib.Path(CXX_ARM).exists():
        print("SKIP: devkitARM not installed"); return 0
    cover, inside = load_art(args.art, args.inside)
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        versions = [("this tree", SRC)]
        if args.before:
            b = td / "before"; b.mkdir()
            # The rasteriser alone from the other revision, as the oracle does it:
            # the interior scene and the piece in hand are this tree's (the driver
            # draws gameCase.cpp's interior as it is now, and gameCaseItem.h needs
            # this tree's gameCaseInteriorRaster.h), so the two builds differ only
            # in how they rasterise the same scene.
            nm = "gameCaseRaster.h"
            blob = subprocess.run(["git", "-C", str(ROOT), "show", f"{args.before}:romsel_dsimenutheme/arm9/source/{nm}"],
                                  capture_output=True, check=True).stdout
            (b / nm).write_bytes(blob)
            for nm in ["gameCaseInteriorRaster.h", *BESIDE]:
                shutil.copyfile(SRC / nm, b / nm)
            versions.append((args.before, b))
        builds = []
        for i, (label, tree) in enumerate(versions):
            elf, host = build(tree, td, f"v{i}")
            check_elf, check_host = build(stable_copy(tree, td / f"stable{i}"), td, f"s{i}")
            builds.append((label, elf, host, check_elf, check_host))
        results = {}
        ok = True
        for pose in poses:
            for label, elf, host, check_elf, check_host in builds:
                sim, _ = run_pose(elf, host, pose, cover, inside, args.art, args.inside, td, compare=False)
                _, same = run_pose(check_elf, check_host, pose, cover, inside, args.art, args.inside, td)
                ok &= same
                results[(pose[0], label)] = (sim, same)
        print(f"{'pose':<34} {'raster':<10} {'frame':>6} {'instr':>9} {'cycles':>9} {'ms@133':>7}   "
              f"{'shadow':>8} {'faces':>9} {'setup':>8}")
        for pose in poses:
            for label, *_ in builds:
                sim, same = results[(pose[0], label)]
                ph = sim.by_phase
                print(f"{pose[0][:34]:<34} {label[:10]:<10} {'same' if same else 'DIFF':>6} {sim.instructions:9d} {sim.cycles:9d} "
                      f"{sim.cycles / CLOCK * 1000:7.3f}   {ph.get(1, [0, 0])[1]:8d} {ph.get(2, [0, 0])[1]:9d} {ph.get(0, [0, 0])[1]:8d}")
            if len(builds) == 2:
                a = results[(pose[0], builds[0][0])][0].cycles; b = results[(pose[0], builds[1][0])][0].cycles
                print(f"{'':<34} {'change':<10} {'':>6} {'':>9} {a - b:+9d} {(a - b) / CLOCK * 1000:+7.3f}   ({(a - b) / b * 100:+.1f}%)")
        if len(builds) == 2 and len(poses) > 1:
            a = [results[(p[0], builds[0][0])][0].cycles for p in poses]
            b = [results[(p[0], builds[1][0])][0].cycles for p in poses]
            print(f"\nover these {len(poses)} frames: mean {sum(a) / len(a):.0f} vs {sum(b) / len(b):.0f} cycles "
                  f"({(sum(a) - sum(b)) / sum(b) * 100:+.2f}%); worst frame {max(a)} vs {max(b)} "
                  f"({(max(a) - max(b)) / max(b) * 100:+.2f}%); largest single-frame change "
                  f"{max(x - y for x, y in zip(a, b)):+d} cycles")
        # where the cycles go, first pose
        for label, *_ in builds:
            sim = results[(poses[0][0], label)][0]
            top = sorted(sim.by_func.items(), key=lambda kv: -kv[1][1])[:10]
            print(f"\n{label}: {poses[0][0]}, cycles by function")
            for fn, (n, c) in top:
                dem = subprocess.run(["/opt/devkitpro/devkitARM/bin/arm-none-eabi-c++filt", fn], capture_output=True, text=True).stdout.strip()
                print(f"   {c:9d} cycles {n:9d} instr  {dem[:100]}")
    if not ok:
        print("FAIL: a simulated frame differs from the host build of the same code (see 'frame')")
        return 1
    print("\nsimulator check: at every pose the simulated frame matches the host build byte for byte")
    return 0


if __name__ == "__main__":
    sys.exit(main())
