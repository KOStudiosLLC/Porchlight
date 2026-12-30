#!/usr/bin/env python3
"""Case rasteriser against exact perspective: texel error, line bend, barcode.

Builds case_raster_oracle.cpp against the REAL raster headers of this tree
(romsel_dsimenutheme/arm9/source/gameCaseRaster.h + gameCaseInteriorRaster.h,
included unmodified, their GC_* hooks switched on) and renders the case at the
poses it really takes: the automatic presentation loop, a manual spin through
every degree, zoomed out and in, the entrance, opening the case in Details and
each item turned in the hand. Every textured pixel left on screen is compared
with exact perspective (double precision) for its triangle, and a grid texture
measures how far straight lines bend.

    python3 tools/host-tests/case_raster/case_raster_oracle.py            # this tree, pass/fail
    python3 tools/host-tests/case_raster/case_raster_oracle.py --before <git-rev> --sheets
        # also renders <git-rev>'s rasteriser at every pose, compares the two
        # pixel for pixel, and writes before/after image sheets

Art: ds/stage-caseart and ds/stage-caseinside next to the checkout (override
with --art / --inside). Output: build/case-raster-oracle/ (git-ignored).

Pass/fail for this tree, every feed, exterior and interior:
  - where a face is drawn at up to 1.6 texels per pixel (every presentation
    pose), each pixel reads within MAX_PRESENTATION_TEXEL of exact perspective;
  - on every face drawn at up to 8 texels per pixel, each pixel's texel lands
    within MAX_DISPLACEMENT_PX of where exact perspective puts it on screen
    (steeper than that is a sliver: one pixel covers dozens or hundreds of
    texels, and its figure is reported separately, not gated);
  - where a face is drawn at up to 1.6 texels per pixel, grid lines are where
    the exact picture (exact coordinates through the same 2x2 blend) has
    them: p99 within MAX_BEND_P99_PX. Denser than that the blend itself jumps
    at texel centres - a pixel 1/100 texel either side of one reads a
    different pair of texels - so exact coordinates move lines there too;
  - no texel is skipped (a cut) where the 2x2 blend can span every texel;
  - with --before: coverage and every untextured pixel are identical.
"""
import argparse, json, pathlib, shutil, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
LOCAL = ROOT.parent
MAX_PRESENTATION_TEXEL = 1 / 16    # texels, faces at <= 1.6 texels per pixel
MAX_DISPLACEMENT_PX = 1 / 16       # pixels, any textured pixel, any pose
MAX_BEND_P99_PX = 0.10             # pixels, grid line vs the exact picture
# --before takes the rasteriser alone from the other revision. The interior
# scene and the piece in hand come from this tree next to it, because the
# oracle's drawInterior() is gameCase.cpp's as it is now (gameCaseItem.h,
# lane/case-putback-fix), so both builds draw the same scene and differ only in
# how they rasterise it.
BEFORE_ONLY = "gameCaseRaster.h"
FROM_TREE = ["gameCaseInteriorRaster.h", "gameCaseItem.h"]


def build(exe, before_dir):
    cmd = ["c++", "-std=gnu++17", "-O2", "-g", "-Wall", "-Wno-unused-variable",
           "-Wno-unused-but-set-variable", "-Wno-macro-redefined",
           f"-I{HERE}", f"-I{SRC}", "-DGAME_CASE_COST",
           f'-DRASTER_A="{SRC / "gameCaseInteriorRaster.h"}"', f'-DITEM_A="{SRC / "gameCaseItem.h"}"']
    if before_dir:
        cmd.append(f'-DRASTER_B="{before_dir / "gameCaseInteriorRaster.h"}"')
        cmd.append(f'-DITEM_B="{before_dir / "gameCaseItem.h"}"')
    cmd += [str(HERE / "case_raster_oracle.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        sys.exit("FAIL: oracle did not compile")


def fuzz(td, iterations):
    """The real triangle() under ASan+UBSan on random and pathological input."""
    exe = td / "fuzz"
    cmd = ["c++", "-std=gnu++17", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
           f"-I{SRC}", str(HERE / "case_raster_fuzz.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        sys.exit("FAIL: fuzz did not compile")
    r = subprocess.run([str(exe), str(iterations)], capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    if r.returncode:
        sys.stderr.write(r.stderr[-4000:])
        return False
    return True


def extract(rev, dest):
    dest.mkdir(parents=True, exist_ok=True)
    name = BEFORE_ONLY
    blob = subprocess.run(["git", "-C", str(ROOT), "show", f"{rev}:romsel_dsimenutheme/arm9/source/{name}"],
                          capture_output=True)
    if blob.returncode:
        sys.exit(f"FAIL: cannot read {name} at {rev}: {blob.stderr.decode().strip()}")
    (dest / name).write_bytes(blob.stdout)
    if b"GC_SAMPLE" not in blob.stdout:
        sys.exit(f"FAIL: {rev} has no GC_SAMPLE hook; pick a revision that carries it")
    # Next to it, so their "gameCaseRaster.h" is the other revision's.
    for name in FROM_TREE:
        shutil.copyfile(SRC / name, dest / name)


def sheets(out, metrics_names):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("  (PIL missing: no image sheets)")
        return []
    import glob
    made = []
    poses = sorted({pathlib.Path(p).name.split("-grid-")[0] for p in glob.glob(str(out / "*-grid-A.ppm"))})
    if not poses:
        return []
    scale = 2
    def load(p):
        return Image.open(p).convert("RGB") if pathlib.Path(p).exists() else None
    for cover in ["AMCE", "ASPE", "YKWE"]:
        rows = []
        for pose in poses:
            a = load(out / f"{pose}-{cover}-art-A.ppm"); b = load(out / f"{pose}-{cover}-art-B.ppm")
            ga = load(out / f"{pose}-grid-A.ppm"); gb = load(out / f"{pose}-grid-B.ppm")
            if a is None:
                continue
            cells = [c for c in (b, a, gb, ga) if c is not None]
            if b is not None:
                diff = Image.new("RGB", a.size)
                pa, pb, pd = a.load(), b.load(), diff.load()
                for y in range(a.size[1]):
                    for x in range(a.size[0]):
                        d = sum(abs(pa[x, y][k] - pb[x, y][k]) for k in range(3))
                        pd[x, y] = (min(255, d * 2), min(255, d), 0)
                cells.append(diff)
            rows.append((pose, cells))
        if not rows:
            continue
        w, h = rows[0][1][0].size
        cols = max(len(c) for _, c in rows)
        sheet = Image.new("RGB", (cols * w * scale + (cols - 1) * 4, len(rows) * (h * scale + 14)), (24, 24, 28))
        draw = ImageDraw.Draw(sheet)
        for r, (pose, cells) in enumerate(rows):
            y0 = r * (h * scale + 14)
            draw.text((2, y0), pose, fill=(230, 230, 230))
            for c, img in enumerate(cells):
                sheet.paste(img.resize((w * scale, h * scale), Image.NEAREST), (c * (w * scale + 4), y0 + 12))
        path = out / f"sheet-{cover}.png"
        sheet.save(path)
        made.append(path)
        # barcode crops, 6x, before | after
        crops = []
        for pose in poses:
            box_file = out / f"{pose}-{cover}-barcode.txt"
            if not box_file.exists():
                continue
            x0, y0, x1, y1 = map(int, box_file.read_text().split())
            x0, y0, x1, y1 = max(0, x0 - 3), max(0, y0 - 3), min(w - 1, x1 + 3), min(h - 1, y1 + 3)
            a = load(out / f"{pose}-{cover}-art-A.ppm"); b = load(out / f"{pose}-{cover}-art-B.ppm")
            k = 6
            pieces = [im.crop((x0, y0, x1 + 1, y1 + 1)).resize(((x1 - x0 + 1) * k, (y1 - y0 + 1) * k), Image.NEAREST)
                      for im in (b, a) if im is not None]
            crops.append((pose, pieces))
        if crops:
            cw = max(sum(p.size[0] for p in pieces) + 8 * len(pieces) for _, pieces in crops)
            ch = sum(max(p.size[1] for p in pieces) + 16 for _, pieces in crops)
            bar = Image.new("RGB", (cw, ch), (24, 24, 28)); draw = ImageDraw.Draw(bar); y = 0
            for pose, pieces in crops:
                draw.text((2, y), pose + ("   before | after" if len(pieces) == 2 else ""), fill=(230, 230, 230)); x = 0
                for p in pieces:
                    bar.paste(p, (x, y + 14)); x += p.size[0] + 8
                y += max(p.size[1] for p in pieces) + 16
            path = out / f"barcode-{cover}.png"
            bar.save(path)
            made.append(path)
    return made


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--before", help="git revision whose rasteriser to compare against")
    ap.add_argument("--art", default=str(LOCAL / "ds" / "stage-caseart"))
    ap.add_argument("--inside", default=str(LOCAL / "ds" / "stage-caseinside"))
    ap.add_argument("--out", default=str(ROOT / "build" / "case-raster-oracle"))
    ap.add_argument("--quick", action="store_true", help="every 6th pose (a smoke run)")
    ap.add_argument("--sheets", action="store_true", help="write the before/after image sheets")
    args = ap.parse_args()

    art = pathlib.Path(args.art)
    if not (art / "AMCE.bin").exists():
        print(f"SKIP: no staged cover art at {art} (pass --art)")
        return 0
    out = pathlib.Path(args.out)
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        before = None
        if args.before:
            before = td / "before"
            extract(args.before, before)
        if not fuzz(td, 50000 if args.quick else 400000):
            sys.exit("FAIL: the rasteriser faulted under the sanitizers")
        exe = td / "oracle"
        build(exe, before)
        fallback = ROOT / "romsel_dsimenutheme" / "nitrofiles" / "graphics" / "fallback-card-label.bin"
        cmd = [str(exe), str(out), str(art), args.inside, str(fallback)] + (["--quick"] if args.quick else [])
        r = subprocess.run(cmd, capture_output=True, text=True)
        sys.stdout.write(r.stdout)
        if r.returncode:
            sys.stderr.write(r.stderr)
            sys.exit("FAIL: oracle run failed")
    m = json.loads((out / "metrics.json").read_text())

    sides = ["A", "B"] if args.before else ["A"]
    label = {"A": "this tree", "B": f"{args.before}"}
    print(f"\n{m['frames_rendered']} renders per rasteriser, covers {', '.join(m['covers'])}")
    print("columns: texel error (max |du|, max |dv|, p99) over every textured pixel; 'max px' the same as a")
    print("screen displacement (faces at <= 8 texels/px); 'pres tex' the texel error where the face is at")
    print("<= 1.6 texels/px, i.e. turned towards the viewer; 'line'")
    print("the grid lines against exact projection (max, p99) and, at <= 1.6 texels/px, against the exact")
    print("picture drawn through the same filter (p99); 'straight' distance from each line's own best fit;")
    print("'barcode' texel error on the back cover's barcode where the back faces the viewer (<= 1.6 texels/px)")
    print("and 'bar px' its screen displacement at every pose; 'cuts' skipped texels.")
    hdr = f"{'feed':<12} {'raster':<10} {'max |du|':>9} {'max |dv|':>9} {'p99 texel':>9} {'max px':>7} " \
          f"{'pres tex':>8} {'line max':>8} {'line p99':>8} {'vs exact':>8} {'straight':>8} {'barcode':>8} {'bar px':>7} {'cuts':>5}"
    print(hdr); print("-" * len(hdr))
    failures = []
    for feed, d in m["feeds"].items():
        for side in sides:
            s = d[side]
            p99 = max(s["du"]["p99"], s["dv"]["p99"])
            bar = max(s["barcode_du"]["max"], s["barcode_dv"]["max"])
            pres = max(s["presentation_du"]["max"], s["presentation_dv"]["max"])
            print(f"{feed:<12} {label[side][:10]:<10} {s['du']['max']:9.4f} {s['dv']['max']:9.4f} {p99:9.4f} "
                  f"{s['dpx']['max']:7.3f} {pres:8.4f} {s['bend']['max']:8.3f} {s['bend']['p99']:8.3f} "
                  f"{s['presentation_bend_vs_exact']['p99']:8.3f} {s['residual']['max']:8.3f} {bar:8.4f} {s['barcode_px']['max']:7.3f} {s['cuts']:5d}")
            if side == "A":
                if pres > MAX_PRESENTATION_TEXEL:
                    failures.append(f"{feed}: presentation texel error {pres:.4f} > {MAX_PRESENTATION_TEXEL:.4f}")
                if s["dpx"]["max"] > MAX_DISPLACEMENT_PX:
                    failures.append(f"{feed}: displacement {s['dpx']['max']:.4f} px > {MAX_DISPLACEMENT_PX:.4f} ({s['worst_px']})")
                if s["presentation_bend_vs_exact"]["p99"] > MAX_BEND_P99_PX:
                    failures.append(f"{feed}: grid lines p99 {s['presentation_bend_vs_exact']['p99']:.3f} px from the exact picture > {MAX_BEND_P99_PX}")
                if s["cuts"]:
                    failures.append(f"{feed}: {s['cuts']} texels skipped where the blend spans every texel")
        if args.before:
            a = d["A"]
            print(f"{'':<12} identity: coverage differs in {a['alpha_diff_pixels']} px over {a['alpha_diff_frames']} frames; "
                  f"untextured colour differs in {a['solid_diff_pixels']} px over {a['solid_diff_frames']} frames")
            if a["alpha_diff_pixels"] or a["solid_diff_pixels"]:
                failures.append(f"{feed}: coverage or untextured pixels differ from {args.before}")
    outside = {side: sum(d[side]["pixels_outside_their_triangle"] for d in m["feeds"].values()) for side in sides}
    print("\nsliver pixels (> 8 texels/px) the edge walk covers although their centre is outside the"
          " triangle (counted, not measured): " + ", ".join(f"{label[s_][:10]} {outside[s_]}" for s_ in sides))
    sliver = {side: max(d[side]["sliver_dpx"]["max"] for d in m["feeds"].values()) for side in sides}
    print("slivers (> 8 texels/px), largest screen displacement: " + ", ".join(f"{label[s_][:10]} {sliver[s_]:.3f} px" for s_ in sides))
    check = max(d["A"]["oracle_selfcheck_px"] for d in m["feeds"].values())
    print(f"\noracle self-check: the reference built from the vertices the rasteriser receives (1/256 px)"
          f" vs the cover projected in pure 3D double precision: worst {check:.4f} px")
    if check > 0.01:
        failures.append(f"oracle self-check {check:.4f} px > 0.01")
    work = {}
    for side in sides:
        tot = {}
        for feed, d in m["feeds"].items():
            for k, v in d[side]["counters_per_frame"].items():
                tot.setdefault(k, []).append(v)
        work[side] = {k: sum(v) / len(v) for k, v in tot.items()}
    print("\nwork per frame, mean over feeds:")
    keys = ["TriCalls", "Scanlines", "Spans", "TexSpans", "TexPixels", "TexBlend", "TexEdge", "Knots", "SubSpans", "SolidPixels"]
    for side in sides:
        print(f"  {label[side][:10]:<10} " + "  ".join(f"{k}={work[side].get(k, 0):.0f}" for k in keys))
    if args.sheets:
        for p in sheets(out, None):
            print(f"sheet: {p}")
    print(f"metrics: {out / 'metrics.json'}")
    if failures:
        print("FAIL:\n  " + "\n  ".join(failures))
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
