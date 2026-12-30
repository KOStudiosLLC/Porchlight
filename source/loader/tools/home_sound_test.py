#!/usr/bin/env python3
"""Read the sound route test's visits from _nds/nds-bootstrap/home/visits.bin of a returned card (read-only).

  home_sound_test.py VISITS.BIN [--after SEQUENCE]

One block per visit made by the test program (word 16 = 'SNDT'), each ending in PASS or FAIL with the
reasons. Exit code 0 only when there is at least one such visit and every one passes.
"""
import struct
import sys

LINE_MS = 1000 / (59.8261 * 263)
STATES = {0: 'the test program asked for no music', 1: 'the second processor refused (sound not held, or the DSi sound word not as expected)',
          2: 'a start value differs', 3: 'memory or access did not switch', 4: 'the sound processor did not start',
          5: 'the second processor never answered', 6: 'the DSi sound word did not take', 7: 'playing',
          8: 'clock off, not borrowed', 9: 'clock write did not take', 10: 'the player did not read back as written'}
RESULTS = {0: 'played to the end', 1: 'the supervisor gave no writer', 2: 'no music in the image',
           3: 'the ring position could not be read', 4: 'stopped at fifteen seconds'}
REASONS = {1: 'no access', 2: 'sound not held', 3: 'DSi sound word not 8008 or 800F', 4: 'never asked',
           5: 'switched', 6: 'write did not take', 7: 'hold or word changed before the switch'}
PER_SECOND = 32728 * 60 / 59.8261      # ring samples in 60 frames: 32,823


def checksum(words):
    value = 2166136261
    for word in words[:127]:
        value = ((value ^ word) * 16777619) & 0xffffffff
    return value


def visits(data):
    if len(data) != 512 * 512:
        raise SystemExit('home_sound_test: FAIL: expected a 262,144-byte visit log, got %d bytes' % len(data))
    out = []
    for index, w in enumerate(struct.iter_unpack('<128I', data)):
        if w[0] != 0x31545648 or w[1] != index or not w[2] or (w[2] - 1) % 512 != index or checksum(w) != w[127]:
            continue
        if w[16] == 0x54444E53:
            out.append(w)
    return sorted(out, key=lambda w: w[2])


def report(w):
    bad = []
    def need(ok, text):
        if not ok: bad.append(text)
    game = struct.pack('<I', w[3]).decode('ascii', 'replace')
    stepped = w[124] & 0xFFFF if (w[124] >> 16) == 0x5352 else None
    secs = [w[30 + i] for i in range(12)]
    full = [s for s in secs[1:10] if s]      # seconds 2 to 10: whole seconds of feeding
    lines = []
    lines.append('visit %d (record %d), game %s, exit code %d' % (w[4], w[2], game, w[5]))
    lines.append('  sound path: %s (%d); test program: %s (%d)' % (STATES.get(w[77], '?'), w[77], RESULTS.get(w[17], '?'), w[17]))
    lines.append('  DSi sound word before / during / after: %04X / %04X / %04X; second processor: %s; way: %s; took %.1f ms out, %.1f ms back; put back again %d times'
                 % (w[10], w[11], w[12], REASONS.get(w[78], w[78]),
                    {None: 'not recorded', 0: 'one write', 1: 'stepped'}[stepped],
                    (w[125] & 0xFFFF) * LINE_MS, (w[125] >> 16) * LINE_MS, w[79]))
    lines.append('  game sound held: %s; power word at the tap %04X, held %04X, master word after %04X'
                 % ('yes' if w[13] else 'NO', w[112] & 0xFFFF, w[113] & 0xFFFF, w[126] & 0xFFFF))
    lines.append('  clock word game / Home / during / after: %04X / %04X / %04X / %04X (%d writes back); access word before / after: %08X / %08X; reset word before: %04X'
                 % (w[86], w[87], w[88], w[89], w[101], w[90], w[104], w[91]))
    lines.append('  start values that differ (bit list): %03X; bank words %08X %08X %08X %08X' % (w[100], w[93], w[94], w[95], w[96]))
    lines.append('  player: enable word %04X, port status %04X; ring position at open %d then %d, at close %d; route answer after %d lines'
                 % (w[84] & 0xFFFF, w[84] >> 16, w[102], w[103], w[111], w[85]))
    lines.append('  memory check words, program bank found / given back: %08X / %08X; data bank: %08X / %08X'
                 % (w[80], w[81], w[82], w[83]))
    lines.append('  frames %d; samples in the music %d, written %d, played by the ring %d; failed writes %d; underruns %d; unreadable positions %d'
                 % (w[18], w[27], w[19], w[22], w[20], w[21], w[23]))
    lines.append('  played per second (60 frames): %s; most in one frame %d; least written ahead %d; frames with no movement %d'
                 % (' '.join(str(s) for s in secs if s), w[24], w[25], w[26]))
    need(w[77] == 7, 'the sound path did not open: ' + STATES.get(w[77], str(w[77])))
    need(w[17] == 0, 'the test program: ' + RESULTS.get(w[17], str(w[17])))
    need(w[13] == 1, "the game's sound was not held")
    need(w[11] == 0x8000, 'the DSi sound word during the visit was %04X, not 8000' % w[11])
    need(w[12] == w[10], 'the DSi sound word came back as %04X, not %04X' % (w[12], w[10]))
    need(w[79] == 0, 'the DSi sound word had to be written back %d more times' % w[79])
    need(stepped is not None, "the second processor's test words are missing")
    need(w[89] == w[87], 'the clock word came back as %04X, not %04X' % (w[89], w[87]))
    need(w[104] == w[90], 'the access word came back as %08X, not %08X' % (w[104], w[90]))
    need((w[84] & 0xFFFF) == 0x8000, 'the player read its enable word as %04X, not 8000' % (w[84] & 0xFFFF))
    need(w[80] == w[81] and w[80], 'the program bank is not as found')
    need(w[82] == w[83] and w[82], 'the data bank is not as found')
    need(w[19] == w[27] and w[27], 'only %d of %d samples were written' % (w[19], w[27]))
    need(w[20] == 0, '%d writes failed' % w[20])
    need(w[21] == 0, '%d underruns' % w[21])
    need(w[23] == 0, 'the ring position could not be read in %d frames' % w[23])
    if w[17] == 0:
        need(256 <= w[25] <= 1536, 'the least written-ahead distance was %d samples (expected about 990; under 256 is close to a gap)' % w[25])
    need(len(full) >= 8, 'fewer than eight whole seconds were counted')
    for s in full:
        if abs(s - PER_SECOND) > PER_SECOND * 0.01:
            bad.append('a second played %d samples, expected %d within 1 %%' % (s, round(PER_SECOND)))
            break
    need(abs(w[22] - w[27]) <= 1536 + 8 * 560, 'the ring played %d samples for %d written' % (w[22], w[27]))
    lines.append('  PASS' if not bad else '  FAIL: ' + '; '.join(bad))
    return '\n'.join(lines), not bad


def main(argv):
    if len(argv) not in (2, 4) or (len(argv) == 4 and argv[2] != '--after'):
        print(__doc__)
        return 2
    after = int(argv[3]) if len(argv) == 4 else 0
    found = [w for w in visits(open(argv[1], 'rb').read()) if w[2] > after]
    if not found:
        print("FAIL: no visit of the sound route's test program in this log" + (' after record %d' % after if after else ''))
        return 1
    ok = True
    for w in found:
        text, good = report(w)
        print(text)
        ok = ok and good
    print('%d visits: %s' % (len(found), 'ALL PASS' if ok else 'NOT ALL PASS'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
