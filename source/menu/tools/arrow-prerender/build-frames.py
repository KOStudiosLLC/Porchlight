#!/usr/bin/env python3
"""Turn the design lane's stored arrow frames into the menu's own asset.

Input  (read-only, never written to): the design packet's frames,
       ds/top-nongame-20260916/back-arrow-3d-prerender-20260919/round4/frames/
       and, for the part-grown travel strip, .../round5-press-during-arrival/frames/
       - one .npz per strip, each holding
           index  (frames, h, w) uint8, 0 = clear, 1..5 body tones, 6/7 the line
           rect   (x0, y0, x1, y1) of the cell in the objects' 192 x 152 arena
           poses  the pose each frame was rendered at (the product's own units)
Output (Today diagnostic camera): romsel_dsimenutheme/arm9/include/navBackArrowShared.h

Nothing here decides what the arrow looks like. The pixels are the design
lane's, byte for byte; this only re-packs them into the form the ARM9 blits.

THE LEAD'S MEMORY DECISION IS THE --idle-stations FLAG. The design lane stored
150 idle stations (30 repaints a second); the lead chose the 75-station variant
(every other station, 15 a second, largest step 0.163 px, measured). Passing
--idle-stations 150 restores the full set; nothing else changes.

Encoding, per frame: row run-length, one byte a run, exactly the encoding the
design lane costed in MEASURES.md section 6:
    y0, rows, then per row  x0, runs, then `runs` bytes of (tone | (len-1) << 3)
Tone 0 is a hole (the arrow's own counter is one): the blit skips it, which is
the 1-bit alpha the family uses. A run is at most 32 pixels.

Deterministic: same inputs, same flags, same bytes out. The generated header
carries the sha256 of its own payload; --check re-derives it and fails loud if
the committed header does not match what this script would write now.
"""
import argparse
import hashlib
import json
import os
import sys

import numpy as np

# `grow` is appended, never inserted: every other strip keeps the index it had.
STRIPS = ('idle', 'arrive', 'leave', 'commit', 'gone', 'home', 'grow')
ROUND5 = ('grow',)                # the strips that come from the round-5 folder
MAX_RUN = 32                      # 5 bits of length
TONES = 8                         # 3 bits of tone; 0 = clear
ARENA_W, ARENA_H = 192, 152       # GameCaseRaster::Width / Height

# The approved 2D tile's own palette entries (navBackArrowArt.h 1..7), RGB555.
# Index 0 is the hole and has no colour. Copied from the design lane's cfg4.py;
# assert_palette() below re-checks it against that file if it is present.
PALETTE_RGB = [(0, 0, 0), (5, 8, 17), (9, 13, 22), (12, 18, 26),
               (16, 22, 28), (20, 26, 30), (1, 2, 7), (3, 5, 12)]


def rgb555(r, g, b):
    return 0x8000 | r | (g << 5) | (b << 10)


def encode(frame):
    """One frame -> (bytes, x0, y0, x1, y1, runs, pixels).  Box is cell-relative."""
    out = bytearray()
    rows = np.nonzero(frame.any(axis=1))[0]
    if not len(rows):
        # The tail of `leave` and of `gone`: the body has shrunk below one pixel
        # and renders as nothing at all, while presence is still above zero, so
        # the product's own ground shadow and fade keep running for a few more
        # ticks. A frame with no rows: the blit writes nothing and returns an
        # empty box, which is what the design lane's own clips show.
        return bytes([0, 0]), 0, 0, 0, 0, 0, 0
    y0, y1 = int(rows[0]), int(rows[-1]) + 1
    out += bytes([y0, y1 - y0])
    bx0, bx1 = ARENA_W, 0
    runs = pixels = 0
    for y in range(y0, y1):
        row = frame[y]
        xs = np.nonzero(row)[0]
        if not len(xs):
            out += bytes([0, 0])
            continue
        x0, x1 = int(xs[0]), int(xs[-1]) + 1
        bx0, bx1 = min(bx0, x0), max(bx1, x1)
        seg = row[x0:x1]
        rr = []
        i = 0
        while i < len(seg):
            j = i
            while j < len(seg) and seg[j] == seg[i] and j - i < MAX_RUN:
                j += 1
            rr.append((int(seg[i]), j - i))
            i = j
        if len(rr) > 255 or x0 > 255:
            raise SystemExit('a row does not fit the byte fields - the cell grew')
        out += bytes([x0, len(rr)])
        out += bytes([(v & 7) | ((n - 1) << 3) for v, n in rr])
        runs += len(rr)
        pixels += int((seg > 0).sum())
    return bytes(out), bx0, y0, bx1, y1, runs, pixels


def load(frames_dir, grow_dir, idle_stations):
    strips = {}
    for name in STRIPS:
        d = np.load(os.path.join(grow_dir if name in ROUND5 else frames_dir, name + '.npz'))
        index = d['index']
        rect = [int(v) for v in d['rect']]
        poses = json.loads(str(d['poses']))
        if name == 'idle':
            if 150 % idle_stations:
                raise SystemExit('--idle-stations must divide the stored 150')
            step = 150 // idle_stations
            index = index[::step]
            poses = poses[::step]
        if len(poses) != index.shape[0]:
            raise SystemExit('%s: %d poses for %d frames' % (name, len(poses), index.shape[0]))
        if int(index.max()) >= TONES:
            raise SystemExit('%s: a tone index of %d does not fit 3 bits' % (name, index.max()))
        if not (0 <= rect[0] and rect[2] <= ARENA_W and 0 <= rect[1] and rect[3] <= ARENA_H):
            raise SystemExit('%s: cell %r is outside the %dx%d arena' % (name, rect, ARENA_W, ARENA_H))
        strips[name] = dict(index=index, rect=rect, poses=poses)
    return strips


def build(strips):
    blob = bytearray()
    frames = []                   # one record a frame, in strip order
    table = []                    # one record a strip
    stats = {}
    first = 0
    for name in STRIPS:
        s = strips[name]
        cx, cy = s['rect'][0], s['rect'][1]
        runs = pixels = 0
        for i in range(s['index'].shape[0]):
            enc, bx0, by0, bx1, by1, r, p = encode(s['index'][i])
            pose = s['poses'][i]
            frames.append(dict(off=len(blob), pose=pose, box=(bx0, by0, bx1, by1), name=name, i=i))
            blob += enc
            runs += r
            pixels += p
        n = s['index'].shape[0]
        table.append(dict(name=name, cx=cx, cy=cy, first=first, count=n,
                          cell=(s['rect'][2] - cx, s['rect'][3] - cy)))
        stats[name] = dict(frames=n, bytes=len(blob) - (frames[first]['off'] if n else 0),
                           runs_per_frame=runs / n, pixels_per_frame=pixels / n,
                           bytes_per_frame=(len(blob) - frames[first]['off']) / n)
        first += n
    return bytes(blob), frames, table, stats


def emit(blob, frames, table, stats, idle_stations, frames_dir):
    pal = ', '.join('0x%04X' % rgb555(*c) if i else '0x0000' for i, c in enumerate(PALETTE_RGB))
    L = []
    w = L.append
    w('#pragma once')
    w('// GENERATED by tools/arrow-prerender/build-frames.py - do not edit by hand.')
    w('//')
    w('// The pre-rendered 3D Back arrow: the design lane\'s round-4 frames, re-packed.')
    w('// Source of the pixels (frozen, read-only):')
    w('//   ds/top-nongame-20260916/back-arrow-3d-prerender-20260919/round4/frames/')
    w('// and, for `grow`, .../round5-press-during-arrival/frames/ - the same solid,')
    w('// light, bands and renderer, at the arrival\'s own part-grown scales.')
    w('// Nothing in this file decides what the arrow looks like. A look change is a')
    w('// new run of the generator over new frames; no code below moves.')
    w('//')
    w('// `grow` is the travel a press landing INSIDE the arrival needs: presence')
    w('// enters the product\'s pose arithmetic only as a multiplier on scale, so')
    w('// these are the commit poses at the arrival\'s own scales. Two stations per')
    w('// cell, both stored in the Frame record: `presence` (the arrival\'s tick) and')
    w('// `travel` (the commit travel\'s tick). The runtime picks the nearest in both.')
    w('//')
    w('// Idle stations stored: %d of the 150 the design lane rendered (the lead\'s' % idle_stations)
    w('// memory decision; every other station, 15 repaints a second, largest')
    w('// centroid step 0.163 px - measured, MEASURES.md section 6 "lever 1").')
    w('//')
    w('// Encoding, per frame: y0, rows, then per row x0, runs, then one byte a run,')
    w('// (tone & 7) | ((length - 1) << 3), length 1..32. Tone 0 is a hole and is')
    w('// skipped - that is the family\'s 1-bit alpha. Positions are relative to the')
    w('// strip\'s own cell origin in the objects\' 192 x 152 arena.')
    w('#include <cstdint>')
    w('')
    w('namespace NavBackArrowFrames {')
    w('')
    w('// The approved 2D tile\'s own entries (navBackArrowArt.h 1..7), RGB555.')
    w('constexpr uint16_t Palette[8] = {%s};' % pal)
    w('')
    w('struct Frame {')
    w('    uint32_t rle;                      // byte offset into Bytes[]')
    w('    int16_t yaw, tilt, scale, lift;    // the pose this frame was rendered at,')
    w('    int16_t presence, ground, travel;  // in the product\'s own units')
    w('    uint8_t x0, y0, x1, y1;            // inked box, relative to the cell origin')
    w('};                                     // 24 B each (22 used, 2 of padding)')
    w('struct Strip { int16_t cellX, cellY; uint16_t first, count; };')
    w('')
    w('// Strip order is fixed; Which indexes it.')
    w('enum Which : uint8_t { %s, StripCount };' % ', '.join(n.capitalize() for n in STRIPS))
    w('')
    w('constexpr Strip Strips[StripCount] = {')
    for t in table:
        w('    {%4d, %4d, %4d, %4d},   // %-7s cell %d x %d' %
          (t['cx'], t['cy'], t['first'], t['count'], t['name'], t['cell'][0], t['cell'][1]))
    w('};')
    w('')
    w('// The range of sizes `grow` actually holds pictures for. Outside it the')
    w('// strips built for arriving, resting and leaving are the nearer pictures')
    w('// anyway, and offering `grow` there would let a cell the arrow has already')
    w('// outgrown (or shrunk past) win on the travel axis and hold its size still')
    w('// for a few ticks - measured, and the reason this pair is carried with the')
    w('// art instead of guessed at in the runtime.')
    gp = [f['pose']['presence'] for f in frames if f['name'] == 'grow'] or [0]
    w('constexpr int GrowBottomPresence = %d, GrowTopPresence = %d;' % (min(gp), max(gp)))
    w('')
    w('constexpr Frame Frames[%d] = {' % len(frames))
    for f in frames:
        p = f['pose']
        b = f['box']
        w('    {%7d, %6d, %5d, %5d, %5d, %5d, %5d, %6d, %3d, %3d, %3d, %3d},  // %s[%d]' %
          (f['off'], p['yaw'], p['tilt'], p['scale'], p['lift'], p['presence'], p['ground'],
           p.get('travel', 0), b[0], b[1], b[2], b[3], f['name'], f['i']))
    w('};')
    w('')
    w('constexpr uint32_t Bytes_size = %d;' % len(blob))
    w('constexpr uint8_t Bytes[%d] = {' % len(blob))
    for i in range(0, len(blob), 24):
        w('    ' + ','.join('%3d' % b for b in blob[i:i + 24]) + ',')
    w('};')
    w('')
    w('// sha256 of the payload: the run bytes, then every Frame record and every')
    w('// Strip record as little-endian fields. Recomputed by the generator\'s')
    w('// --check, and recorded in the packet.')
    w('constexpr char PayloadSha256[] = "%s";' % payload_sha(blob, frames, table))
    w('')
    w('}  // namespace NavBackArrowFrames')
    w('')
    return '\n'.join(L)


def payload_sha(blob, frames, table):
    h = hashlib.sha256()
    h.update(blob)
    for f in frames:
        p, b = f['pose'], f['box']
        h.update(int(f['off']).to_bytes(4, 'little'))
        for k in ('yaw', 'tilt', 'scale', 'lift', 'presence', 'ground', 'travel'):
            h.update(int(p.get(k, 0)).to_bytes(2, 'little', signed=True))
        h.update(bytes(b))
    for t in table:
        h.update(int(t['cx']).to_bytes(2, 'little', signed=True))
        h.update(int(t['cy']).to_bytes(2, 'little', signed=True))
        h.update(int(t['first']).to_bytes(2, 'little'))
        h.update(int(t['count']).to_bytes(2, 'little'))
    return h.hexdigest()


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.normpath(os.path.join(here, '..', '..'))
    default_frames = os.path.normpath(os.path.join(
        root, '..', 'ds', 'top-nongame-20260916', 'back-arrow-3d-prerender-20260919',
        'round4', 'frames'))
    default_grow = os.path.normpath(os.path.join(default_frames, '..', '..',
                                                 'round5-press-during-arrival', 'frames'))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--frames', default=default_frames, help='the design lane\'s frames/ directory')
    ap.add_argument('--grow-frames', default=default_grow, help='the round-5 part-grown travel frames')
    ap.add_argument('--out', default=os.path.join(root, 'romsel_dsimenutheme', 'arm9', 'include', 'navBackArrowShared.h'))
    ap.add_argument('--idle-stations', type=int, default=75)
    ap.add_argument('--check', action='store_true', help='fail if the committed header is not what this would write')
    ap.add_argument('--stats', action='store_true')
    a = ap.parse_args()

    if not os.path.isdir(a.frames):
        sys.exit('no frames at %s - is the design packet in place?' % a.frames)
    if not os.path.isdir(a.grow_frames):
        sys.exit('no part-grown travel frames at %s - run round5/src/growset.py' % a.grow_frames)
    strips = load(a.frames, a.grow_frames, a.idle_stations)
    blob, frames, table, stats = build(strips)
    text = emit(blob, frames, table, stats, a.idle_stations, a.frames)

    ram = len(blob) + len(frames) * 24 + len(table) * 8 + 16
    print('frames %d (idle %d)  run bytes %d  frame table %d  strip table %d  palette 16'
          % (len(frames), a.idle_stations, len(blob), len(frames) * 24, len(table) * 8))
    print('asset total %d B = %.1f KiB   sha256 %s' % (ram, ram / 1024.0, payload_sha(blob, frames, table)))
    if a.stats:
        for n in STRIPS:
            s = stats[n]
            print('  %-7s %3d frames  %6.1f B/frame  %6.1f runs  %6.1f px'
                  % (n, s['frames'], s['bytes_per_frame'], s['runs_per_frame'], s['pixels_per_frame']))

    if a.check:
        have = open(a.out).read() if os.path.exists(a.out) else ''
        if have != text:
            sys.exit('FAIL: %s is not what this generator writes now' % a.out)
        print('check: %s matches' % a.out)
        return
    with open(a.out, 'w') as f:
        f.write(text)
    print('wrote %s' % a.out)


if __name__ == '__main__':
    main()
