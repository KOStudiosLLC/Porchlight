#!/usr/bin/env python3
"""The copy of the reader's page into video memory (ManualPaper::run): its two ARM loops, taken as they stand in manualPaper.h, are
carried out here one instruction at a time, with the lines about them written out, for every length and both ways the dots can lie.
Every dot lands in its place, none beside it is written, none past the last word is read. Five broken loops must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
from pathlib import Path
SRC = (Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source/manualPaper.h').read_text()
a = SRC.index('    PAPER_ARM static void run('); BODY = SRC[a:SRC.index('static inline void plain(', a)]
LOOPS = [''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', m)).replace('\\n', '\n') for m in re.findall(r'asm volatile\((.*?)\n\s*: "\+r"', BODY, re.S)]
assert len(LOOPS) == 2 and 'lsr' in LOOPS[0] and 'lsr' not in LOOPS[1]
CLOBBERED = [re.findall(r'"(r\d+)"', m) for m in re.findall(r': : ("r3".*?)\);', BODY)]
for line in ('int m = (n - 2) >> 4; m > 0', 'int m = n >> 4; m > 0', 'n == 2 ? from[1] : *q++'): assert line in BODY, line      # what is written out below
M = 0xFFFFFFFF
class Memory:
    def __init__(self, dots, base): self.d, self.base, self.touched = dots, base, set()
    def word(self, at): i = (at - self.base) // 2; assert at % 4 == 0 and 0 <= i and i + 1 < len(self.d), 'read past the end'; self.touched |= {i, i + 1}; return self.d[i] | self.d[i + 1] << 16
    def put(self, at, w): i = (at - self.base) // 2; assert at % 4 == 0 and 0 <= i and i + 1 < len(self.d), 'written past the end'; self.d[i], self.d[i + 1] = w & 0xFFFF, w >> 16
def names(text):
    out = []
    for q in text.split(','):
        q = q.strip().split('-'); lo = int(q[0][1:]); out += ['r%d' % k for k in range(lo, int(q[-1][1:]) + 1)]
    return out
def carry_out(loop, regs, src, dst, clobbered):
    code = [l.strip() for l in loop.replace('1:', '').split('\n') if l.strip()]; steps = zero = 0
    while True:
        for l in code:
            steps += 1; assert steps < 10000, 'no end'
            op, rest = l.split(None, 1)
            if op in ('ldmia', 'stmia'):
                at, which = re.fullmatch(r'(%\d)!, \{(.*)\}', rest).groups(); which = names(which); assert which == sorted(which, key=lambda r: int(r[1:])) and set(which) <= set(clobbered), l
                for r in which:
                    if op == 'ldmia': regs[r] = src.word(regs[at])
                    else: dst.put(regs[at], regs[r])
                    regs[at] += 4
            elif op == 'mov':
                q = [x.strip() for x in rest.split(',')]; v = regs[q[1]]; regs[q[0]] = v >> int(q[2].split('#')[1]) if len(q) == 3 else v; assert len(q) == 2 or q[2].startswith('lsr')
            elif op == 'orr':
                q = [x.strip() for x in rest.split(',')]; assert q[3].startswith('lsl'); regs[q[0]] = (regs[q[1]] | regs[q[2]] << int(q[3].split('#')[1])) & M
            elif op == 'subs': regs[rest.split(',')[0]] -= 1; zero = regs[rest.split(',')[0]] == 0
            elif op == 'bne':
                if zero: return
            else: raise AssertionError(l)
def copy(loops, n, to_odd, from_odd):
    A, B = 0x2000000, 0x6000000; N = 160; src = Memory([(i * 40503 + 7) & 0xFFFF for i in range(N)], A); dst = Memory([0xEEEE] * N, B); t, f, left = 32 + to_odd, 32 + from_odd, n; t0, f0 = t, f
    end = f + n
    if left > 0 and t & 1: dst.d[t] = src.d[f]; t += 1; f += 1; left -= 1
    d = B + t * 2
    if f & 1:
        if left >= 2:
            q = A + (f - 1) * 2; w = src.word(q); q += 4; m = (left - 2) >> 4
            if m > 0: left -= m * 16; f += m * 16; r = {'%0': q, '%1': d, '%2': m, '%3': w}; carry_out(loops[0], r, src, dst, CLOBBERED[0]); q, d, w = r['%0'], r['%1'], r['%3']
            while left >= 2:
                if left == 2: x = src.d[f + 1]
                else: x = src.word(q); q += 4
                dst.put(d, w >> 16 | (x << 16) & M); d += 4; w = x; left -= 2; f += 2
    else:
        q = A + f * 2; m = left >> 4
        if m > 0: left -= m * 16; f += m * 16; r = {'%0': q, '%1': d, '%2': m}; carry_out(loops[1], r, src, dst, CLOBBERED[1]); q, d = r['%0'], r['%1']
        while left >= 2: dst.put(d, src.word(q)); q += 4; d += 4; left -= 2; f += 2
    if left > 0: dst.d[(d - B) // 2] = src.d[f]
    want = [0xEEEE] * N; want[t0:t0 + n] = src.d[f0:f0 + n]
    assert dst.d == want, 'wrong dots'; assert not src.touched or max(src.touched) <= (end - 1) | 1, 'read past the last word'
def good(loops):
    try:
        for n in range(0, 100):
            for t in (0, 1):
                for f in (0, 1): copy(loops, n, t, f)
    except AssertionError as e: return str(e)
said = good(LOOPS); assert not said, said
for name, k, x, y in (('a half is left out', 0, 'orr r7, r7, r8, lsl #16', 'orr r7, r7, r7, lsl #16'), ('the last half is not kept', 0, 'mov %3, r12', 'mov %3, r10'), ('a word is not read', 0, '{r4-r10, r12}', '{r4-r10}'),
                      ('a word is not written', 1, '{r3-r10}\n bne', '{r3-r9}\n bne'), ('one round too few', 1, 'subs %2, %2, #1\n stmia %1!, {r3-r10}', 'subs %2, %2, #1\n bne 1b\n stmia %1!, {r3-r10}')):
    assert LOOPS[k].count(x) == 1, name; broken = list(LOOPS); broken[k] = broken[k].replace(x, y)
    try: said = good(broken)
    except KeyError: said = 'a register that holds nothing'
    assert said, name + ': not noticed'
print('PASS manual_copy: every length to 99 dots, both ways of lying; five broken loops refused')
