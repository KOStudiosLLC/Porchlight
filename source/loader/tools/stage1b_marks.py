#!/usr/bin/env python3
"""Read stage 1b's marks and counters from _nds/nds-bootstrap/home/visits.bin of a returned card (read-only).

  stage1b_marks.py VISITS.BIN [--after SEQUENCE]
  stage1b_marks.py --selftest

The map is retail/common/include/home_marks.h (this tool reads the numbers from that file, so the two cannot
drift). One block per visit that carries the marks: how far the tap and the return got and how long each step
took, the game's card reads in play since the visit before, and what the guest (Home or the stand-in) said
about its measurement of the scroll words and about hidden words. A visit that began and never returned is
shown as such. Exit code 0 only when there is at least one such visit and every one passes.
"""
import re
import struct
import sys
from pathlib import Path

LINE_MS = 1000 / (59.8261 * 263)
HEADER = Path(__file__).resolve().parent.parent / 'retail/common/include/home_marks.h'
TAP = ['T1 tap seen', 'T2 pause point', 'T3 admission', 'T4 block transfers stopped', 'T5 picture to black', 'T6 readable words kept',
       'T7 video memory aside', 'T8 sound', 'T9 the guest called']
RETURN = ['R1 the guest returned', 'R2 sound closed', 'R3 video memory back', 'R4 one frame for the 3D picture', 'R5 picture up', 'R6 release']
WHO = {0x54535748: 'the stand-in', 0x454D4F48: 'Home'}
WHY = {0: 'measured', 1: 'the capture never finished', 2: 'no pattern edge along the row', 3: 'no pattern edge down the column',
       4: 'a colour that is not in the pattern', 5: 'two neighbours of the same kind', 6: 'the third reading disagrees'}


def header():
    text = HEADER.read_text()
    d = {}
    for name, shift, plain in re.findall(r'#define\s+(HGM_\w+)\s+(?:\(1u << (\d+)\)|(0x[0-9A-Fa-f]+|\d+)u?)', text):
        d[name] = 1 << int(shift) if shift else int(plain, 0)
    body = re.search(r'enum \{(.*?)\};', text, re.S).group(1)
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    value = 0
    for item in [i.strip() for i in body.split(',') if i.strip()]:
        if '=' in item:
            name, expr = [x.strip() for x in item.split('=')]
            value = eval(expr, {}, d)
        else:
            name = item
        d[name] = value
        value += 1
    return d


H = header()
AT, G = H['HGM_AT'], H['HGM_GUEST_AT']


def checksum(words):
    value = 2166136261
    for word in words[:127]:
        value = ((value ^ word) * 16777619) & 0xffffffff
    return value


def visits(data):
    if len(data) != 512 * 512:
        raise SystemExit('stage1b_marks: FAIL: expected a 262,144-byte visit log, got %d bytes' % len(data))
    out = []
    for index, w in enumerate(struct.iter_unpack('<128I', data)):
        if w[0] != 0x31545648 or w[1] != index or not w[2] or (w[2] - 1) % 512 != index or checksum(w) != w[127]:
            continue
        if w[AT + H['HGM_MAGIC']] == H['HGM_MARKS_MAGIC']:
            out.append(w)
    return sorted(out, key=lambda w: w[2])


def halves(w, first, n):
    return [(w[AT + first + i // 2] >> (16 * (i & 1))) & 0xFFFF for i in range(n)]


def report(w):
    bad = []
    def need(ok, text):
        if not ok: bad.append(text)
    steps = w[AT + H['HGM_STEPS']]
    tap, ret, flags = steps & 255, steps >> 8 & 255, steps
    game = struct.pack('<I', w[3]).decode('ascii', 'replace')
    how = {0: 'back to the game', 5: 'back to the game, the guest asked to be kept', 1: 'Close', 2: 'Switch', 0x80000000: 'a fault', 0x80000001: 'the loader (forced return)'}.get(w[5], 'exit code 0x%08X' % w[5])
    hidden = bool(flags & H['HGM_F_HIDDEN'])
    lines = ['%s %d (record %d), game %s, ended by: %s' % ('THE HIDDEN VISIT at the game\'s start, counted as visit' if hidden else 'visit', w[4], w[2], game, how)]
    if hidden:
        lines.append('  nobody asked for it and nothing was shown: Home got ready and %s%s'
                     % ('waits for the first tap' if flags & H['HGM_F_ASIDE'] else 'was NOT kept: the first tap starts it fresh',
                        '; a tap came meanwhile, the next visit answers it' if flags & H['HGM_F_TAPPED'] else ''))
        need(flags & H['HGM_F_ASIDE'], 'the hidden visit left nothing ready')
    if flags & H['HGM_F_BEGUN_ON_CARD'] and not ret:
        lines.append('  BEGUN AND NEVER RETURNED: this record was written as the picture began to fade and never again; '
                     'its marks end at that moment (T3), the visit itself may have got further')
    lines.append('  the tap got to: %s; the return got to: %s when the record was sealed%s' % (TAP[tap - 1] if 1 <= tap <= 9 else 'no step (%d)' % tap,
                 RETURN[ret - 1] if 1 <= ret <= 6 else 'no step (%d)' % ret, '; the return was FORCED' if flags & H['HGM_F_FORCED'] else ''))
    if flags & (H.get('HGM_F_KEPT', 0) | H.get('HGM_F_ASIDE', 0)) or w[5] == 5:
        lines.append('  kept guest: this visit %s; at its return it %s'
                     % ('WENT ON in the guest kept in memory' if flags & H['HGM_F_KEPT'] else 'started the guest fresh',
                        'was put aside and is kept' if flags & H['HGM_F_ASIDE'] else 'was NOT kept'))
        KW = {0: 'nothing', 1: 'it did not return "aside"', 2: 'the guest offers no way to go on', 3: 'its record does not check', 4: 'its record names another visit',
              5: 'a range in its record is not its own memory', 6: 'its record had changed', 7: 'its memory had changed (the sum)'}
        if w[46]:
            lines.append('  the card store: the game played with %d of its %d blocks before this tap' % (w[46] & 0xFFFF, w[46] >> 16))
        lines.append('  kept guests so far: %d visits went on in one, %d dropped; at this return not kept because: %s; the guest kept before this visit: %s'
                     % (w[47] >> 8 & 255, w[47] >> 16 & 255, KW.get(w[47] & 15, '?'),
                        'DROPPED at this tap: ' + KW.get(w[47] >> 4 & 15, '?') if w[47] >> 4 & 15 else 'not dropped'))
    if flags & (H['HGM_F_BEGUN_ASKED'] | H['HGM_F_BEGUN_ON_CARD']):
        lines.append('  "visit begun" was asked for before the screens went black; on the card, read back: %s' % ('yes' if flags & H['HGM_F_BEGUN_SEEN'] else 'NO ANSWER'))
    t = halves(w, H['HGM_TAP_LINES'], 10)
    r = halves(w, H['HGM_RETURN_LINES'], 6)
    prev = steps >> H['HGM_PREV_STEP_SHIFT'] & 15
    pr = halves(w, H['HGM_PREV_RETURN'], 6)
    def spans(names, values, upto):
        out, before = [], 0
        for i in range(upto):
            v = values[i]
            out.append('%s %s' % (names[i].split()[0], 'over 4 s' if v == 0xFFFF else '%d lines' % (v - before) if v >= before else '?'))
            before = v
        return ', '.join(out)
    if tap:
        lines.append('  from the tap (at line %d) to the guest: %d lines = %.1f frames (%.0f ms): %s'
                     % (t[9], t[tap - 1], t[tap - 1] / 263, t[tap - 1] * LINE_MS, spans(TAP, t, tap)))
    if ret:
        lines.append('  from the guest\'s return to the seal, in whole frames: %s (R3 to R6 are written with the next visit)' % spans(RETURN, r, ret))
    if prev:
        lines.append('  the return of the visit BEFORE this one got to: %s; from its guest\'s return, at least %d lines = %.1f frames (%.0f ms), in whole frames: %s'
                     % (RETURN[prev - 1] if prev <= 6 else 'no step (%d)' % prev, pr[min(prev, 6) - 1], pr[min(prev, 6) - 1] / 263,
                        pr[min(prev, 6) - 1] * LINE_MS, spans(RETURN, pr, min(prev, 6))))
        need(prev == 6, 'the return of the visit before stopped at step %d' % prev)
    if flags & H['HGM_F_PLAY_COUNTS']:
        reads, longest, frames = (w[AT + H[k]] for k in ('HGM_PLAY_READS', 'HGM_PLAY_LONGEST', 'HGM_PLAY_FRAMES'))
        lines.append('  in play before this visit: %d card reads in %d frames (%.1f a minute), the longest %d lines (%.1f ms)'
                     % (reads, frames, reads * 3589.6 / frames if frames else 0, longest, longest * LINE_MS))
    else:
        lines.append('  card reads in play: not counted in this build')
    g = w[G:G + 14]
    exact = w[32] == 0x31415748 and (w[33] >> 8 & 3) == 1      # sv_main.c: the report's bits; 1 = measured, handed over
    who = WHO.get(g[H['HGM_G_MAGIC']])
    if who:
        m = g[H['HGM_G_MEASURE']]
        s1, s2 = w[35], w[36]
        lines.append('  %s reached its step %d; scroll values measured: layer 1 %d, %d (%s); layer 2 %d, %d (%s); written back exactly: %s'
                     % (who, g[H['HGM_G_STEP']], s1 & 0xFFFF, s1 >> 16, WHY.get(m & 15, m & 15), s2 & 0xFFFF, s2 >> 16, WHY.get(m >> 4 & 15, m >> 4 & 15),
                        'yes' if exact else 'NO'))
        hid = g[H['HGM_G_HIDDEN']]
        lid = hid != H['HGM_NOT_COUNTED'] and hid >> 28 == H['HGM_G_LID_LAYOUT']
        if lid:
            lines.append('  the lid: slept %d time(s), %d frames shut in all%s' % (hid & 255, hid >> 8 & 0xFFFF,
                         '; in %d of them the power bus was in use: nothing was switched, Home waited behind its own black' % (hid >> 24 & 15) if hid >> 24 & 15 else ''))
        else:
            lines.append('  hidden words written where none may be: %s' % ('not counted (this guest has no write watch)' if hid == H['HGM_NOT_COUNTED']
                         else 'second engine %d, main engine %d' % (hid & 0xFFFF, hid >> 16)))
        need(not (m & 255), 'the scroll values were not measured')
        need(exact, 'the scroll words were not written back exactly')
        need(lid or hid == H['HGM_NOT_COUNTED'] or hid == 0, 'a hidden word was written')
    else:
        lines.append('  the guest left no words of its own (second word %08X)' % g[H['HGM_G_MAGIC']])
        need(False, 'no words from the guest')
    need(tap == 9, 'the tap stopped at step %d' % tap)
    need(ret == 2, 'the record was sealed at return step %d (2 is right)' % ret)
    need(not flags & H['HGM_F_FORCED'], 'the return was forced')
    need(w[5] in (0, 1, 2, 5), 'the visit was ended by: %s' % how)   # Close and Switch are ways to end a visit, not faults
    return lines, bad


def main(argv):
    if argv[1:] == ['--selftest']:
        return selftest()
    if len(argv) not in (2, 4) or (len(argv) == 4 and argv[2] != '--after'):
        print(__doc__)
        return 2
    after = int(argv[3]) if len(argv) == 4 else 0
    found = [w for w in visits(open(argv[1], 'rb').read()) if w[2] > after]
    if not found:
        print('stage1b_marks: FAIL: no visit with stage 1b\'s marks in this log')
        return 1
    failed = 0
    for w in found:
        lines, bad = report(w)
        print('\n'.join(lines))
        print('  PASS' if not bad else '  FAIL: ' + '; '.join(bad))
        failed += bool(bad)
    print('%d visits, %d failed' % (len(found), failed))
    return 1 if failed else 0


def selftest():
    if not (AT == 48 and G == 16 and H['HGM_COUNT'] == 16 and H['HGM_RETURN_LINES'] == 7 and H['HGM_PLAY_READS'] == 10):
        print('stage1b_marks selftest: FAIL: the header reads as %r' % {k: H[k] for k in ('HGM_AT', 'HGM_GUEST_AT', 'HGM_COUNT', 'HGM_RETURN_LINES', 'HGM_PLAY_READS')})
        return 1
    def record(tap=9, ret=2, prev=6, flags=None, inexact=False, **change):
        w = [0] * 128
        w[0], w[1], w[2], w[3], w[4] = 0x31545648, 4, 5, 0x45434D41, 1
        w[AT] = H['HGM_MARKS_MAGIC']
        w[AT + 1] = tap | ret << 8 | (H['HGM_F_PLAY_COUNTS'] if flags is None else flags) | prev << H['HGM_PREV_STEP_SHIFT']
        w[32], w[33], w[35], w[36] = 0x31415748, (0 if inexact else 1) << 8, 37 | 400 << 16, 511
        t = [2, 140, 150, 160, 1740, 1760, 2240, 2560, 2600, 133]
        r = [0, 263, 789, 1052, 2630, 2893]
        for i, v in enumerate(t): w[AT + 2 + i // 2] |= v << 16 * (i & 1)
        for i, v in enumerate(r[:ret]): w[AT + 7 + i // 2] |= v << 16 * (i & 1)
        for i, v in enumerate(r[:prev]): w[AT + H['HGM_PREV_RETURN'] + i // 2] |= v << 16 * (i & 1)
        w[AT + 10], w[AT + 11], w[AT + 12] = 66, 80, 3600
        g = [8, 0x54535748] + [0] * 10 + [0, 0xFFFFFFFF]
        for k, v in change.items(): g[int(k[1:])] = v
        w[G:G + 14] = g
        w[127] = checksum(w)
        return w
    cases = [(record(), 0), (record(tap=7, ret=0), 1), (record(ret=1), 1), (record(prev=3), 1), (record(prev=0), 0), (record(inexact=True), 1), (record(g12=3), 1),
             (record(g13=1), 1), (record(g13=0), 0), (record(g1=0), 1), (record(flags=H['HGM_F_FORCED']), 1),
             (record(flags=H['HGM_F_HIDDEN'] | H['HGM_F_ASIDE']), 0), (record(flags=H['HGM_F_HIDDEN'] | H['HGM_F_TAPPED']), 1),
             (record(tap=4, ret=0, flags=H['HGM_F_BEGUN_ON_CARD']), 1)]
    for i, (w, want) in enumerate(cases):
        lines, bad = report(w)
        if (1 if bad else 0) != want:
            print('stage1b_marks selftest: FAIL: case %d gave %r' % (i, bad))
            return 1
    text = '\n'.join(report(cases[0][0])[0])
    for must in ('2600 lines = 9.9 frames', 'T5 1580 lines', 'R4 263 lines', 'the visit BEFORE this one got to: R6 release', '66 card reads in 3600 frames (65.8 a minute), the longest 80 lines (5.1 ms)', 'layer 1 37, 400'):
        if must not in text:
            print('stage1b_marks selftest: FAIL: the good record does not print %r:\n%s' % (must, text))
            return 1
    if 'NEVER RETURNED' not in '\n'.join(report(cases[-1][0])[0]):
        print('stage1b_marks selftest: FAIL: a begun record is not shown as never returned')
        return 1
    data = bytearray(512 * 512)
    struct.pack_into('<128I', data, 4 * 512, *cases[0][0])
    if len(visits(bytes(data))) != 1:
        print('stage1b_marks selftest: FAIL: the record was not found in a log')
        return 1
    print('stage1b_marks selftest: PASS, 3 good records pass, %d faulty ones fail, the printed figures are right' % (len(cases) - 3))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
