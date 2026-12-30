#!/usr/bin/env python3
"""Add the music to the sound route's test program and seal it (HGI1).

  soundtest_pack.py RAW PCM RATE OUT
  soundtest_pack.py --verify IMAGE

RAW   retail/homeguest/soundtest/soundtest.raw (the program, no music)
PCM   signed 16-bit little-endian mono samples at the ring's rate, fades already in them
RATE  their sample rate in Hz, written into the image for the record (the ring plays at 32,728 Hz)
OUT   the image for the card: _nds/nds-bootstrap/home/soundtest.hgi

The program names the place of its music in the word after its 64-byte header. The music is a 16-byte
header ('SNDM', sample count, rate, 0) and the samples. Fails loudly on anything unexpected.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hgi_seal

MUSIC_MAGIC = 0x4D444E53
GUEST_MAX = 0x1C0000   # the loader's fit guard fails at 1,792 KiB


def fail(msg):
    raise SystemExit("soundtest_pack: FAIL: " + msg)


def pack(raw, pcm, rate):
    if len(raw) < 68 or struct.unpack_from("<I", raw, 0)[0] != hgi_seal.MAGIC:
        fail("RAW is not the test program")
    at = struct.unpack_from("<I", raw, 64)[0]
    if at % 32 or at < len(raw) or at > len(raw) + 32:
        fail("the program's music offset %d does not follow its %d bytes" % (at, len(raw)))
    if not pcm or len(pcm) % 2:
        fail("PCM must be a whole number of 16-bit samples")
    samples = len(pcm) // 2
    img = bytearray(raw) + bytes(at - len(raw)) + struct.pack("<IIII", MUSIC_MAGIC, samples, rate, 0) + pcm
    if len(img) > GUEST_MAX:
        fail("image of %d bytes is over the loader's %d" % (len(img), GUEST_MAX))
    return hgi_seal.seal(bytes(img)), at, samples


def verify(img):
    ok, info = hgi_seal.verify(img)
    if not ok:
        fail("the image's size or check word is wrong: %s" % info)
    at = struct.unpack_from("<I", img, 64)[0]
    magic, samples, rate, zero = struct.unpack_from("<IIII", img, at)
    if magic != MUSIC_MAGIC or zero or at + 16 + samples * 2 > len(img) or len(img) - (at + 16 + samples * 2) > 3:
        fail("no music where the program expects it")
    flags = struct.unpack_from("<I", img, 36)[0]
    if flags != 4:
        fail("header flags %d, expected 4 (the second sound processor)" % flags)
    info.update(music_at=at, samples=samples, rate=rate, seconds=round(samples / rate, 3))
    return info


def main(argv):
    if len(argv) == 3 and argv[1] == "--verify":
        print("OK " + str(verify(open(argv[2], "rb").read())))
        return 0
    if len(argv) != 5:
        print(__doc__)
        return 2
    img, at, samples = pack(open(argv[1], "rb").read(), open(argv[2], "rb").read(), int(argv[3]))
    if os.path.exists(argv[4]):
        fail("%s exists already; name a new file" % argv[4])
    open(argv[4], "wb").write(img)
    print("sealed %s %s" % (argv[4], verify(img)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
