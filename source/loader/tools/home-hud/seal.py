#!/usr/bin/env python3
"""seal.py <homehud.bin> <supervisor.bin> <out> : the pill's image and behind it the supervisor's, as they lie in the memory (home_hud.h): the
loader reads both in one go. The pill's header gets the file's size, and a word that makes the sum of all words 0 (HsvHudImage.check)."""
import pathlib, struct, sys
ROOM = 0xB7C0                                                  # HSV_HUD_BYTES
b = bytearray(pathlib.Path(sys.argv[1]).read_bytes()); n = len(b); s = pathlib.Path(sys.argv[2]).read_bytes()
if n % 4 or n < 48 or struct.unpack_from('<I', b, 8)[0] != n or n > ROOM: raise SystemExit('homehud: size and header differ')
if len(s) % 4 or len(s) > 0x18000: raise SystemExit('homehud: the supervisor is no image')
b += bytes(ROOM - n) + s
struct.pack_into('<I', b, 28, 0); struct.pack_into('<I', b, 44, len(b))
struct.pack_into('<I', b, 28, -sum(struct.unpack('<%dI' % (len(b) // 4), b)) & 0xFFFFFFFF)
pathlib.Path(sys.argv[3]).write_bytes(b); print('homehud', n, 'bytes and the supervisor', len(s))
