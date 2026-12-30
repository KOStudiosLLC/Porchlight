#!/usr/bin/env python3
"""Before/after pictures of the card seam at chosen poses (tools/card_seam_test.c).

usage: card_seam_render.py SCREENSHOT OLD_BIN NEW_BIN OUT_DIR REV:FRAME [REV:FRAME...]
SCREENSHOT is a melonDS window capture at 4x (1024 wide, 64 px title bar) whose top
screen becomes the paused picture. Writes per pose: <rev>-<frame>-{old,new}.png (what the
screen shows, 4x nearest) and <rev>-<frame>-{old,new}-holes.png (holes in magenta)."""
import subprocess, sys, struct
from pathlib import Path
import numpy as np
from PIL import Image

shot, old_bin, new_bin, out = Path(sys.argv[1]), sys.argv[2], sys.argv[3], Path(sys.argv[4])
out.mkdir(parents=True, exist_ok=True)
im = np.asarray(Image.open(shot).convert('RGB')).astype(np.int32)
top = im[64 + 2:64 + 768:4, 2:1024:4][:192, :256]            # centre of each 4x4 cell
r, g, b = (top[..., 0] >> 3), (top[..., 1] >> 3), (top[..., 2] >> 3)
pic = (0x8000 | (b << 10) | (g << 5) | r).astype('<u2')
(out / 'picture.rgb555').write_bytes(pic.tobytes())

def load(path):
    raw = path.read_bytes()
    c = np.frombuffer(raw[:98304], '<u2').reshape(192, 256).astype(np.int32)
    k = np.frombuffer(raw[98304:], np.uint8).reshape(192, 256)
    rgb = np.stack([(c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3], -1).astype(np.uint8)
    return rgb, k

for pose in sys.argv[5:]:
    rev, frame = pose.split(':')
    for name, binary in (('old', old_bin), ('new', new_bin)):
        dump = out / f'{rev}-{frame}-{name}.rgb555'
        subprocess.run([binary, '--picture', str(out / 'picture.rgb555'), '--dump', f'{rev}:{frame}:{dump}'],
                       stdout=subprocess.DEVNULL, check=False)
        rgb, k = load(dump)
        Image.fromarray(rgb).resize((1024, 768), Image.NEAREST).save(out / f'{rev}-{frame}-{name}.png')
        diag = rgb.copy(); diag[k == 3] = (255, 0, 255)
        Image.fromarray(diag).resize((1024, 768), Image.NEAREST).save(out / f'{rev}-{frame}-{name}-holes.png')
        dump.unlink()
        print(pose, name, 'holes', int((k == 3).sum()))
