#!/usr/bin/env python3
"""Review pictures of the productionised POWER-tap reply ("huh?").

  review.py sheets OUT      the art at 8x in each theme's palette, and 1x on the
                            three themes (Cinnamoroll, Persona 5, stock white)
  review.py clip OUT        the final result as a 3x and a 1x MP4 with sound:
                            the option clip's four scenes plus Back and the case
  review.py frames OUT      every frame of the clip as 1x PNG strips for review

Every top-screen pixel comes from the product: the objects from replyscene
(this directory; NavObject::State + paint + Look, the case raster), the reply
from the same harness drawing the real tiles through their OAM words with the
theme's palette from PowerReply::palette(), all composited onto the
product-true stage plates exactly as ThemeTextures::drawObjectRect blends
(a==31 copies, else (fg*a + bg*(32-a)) >> 5), OBJs opaque on top, the two
de-band fields averaged at the end. The status bar, bottom screens, music and
theme sounds are the option clip's own (its npl/sfx/build modules, read-only).
The reply's sounds are read from the bank the menu loads (replyfx.bin).
"""
import os
import pathlib
import struct
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LOCAL = ROOT.parent                                      # console-additions-20260911
DS = LOCAL / "ds"
NP = DS / "agent-coordination-20260916" / "hud-system" / "nothing-paused"
SF = DS / "agent-coordination-20260916" / "shadow-floor" / "work"
sys.path.insert(0, str(NP / "src"))
sys.path.insert(0, str(HERE))
import npl      # noqa: E402  (the option clip's compositing library, read-only)
import sfx      # noqa: E402
import build as optbuild  # noqa: E402
import build_art  # noqa: E402
import build_sounds  # noqa: E402

SCRATCH = pathlib.Path(os.environ.get("REPLY_SCRATCH", "/tmp/replyscene"))
ART_DIRS = ":".join(str(p) for p in [NP / "work" / "art", DS / "top-nongame-20260916" / "oracle" / "art",
                                      DS / "top-nongame-20260916" / "folder-papers-personality-20260919" / "work" / "art"])
THEMES = {
    "cinnamoroll": dict(box=DS / "top-nongame-20260916" / "oracle" / "themes" / "cinnamoroll", backdrop=0x7FFF, bar=True),
    "persona": dict(box=DS / "top-nongame-20260916" / "oracle" / "themes" / "persona", backdrop=0x801A, bar=False),
    "white": dict(box=ROOT / "romsel_dsimenutheme" / "nitrofiles" / "themes" / "dsi" / "white" / "grf", backdrop=0xEB5A, bar=False),
}
TITLE = {"cinnamoroll": "Cinnamoroll", "persona": "Persona 5", "white": "stock white"}
CASE_ART = DS / "rig-responsive" / "sd" / "_nds" / "TWiLightMenu" / "caseart" / "ASPE.bin"
T0 = 400                                                  # a scene's frame 0: the object arrived long ago


# ----------------------------------------------------------------------------- the harness
def harness():
    exe = SCRATCH / "replyscene"
    SCRATCH.mkdir(parents=True, exist_ok=True)
    src = HERE / "replyscene.cpp"
    if not exe.exists() or exe.stat().st_mtime < max(p.stat().st_mtime for p in [src, *(ROOT / "romsel_dsimenutheme" / "arm9" / "source").glob("nav*.h")]):
        subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "-I", str(ROOT / "romsel_dsimenutheme" / "arm9" / "source"),
                        "-I", str(ROOT / "romsel_dsimenutheme" / "arm9" / "include"), "-I", str(ROOT / "universal" / "include"),
                        "-o", str(exe), str(src)], check=True)
    return exe


def plate(theme):
    raw = np.fromfile(SF / f"stage-{theme}.bin", dtype="<u2")
    f0, f1 = npl.lanes(raw[:256 * 192].reshape(192, 256)), npl.lanes(raw[256 * 192:].reshape(192, 256))
    if THEMES[theme]["bar"]:
        bar = npl.status_bar()
        f0[:20] = bar
        f1[:20] = bar
    return f0, f1


def tone(theme):
    """PowerReply::stageTone() in 1/16 steps: the de-band fields averaged (the
    menu reads the undithered stage, ThemeTextures::objectTopBorder())."""
    raw = np.fromfile(SF / f"stage-{theme}.bin", dtype="<u2").astype(np.int64)
    out = []
    for fi in (0, 1):
        f = raw[fi * 256 * 192:(fi + 1) * 256 * 192].reshape(192, 256)[20:172:2, 32:224:2]
        out.append([int(((f >> (5 * i)) & 31).sum() * 16 // f.size) for i in range(3)])
    return [(a + b) // 2 for a, b in zip(*out)]


def run_scene(name, theme, script):
    exe = harness()
    out = SCRATCH / f"{name}-{theme}"
    t = THEMES[theme]
    subprocess.run([str(exe), str(out), str(t["box"]), ART_DIRS, ",".join(map(str, tone(theme))), f"{t['backdrop']:04x}", script],
                   check=True, stdout=subprocess.DEVNULL)
    return out


class Scene:
    """One harness run: the arena cells, the sprite layers, the log."""

    def __init__(self, prefix):
        self.cells = npl.Cells(str(prefix) + ".cells")
        self.pal = npl.lanes(np.fromfile(str(prefix) + ".pal", dtype="<u2"))
        self.log = [l.rstrip("\n").split("\t") for l in open(str(prefix) + ".tsv")]
        self.cols = {k: i for i, k in enumerate(self.log[0])}
        self.log = self.log[1:]
        self.layers = []
        data = open(str(prefix) + ".obj", "rb").read()
        at, cur = 0, np.zeros((192, 256), np.uint8)
        while at < len(data):
            changed = data[at]; at += 1
            if changed:
                cur = np.frombuffer(data, np.uint8, 256 * 192, at).reshape(192, 256).copy(); at += 256 * 192
            self.layers.append(cur)

    def row(self, tick):
        return {k: self.log[tick][i] for k, i in self.cols.items()}

    def top(self, tick, theme):
        f0, f1 = plate(theme)
        c = self.cells.at(tick)
        npl.composite_object(f0, c)
        npl.composite_object(f1, c)
        layer = self.layers[tick]
        m = layer > 0
        for f in (f0, f1):
            f[m] = self.pal[layer[m]]
        return npl.fields_to_rgb(f0, f1), layer


# ----------------------------------------------------------------------------- scenes of the clip
# (name, title, frames, script builder, bottom, first press)
def folder_script(taps, n, first=False):
    s = f"0:folder=action-rpgs/maplestory," + ",".join(f"{T0 + p + 1}:tap" for p in taps) + f",{T0 + n + 5}:end"
    return ("0:first," if first else "") + s


A_FRAME_D, LISTING = 36, optbuild.LISTING
D0 = optbuild.A_TICK_D - A_FRAME_D                          # scene d's frame 0 (the design's own tick numbers)
SCENES = [
    ("a", "first press ever", 190, folder_script([36], 190, first=True), "folder"),
    ("b", "a normal press", 150, folder_script([36], 150), "folder"),
    ("c", "hammering, a pause, one more", 300, folder_script([36, 45, 54, 63, 72, 81, 156], 300), "folder"),
    ("d", "a press while a folder opens", 180,
     f"0:folder=none/dir/dir/dir,{optbuild.A_TICK_D}:enter,{optbuild.A_TICK_D + LISTING}:back,{D0 + 40 + 1}:tap,{D0 + 185}:end", "open"),
    ("e", "Back (leans by placement)", 150, f"0:back,{T0 + 37}:tap,{T0 + 155}:end", "back"),
    ("f", "the case, in Details", 150, f"0:case={CASE_ART},{T0 + 37}:tap,{T0 + 155}:end", "case"),
]
BOTTOMS = {"folder": "v59-cinna-folder-footer-1x.png", "back": "arrow-rest-1x.png", "case": "v59-case-rest-1x.png"}
TAPS = {"a": [36], "b": [36], "c": [36, 45, 54, 63, 72, 81, 156], "d": [40], "e": [36], "f": [36]}


def scene_frames(sid, n, script, kind, theme="cinnamoroll"):
    prefix = run_scene(sid, theme, script)
    sc = Scene(prefix)
    start = D0 if sid == "d" else T0
    opened = optbuild.OpenScene(str(prefix) + ".cells", A_FRAME_D) if kind == "open" else None
    bottom = None if kind == "open" else npl.capture(BOTTOMS[kind])[1]
    frames, layers, rows = [], [], []
    for f in range(n):
        top, layer = sc.top(start + f, theme)
        if opened is not None and f >= opened.commit:          # the page strip, as the clip stamped it
            m, src = opened.pager
            top = top.copy()
            top[m] = npl.to8(src)[m]
        bot = npl.to8(opened.bottom(f)) if opened is not None else npl.to8(bottom)
        frames.append((top, bot))
        layers.append(layer)
        rows.append(sc.row(start + f))
    return frames, layers, rows, sc


# ----------------------------------------------------------------------------- sound
def bank_sounds():
    data = (ROOT / "romsel_dsimenutheme" / "nitrofiles" / "sound" / "replyfx.bin").read_bytes()
    return [p[4].astype(np.float64) / 32768.0 for p in build_sounds.parse(data)]


def play_at(x, rate_q10):
    """A bank sample as maxmod plays it at `rate` (1024 = as recorded), at the clip's 32 kHz."""
    src_rate = build_sounds.SR * rate_q10 / 1024
    n = int(round(len(x) * sfx.SR / src_rate))
    t = np.arange(n) * src_rate / sfx.SR
    i = np.clip(t.astype(int), 0, len(x) - 1)
    j = np.clip(i + 1, 0, len(x) - 1)
    fr = t - i
    return x[i] * (1 - fr) + x[j] * fr


# ----------------------------------------------------------------------------- the clip
def clip(outdir):
    outdir = pathlib.Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    bank = bank_sounds()
    tops, bots, caps, marks, audio, all_rows = [], [], [], [], [], []
    offset = 0
    for sid, title, n, script, kind in SCENES:
        frames, layers, rows, _ = scene_frames(sid, n, script, kind)
        taps = TAPS[sid]
        for f, (t, b) in enumerate(frames):
            tops.append(t); bots.append(b)
            caps.append(("huh?", f"{sid})  {title}"))
            m = ["POWER"] if any(0 <= f - p < 6 for p in taps) else []
            if sid == "d" and 0 <= f - A_FRAME_D < 6:
                m.append("A")
            marks.append(m)
            r = rows[f]
            if r["sound"] != "-":
                which = {"Question": 0, "Hm": 1, "Plip": 2}[r["sound"]]
                audio.append((offset + f, play_at(bank[which], int(r["rate"])), r["sound"]))
        if sid == "d":
            audio.append((offset + A_FRAME_D, sfx.theme_sfx("select"), "theme select (A)"))
        all_rows.append((sid, rows))
        offset += n
    # The console plays music and effects at the same gain; the option clip had
    # the music at 0.42 against effects at 1. Mixed here as the console will.
    mix = sfx.Mix(offset, bgm_gain=1.0)
    for k, x, what in audio:
        mix.add(k, x, what)
    wav = outdir / "huh-production.wav"
    mix.write(str(wav))
    outs = []
    for k in (3, 1):
        imgs = [npl.stack(tops[i], bots[i], caps[i][0], k, caps[i][1], marks[i]) for i in range(offset)]
        out = outdir / f"huh-production-{k}x.mp4"
        npl.encode(imgs, str(out), str(wav))
        outs.append(out)
    np.save(SCRATCH / "clip-tops.npy", np.stack(tops))
    return outs, all_rows, audio


# ----------------------------------------------------------------------------- sheets
def art_sheet(out):
    """Every frame at 8x (nearest; a review view of the tiles, not an asset),
    one row per theme palette, with a 1-texel grid."""
    frames = [("QSmall", build_art.Q_SMALL), ("QRest", build_art.Q_REST), ("TicksPop", build_art.TICKS_POP),
              ("TicksShake", build_art.TICKS_SHAKE), ("CloudSmall", build_art.CLOUD_SMALL), ("Cloud", build_art.cloud_rest()),
              ("Cloud glint 17", None)]
    K, PAD = 8, 24
    exe = harness()
    rows = []
    for theme in THEMES:
        out_pal = subprocess.run([str(exe), "/dev/null", str(THEMES[theme]["box"]), ART_DIRS, ",".join(map(str, tone(theme))),
                                  f"{THEMES[theme]['backdrop']:04x}", "0:end"], capture_output=True)
        pal = npl.lanes(np.fromfile("/dev/null.pal", dtype="<u2")) if False else None
        # the palette the product computes, via a 1-tick harness run
        prefix = run_scene("pal", theme, "0:end")
        pal = npl.lanes(np.fromfile(str(prefix) + ".pal", dtype="<u2"))
        # behind each frame: a checker of the theme's own stage tone, so the
        # ink outline and the white fill are judged against what they sit on
        st = np.array(tone(theme)) / 16.0
        bg = np.array([np.clip(st * 255 / 31, 0, 255), np.clip(st * 255 / 31 * 0.92, 0, 255)], np.uint8)
        tiles = []
        for name, grid in frames:
            if grid is None:
                grid = [list(r) for r in build_art.cloud_rest()]
                glass = build_art.glass_rows()
                for r_i, (gy, a, b) in enumerate(glass):
                    gx = build_art.GLINT_X0 + 17 - (gy - glass[0][0])
                    if a <= gx <= b:
                        grid[gy][gx] = "h"
                grid = ["".join(r) for r in grid]
            idx = np.array([[build_art.LEGEND.index(c) for c in r] for r in grid])
            h, w = idx.shape
            img = np.zeros((h * K, w * K, 3), np.uint8)
            for y in range(h):
                for x in range(w):
                    col = bg[(x + y) & 1] if idx[y, x] == 0 else (pal[idx[y, x]] * 255 // 31).astype(np.uint8)
                    img[y * K:(y + 1) * K, x * K:(x + 1) * K] = col
            img[::K, :] = (img[::K, :] * 0.8).astype(np.uint8)
            img[:, ::K] = (img[:, ::K] * 0.8).astype(np.uint8)
            tiles.append((name, img))
        sw = np.zeros((2 * K * 2, 8 * K * 3, 3), np.uint8)
        for i in range(1, 8):
            sw[:, (i - 1) * K * 3:i * K * 3 - 4] = (pal[i] * 255 // 31).astype(np.uint8)
        tiles.append(("palette 1-7: ink fill shade key rim glass glint", sw[:, :7 * K * 3]))
        rows.append((theme, tiles))
    W = PAD + sum(t[1].shape[1] + PAD for t in rows[0][1][:-1]) + 40
    H = PAD + sum(max(t[1].shape[0] for t in r[1]) + PAD + 30 for r in rows) + 40
    sheet = Image.new("RGB", (W, H), (22, 22, 26))
    d = ImageDraw.Draw(sheet)
    d.text((PAD, 10), "huh? - the reply's frames at 8x in each theme's palette (review magnification; the assets are 1x tiles)", fill=(230, 230, 230), font=npl.font(18, True))
    y = 44
    for theme, tiles in rows:
        d.text((PAD, y), TITLE[theme], fill=(200, 200, 210), font=npl.font(16, True))
        y += 26
        x = PAD
        for name, img in tiles[:-1]:
            sheet.paste(Image.fromarray(img), (x, y))
            d.text((x, y + img.shape[0] + 2), name, fill=(170, 170, 180), font=npl.font(13))
            x += img.shape[1] + PAD
        name, img = tiles[-1]
        sheet.paste(Image.fromarray(img), (PAD + 296, y + 130))
        d.text((PAD + 296, y + 130 + img.shape[0] + 2), name, fill=(170, 170, 180), font=npl.font(13))
        y += max(t[1].shape[0] for t in tiles) + PAD + 8
    sheet.save(out)
    return out


def theme_sheet(out):
    """The top screen at 1x on each theme: the "?" at rest, a further tap (shake
    arcs), and the first-press thought with its glint; plus the look itself."""
    shots = []
    for theme in THEMES:
        prefix = run_scene("sheet", theme, folder_script([36], 190, first=True))
        sc = Scene(prefix)
        row = []
        for f, label in [(T0 + 30, "at rest"), (T0 + 44, "the look + \"?\""), (T0 + 80, "first press: the thought"), (T0 + 90, "its glint")]:
            top, _ = sc.top(f, theme)
            row.append((label, top))
        prefix2 = run_scene("sheet2", theme, folder_script([36, 45], 150))
        sc2 = Scene(prefix2)
        top, _ = sc2.top(T0 + 47, theme)
        row.insert(3, ("a further tap", top))
        shots.append((theme, row))
    PAD = 12
    W = PAD + 5 * (256 + PAD)
    H = 30 + len(shots) * (192 + 40)
    sheet = Image.new("RGB", (W, H), (22, 22, 26))
    d = ImageDraw.Draw(sheet)
    d.text((PAD, 6), "huh? at 1x (native pixels) on three themes", fill=(230, 230, 230), font=npl.font(14, True))
    y = 30
    for theme, row in shots:
        x = PAD
        for label, img in row:
            sheet.paste(Image.fromarray(img), (x, y))
            d.text((x, y + 194), f"{TITLE[theme]}: {label}", fill=(180, 180, 190), font=npl.font(11))
            x += 256 + PAD
        y += 192 + 40
    sheet.save(out)
    return out


def check():
    """Every scene against its untapped twin: identical until the tap, identical
    again once the look and the reply are over; the reply never on the bar."""
    ok = True
    for sid, title, n, script, kind in SCENES:
        twin_script = ",".join(p for p in script.split(",") if not p.endswith(":tap") and p != "0:first")
        a, b = Scene(run_scene(sid, "cinnamoroll", script)), Scene(run_scene(sid + "-twin", "cinnamoroll", twin_script))
        start = D0 if sid == "d" else T0
        first_tap = start + TAPS[sid][0] + 1
        # the last tick anything of the reply or the look is still moving
        busy = [t for t in range(start, start + n) if a.row(t)["active"] == "1" or a.row(t)["lookYaw"] != "0" or a.row(t)["lookPerk"] != "0"]
        last_busy = max(busy) if busy else start
        same = [np.array_equal(a.top(t, "cinnamoroll")[0], b.top(t, "cinnamoroll")[0]) for t in range(start, start + n)]
        diff_before = [start + i for i in range(first_tap - start) if not same[i]]
        settled = n
        while settled > 0 and same[settled - 1]:
            settled -= 1
        # the papers the look carried settle on their own springs after it: allow them 40 frames
        settle_after = settled - (last_busy + 1 - start)
        on_bar = [t for t in range(start, start + n) if a.layers[t][:20].any()]
        yaws = [int(a.row(t)["lookYaw"]) for t in range(start, start + n)]
        step = max(abs(y1 - y0) for y0, y1 in zip(yaws, yaws[1:]))
        good = not diff_before and settled < n and settle_after <= 40 and not on_bar
        ok = ok and good
        print(f"{sid}) {title}: {'ok' if good else 'FAIL'} - the untapped twin's picture before the tap; the look and the reply "
              f"end at frame {last_busy + 1 - start}, the picture is the twin's again from frame {settled} "
              f"({max(0, settle_after)} frames of carried papers settling) to the end; reply on the bar: {len(on_bar)} frames; "
              f"largest look step {step} (of {min(yaws)})" + (f"; differs before the tap at {diff_before[:3]}" if diff_before else ""))
    return ok


def main():
    cmd = sys.argv[1]
    if cmd == "check":
        sys.exit(0 if check() else 1)
    out = pathlib.Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    if cmd == "sheets":
        print(art_sheet(out / "huh-art-8x.png"))
        print(theme_sheet(out / "huh-themes-1x.png"))
    elif cmd == "clip":
        outs, _, audio = clip(out)
        for o in outs:
            print(o)
        for k, _, what in audio:
            print(f"  sound f{k}: {what}")
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
