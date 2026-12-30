#!/usr/bin/env python3
"""helper.py IN OUT [keep-display] [clear-end=HEX] : boot.nds's own copy of the menu tree's boot helper (load.bin), with single instructions changed.
keep-display      its first ARM9 step leaves the transfer channels, the video blocks (all but its own, C) and the screens' order alone.
clear-end=HEX     its ARM7 step clears main memory from 02004000 to here instead of to 02FF4000.
Every place is compared before it is changed, and another helper is refused."""
import hashlib, struct, sys
d = bytearray(open(sys.argv[1], 'rb').read()); BASE = 0x06008000; NOP = 0xE1A00000
if hashlib.sha256(d).hexdigest() != '38df3a2f0f5ec2ddd96ce90a33c9089fa9739f15342b566d6d754013699717ad': sys.exit('helper: not the helper this was made for')
P = {}      # place: (what is there, what comes there)
for a in sys.argv[3:]:
    k, _, v = a.partition('=')
    if k == 'keep-display':
        P.update({p: (w, NOP) for p, w in {0x06008114: 0xE5802000, 0x06008118: 0xE5002008, 0x0600811C: 0xE5002004,       # a channel's control, source, destination = 0
            0x06008190: 0xE5801240,                                                                                      # blocks A and B plain
            **{0x0600819C + 4 * i: 0xE5C32140 + n for i, n in enumerate((0, 1, 3, 4, 5, 6, 8, 9))},                      # A B D E F G H I off
            0x060081BC: 0xE1C670B4}.items()})                                                                            # POWERCNT = 0x820F
    elif k == 'clear-end':
        e = int(v, 16)
        if not 0x02004400 <= e <= 0x02FF4000 or e & 31: sys.exit('helper: clear-end')
        P[0x06009C5C] = (0x023F4000, e - 0xC00000 & 0xFFFFFFFF)          # the helper adds 0xC00000 in DSi mode
    else: sys.exit('helper: what is ' + a)
for a, (w, n) in P.items():
    got, = struct.unpack_from('<I', d, a - BASE)
    if got != w: sys.exit('helper: %08X holds %08X, not %08X' % (a, got, w))
    struct.pack_into('<I', d, a - BASE, n)
open(sys.argv[2], 'wb').write(d); print('helper: %s: %d words changed, sha256 %s' % (' '.join(sys.argv[3:]) or 'as it is', len(P), hashlib.sha256(d).hexdigest()[:16]))
