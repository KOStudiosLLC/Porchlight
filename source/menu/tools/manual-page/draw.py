#!/usr/bin/env python3
"""draw.py <pages folder of the manual> : puts Porchlight's own first page in front of the manual in every language.

The page is drawn here from the menu's own letters (tools/system-font), nothing else. The first page of TWiLight Menu++'s
manual stays as the page "twilight", one tap away. Its page about
TWiLight Menu++'s own chat goes: people with a question about Porchlight should not land there. Needs Pillow."""
import pathlib, re, sys
from PIL import Image, ImageDraw
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'system-font'))
import sysfont
BACK, LINE, CARD, INK, LINK, SOFT = (56, 56, 56), (64, 64, 64), (206, 206, 206), (24, 24, 24), (16, 72, 168), (150, 150, 150)
W = 256
FONT = sysfont.build_all()
PAGE = [
    ('', ['Play games from your SD card.', 'Uses TWiLight Menu++ and nds-bootstrap.']),
    ('In the menu', [('A', 'Play or open a folder'), ('B', 'Back'), ('Y', 'Game details'), ('X', 'Pick up to move or delete'),
                     ('Up', 'Recent games'), ('Down', 'Folders'), ('L  R', 'Previous or next page'), ('SELECT', 'More')]),
    ('POWER shortcuts', [('Tap POWER once', 'Suspend / Resume'), ('Tap POWER twice', 'Quick Swap')]),
    ('Volume and brightness', [('Volume', 'Press + or -'), ('Brightness', 'Hold SELECT and press + or -')]),
    ('More', ['>cardcheck|SD card troubleshooting', '>twilight|TWiLight Menu++ manual']),
]
CHECK = [
    ('', ['If you see "SD card problem",', 'back up your files before you', 'check the card for errors.']),
    ('1  Back up your files', ['Turn off the DSi. Insert the SD card', 'into your computer and copy all files', 'to a new folder. If the copy fails,', 'stop and try another card reader.']),
    ('2  Check the card', ['Follow the steps for your computer.']),
    ('Windows', ['Open This PC. Right-click the SD', 'card and select Properties. Open', 'the Tools tab and select Check.']),
    ('Mac', ['Open Disk Utility. Select the SD', 'card, then First Aid, then Run.']),
    ('Linux', ['Open GNOME Disks. Select the SD', 'card and its FAT32 partition.', 'Unmount the partition. In the gear', 'menu, choose Check Filesystem.']),
    ('3  Try again', ['Eject the card from your computer.', 'Insert the card into the DSi and', 'turn on the system.']),
    ('Still seeing the error?', ['Keep your backup. Try a different', 'card reader or another SD card.']),
]
def text(d, x, y, s, ink, weight='regular'):
    m, g = FONT[weight]; w, dots = sysfont.render(m, g, s)
    for px, row in dots: d.point((x + px, y + row), ink)
    return w
def draw(page=PAGE):
    im = Image.new('RGB', (W, 1200), BACK); d = ImageDraw.Draw(im); links = []
    for y in range(0, 1200, 2): d.line((0, y, W, y), LINE)
    m, g = FONT['bold']; w, dots = sysfont.render(m, g, 'Porchlight')
    # At open, the top screen shows 174 lines and the bottom shows 192.
    # Put the hinge between rows and keep both POWER gestures in view.
    title_y, y = (40, 56) if page is PAGE else (44, 72)
    for px, row in dots: d.rectangle(((W - 2 * w) // 2 + 2 * px, title_y + 2 * row, (W - 2 * w) // 2 + 2 * px + 1, title_y + 1 + 2 * row), CARD)
    for head, rows in page:
        if head:
            tw = sysfont.render(*FONT['bold'], head)[0]
            d.rounded_rectangle((2, y, tw + 22, y + 30), 7, CARD); text(d, 12, y + 15, head, INK, 'bold'); y += 21
        d.rounded_rectangle((2, y, W - 3, y + 14 + 17 * len(rows)), 7, CARD)
        # Align actions within each section, leaving room for the longest button label.
        labels = [sysfont.render(*FONT['bold'], r[0])[0] for r in rows if isinstance(r, tuple)]
        action_x = max(68, 12 + max(labels, default=0) + 12)
        for i, r in enumerate(rows):
            b = y + 19 + 17 * i
            if isinstance(r, tuple):
                if i: d.line((12, b - 13, W - 13, b - 13), SOFT)
                text(d, 12, b, r[0], INK, 'bold')
                if action_x + text(d, action_x, b, r[1], INK) > W - 12:
                    raise ValueError(f'Manual row too wide in {head}: {r}')
            elif r[0] == '>': dest, _, name = r[1:].partition('|'); links.append((12, b - 11, text(d, 12, b, name, LINK), 16, dest))
            else: text(d, 12, b, r, INK)
        y += 22 + 17 * len(rows)
    return im.crop((0, 0, W, max(y, 366))), links
def without_chat(lang):
    for e in ('gif', 'ini'): (lang / ('chat.' + e)).unlink(missing_ok=True)
    f = lang / 'twilight.ini'; t = f.read_text('utf-8').replace('\r\n', '\n'); head, *links = re.split(r'(?m)^\[LINK\d+\]\n', t); gone = [l for l in links if re.search(r'(?m)^DEST = chat$', l)]
    if not gone: return
    x, y, w, h = (int(re.search(r'(?m)^%s = (\d+)' % k, gone[0])[1]) for k in 'XYWH')
    im = Image.open(lang / 'twilight.gif'); im.load(); mid = x + w // 2; box = (min(x, mid - 24) - 1, y - 48, max(x + w, mid + 24) + 1, y + h + 1); im.paste(im.getpixel((mid, y - 50)), box)
    im.save(lang / 'twilight.gif', interlace=False, optimize=False)
    f.write_text(head + ''.join('[LINK%d]\n%s' % (i, l) for i, l in enumerate(l for l in links if l not in gone)), 'utf-8', newline='\n')
def whole(root):
    """Pages that are only the picture of a web error (white instead of the manual's dark paper): the English page stands in."""
    n = 0
    for f in sorted(root.glob('*/*.gif')):
        if min(Image.open(f).convert('RGB').getpixel((5, 3))) > 200 and (en := root / 'en' / f.name).exists():
            for e in ('.gif', '.ini'): f.with_suffix(e).write_bytes(en.with_suffix(e).read_bytes())
            n += 1
    return n
def main(folder):
    print('pages that were web errors, now English:', whole(pathlib.Path(folder)))
    n = 0; made = {}
    for name, title, page in (('index', 'Porchlight Manual', PAGE), ('cardcheck', 'SD card troubleshooting', CHECK)):
        im, links = draw(page)
        made[name] = (im.quantize(16, dither=Image.Dither.NONE), '[INFO]\nTITLE = %s\nBG_COLOR_1 = 0x9CE7\nBG_COLOR_2 = 0xA108\n' % title + ''.join('[LINK%d]\nX = %d\nY = %d\nW = %d\nH = %d\nDEST = %s\n' % ((i,) + l) for i, l in enumerate(links)))
    for lang in sorted(pathlib.Path(folder).iterdir()):
        if not (lang / 'index.gif').is_file() or (lang / 'twilight.gif').exists(): continue
        for e in ('gif', 'ini'): (lang / ('index.' + e)).rename(lang / ('twilight.' + e))
        for other in lang.glob('*.ini'):                                # links to the old first page follow it
            t = other.read_bytes(); u = t.replace(b'DEST = index\n', b'DEST = twilight\n').replace(b'DEST = index\r\n', b'DEST = twilight\r\n')
            if u != t: other.write_bytes(u)
        for name, (p, ini) in made.items(): p.save(lang / (name + '.gif'), optimize=False, interlace=False); (lang / (name + '.ini')).write_text(ini, newline='\n')
        without_chat(lang); n += 1
    if not n: sys.exit('draw.py: no language with a first page in ' + str(folder))
    print('first page and card page in', n, 'languages,', [p.size for p, _ in made.values()])
if __name__ == '__main__': main(sys.argv[1])
