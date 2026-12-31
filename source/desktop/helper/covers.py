"""Every game's box front in one file (_nds/TWiLightMenu/rowcovers.bin), so that the menu shows a box at once when you come to a game.

    update(card, games, tell) -> how many covers were made

The menu makes the same file by itself, one cover at a time while a game stands in the row; until then a box comes with only the game's icon on it.
Standard library only. The file's form is told in tools/row-covers/make.py of the menu; the rules for which picture is whose are navGameIdentity.cpp's.
A picture this cannot read (larger than 256 x 192, interlaced, damaged) is left to the menu, which decides for itself."""
import array, heapq, json, struct, sys, zlib
import card as disk
MENU = '_nds/TWiLightMenu'; FILE = 'rowcovers.bin'; NOTE = 'helper/covers.json'
COLOURS, SECTORS, SPARE = 246, 37, 256       # SPARE: places left free for what the menu adds itself
FRONT, SPINE = 128 * 128, 16 * 128; SIZE = SECTORS * 512; FLAT = 8
KEY = struct.Struct('<10sHI')

def u16(b): a = array.array('H', b); sys.byteorder == 'big' and a.byteswap(); return a
def raw16(a): a = array.array('H', a); sys.byteorder == 'big' and a.byteswap(); return a.tobytes()

def png(b):
    """(width, height, rows of (r, g, b) bytes) or None. As the menu's decoder gives them: see-through dots keep their colour."""
    if b[:8] != b'\x89PNG\r\n\x1a\n': return None
    at, data, table = 8, [], b''; head = None
    while at + 12 <= len(b):
        n, kind = struct.unpack_from('>I4s', b, at); part = b[at + 8:at + 8 + n]; at += 12 + n
        if len(part) < n: return None
        if kind == b'IHDR':
            if n != 13: return None
            head = struct.unpack('>IIBBBBB', part)
        elif kind == b'PLTE': table = part
        elif kind == b'IDAT': data.append(part)
        elif kind == b'IEND': break
    if not head: return None
    w, h, bits, colour, _, _, laced = head; per = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(colour)
    if not per or laced or not 0 < w <= 256 or not 0 < h <= 192 or bits not in (1, 2, 4, 8, 16) or (bits < 8 and colour not in (0, 3)): return None
    line = (w * per * bits + 7) // 8; step = max(1, per * bits // 8)
    try: d = zlib.decompressobj().decompress(b''.join(data), (line + 1) * h)
    except zlib.error: return None
    if len(d) != (line + 1) * h: return None
    rows, last = [], bytearray(line)
    for y in range(h):
        how = d[y * (line + 1)]; r = bytearray(d[y * (line + 1) + 1:(y + 1) * (line + 1)])
        if how == 1:
            for i in range(step, line): r[i] = (r[i] + r[i - step]) & 255
        elif how == 2: r = bytearray((a + c) & 255 for a, c in zip(r, last))
        elif how == 3:
            for i in range(line): r[i] = (r[i] + ((r[i - step] if i >= step else 0) + last[i] >> 1)) & 255
        elif how == 4:
            for i in range(line):
                a, c, e = (r[i - step], last[i], last[i - step]) if i >= step else (0, last[i], 0); p = a + c - e; x, y_, z = abs(p - a), abs(p - c), abs(p - e)
                r[i] = (r[i] + (a if x <= y_ and x <= z else c if y_ <= z else e)) & 255
        elif how: return None
        last = r
        if bits == 16: r = r[::2]
        elif bits < 8: many = 8 // bits; full = (1 << bits) - 1; r = bytearray((v >> (8 - bits - k * bits)) & full for v in r for k in range(many)); r = r if colour == 3 else bytearray(v * 255 // full for v in r)
        if colour == 3:
            if max(r[:w]) * 3 + 2 >= len(table): return None
            rows.append(b''.join(table[v * 3:v * 3 + 3] for v in r[:w]))
        elif colour in (0, 4): rows.append(bytes(v for i in range(w) for v in (r[i * per],) * 3))
        elif colour == 2: rows.append(bytes(r))
        else: rows.append(bytes(v for i in range(0, w * 4, 4) for v in r[i:i + 3]))
    return w, h, rows

def flat(b):
    """The front made of a cover picture, 128 x 128 dots of the console: gameCaseCoversMake()."""
    got = png(b)
    if not got: return None
    w, h, rows = got; xs = [x * w // 128 * 3 for x in range(128)]; out = []
    for y in range(128): r = rows[y * h // 128]; out += [r[x] >> 3 | r[x + 1] >> 3 << 5 | r[x + 2] >> 3 << 10 for x in xs]
    return out

def case(b):
    """(form, front, spine) of an artwork file, or None."""
    if len(b) != 32 + 2 * (2 * FRONT + SPINE) or b[:5] != b'TWCB\1' or b[5] > 7 or not b[5] & 1 or b[12:15] != bytes((128, 128, 16)): return None
    d = u16(b[32:]); front = [v & 0x7FFF for v in d[:FRONT]]; spine = [v & 0x7FFF for v in d[2 * FRONT:]] if b[5] & 4 else None
    return b[5] & 5, front, spine

def source(front, spine): return (sum(front) + 3 * sum(spine or ())) & 0xFFFFFFFF

def few(dots):
    """(colours, a colour's number for each): rowCoverMake.h. The box with most to lose is cut in two at the mean of its widest side."""
    count = {}
    for v in dots: count[v] = count.get(v, 0) + 1
    def box(part):
        n = sum(c for _, c in part); loss, wide, side, mean = 0, 0, 0, []
        for k in (0, 5, 10):
            s = sum((v >> k & 31) * c for v, c in part); q = sum((v >> k & 31) ** 2 * c for v, c in part); off = q - s * s // n; mean.append((s + n // 2) // n); loss += off
            if off > wide: wide, side = off, k
        return loss, side, mean, part
    boxes = [box(list(count.items()))]; heap = [(-boxes[0][0], 0)]
    while len(boxes) < COLOURS and heap[0][0]:
        _, i = heapq.heappop(heap); _, side, mean, part = boxes[i]; at = mean[side // 5]
        low = [p for p in part if (p[0] >> side & 31) < at] or [p for p in part if (p[0] >> side & 31) <= at]; those = {v for v, _ in low}
        for n, p in ((i, low), (len(boxes), [p for p in part if p[0] not in those])):
            b = box(p); boxes[n:n + 1] = [b]; heapq.heappush(heap, (-b[0], n))
    number = {v: n for n, b in enumerate(boxes) for v, _ in b[3]}
    return [0x8000 | b[2][0] | b[2][1] << 5 | b[2][2] << 10 for b in boxes] + [0x8000] * (COLOURS - len(boxes)), bytes(number[v] for v in dots)

def cover(key, form, front, spine):
    colours, dots = few(front + (spine or []))
    dots = dots.ljust(FRONT + SPINE, b'\0'); a = array.array('I', dots); sys.byteorder == 'big' and a.byteswap()
    return raw16(colours) + KEY.pack(key.encode(), form, source(front, spine)) + struct.pack('<I', (sum(a) + sum(colours)) & 0xFFFFFFFF) + dots

def held(b):
    """{key: (form, source, its sectors)} of the file as it lies on the card; {} when it is none."""
    if len(b) < 512 or b[:4] != b'TWRC' or struct.unpack_from('<2H', b, 4) != (1, SECTORS) or struct.unpack_from('<3H', b, 12) != (128, 128, 16): return {}
    places, first = struct.unpack_from('<2H', b, 8); out = {}
    for i in range(places):
        if 512 + i * 16 + 16 > len(b): break
        key, form, src = KEY.unpack_from(b, 512 + i * 16); at = (first + i * SECTORS) * 512; one = b[at:at + SIZE]
        if key[0] and form & 1 and len(one) == SIZE and one[492:508] == KEY.pack(key, form, src):
            a = array.array('I', one[512:]); sys.byteorder == 'big' and a.byteswap()
            if (sum(a) + sum(u16(one[:492]))) & 0xFFFFFFFF == struct.unpack_from('<I', one, 508)[0]: out[key.rstrip(b'\0').decode('latin-1')] = form, src, one
    return out

def whole(covers):
    places = (len(covers) + SPARE + 31) // 32 * 32; first = 1 + places // 32; items = sorted(covers.items())
    return struct.pack('<4s7H', b'TWRC', 1, SECTORS, places, first, 128, 128, 16).ljust(512, b'\0') + b''.join(KEY.pack(k.encode('latin-1'), f, s) for k, (f, s, _) in items).ljust(places * 16, b'\0') + b''.join(c for _, (_, _, c) in items)

def wanted(menu, games):
    """{name in the file: the picture} for the games that have one. Homebrew has none there: its box is its own."""
    out = {}
    for g in sorted(games, key=lambda g: g.word != 'own'):                # where two share a name, it is the original's
        if g.damaged or not g.finds: continue
        side = g.path.with_name(g.stem + '.menu.png'); apart = g.apart; plain = g.finds[-1]
        key = apart if side.exists() or g.word == 'other' or (g.word == 'copy' and (menu / 'caseart' / (apart + '.bin')).exists()) else plain
        english = menu / 'en/caseart' / (key + '.bin'); own = menu / 'caseart' / (key + '.bin'); beside = side.exists()
        if english.exists(): out.setdefault(key[:4] + '+' + key[5:], english)
        if own.exists(): out.setdefault(key, own)
        if english.exists() or own.exists(): continue
        for p in [side] * beside + [menu / 'boxart' / (g.file + '.png')] + [menu / at / (k + '.png') for k in g.finds for at in ('en/boxart', 'boxart')]:
            if p.exists(): out.setdefault(key, p); break
    return out

def update(card, games, tell=lambda done, of: None):
    menu = card / MENU; want = wanted(menu, games); at = menu / FILE
    old = held(at.read_bytes()) if at.exists() else {}
    try: note = json.loads((menu / NOTE).read_text('utf-8')); note = note if isinstance(note, dict) else {}
    except (OSError, ValueError): note = {}
    made, said, todo = 0, {}, []
    for key, p in want.items():
        try: b = p.read_bytes()
        except OSError: continue
        said[key] = '%08x-%d' % (zlib.crc32(b), len(b))
        if key not in old or note.get(key) != said[key]: todo.append((key, p, b))
    for n, (key, p, b) in enumerate(todo):
        tell(n, len(todo)); got = case(b) if p.suffix == '.bin' else None
        if p.suffix == '.png' and (front := flat(b)): got = 1 | FLAT, front, None
        if not got: said.pop(key); continue
        if key in old and key not in note and old[key][:2] == (got[0], source(*got[1:])): continue     # the menu has made it of this very picture (a sum: a mirrored picture has the same, so not where the file was noted)
        one = cover(key, *got); old[key] = got[0], source(*got[1:]), one; made += 1
    if made: disk.write(card, '%s/%s' % (MENU, FILE), whole(old))
    if said != note and (made or said): disk.write(card, '%s/%s' % (MENU, NOTE), json.dumps(said, indent=0, sort_keys=True).encode('utf-8'))
    return made
