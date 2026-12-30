#!/usr/bin/env python3
"""cold-cross.py ELF: calls and pointers out of one loaded part (coldPages.h) into another that need not be in memory then. The linker refuses them from the
program that stays, not between two parts. Allowed: "shelf" from all but "files" (it is read before all others), "tiles" from the five that are its pages.
"files" only through its doors (coldFiles.h): a folder's page called the planner in there itself, and Home broke at its rename (26 Dec 2026)."""
import bisect, re, subprocess, sys
T = '/opt/devkitpro/devkitARM/bin/arm-none-eabi-'
elf = sys.argv[1]
run = lambda *a: subprocess.run([T + a[0], *a[1:], elf], capture_output=True, text=True, check=True).stdout.splitlines()
syms = [l.split(None, 3) for l in run('nm', '-n', '-S') if l[0] != ' ']
at = {s[-1]: int(s[0], 16) for s in syms}
page = {n[11:-6]: (a, at[n[:-5] + 'end']) for n, a in at.items() if n.startswith('__coldpage_') and n.endswith('_start')}
secs = [m[1] for m in (re.match(r'\s*\d+ (\.cold\.\S+)', l) for l in run('objdump', '-h')) if m and m[1] != '.cold.gate']
if '.cold.pages' not in secs: sys.exit('cold-cross: no loaded parts in ' + elf)
one = {p: r for p, r in page.items() if '.cold.' + p not in secs and r[0] < r[1]}      # those that lie one behind the other; the rest share places
funcs = {}
for s in syms:
    if len(s) == 4 and s[2] in 'tTwW': funcs.setdefault(int(s[0], 16) & ~1, s[3])
starts = sorted(funcs)
bad = set()
for sec in secs:
    here = '?'
    for l in run('objdump', '-d', '-j', sec):
        m = re.match(r'[0-9a-f]+ <(.+)>:$', l)
        if m: here = m[1]; continue
        m = re.match(r'\s*([0-9a-f]+):\t[^\t]*\t(bl|blx|b\S*|\.word)\t(?:0x)?([0-9a-f]+)\b', l)
        if not m: continue
        a, to = int(m[1], 16), int(m[3], 16) & ~1
        mine = sec[6:] if sec != '.cold.pages' else next((p for p, (lo, hi) in one.items() if lo <= a < hi), None)
        for p, (lo, hi) in one.items():
            if m[2] == '.word' and int(m[3], 16) == lo: continue      # the end of a table of its own, right before that part; a function there has the bit for Thumb
            if not lo <= to < hi or p == mine or p == 'shelf' and mine != 'files' or p == 'tiles' and mine in ('dsi', 'cheats', 'folder', 'today', 'large'): continue
            bad.add((mine, p, funcs.get(to) or 'data behind ' + funcs[starts[max(0, bisect.bisect_right(starts, to) - 1)]], here))
for b in sorted(bad, key=str): print('%s -> %s: %s, from %s' % b)
print('cold-cross: %d' % len(bad)); sys.exit(bool(bad))
