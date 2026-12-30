"""Assemble exact integer-scale emulator panels and check the Run in footer.

From build/claude use menu_panels.py OUTPUT.png RUN:FRAME ... [--check-counter].
"""
import argparse
import csv
import hashlib
from pathlib import Path

from PIL import Image, ImageDraw

base = Path(__file__).resolve().parents[2]


def panel(spec):
    name, frame = spec.rsplit(':', 1)
    folder = base / 'runs' / name / 'menu/capture'
    with (folder / 'frames.tsv').open() as f:
        row = next(r for r in csv.DictReader(f, delimiter='\t') if r['frame'] == frame)
    result = Image.new('RGB', (256, 384))
    for y, key in [(0, 'top'), (192, 'bottom')]:
        with Image.open(folder / 'screens' / (row[key] + '.png')) as img:
            assert img.size == (256, 192)
            result.paste(img, (0, y))
    print(spec, row['top'], row['bottom'])
    return result


def ink(page, rect):
    """Inclusive bounds, including the light edge of anti-aliased glyphs."""
    left, top, right, bottom = rect
    points = [(x, y) for y in range(top, bottom) for x in range(left, right)
              if min(page.getpixel((x, y))) < 245]
    if not points:
        return None
    xs, ys = zip(*points)
    return min(xs), min(ys), max(xs), max(ys)


def check_options(page, row, show_hint):
    divider = next(y for y in range(165, 177)
                   if len(page.crop((20, y, 236, y + 1)).getcolors()) == 1
                   and page.getpixel((120, y)) != (255, 255, 255))
    counter = ink(page, (16, 153, 48, divider))
    hint = ink(page, (50, 153, 240, divider))
    buttons = ink(page, (20, divider + 1, 236, 190))
    assert counter and buttons and bool(hint) == show_hint
    assert divider - counter[3] - 1 >= 4 and buttons[1] - divider - 1 >= 4
    if hint:
        assert divider - hint[3] - 1 >= 4 and hint[2] in (234, 235)
        assert abs(sum(hint[1::2]) - sum(counter[1::2])) <= 1
    arrow = ink(page, (18, 92, 28, 153))
    assert arrow and arrow[2] - arrow[0] == 4 and arrow[3] - arrow[1] == 6
    labels = [ink(page, (29, y, 118, y + 14)) for y in (94, 109, 124, 139)]
    assert all(labels)
    assert all(14 <= b[1] - a[1] <= 16 for a, b in zip(labels, labels[1:]))
    assert len({label[0] for label in labels}) == 1
    label = labels[row]
    delta = abs(sum(arrow[1::2]) - sum(label[1::2])) / 2
    gap = label[0] - arrow[2] - 1
    assert delta <= 0.5 and gap >= 5, (row, label, arrow, delta, gap)
    assert counter[1] - labels[-1][3] - 1 >= 4
    print('row', row, 'pointer offset', delta, 'gutter', gap, 'counter', counter, 'hint', hint,
          'divider', divider, 'clear above/below', divider - counter[3] - 1, buttons[1] - divider - 1)
    return page.crop((16, 153, 48, divider)).tobytes()


def check_counter(panels):
    assert len(panels) == 5
    reference = None
    for i, p in enumerate(panels):
        page = p.crop((0, 192, 256, 384))
        counter = check_options(page, [0, 2, 2, 2, 3][i], i in (1, 2, 3))
        if reference is None:
            reference = counter
            print('counter SHA256', hashlib.sha256(reference).hexdigest())
        assert counter == reference
        if i in (2, 3):
            assert p.crop((50, 345, 240, 362)).tobytes() == panels[1].crop((50, 345, 240, 362)).tobytes()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('frames', nargs='+')
    parser.add_argument('--check-counter', action='store_true')
    args = parser.parse_args()
    panels = [panel(s) for s in args.frames]
    if args.check_counter:
        check_counter(panels)
    sheet = Image.new('RGB', (520 * len(panels) - 8, 784), 'white')
    draw = ImageDraw.Draw(sheet)
    for i, (spec, p) in enumerate(zip(args.frames, panels)):
        draw.text((i * 520 + 4, 1), 'frame ' + spec.split(':')[-1], fill='black')
        sheet.paste(p.resize((512, 768), Image.Resampling.NEAREST), (i * 520, 16))
    with args.output.open('xb') as f:
        sheet.save(f, format='PNG')
