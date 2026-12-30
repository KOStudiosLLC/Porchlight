#!/usr/bin/env python3
"""Guest Home clock (universal/home_guest/include/hgClock.h), on the host.

In Home, time() comes from the console clock's registers that the ARM7 Home
service samples (ABI 2.2 section 3b): BCD year/month/day/weekday/hour/minute/
second plus status register 1 (bit 1: 24-hour mode; else twelves with the PM
bit 6). hgClockFromRtc() must give exactly what the menu's own ARM7 publishes
outside Home: the clock's local date and time as seconds since 1970 (Python's
calendar.timegm is the reference here).

Checked: 24-hour mode over 2000-2099 (month ends, the leap days of 2000, 2024
and 2096, midnight and 23:59:59, 3000 random instants), 12-hour mode with and
without PM (12 AM = 0 h, 11 PM = 23 h), the PM bit that 24-hour mode also
sets, the sample the emulator's clock gave (26 09 22 02 52 01 06, status 0x02
= 2026-09-22 12:01:06), and registers no clock holds (a BCD digit over 9,
month 0 or 13, hour 24, minute 60, 13 in 12-hour mode) -> 0.

Negative controls: six mutated copies of hgClock.h (PM ignored, 24-hour flag
ignored, BCD read as binary, no leap days, the PM bit kept in the hour, the
range check gone) must each fail the same test. Needs a host C compiler only.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import calendar
import os
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CLOCK = ROOT / 'universal' / 'home_guest' / 'include' / 'hgClock.h'

MUTANTS = [
    ('PM ignored in 12-hour mode', '((rtc[4] & 0x40) ? 12 : 0)', '0'),
    ('24-hour flag ignored', 'if (!(status1 & 0x02)) {', 'if (1) {'),
    ('BCD read as binary', 'return (v >> 4) * 10 + (v & 0x0F);', 'return v;'),
    ('no leap days', 'yoe * 365 + yoe / 4 - yoe / 100 + doy', 'yoe * 365 + doy'),
    ('the PM bit kept in the hour', 'int hour = hgClockBcd(rtc[4] & 0x3F, &ok);', 'int hour = hgClockBcd(rtc[4] & 0x7F, &ok);'),
    ('the range check gone', 'if (!ok || month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59)',
     'if (0)'),
]


def fail(msg):
    print('FAIL home_guest_clock_test: ' + msg)
    sys.exit(1)


def bcd(n):
    return ((n // 10) << 4) | (n % 10)


def vectors():
    """(rtc bytes, status1, expected) triples."""
    out = []

    def add24(y, mo, d, h, mi, s, wd=0):
        rtc = [bcd(y - 2000), bcd(mo), bcd(d), wd, bcd(h) | (0x40 if h >= 12 else 0), bcd(mi), bcd(s)]
        out.append((rtc, 0x02, calendar.timegm((y, mo, d, h, mi, s, 0, 0, 0))))

    def add12(y, mo, d, h, mi, s):
        rtc = [bcd(y - 2000), bcd(mo), bcd(d), 0, bcd(h % 12) | (0x40 if h >= 12 else 0), bcd(mi), bcd(s)]
        out.append((rtc, 0x00, calendar.timegm((y, mo, d, h, mi, s, 0, 0, 0))))

    for y, mo, d in ((2000, 1, 1), (2000, 2, 29), (2000, 3, 1), (2000, 12, 31), (2024, 2, 29), (2024, 3, 1),
                     (2025, 2, 28), (2025, 3, 1), (2026, 9, 25), (2096, 2, 29), (2099, 12, 31)):
        for h, mi, s in ((0, 0, 0), (12, 0, 0), (23, 59, 59), (11, 59, 59), (13, 1, 6)):
            add24(y, mo, d, h, mi, s)
            add12(y, mo, d, h, mi, s)
    rnd = random.Random(20260925)
    for _ in range(3000):
        y, mo = rnd.randint(2000, 2099), rnd.randint(1, 12)
        d = rnd.randint(1, calendar.monthrange(y, mo)[1])
        h, mi, s = rnd.randint(0, 23), rnd.randint(0, 59), rnd.randint(0, 59)
        (add24 if rnd.random() < 0.5 else add12)(y, mo, d, h, mi, s)
    # the emulator's clock at the Stage 2 gates (melonDS RTC state: status 0x02, then 26 09 22 02 52 01 06)
    out.append(([0x26, 0x09, 0x22, 0x02, 0x52, 0x01, 0x06], 0x02, calendar.timegm((2026, 9, 22, 12, 1, 6, 0, 0, 0))))
    # registers no clock holds
    for rtc, st in (([0x1A, 0x01, 0x01, 0, 0x00, 0x00, 0x00], 0x02), ([0x26, 0x00, 0x01, 0, 0x00, 0x00, 0x00], 0x02),
                    ([0x26, 0x13, 0x01, 0, 0x00, 0x00, 0x00], 0x02), ([0x26, 0x01, 0x01, 0, 0x24, 0x00, 0x00], 0x02),
                    ([0x26, 0x01, 0x01, 0, 0x10, 0x60, 0x00], 0x02), ([0x26, 0x01, 0x01, 0, 0x13, 0x00, 0x00], 0x00),
                    ([0x26, 0x01, 0x00, 0, 0x10, 0x00, 0x00], 0x02)):
        out.append((rtc, st, 0))
    return out


def harness(vs):
    rows = ',\n'.join('{{%s}, 0x%02X, %dLL}' % (', '.join('0x%02X' % b for b in r), st, e) for r, st, e in vs)
    return '''#include <stdio.h>
#include <stdint.h>
#include "hgClock.h"
typedef struct { uint8_t rtc[7]; uint8_t st; long long want; } V;
static const V v[] = {
%s
};
int main(void) {
    int bad = 0;
    for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
        long long got = (long long)hgClockFromRtc(v[i].rtc, v[i].st);
        if (got != v[i].want) {
            if (bad < 3) printf("vector %%u: %%02X %%02X %%02X %%02X %%02X %%02X %%02X st %%02X -> %%lld, want %%lld\\n", i,
                v[i].rtc[0], v[i].rtc[1], v[i].rtc[2], v[i].rtc[3], v[i].rtc[4], v[i].rtc[5], v[i].rtc[6], v[i].st, got, v[i].want);
            bad++;
        }
    }
    if (bad) { printf("%%d of %%u vectors wrong\\n", bad, (unsigned)(sizeof(v) / sizeof(v[0]))); return 1; }
    printf("clock: %%u vectors (24- and 12-hour, leap days, the emulator sample, impossible registers) exact\\n",
           (unsigned)(sizeof(v) / sizeof(v[0])));
    return 0;
}
''' % rows


def build_and_run(tmp, header_dir, tag):
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang') or shutil.which('gcc')
    if not cc:
        fail('no host C compiler')
    exe = tmp / ('clock_' + tag)
    src = tmp / 'clock_test.c'
    r = subprocess.run([cc, '-std=c11', '-O1', '-g', '-Wall', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-I%s' % header_dir, str(src), '-o', str(exe)],
                       capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    vs = vectors()
    with tempfile.TemporaryDirectory(prefix='hg-clock.') as tmp:
        tmp = Path(tmp)
        (tmp / 'clock_test.c').write_text(harness(vs))
        rc, out = build_and_run(tmp, CLOCK.parent, 'real')
        if rc != 0:
            fail('the real decode failed:\n' + out)
        print(out.strip())
        src = CLOCK.read_text()
        caught = 0
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from hgClock.h; update the control' % name)
            d = tmp / ('m%d' % caught)
            d.mkdir()
            (d / 'hgClock.h').write_text(src.replace(old, new))
            rc, out = build_and_run(tmp, d, str(caught))
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:110] if out.strip() else 'exit %d' % rc))
            caught += 1
    print('PASS home_guest_clock_test: Home\'s time() equals the console clock\'s date and time; %d of %d negative '
          'controls caught' % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
