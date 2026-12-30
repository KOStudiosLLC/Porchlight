#!/usr/bin/env python3
"""The first frame's takeover when the game answers late (ABI 2.2), on the host.

The supervisor puts header.firstFrame up itself in the press VBlank
(sv_main.c: hsvMain's admission, session(), firstFrameTakeover ->
presentCopy): after the admission checks and the entry setup it waits for a
VBlank line (VCOUNT >= 192) if it is on a display line, switches engine A to
VRAM display, and saves and replaces the bank's 256 rows in order, row 0
first, while the beam goes on. The frame after the press shows the guest's
frame only if every displayed row (0-191) is written before the beam scans it.

This test models exactly that rule with the measured figures (emulator):
  - the copy: 256 rows saved and replaced in 75-76 lines at 133 MHz (3.37
    rows a line; half that at 67 MHz);
  - the setup between the request and the copy: SETUP_133 lines when the
    clock goes up at admission (hsvMain, c445f9a), measured on the rig (s2j:
    Peach, requests at lines 204/205/256, copies from 210/210/262); 9 lines at
    67 MHz (s2f: request at 204, copy from 213; request at 256, a frame late);
and the NDS scanline timing (263 lines a frame, 192 displayed), for a request
answered on every line of the frame. The rule it proves:
  - at 133 MHz (the clock raised at admission): a request on VBlank lines
    192..(262 - SETUP_133) shows the guest's first frame whole on the frame
    after the press (+1), the late case the emulator measured (line 256)
    included; a later one, or one on a display line, shows it the frame after
    (+2) and never tears it;
  - at 67 MHz (SCFG locked, the clock cannot go up): the same with 9 lines.
Negative controls, each must fail: a takeover that starts on a display line
without waiting (a torn frame); a copy at a third of the rate (the beam
overtakes it); a copy that writes the rows bottom-up; the clock raised only
after the setup (the old order: line 256 is +2).
Exit 0 = the rule holds and every control failed.
"""
import sys

LINES, SHOWN = 263, 192
ROWS_PER_LINE_133 = 256 / 75.5
ROWS_PER_LINE_67 = ROWS_PER_LINE_133 / 2
SETUP_133 = 6          # lines from the request to the copy, clock raised at admission (measured on s2j: 204->210, 256->262)
SETUP_67 = 9           # the same at 67 MHz (measured on s2f)
LATE_MEASURED = 256    # Peach entry 2's request line (s2b, s2f)


def takeover(answer_line, rate, setup, wait=True, bottom_up=False):
    """Frames after the press until the guest's first frame is whole, or 'torn'.
    The press frame's VBlank is the frame 0 VBlank; answer_line is where the
    supervisor gets the request, counted from line 0 of the press frame
    (192-262 in its VBlank, 263+ on the next frame's lines)."""
    t = answer_line + setup
    if wait:
        while (t % LINES) < SHOWN:                 # on a display line: wait for the next VBlank
            t += 1
    start = t
    if (start % LINES) < SHOWN:                    # engine A switched on a display line: the rest of this frame
        return 'torn'                              # shows the bank mid-copy under the game's upper rows
    shown_frame = (start // LINES) + 1             # the frame whose scan follows this VBlank
    frame_start = shown_frame * LINES              # its line 0
    for i in range(256):
        row = 255 - i if bottom_up else i
        done = start + (i + 1) / rate              # the line by which row i of the copy is written
        if row < SHOWN and done > frame_start + row:
            return 'torn'
    return shown_frame


def check(real):
    fails = []
    for rate, setup, name in ((ROWS_PER_LINE_133, SETUP_133, '133 MHz'), (ROWS_PER_LINE_67, SETUP_67, '67 MHz')):
        last_plus1 = LINES - 1 - setup
        for line in range(192, 263):
            r = real(line, rate, setup)
            want = 1 if line <= last_plus1 else 2
            if r != want:
                fails.append('%s: answered on VBlank line %d gives %s, not +%d' % (name, line, r, want))
        for line in range(263, 263 + 192):
            r = real(line, rate, setup)
            if r != 2:
                fails.append('%s: answered on display line %d gives %s, not +2' % (name, line - 263, r))
    if real(LATE_MEASURED, ROWS_PER_LINE_133, SETUP_133) != 1:
        fails.append('the measured late case (line %d) is not +1 at 133 MHz' % LATE_MEASURED)
    return fails


def main():
    fails = check(lambda line, rate, setup: takeover(line, rate, setup))
    if fails:
        for f in fails[:10]:
            print('  ' + f)
        print('FAIL takeover_timing_test: the takeover rule does not hold')
        sys.exit(1)
    print('takeover: +1 for a request on VBlank lines 192-%d at 133 MHz (192-%d at 67 MHz), the measured late '
          'case (line %d) included; +2 and never torn after that or on a display line'
          % (LINES - 1 - SETUP_133, LINES - 1 - SETUP_67, LATE_MEASURED))
    controls = [
        ('no wait on a display line', lambda line, rate, setup: takeover(line, rate, setup, wait=False)),
        ('a third of the copy rate', lambda line, rate, setup: takeover(line, rate / 3, setup)),
        ('rows written bottom-up', lambda line, rate, setup: takeover(line, rate, setup, bottom_up=True)),
        ('the clock raised only after the setup (9 lines at 67 MHz first)',
         lambda line, rate, setup: takeover(line, rate, SETUP_67 if rate == ROWS_PER_LINE_133 else setup)),
    ]
    caught = 0
    for name, fn in controls:
        f = check(fn)
        if not f:
            print('FAIL takeover_timing_test: negative control not caught: %s' % name)
            sys.exit(1)
        print('negative control caught: %s (%s)' % (name, f[0]))
        caught += 1
    print('PASS takeover_timing_test: the first frame is up on the frame after the press for a request up to line '
          '%d (133 MHz); %d of %d negative controls caught' % (LINES - 1 - SETUP_133, caught, len(controls)))


if __name__ == '__main__':
    main()
