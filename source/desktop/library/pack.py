"""gameinfo/library.pack: facts about games, by ID and by title, read by the menu with three short reads (navFacts.h).

    0   "TWFACTS1"
    8   u32 rows in the ID table, u32 rows in the title table
   16   u32 offset of the ID table, u32 of the title table, u32 of the records, u32 size of the whole file
   32   first key of every block of 64 rows of the ID table, then of the title table (u32 each)
        ID table, title table: u32 key, u32 offset from the records; sorted by key
        records: u16 bytes, then TITLE, PUBLISHER, YEAR, GENRE, DESCRIPTION, SOURCE in UTF-8, a zero byte between them
All numbers little-endian. The ID's key is its four letters read as one number, first letter highest."""
import re, struct
import identity
FIELDS = ('TITLE', 'PUBLISHER', 'YEAR', 'GENRE', 'DESCRIPTION', 'SOURCE')
BLOCK = 64; MOST = 4000   # bytes in a record

def id_key(i): return int.from_bytes(i.encode('ascii'), 'big')
def title_key(text):
    """The same for "Mario & Luigi: Partners in Time" and "MARIO AND LUIGI - PARTNERS IN TIME". Other scripts: the letters, without spaces."""
    said = ' '.join(identity.words(text)) if not any(ord(c) >= 0x3000 for c in text) else ''.join(c for c in text if c not in ' \u3000')
    h = 2166136261
    for b in said.encode('utf-8'): h = (h ^ b) * 16777619 & 0xFFFFFFFF
    return h if said else 0

def homebrew_name(title):
    """Without a version at the end, "GameYob v0.5.2" and "ColecoDS 11.2"; navHomebrewTitle.h does the same."""
    head, _, last = title.rpartition(' ')
    return 'homebrew ' + (head if head and re.match(r'[vV]\d|\d.*\.', last) else title)

def write(ids, names):
    at, records = {}, bytearray()
    def put(f):
        r = b'\0'.join(f.get(k, '').replace('\0', '').encode('utf-8') for k in FIELDS)
        assert len(r) <= MOST, (len(r), f['TITLE'])
        if r not in at: at[r] = len(records); records.extend(struct.pack('<H', len(r)) + r)
        return at[r]
    tables = [sorted((k, put(f)) for k, f in t) for t in (((id_key(i), f) for i, f in sorted(ids.items())), ((k, f) for k, f in sorted(names.items()) if k))]
    tops = [t[::BLOCK] for t in tables]; o = 32 + 4 * sum(map(len, tops)); o2 = o + 8 * len(tables[0]); o3 = o2 + 8 * len(tables[1])
    out = b'TWFACTS1' + struct.pack('<6I', len(tables[0]), len(tables[1]), o, o2, o3, o3 + len(records))
    for t in tops: out += struct.pack(f'<{len(t)}I', *(k for k, _ in t))
    for t in tables: out += b''.join(struct.pack('<2I', *r) for r in t)
    return out + bytes(records)

def find(data, key, title=False):
    n = struct.unpack_from('<6I', data, 8); base, count = n[2 + title], n[title]
    lo, hi = 0, count
    while lo < hi:
        m = (lo + hi) // 2; k, = struct.unpack_from('<I', data, base + 8 * m)
        if k < key: lo = m + 1
        else: hi = m
    if lo == count or struct.unpack_from('<I', data, base + 8 * lo)[0] != key: return None
    at = n[4] + struct.unpack_from('<I', data, base + 8 * lo + 4)[0]; size, = struct.unpack_from('<H', data, at)
    return dict(zip(FIELDS, data[at + 2:at + 2 + size].decode('utf-8').split('\0')))

def check(data, ids, names):
    """Everything that went in comes out again."""
    assert len(data) == struct.unpack_from('<I', data, 28)[0]
    for i, f in ids.items(): assert find(data, id_key(i)) == {k: f.get(k, '') for k in FIELDS}, i
    for k, f in names.items(): assert not k or find(data, k, True) == {x: f.get(x, '') for x in FIELDS}, f
