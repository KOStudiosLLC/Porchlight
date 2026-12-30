#!/usr/bin/env python3
"""The second processor's "everything back at once" (homeGuestService.c htpRestoreNow), read from the built program.

  ce7_restore_test.py <cardenginei_arm7.elf> [...]

A request that paused the game and is then refused, put off or cancelled ends in htpRestoreNow: htpSlots makes the list
of five register writes (the game's held timers, its sound unit), htpBurst5 does them. With GCC's -fipa-ra the call of
htpBurst5 took r0 as still holding the list after htpSlots, whose Thumb return is "pop {r0}; bx r0": the writes went
nowhere, a held timer stayed held and the game's sound off (Mario Kart DS hung on its first white screen). So: between
the two calls r0 must be loaded again. PASS (exit 0) only when that holds in every program named.
"""
import struct, sys

def symbols(d):
    sh, n = struct.unpack_from('<I', d, 32)[0], struct.unpack_from('<H', d, 48)[0]
    S = [struct.unpack_from('<10I', d, sh + 40 * i) for i in range(n)]
    out = {}
    for s in S:
        if s[1] != 2: continue
        names = S[s[6]][4]
        for o in range(s[4], s[4] + s[5], 16):
            nm, val, size, info, _, sec = struct.unpack_from('<IIIBBH', d, o)
            if sec and sec < n: out.setdefault(d[names + nm:d.index(b'\0', names + nm)].decode(), []).append((val, size, S[sec]))
    return out

def writes_r0(h):
    if h >> 13 == 0: return h & 7 == 0                                   # shifts, add/sub of three
    if h >> 11 in (0b00100, 0b00110, 0b00111): return h >> 8 & 7 == 0    # movs, adds, subs with a constant
    if h >> 10 == 0b010000: return h & 7 == 0 and h >> 6 & 15 not in (8, 10, 11)
    if h >> 8 in (0b01000100, 0b01000110): return h & 0x87 == 0          # add, mov with a high register
    if h >> 11 in (0b01001, 0b10010 | 1, 0b10100, 0b10101): return h >> 8 & 7 == 0   # ldr from pc or sp, add to pc or sp
    if h >> 11 in (0b01101, 0b01111, 0b10001): return h & 7 == 0         # ldr, ldrb, ldrh
    return False

def check(path):
    d = open(path, 'rb').read(); sym = symbols(d)
    at = {v & ~1: k for k, l in sym.items() for v, _, _ in l if k.startswith(('htpSlots', 'htpBurst5', '__htpBurst5'))}
    if 'htpRestoreNow' not in sym: return 'no htpRestoreNow in it'
    val, size, sec = sym['htpRestoreNow'][0]
    base = sec[4] + (val & ~1) - sec[3]
    if not val & 1: return 'htpRestoreNow is not Thumb code'
    after, a = None, 0
    while a < size:
        h = struct.unpack_from('<H', d, base + a)[0]
        if h >> 11 == 0b11110:                                           # bl, two halfwords
            lo = struct.unpack_from('<H', d, base + a + 2)[0]
            off = (h & 0x7FF) << 12 | (lo & 0x7FF) << 1
            name = at.get((val & ~1) + a + 4 + (off - (1 << 23) if off >> 22 else off), '')
            if 'htpBurst5' in name: return None if after else 'htpBurst5 is called with whatever htpSlots left in r0' if after is False else 'no htpSlots before htpBurst5'
            after = False if name.startswith('htpSlots') else after
            a += 4; continue
        if after is False and writes_r0(h): after = True
        a += 2
    return 'htpBurst5 is not called'

bad = 0
if len(sys.argv) < 2: sys.exit(__doc__)
for p in sys.argv[1:]:
    why = check(p); bad += bool(why)
    print('%s %s%s' % ('FAIL' if why else 'PASS', p, ': ' + why if why else ''))
sys.exit(1 if bad else 0)
