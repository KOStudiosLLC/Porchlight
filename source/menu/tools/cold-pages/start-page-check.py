#!/usr/bin/env python3
"""Fails when something can lead into the start page before it is read (arm9/start_page_ds9.ld).

  start-page-check.py <arm9.elf>

Reads the finished program: every constructor and everything main() calls before coldPageStart() is a root, every
branch and every literal that names an address is a way (so also a function that is only stored). A way into
.cold.start is an error, with the way there. What it cannot see (a call through a pointer that was made up at run
time) runs into undefined instructions at the first start: coldPages.cpp fills the page with them.
"""
import bisect
import re
import subprocess
import sys

TOOL = '/opt/devkitpro/devkitARM/bin/arm-none-eabi-'
# main() in universal/arm9/source/mainAll.cpp, up to coldPageStart()
EARLY = ('homePaperVram', 'vramDefault', '_Z13SetBrightnessha', 'legacyFifoCompatInit', 'myExceptionHandler', 'crashRecordArm',
         'pmSetSleepAllowed', '_ZN13SystemDetails14initFilesystemEPKc', '_ZN13SystemDetails19initArm7RegStatusesEv',
         'consoleDemoInit', 'iprintf', '_Z13coldPageStartv', '_ZN13SystemDetailsC2Ev', '__libc_init_array',
         '_Z14runningPathForiPPc', 'startPictureOff', 'fifoSendValue32', '__wrap_systemStartup', '__wrap_pmInit', 'menuEntry')
# Not ways: a table of bytes that reads like addresses.
TABLES = ('__clzsi2', '__clzdi2')


def run(*a):
    r = subprocess.run([TOOL + a[0], *a[1:]], capture_output=True, text=True, errors='replace')
    if r.returncode:
        sys.exit('start-page-check: %s: %s' % (a[0], r.stderr.strip()[:300]))
    return r.stdout


def check(elf):
    size = lo = 0
    loaded = []                    # what is not there when the constructors run: this page and the others
    for l in run('readelf', '-SW', elf).splitlines():
        m = re.search(r'\s\.cold\.start\s+\S+\s+([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)', l)
        if m:
            lo, size = int(m[1], 16), int(m[2], 16)
        m = re.search(r'\s(\.cold\.(?:start|pages))\s+\S+\s+([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)', l)
        if m:
            loaded.append((m[1], int(m[2], 16), int(m[2], 16) + int(m[3], 16)))
    if not size:
        return 'no .cold.start in this program (arm9/start_page_ds9.ld not used?)'
    begins = set()                 # of functions: a literal into the middle of one is a number, not a way
    for l in run('readelf', '-sW', elf).splitlines():
        p = l.split()
        if len(p) == 8 and p[3] == 'FUNC':
            begins.add(int(p[1], 16) & ~1)
    syms = {}
    for l in run('nm', '-n', elf).splitlines():
        p = l.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    heap = min(syms.get('__heap_start_ntr', 0), syms.get('__heap_start_twl', 0))
    if heap < lo + size:
        return 'the heap begins inside the page (0x%08X, page to 0x%08X)' % (heap, lo + size)
    missing = [n for n in EARLY if n not in syms]
    if missing:
        return 'main() has changed: %s not in the program. Read mainAll.cpp and correct EARLY' % ', '.join(missing)
    starts, names, refs, here = [], {}, {}, None
    for l in run('objdump', '-d', '--no-show-raw-insn', elf).splitlines():
        m = re.match(r'([0-9a-f]{8}) <(.*)>:$', l)
        if m:
            here = int(m[1], 16)
            if here not in names:
                starts.append(here)
                refs[here] = set()
            names[here] = m[2]
            continue
        if here is None:
            continue
        m = re.match(r'\s*[0-9a-f]+:\s+(?:\.word\s+0x([0-9a-f]{8})|\S+\s.*?\b([0-9a-f]{6,8}) <)', l)
        if m:
            refs[here].add((int(m[1] or m[2], 16) & ~1, bool(m[1])))
    starts.sort()

    def at(a):
        i = bisect.bisect_right(starts, a) - 1
        return starts[i] if i >= 0 else None
    roots = [syms[n] & ~1 for n in EARLY]
    for l in run('objdump', '-s', '-j', '.init_array', elf).splitlines():
        m = re.match(r' [0-9a-f]+ ((?:[0-9a-f]{8} ?)+)', l)
        for w in m[1].split() if m else ():
            roots.append(int.from_bytes(bytes.fromhex(w), 'little') & ~1)
    came, todo = {}, []
    for r in roots:
        for name, a, b in loaded:
            if a <= r < b:
                return 'this runs before anything is read, and lies in %s itself: %s\n    (a global of that file needs a constructor: make it at its first use)' % (name, names.get(at(r)))
        came.setdefault(at(r), None)
        todo.append(at(r))
    while todo:
        f = todo.pop()
        if names[f] in TABLES:
            continue
        for t, word in refs[f]:
            if not (0x01FF8000 <= t < 0x02000000 or 0x02001000 <= t < 0x02400000):
                continue
            g = at(t)
            if g in came or (word and g in begins and t != g):
                continue
            came[g] = f
            if lo <= t < lo + size:
                way = [names[g]]
                while f is not None:
                    way.append(names[f])
                    f = came[f]
                return 'this can run before the page is read:\n    ' + '\n    '.join(reversed(way))
            todo.append(g)
    print('start page: %d bytes out of the program file; %d functions can run before it is read, none leads into it' % (size, len(came)))
    return None


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    why = check(sys.argv[1])
    if why:
        sys.exit('start-page-check: ' + why)
