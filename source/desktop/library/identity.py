"""Which game is a file really? The menu's own rule (include/navGameIdentity.h), word for word; test_library.py holds the two together."""
SMALL = {'the', 'a', 'an', 'of', 'and', 'ds', 'in', 'to', 'for', 'on', 'version', 'edition', 'game'}
FOLD = 'aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy'   # U+00C0..00FF

def words(text):
    out = ['']
    for c in text:
        o = ord(c); put = ' '
        if c == "'": continue
        if c == '&':
            if out[-1]: out.append('and')
            else: out[-1] = 'and'
            out.append(''); continue
        if '0' <= c <= '9': put = c
        elif 'a' <= c.lower() <= 'z' and o < 0x80: put = c.lower()
        elif 0xC0 <= o <= 0xFF: put = FOLD[o & 63]
        elif 0x80 <= o < 0xC0: continue
        elif 0x2100 <= o < 0x2140 or (0x2000 <= o < 0x3000 and o & 63 == 0x19): continue   # ™ and ’
        if put != ' ': out[-1] += put
        elif out[-1]: out.append('')
    return out if out[-1] else out[:-1]

def has(of, w): return w in of or (len(w) > 3 and w in ''.join(of))
def short_for(w, of):
    if len(w) < 2: return False
    if any(all(of[i + k][0] == w[k] for k in range(len(w))) for i in range(len(of) - len(w) + 1)): return True
    for o in of:
        if o[0] != w[0] or len(o) <= len(w): continue
        k = 0
        for c in o:
            if k < len(w) and c == w[k]: k += 1
        if k == len(w): return True
    return False
def foreign(own, record): return sum(w not in SMALL and not has(record, w) and not short_for(w, record) for w in own)
def names_another(i, record, own):
    if i[3] not in 'EOTUPVWXYZ': return False
    r, o = words(record), words(own)
    return any(w not in SMALL and not has(o, w) for w in r) and bool(o) and foreign(o, r) > 0
def plain_name(file):
    out, depth = '', 0
    for c in file[:file.rfind('.')] if '.' in file else file:
        if c in '([': depth += 1
        elif c in ')]': depth -= depth > 0
        elif not depth: out += c
    return out
def usable(i): return len(i) == 4 and all('A' <= c <= 'Z' or '0' <= c <= '9' for c in i)
# getGameInfo(): the first four words of the program itself; what a commercial game's own start code never has.
def homebrew(row): return bool(row.get('homebrew'))

def borrowed(record, own, its, original):
    """A file that names another game: 'copy' while its icon is the original's, else 'other'. 0: no icon to compare; then by the title."""
    if its and original: return 'copy' if its == original else 'other'
    o = words(own); names = [w for w in words(record) if w not in SMALL]
    return 'copy' if sum(has(o, w) for w in names) * 2 >= len(names) else 'other'
def icon_sum(icon):
    s = 0xFFFF
    for b in icon:
        s ^= b
        for _ in range(8): s = s >> 1 ^ 0xA001 if s & 1 else s >> 1
    return s

def judge(rows, titles):
    """{path: 'own' | 'copy' | 'other'} for every commercial file with an ID. rows: read_card(); titles: {ID: the game's name}.
    copy: a changed copy, which has the original's things until it has its own; other: it only borrows the ID."""
    out = {}; by = {}
    for r in rows:
        if not r.get('damaged') and not r['homebrew'] and usable(r['id']): by.setdefault(r['id'], []).append(r)
    for i, group in by.items():
        record = titles.get(i, ''); another = {r['path']: names_another(i, record, r['title']) for r in group}
        for r in group:
            other = another[r['path']]
            # The only file with this ID, and its name says the game's in full: a maker or subtitle in the title, no other game.
            if other and len(group) == 1: other = any(w not in SMALL and w not in words(plain_name(r['file'])) for w in words(record))
            out[r['path']] = 'copy' if other else 'own'
        for r in group:                                                    # nobody knows the game: by the file's own title, as in the menu
            game = words(record or r['title']); says = lambda x: foreign(words(plain_name(x['file'])), game)
            if any(says(o) < says(r) for o in group if o['header_crc'] != r['header_crc']): out[r['path']] = 'copy'
        original = next((r['icon'] for r in group if out[r['path']] == 'own' and r['icon']), 0)
        for r in group:
            if out[r['path']] == 'copy' and another[r['path']]: out[r['path']] = borrowed(record, r['title'], r['icon'], original)
        # Files that are the same down to the check sum are the same game: the best word on any of them.
        for word in ('copy', 'own'):
            sums = {r['header_crc'] for r in group if out[r['path']] == word}
            for r in group:
                if r['header_crc'] in sums: out[r['path']] = word
    return out
