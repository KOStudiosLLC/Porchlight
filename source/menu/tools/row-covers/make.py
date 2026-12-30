#!/usr/bin/env python3
"""make.py CASEART_FOLDER OUT : every case's front and spine in 246 colours, in one file at known places (rowCovers.h). Those in English lie in
en/caseart beside it, and go by A2DE+ and A2DE+2542 in the file (rowCovers.h, Name).

The menu shows them while the row runs; once it rests the case's own file is read and takes over. A cover the file does not have,
or has for another picture, the menu makes itself.

  sector 0        "TWRC", version 1, sectors a cover (37), places, first cover's sector, dots across, down, spine
  sector 1 on     a place each, 16 bytes: key (10, ended by 0), form (1 front, 4 spine; 0 free), sum of the picture it was made from
  then            the covers: 246 colours, key, form, sum of its source, sum of itself, 128 x 128 dots, 16 x 128 dots
"""
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

COLOURS, SECTORS, SPARE = 246, 37, 256   # SPARE: free places for what the menu makes itself, games without artwork; 20 bytes each (64 were fewer than a card had of those)
FRONT, SPINE = 128 * 128, 16 * 128


def cover(raw: bytes):
    """(form, source, 37 sectors) of an artwork file, or None."""
    if len(raw) != 32 + 2 * (2 * FRONT + SPINE) or raw[:5] != b"TWCB\1" or raw[5] > 7 or not raw[5] & 1 or raw[12:15] != bytes((128, 128, 16)):
        return None
    dots = np.frombuffer(raw[32:], "<u2") & 0x7FFF
    front, spine = dots[:FRONT].reshape(128, 128), dots[2 * FRONT:].reshape(128, 16)
    form = raw[5] & 5
    if not form & 4:
        spine = np.zeros_like(spine)
    source = (int(front.astype(np.uint64).sum()) + int(spine.astype(np.uint64).sum()) * 3) & 0xFFFFFFFF
    both = np.concatenate([front, spine] if form & 4 else [front], 1)
    rgb = np.stack([(both >> s & 31).astype(np.uint16) * 255 // 31 for s in (0, 5, 10)], -1).astype(np.uint8)
    few = Image.fromarray(rgb).quantize(COLOURS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE, kmeans=2)
    at = np.asarray(few)
    table = np.zeros((COLOURS, 3), np.uint32)
    got = np.array(few.getpalette()[:COLOURS * 3], np.uint32).reshape(-1, 3)
    table[:len(got)] = (got * 31 + 127) // 255
    colour = (0x8000 | table[:, 0] | table[:, 1] << 5 | table[:, 2] << 10).astype("<u2")
    body = at[:, :128].astype(np.uint8).tobytes() + (at[:, 128:].astype(np.uint8).tobytes() if form & 4 else bytes(SPINE))
    own = (int(np.frombuffer(body, "<u4").astype(np.uint64).sum()) + int(colour.astype(np.uint64).sum())) & 0xFFFFFFFF
    return form, source, colour.tobytes(), own, body


def make(files, out):
    """files: (key, bytes of the artwork file)"""
    good = [(k, c) for k, c in ((k, cover(raw)) for k, raw in files) if c and 0 < len(k) < 10]
    places = (len(good) + SPARE + 31) // 32 * 32
    first = 1 + places // 32
    with open(out, "wb") as f:
        f.write(struct.pack("<4s7H", b"TWRC", 1, SECTORS, places, first, 128, 128, 16).ljust(512, b"\0"))
        f.write(b"".join(struct.pack("<10sHI", k.encode(), c[0], c[1]) for k, c in good).ljust(places * 16, b"\0"))
        for k, (form, source, colour, own, body) in good:
            f.write(colour + struct.pack("<10sHII", k.encode(), form, source, own) + body)
    return len(good)


def artwork(folder):
    """(key, bytes) of a caseart folder. A card may say A2DE.BIN where another says A2DE.bin, and the menu asks in capitals."""
    for at, english in ((folder, False), (folder.parent / "en" / folder.name, True)):
        for f in sorted(at.iterdir()) if at.is_dir() else ():
            if f.suffix.lower() == ".bin" and not f.name.startswith("."):
                key = f.stem.upper()
                yield (key[:4] + "+" + key[5:] if english else key), f.read_bytes()


if __name__ == "__main__":
    n = make(artwork(Path(sys.argv[1])), sys.argv[2])
    print(n, "covers,", Path(sys.argv[2]).stat().st_size, "bytes")
