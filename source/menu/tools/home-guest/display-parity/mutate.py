#!/usr/bin/env python3
"""Negative controls for the display parity ROM: copies of the software gl2d
and compositor, each with one deliberate mistake. Every one must make the ROM
report FAIL; a mutation whose text is not found fails here (the source moved
on, so the control no longer tests anything).

    mutate.py NAME RUNTIME_DIR OUT_DIR
"""
import sys
from pathlib import Path

MUTATIONS = {
    # gl2d's flipped texture coordinates one texel off (width, not width - 1)
    'flip': ('hgGl2d.c', 'const int u1 = spr->u_off + ((flipmode & 4) ? spr->width - 1 : 0);',
             'const int u1 = spr->u_off + ((flipmode & 4) ? spr->width : 0);'),
    # vertex-colour modulation without the hardware's -1 before the shift
    'modulate': ('hgGl2d.c', 'const u32 r = ((tr6 + 1) * (vr + 1) - 1) >> 6,', 'const u32 r = ((tr6 + 1) * (vr + 1)) >> 6,'),
    # sprites of equal priority: the higher OAM index on top instead of the lower
    'tie': ('hgCompose.c', 'for (int i = 127; i >= 0; i--) {', 'for (int i = 0; i < 128; i++) {'),
    # the rasterizer's right vertical edge drawn one pixel wider
    'rightedge': ('hgGl2d.c', 'if (R.inc == 0 && (L.inc != 0 || xstart != xend) && xend != 0)\n\t\txend--;',
                  'if (0)\n\t\txend--;'),
    # brightness decrease rounding (bias 8 instead of the engine's 7)
    'fade': ('hgCompose.c', 'rb -= (((rb * f) + (0x7 * 0x010001)) >> 4) & 0x3F003F;',
             'rb -= (((rb * f) + (0x8 * 0x010001)) >> 4) & 0x3F003F;'),
}


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in MUTATIONS:
        sys.exit('usage: mutate.py {%s} RUNTIME_DIR OUT_DIR' % '|'.join(MUTATIONS))
    name, runtime, out = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
    target, old, new = MUTATIONS[name]
    out.mkdir(parents=True, exist_ok=True)
    for f in ('hgGl2d.c', 'hgCompose.c'):
        text = (runtime / f).read_text()
        if f == target:
            if text.count(old) != 1:
                sys.exit('mutate.py: %s: the text for %r is in %s %d times (want 1)' % (name, old, f, text.count(old)))
            text = text.replace(old, new)
        (out / f).write_text(text)
    print('mutate.py: %s applied to %s' % (name, target))


if __name__ == '__main__':
    main()
