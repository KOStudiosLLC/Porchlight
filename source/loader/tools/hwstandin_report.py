#!/usr/bin/env python3
"""Read the hardware stand-in's visits from _nds/nds-bootstrap/home/visits.bin of a returned card (read-only).

  hwstandin_report.py VISITS.BIN [--after SEQUENCE] [--at WORD]
  hwstandin_report.py --selftest

The stand-in hands the supervisor a report (boot->report.reserved[0]): the four measured scroll values and fourteen
counter words. The supervisor copies the counters into the visit's record from word WORD on (default 16) and the
scroll values into words 35 and 36, with the report's bits in word 33 (sv_main.c, 'HWA1' in word 32). One block per visit of the stand-in (second word =
'HWST'), each ending in PASS or FAIL with the reasons. Exit code 0 only when there is at least one such visit and
every one passes.
"""
import struct
import sys

LINE_MS = 1000 / (59.8261 * 263)
STEPS = {0: 'never started', 1: 'entered', 2: 'scroll values measured, screens black', 3: 'set-up done, screens still black',
         4: 'first lit frame', 5: 'fully lit', 6: 'button seen, closing', 7: 'black again', 8: 'returned'}
WHY = {0: 'measured', 1: 'the capture never finished', 2: 'no pattern edge found along the row', 3: 'no pattern edge found down the column',
       4: 'a colour that is not in the pattern', 5: 'two neighbours of the same kind', 6: 'the third reading disagrees'}
MAGIC = 0x54535748
DEAF = {0x31445748: 1, 0x32445748: 2}      # the variants that never return (HWSTANDIN_DEAF=1, 2)
FORCED = 0x80000001                        # HGA_EXIT_FORCED


def checksum(words):
    value = 2166136261
    for word in words[:127]:
        value = ((value ^ word) * 16777619) & 0xffffffff
    return value


def visits(data, at):
    if len(data) != 512 * 512:
        raise SystemExit('hwstandin_report: FAIL: expected a 262,144-byte visit log, got %d bytes' % len(data))
    out = []
    for index, w in enumerate(struct.iter_unpack('<128I', data)):
        if w[0] != 0x31545648 or w[1] != index or not w[2] or (w[2] - 1) % 512 != index or checksum(w) != w[127]:
            continue
        if w[at + 1] == MAGIC or w[at + 1] in DEAF:
            out.append(w)
    return sorted(out, key=lambda w: w[2])


def report(w, at=16):
    bad = []
    def need(ok, text):
        if not ok: bad.append(text)
    c = w[at:at + 14]
    handed = w[32] == 0x31415748 and w[33] >> 8 & 1
    game = struct.pack('<I', w[3]).decode('ascii', 'replace')
    lines = ['visit %d (record %d), game %s, exit code %d' % (w[4], w[2], game, w[5])]
    lines.append('  last step reached: %s (%d)' % (STEPS.get(c[0], '?'), c[0]))
    if c[1] in DEAF:
        # the variant that never returns: the only thing to judge is that the supervisor ended the visit
        lines.append('  the stand-in that NEVER RETURNS (variant %d). Supervisor: asked %d, interrupts counted %d, forced %d (word 45 = %08X)'
                     % (DEAF[c[1]], w[45] & 0xFF, w[45] >> 8 & 0xFFFF, w[45] >> 24, w[45]))
        need(w[5] == FORCED, 'the visit did not end by the forced return (exit code %08X)' % w[5])
        need(w[45] >> 24, 'word 45 does not say forced')
        need(STEPS.get(c[0]) is not None and c[0] >= 5, 'it was not fully lit when the visit was ended')
        return lines, bad
    if c[0] == 1 and not c[9]:
        lines.append('  it went no further: no hardware session was granted (boot flags %08X), or it stopped at entry' % w[6])
        need(False, 'no hardware session')
        return lines, bad
    power, capture, irq, status = c[6] & 0xFFFF, c[6] >> 16 & 1, c[6] >> 17 & 1, c[6] >> 24
    lines.append('  found at entry: brightness %04X / %04X, control words %08X / %08X, screen power %04X, display status ..%02X, capture word %s, interrupts %s'
                 % (c[3] & 0xFFFF, c[3] >> 16, c[4], c[5], power, status, 'NOT 0' if capture else '0', 'ENABLED' if irq else 'off'))
    why1, why2 = c[12] & 15, c[12] >> 4 & 15
    lines.append('  scroll values measured: layer 1 %d, %d (%s); layer 2 %d, %d (%s)'
                 % (w[35] & 0xFFFF, w[35] >> 16, WHY.get(why1, why1), w[36] & 0xFFFF, w[36] >> 16, WHY.get(why2, why2))
                 + ('; handed to the supervisor before the first write' if handed else '; NOT handed to the supervisor'))
    if why1 or why2:
        lines.append('  the failed reading: right %d, below %d, edge at x %d, y %d' % (c[12] >> 8 & 255, c[12] >> 16 & 255, c[12] >> 24 & 15, c[12] >> 28))
    measure, draw = c[7] >> 9 & 0x7FF, c[7] >> 20
    lines.append('  entered at line %d; measuring took %d lines (%.1f ms), drawing %d lines (%.1f ms); first lit frame %d, fully lit at frame %d; stayed %d frames (%.1f s)'
                 % (c[7] & 0x1FF, measure, measure * LINE_MS, draw, draw * LINE_MS, c[8] & 0xFFFF, c[8] >> 16, c[9], c[9] / 59.8261))
    line_in, line_out, late = c[10] & 0x1FF, c[10] >> 9 & 0x1FF, c[10] >> 18
    lines.append('  vertical-blank work: began at line %d at the latest, ended at line %d at the latest; began outside lines 192-200 in %d frames'
                 % (line_in, line_out, late))
    bars = c[11] & 255
    lines.append('  bars stacked when it left: %d (%d sprite dots a line under the bars); keys %04X%s'
                 % (bars, 256 * (1 + bars), c[11] >> 16, ', a second Power tap' if c[11] >> 8 & 1 else ''))
    if c[11] >> 9 & 7:
        ans = c[11] >> 12 & 15
        lines.append('  slept on the lid %d time(s); the last answer: %s' % (c[11] >> 9 & 7, {0: 'slept and woke', 6: 'waited with nothing switched, the power bus was in use', 15: 'the lid was open again, nothing switched'}.get(ans, 'status %d' % ans)))
        need(ans in (0, 6, 15), 'the sleep request was not served')
    lines.append('  left with brightness %04X / %04X' % (c[2] & 0xFFFF, c[2] >> 16))
    kept = c[6] >> 18 & 63
    if kept:
        # the stand-in that stays in memory (HWSTANDIN_KEEP): bit 0 this call went on in it, 1 its video memory
        # came back, 2 its sprite tables and palettes, 3 the loader offered to keep it, 4-5 its count of calls
        if kept & 1:
            lines.append('  WENT ON in the kept stand-in (an %s call of it): its video memory %s, its sprite tables and palettes %s'
                         % ('odd' if kept >> 4 & 1 else 'even', 'as it left it' if kept & 2 else 'NOT as it left it', 'as it left them' if kept & 4 else 'NOT as it left them'))
            need(kept & 2, 'the kept stand-in did not find its video memory as it left it')
            need(kept & 4, 'the kept stand-in did not find its sprite tables and palettes as it left them')
        else:
            lines.append('  a fresh start of the stand-in that can be kept; the loader %s' % ('offered to keep it' if kept & 8 else 'did NOT offer to keep it'))
        lines.append('  it returned: %s' % ('put aside (exit code 5)' if w[5] == 5 else 'exit code %d' % w[5]))
    photo = w[6] >> 13 & 1          # HGA_BOOT_PHOTO: called with the game's picture standing as its sprites
    if photo:
        lines.append('  CALLED WITH THE PHOTO standing as its sprites (plan %d); the pieces it was handed %s'
                     % (w[106] & 1, 'are the rows it was handed, every dot solid' if kept & 32 else 'are NOT the rows it was handed'))
        need(kept & 32, 'the photo\'s pieces are not the rows (or a dot is not solid)')
        # 2.7: the screen without the photo is handed over white (HGA_BOOT_WHITE): the main engine's with plan 0, the second's with plan 1
        want = (0x40100000 if w[106] & 1 else 0x4010) if w[6] >> 18 & 1 else 0
        need(c[3] == want and c[2] == 0, 'a brightness word was not as promised with the photo standing (at entry %08X, promised %08X, as it left %08X)' % (c[3], want, c[2]))
        need(c[0] == 8, 'did not reach its return')
        need(late == 0, 'vertical-blank work began late in %d frames' % late)
        need(w[5] == (5 if c[6] >> 21 & 1 else 0), 'exit code %d' % w[5])
        return lines, bad
    if w[6] >> 17 & 1:                # HGA_BOOT_PREPARE: the hidden visit
        lines.append('  THE HIDDEN VISIT: it got ready behind the hold and showed nothing')
        need(c[0] == 8, 'did not reach its return')
        need(c[3] & 0xFFFF in (0x8010, 0x4010) and c[3] >> 16 in (0x8010, 0x4010), 'the screens were not held at full black or white at entry')
        need(c[2] == c[3], 'the brightness words changed while it got ready')
        need(not c[8], 'it lit a frame')
        need(w[5] == 5, 'exit code %d' % w[5])
        return lines, bad
    need(c[0] == 8, 'did not reach its return')
    need(c[3] == 0x80108010, 'the screens were not at full black at entry')
    need(c[4] == 0x10000 and c[5] == 0x10000, 'a control word was not 00010000 (display on, no layer) at entry')
    need(handed, 'the measured values were not handed to the supervisor')
    need(power & 0x0203 == 0x0203, 'an engine was switched off at entry')
    need(not capture, 'the capture word was not 0 at entry')
    need(not why1 and not why2, 'the scroll values were not measured')
    need(c[2] == 0x80108010, 'it did not leave the screens at full black')
    need(late == 0, 'vertical-blank work began late in %d frames' % late)
    need(192 <= line_out <= 262, 'vertical-blank work ran past the blank (line %d)' % line_out)
    need(c[8] & 0xFFFF, 'no lit frame')
    need(w[5] == (5 if c[6] >> 21 & 1 else 0), 'exit code %d' % w[5])
    return lines, bad


def main(argv):
    if argv[1:] == ['--selftest']:
        return selftest()
    args = argv[1:]
    opt = {}
    for name in ('--after', '--at'):
        if name in args:
            i = args.index(name)
            opt[name] = int(args[i + 1])
            del args[i:i + 2]
    if len(args) != 1:
        print(__doc__)
        return 2
    at = opt.get('--at', 16)
    found = [w for w in visits(open(args[0], 'rb').read(), at) if w[2] > opt.get('--after', 0)]
    if not found:
        print('hwstandin_report: FAIL: no visit of the stand-in in this log')
        return 1
    failed = 0
    for w in found:
        lines, bad = report(w, at)
        print('\n'.join(lines))
        print('  PASS' if not bad else '  FAIL: ' + '; '.join(bad))
        failed += bool(bad)
    print('%d visits, %d failed' % (len(found), failed))
    return 1 if failed else 0


def selftest():
    def record(**change):
        w = [0] * 128
        w[0], w[1], w[2], w[3], w[4] = 0x31545648, 4, 5, 0x45434D41, 1
        c = [8, MAGIC, 0x80108010, 0x80108010, 0x10000, 0x10000, 0x8203, 120 | 800 << 9 | 300 << 20, 4 | 12 << 16, 620, 193 | 196 << 9, 8 | 1 << 16,
             0, 0xFFFFFFFF]
        w[32], w[33], w[35], w[36] = 0x31415748, 1 << 8, 37 | 400 << 16, 511
        for k, v in change.items():
            if k[0] == 'c': c[int(k[1:])] = v
            else: w[int(k[1:])] = v
        w[16:30] = c
        w[127] = checksum(w)
        return w
    cases = [({}, 0), (dict(c0=5), 1), (dict(c3=0x80100000), 1), (dict(c5=0), 1), (dict(w33=0), 1), (dict(c2=0x80088010), 1), (dict(c10=193 | 196 << 9 | 2 << 18), 1),
             (dict(c10=193 | 10 << 9), 1), (dict(c8=0), 1), (dict(c12=6), 1), (dict(c12=2 << 4), 1), (dict(c6=0x8001), 1), (dict(c6=0x18203), 1),
             (dict(c0=1, c9=0), 1),
             # the variant that never returns: good only when the supervisor ended the visit
             (dict(c1=0x31445748, c0=5, w5=FORCED, w45=1 | 60 << 8 | 1 << 24), 0), (dict(c1=0x31445748, c0=5), 1),
             (dict(c1=0x31445748, c0=3, w5=FORCED, w45=1 | 60 << 8 | 1 << 24), 1)]
    for change, want in cases:
        got = 1 if report(record(**change))[1] else 0
        if got != want:
            print('hwstandin_report selftest: FAIL: %r gave %d, expected %d' % (change, got, want))
            return 1
    data = bytearray(512 * 512)
    struct.pack_into('<128I', data, 4 * 512, *record())
    if len(visits(bytes(data), 16)) != 1:
        print('hwstandin_report selftest: FAIL: the record was not found in a log')
        return 1
    good = sum(1 for _, want in cases if not want)
    print('hwstandin_report selftest: PASS, %d good records pass, %d faulty ones fail' % (good, len(cases) - good))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
