#!/usr/bin/env python3
"""Everything the menu shows about the games on a card, made in one go:

    library.py --card <card> --sources <folder> --out <new folder> [--public]
    library.py --public --sources <folder> --out <new folder>        the facts file for everybody, from no card at all

It reads the card (never writes to it) and makes, in the new folder, exactly what belongs on the card:
    _nds/TWiLightMenu/gameinfo/copies.txt      which file with a game's ID is that game, which a changed copy of it, and
                                               which only borrows the ID
    _nds/TWiLightMenu/gameinfo/library.pack    title, maker, year, genre and a few sentences for every game known
    WHAT-IS-MISSING.md                         what each game on the card still lacks, and where it could come from
    FILES.txt                                  every file made, with its check sum
Run it again whenever games were added: the same card and sources give the same files, byte for byte.

--sources: a folder holding what was fetched before (nothing is fetched here):
    wikidata/{names,publishers,genres,dates,articles}.csv     CC0
    wikipedia/texts.jsonl                                     CC BY-SA 4.0
    universal-db/full.json   homebrew: name, author, kind and one line; the line is not in a --public pack
    gametdb.xml          not in a --public pack: its owners have not said yes
--corrections FILE       lines like "A2DE 2542 copy": a person's word goes before the rule's"""
import argparse, collections, csv, hashlib, json, re, struct, sys, unicodedata, urllib.parse
import xml.etree.ElementTree as ET
from pathlib import Path
import identity, pack

FIELDS = ('TITLE', 'PUBLISHER', 'YEAR', 'GENRE', 'DESCRIPTION', 'SOURCE')
clean = lambda s: re.sub(r'\s+', ' ', s or '').strip()

def sdk(sig):
    a, b, c, d = struct.unpack('<4I', sig)
    if not ((a == 0xE3A0C301 or 0xEA000000 <= a < 0xEC000000) and b == 0xE58CC208): return False
    return (0xEB000000 <= c < 0xEC000000 and 0xE3A00000 <= d < 0xE3A01000) or (c, d) in ((0xE1DC00B6, 0xE3500000), (0xEAFFFFFF, 0xE1DC00B6))

COMPANY = set('interactive entertainment software games studios publishing company inc ltd co corp llc of america europe usa'.split())
def split_title(text):
    """(title, maker): NavGameTitle::takeMaker(), word for word. The last of two or more lines is the maker's; of a long name the last two."""
    lines = text.rstrip().split('\n')
    if len(lines) < 2 or not clean(' '.join(lines[:-1])): return clean(text), ''
    by = lines.pop()
    while not clean(lines[-1]): lines.pop()
    words = re.sub('[.,]', '', by).lower().split()
    if words and all(w in COMPANY for w in words) and clean(' '.join(lines[:-1])):
        head, slash, tail = lines.pop().rpartition(' / '); by = tail + ' ' + by
        if slash: lines.append(head)
    return clean(' '.join(lines)), clean(by)

ENDINGS = ('.nds', '.dsi', '.ids', '.srl', '.app')
def read_card(card, files=None):
    """files: which ones, for a card whose games lie somewhere else than in roms."""
    rows = []
    for p in sorted((card / 'roms').rglob('*') if files is None else files, key=lambda p: p.relative_to(card).parts):   # the same order on every computer: Windows would not tell capitals apart
        if p.suffix.lower() not in ENDINGS or p.name.startswith('.') or not p.is_file(): continue
        size = p.stat().st_size; row = dict(path=p.relative_to(card).as_posix(), file=p.name, size=size); rows.append(row)
        with p.open('rb') as f:
            h = f.read(0x200)
            if len(h) < 0x160 or not any(h[:0x40]): row['damaged'] = True; continue     # nothing in it: too short, or only zeros
            a9, entry, ram, n9, a7, _, _, n7 = struct.unpack_from('<8I', h, 0x20); banner, = struct.unpack_from('<I', h, 0x68)
            i = h[12:16].decode('latin-1')
            f.seek(a9 + (0x02000800 if i[:3] == 'BIG' else entry) - ram if entry >= ram else a9); sig = f.read(16).ljust(16, b'\0')
            f.seek(banner); b = f.read(0x840) if banner else b''
        row['icon'] = identity.icon_sum(b[0x20:0x240]) if len(b) >= 0x240 else 0
        row.update(id=i, maker=h[16:18].decode('latin-1'), unit=h[0x12], header_crc=struct.unpack_from('<H', h, 0x15E)[0], homebrew=not sdk(sig) and i[:3] != 'HNA')
        if max(a9 + n9, a7 + n7) > size or (not row['homebrew'] and struct.unpack_from('<I', h, 0x80)[0] > size): row['damaged'] = True
        titles = [b[0x240 + 256 * k:0x340 + 256 * k].decode('utf-16-le', 'replace').split('\0')[0].strip() for k in range(6)] if len(b) >= 0x840 else []
        said = next((t for t in titles[1:2] + titles[:1] if t), ''); row['name'] = clean(said.split('\n')[0]); row['title'], row['by'] = split_title(said)
    return rows

def table(path):
    with open(path, encoding='utf-8') as f: return list(csv.DictReader(f))

GENRES = {'action-adventure game': 'Action-adventure', 'role-playing video game': 'Role-playing', "shoot 'em up": "Shoot 'em up", "beat 'em up": "Beat 'em up", 'crossover fiction': '',
          'science fiction video game': '', 'association football video game': 'Football', 'music video game': 'Music', 'life simulation game': 'Life simulation'}
# Not a kind of game at all; and words for where a story is set or for whom it is, which stand only where nothing better is known.
NO_KIND = {'Game', 'Non-', 'Application', 'Media', 'Episodic', 'Christmas', 'Halloween', 'Video game art', 'Video game with LGBT character', 'LGBT-themed', 'Adventure film', 'Fantasy film', 'Family film', 'Collect-a-thon platformer'}
SETTING = {'Traditional', 'Fairy tale', 'Post-apocalyptic', 'Cyberpunk', 'Espionage', 'Cheerleading', 'Space opera', 'Historical', 'Science fantasy', 'Urban fantasy', 'Fantasy', 'Steampunk', 'Neo-noir', 'Time travel', 'Superhero', 'Mecha', 'Detective', 'Magical girl', 'Horror',
           'Psychological horror fiction', 'Science fiction horror', 'Comedy anime and manga', 'Fantasy anime and manga', 'Magical girl anime and manga', 'School anime and manga', 'Ecchi', 'Art'}
def kinds(words):
    words = [w for w in words if w not in NO_KIND]; return ([w for w in words if w not in SETTING] or words)[:3]
PLAINER = {'Breakout clone': 'Brick breaker', 'Airdasher': 'Fighting', 'Puzz Loop clone': 'Puzzle', 'Mini': 'Minigame collection'}
def genre(name):
    if name in GENRES: return GENRES[name]
    g = re.sub(r'\s*(video )?games?$', '', name).strip(); g = g[:1].upper() + g[1:]; return PLAINER.get(g, g)
WHERE = {'E': ('North America', 'United States'), 'P': ('Europe', 'PAL region', 'United Kingdom', 'Australia', 'Australasia'), 'J': ('Japan',), 'K': ('South Korea',), 'U': ('Australia', 'Australasia', 'Europe')}
def year(dates, region):
    """(the year it came out in this region, the first year anywhere). Nothing on the DS is older than the DS."""
    dates = [d for d in dates if d['system'] in ('', 'Nintendo DS', 'Nintendo DSi') and '2004' <= d['date'][:4] <= '2016']
    return tuple(min((d['date'][:4] for d in x), default='') for x in ([d for d in dates if d['where'] in WHERE.get(region, ())], dates))
def year_in_words(text):
    m = re.search(r'\b(?:is|was) an? (?:[A-Z][a-z]+ )?(20\d\d) |\b(?:released|published)\b[^.]*?\b(20\d\d)\b', text); return (m[1] or m[2]) if m else ''

SERIES = re.compile(r'\b(?:is|was|are) an? [^.]*?\b(?:series|franchise)\b')
class Known:
    """Wikidata's games by name, with Wikipedia's words. A name two games share belongs to the one that is mainly called that, else to nobody,
    unless both are called just that: then it has what both say."""
    def __init__(self, at):
        self.called = {}; self.pages = []; self.names, self.main, self.items = collections.defaultdict(set), collections.defaultdict(set), collections.defaultdict(lambda: dict(names={}, PUBLISHER=[], GENRE=[], dates=[], text=''))
        for r in table(at / 'wikidata/names.csv'):
            q = r['g'].rsplit('/', 1)[1]; self.names[pack.title_key(r['name'])].add(q)
            if r['kind'] == 'label': self.main[pack.title_key(r['name'])].add(q)
            if r['kind'] == 'label': self.items[q]['names'].setdefault(r['lang'], r['name'])
            if all(ord(c) < 0x2E80 for c in r['name']): k = pack.title_key(r['name']); self.called[k] = min(self.called.get(k, (9,)), (2 * (r['lang'] != 'en') + (r['kind'] != 'label'), r['name']))
        for f, k in (('publishers', 'PUBLISHER'), ('genres', 'GENRE')):
            for r in table(at / f'wikidata/{f}.csv'):
                v = genre(r['value']) if k == 'GENRE' else r['value']; to = self.items[r['g'].rsplit('/', 1)[1]][k]
                if v and v not in to: to.append(v)
        for r in table(at / 'wikidata/dates.csv'): self.items[r['g'].rsplit('/', 1)[1]]['dates'].append(r)
        t = at / 'wikipedia/texts.jsonl'
        for l in t.open(encoding='utf-8') if t.exists() else ():
            r = json.loads(l); self.items[r['item']]['text'] = sentences(r['text']); self.pages.append((r['article'], r['revision'], self.items[r['item']]['text']))
        self.also, self.shown = {}, {}; t = Path(__file__).parent / 'also-called.tsv'           # what games call themselves where nobody else does: "Thor : God of Thunder WAYFORWARD"
        for l in t.read_text('utf-8').splitlines() if t.exists() else ():
            if l and l[0] != '#': own, q, name = l.split('\t'); self.also[pack.title_key(own)] = q; self.shown[pack.title_key(own)] = name
    def item(self, key):
        if key in self.also:                                                   # as under its usual name, where that is its own
            q = self.also[key]; i = self.items[q]; usual = pack.title_key(i['names'].get('en', ''))
            return usual != key and usual not in self.also and self.main.get(usual) == {q} and self.item(usual) or i
        q = self.names.get(key, ()); x = [self.items[i] for i in sorted(q)]
        if len(x) < 2: return x[0] if x else None
        if len(self.main.get(key, ())) == 1 and (i := self.mainly(key, next(iter(self.main[key])), q)): return i
        if len({i['names'].get('en', '').lower() for i in x}) != 1 or pack.title_key(x[0]['names'].get('en', '')) != key: return None
        first = {year(i['dates'], '')[1] for i in x}; both = lambda k: [v for v in x[0][k] if all(v in i[k] for i in x)]
        return dict(names=x[0]['names'], PUBLISHER=both('PUBLISHER'), GENRE=both('GENRE'), dates=x[0]['dates'] if len(first) == 1 else [], text='')
    def mainly(self, key, q, all):
        """"Elite Beat Agents": a series is called that too. Not where the holder is a series itself or
        says more in English ("Naruto: Ninja Council 3" for "Naruto: Ninja Council"), or another has the same English name.
        What it lacks comes from the entry for both versions, "Pokémon Black and White" for "Pokémon Black"."""
        i = self.items[q]; own = i['names'].get('en', ''); others = [self.items[o] for o in sorted(all - {q})]; mine = set(identity.words(own)); said = set(identity.words(self.called.get(key, (0, ''))[1]))
        if not own or said and said < mine or SERIES.search(i['text'][:200]) or any(o['names'].get('en', '').lower() == own.lower() for o in others): return None
        pair = [o for o in others if {'and', '&'} & set(o['names'].get('en', '').lower().split()) - set(own.lower().split()) and mine < set(identity.words(o['names']['en']))]
        i = dict(i, **{k: i[k] or pair[0][k] for k in ('PUBLISHER', 'GENRE', 'dates', 'text')}) if pair else i
        return i if i['text'] or i['dates'] or i['PUBLISHER'] else None
    def title(self, key, usual):
        """The name it was found under when that says something else: "Rayman DS", not "Rayman 2", the game it was made from."""
        said = self.called.get(key, (0, ''))[1]; a, b = identity.words(said), identity.words(usual)
        new = lambda x, y: sum(w not in identity.SMALL and not identity.has(y, w) for w in x)
        return said if said and (not usual or new(a, b) or new(b, a) > 1) else usual
    def find(self, *titles):
        for t in titles:
            if t and (i := self.item(pack.title_key(t))): return i

def sentences(text, room=420):
    """The first whole sentences that fit; a bracket full of names and dates right after the title is left out."""
    text = clean(re.sub(r'\s*\((?:[^()]|\([^()]*\))*\)', '', text, count=1) if '(' in text[:120] else text)
    out = ''
    for s in re.split(r'(?<=[.!?])\s+(?=[A-Z"“])', text):
        if out and len(out) + len(s) + 1 > room: break
        out = (out + ' ' + s).strip()
    if len(out) <= room * 2: return out
    return ''

def facts_of(item, region):
    return dict(PUBLISHER=', '.join(item['PUBLISHER'][:2]), YEAR=next(filter(None, year(item['dates'], region)), '') or year_in_words(item['text']), GENRE=', '.join(kinds(item['GENRE'])),
                DESCRIPTION=item['text'], SOURCE='Wikipedia' if item['text'] else '')

LEGAL = {'inc', 'ltd', 'co', 'corp', 'llc', 'gmbh', 'sa', 'kk'}; PLACES = {'japan', 'korea', 'america', 'usa', 'europe', 'uk'}
def maker_name(line):
    """A maker's line as a name: "©2007 Electronic Arts Inc." is Electronic Arts, "SQUARE ENIX" Square Enix."""
    line = re.sub(r'^\s*(?:(?:©|\([cC]\))\s*)?(?:(?:19|20)\d\d\s+)?(?:[Bb]y\s+)?', '', re.sub('[™®]', '', line)); out = []
    for w in line.split():
        if re.sub(r'\W', '', w).lower() in LEGAL: break
        out.append(w)
    while len(out) > 1 and out[-1].lower().strip('.,') in PLACES | {'of'}: out.pop()
    loud = ' '.join(out).isupper(); return ' '.join(w.capitalize() if loud and len(re.sub(r'\W', '', w)) > 3 else w for w in out).rstrip(' ,')
def publisher(said, line):
    """Of the publishers a source names, the one the game itself names: they are often another region's. None of them: the game's own word."""
    mine = maker_name(line); name = lambda t: [{'wb': 'warner'}.get(w, w) for w in identity.words(t)]; plain = lambda t: [w for w in name(t) if w not in COMPANY | LEGAL | PLACES]
    if not plain(mine): return maker_name(said) if said and ',' not in said and '/' not in said else said
    for part in re.split(r'\s*[,/]\s+', said):
        a, b = ''.join(name(part)), ''.join(name(mine))
        if set(plain(part)) & set(plain(mine)) or (a and (b.startswith(a) or a.startswith(b))): return maker_name(part)
    return mine

EN = set('the of and is to with your you in on for it from this that are as by at'.split())
OTHER = set('der die das und ist mit dem den ein eine sie für von zu im auf le les des et est une un dans pour vous du sur el los las una con por para en que il gli che di per sono het een van je met voor og og de'.split())
def english(text):
    """The source keeps German and French words under "EN" for games that came out only there."""
    w = re.findall(r"[^\W\d_]+", text.lower()); return sum(x in EN for x in w) >= sum(x in OTHER for x in w)

def gametdb(path):
    out = {}
    if not path.exists(): return out
    for g in ET.parse(path).getroot().iter('game'):
        i = g.findtext('id') or ''
        if not identity.usable(i): continue
        said = {l.get('lang'): l for l in g.findall('locale')}; en = said.get('EN')
        name = next((clean(said[k].findtext('title')) for k in ('EN', 'JA', 'KO', 'FR', 'DE', 'ES', 'IT') if k in said and clean(said[k].findtext('title'))), '')
        d = g.find('date'); told = (d.get('year') or '') if d is not None else ''; text = clean(en.findtext('synopsis')) if en is not None else ''
        if told and not ('2005' <= told <= '2016' or told == '2004' and d.get('month') in ('11', '12')): told = ''   # its form says 1 January 2004 where nobody filled it in; the DS came out on 21 November 2004
        if re.match(r'a\.?k\.?a\b', text, re.I): text = ''
        kinds = ', '.join(w[:1].upper() + w[1:] for w in (clean(x) for x in (g.findtext('genre') or '').split(',')) if w)
        out[i] = dict(TITLE=name, PUBLISHER=clean(g.findtext('publisher')), YEAR=told, sure=bool(told and d.get('month')), GENRE=kinds,
                      DESCRIPTION=text, SOURCE='GameTDB' if text else '')
    return out

ORDINARY = {pack.title_key(pack.homebrew_name(t)) for t in ('Box', 'Gravity', 'Videogame', 'Colors!', 'Relaunch')}   # another program may well be called that
KINDS = {'app': 'Application', 'save-tool': 'Save tool'}
def homebrew(path, public):
    """{title key: facts}. Homebrew is asked for as "homebrew <name>" (navHomebrewTitle.h): a program called like a game is not that game."""
    out, twice = {}, set()
    for a in json.loads(path.read_text('utf-8')) if path.exists() else ():
        if 'DS' not in (a.get('systems') or ()) or not clean(a.get('title')): continue
        k = pack.title_key(pack.homebrew_name(clean(a['title']))); line = '' if public else sentences(re.sub(r'\s*:[a-z0-9_+-]+:(?=\W|$)', '', a.get('description') or ''))
        if pack.title_key(pack.homebrew_name(line.rstrip('.'))) == k: line = ''   # its name and a version say nothing
        if k in ORDINARY: continue
        if k in out: twice.add(k)
        out[k] = dict(TITLE=clean(a['title']), PUBLISHER=clean(a.get('author')), YEAR='', GENRE=', '.join(KINDS.get(c, c[:1].upper() + c[1:]) for c in a.get('categories') or ()),
                      DESCRIPTION=line and line + ('' if line[-1] in '.!?' else '.'), SOURCE='Universal-DB' if line else '')
    return {k: f for k, f in out.items() if k not in twice}

def records(rows, verdict, known, db, public):
    """(by ID, by title): what the pack holds. A public pack knows no IDs, only the names games give themselves."""
    ids, names = {}, {}
    family = collections.defaultdict(list)
    for i in db: family[i[:3]].append(i)
    if not public:
        own = {r['id']: r for r in rows if verdict.get(r['path']) == 'own'}
        for i in sorted(set(db) | set(own)):
            f = dict(db.get(i) or dict.fromkeys(FIELDS, '')); r = own.get(i)
            if r and not f['TITLE']: f['TITLE'] = r['title']
            near = sorted((db[j] for j in family[i[:3]] if j != i), key=lambda x: x['TITLE'])
            item = known.find(f['TITLE'], r['title'] if r else '', *(x['TITLE'] for x in near))
            for other in ([facts_of(item, i[3])] if item else []) + near:      # another region shares maker, genre and words, never the title
                for k in ('PUBLISHER', 'GENRE'): f[k] = f[k] or other[k]
                if other['DESCRIPTION'] and (not f['DESCRIPTION'] or not english(f['DESCRIPTION']) and english(other['DESCRIPTION'])): f['DESCRIPTION'], f['SOURCE'] = other['DESCRIPTION'], other['SOURCE']
            if item and not f.get('sure'):                                     # a full date of GameTDB's stays; else Wikidata's in this region; a bare year that can follow its first one, the first; the text's
                here, first = year(item['dates'], i[3]); told = f['YEAR']
                f['YEAR'] = here or (told if told and first and 0 <= int(told) - int(first) <= 2 else '') or first or told or year_in_words(item['text'])
            if r: f['PUBLISHER'] = publisher(f['PUBLISHER'], r['by'])
            if any(f[k] for k in FIELDS[:5]): ids[i] = f
        lines = {r['by']: ids[i]['PUBLISHER'] for i, r in sorted(own.items()) if i in ids and ids[i]['PUBLISHER']}
        for i, r in own.items():                                               # a maker's line in another script: named as in another game of theirs
            if i in ids and not ids[i]['PUBLISHER']: ids[i]['PUBLISHER'] = lines.get(r['by'], '') if r['by'] else ''
    for key in [*known.names, *(k for k in known.also if k not in known.names)]:
        if key and (item := known.item(key)): names[key] = dict(facts_of(item, ''), TITLE=known.shown[key] if key in known.also else known.title(key, item['names'].get('en', '')))
    return ids, names

def copies_text(rows, verdict):
    """gameinfo/copies.txt. Changed copies first, with their names for people; the menu reads the rest quickly and keeps the first 512 lines."""
    listed = [r for r in rows if r['path'] in verdict]
    lines = sorted({f"{r['id']} {r['header_crc']:04X} {verdict[r['path']]} {r['file'].rsplit('.', 1)[0]}" for r in listed if verdict[r['path']] != 'own'})
    lines += sorted({f"{r['id']} {r['header_crc']:04X} own" + (f" {r['icon']:04X}" if r['icon'] else '') for r in listed if verdict[r['path']] == 'own'})
    return "Which file with a game's ID is that game (own, and its icon's check sum), which a changed copy of it (copy), and which only borrows the ID (other). Made by library.py; corrections go in its own file.\n" + ''.join(l + '\n' for l in lines)

def credits(pages, data):
    """What has to go with a facts file that is given to others: who wrote it, under which licence, and what was changed."""
    used = sorted({(a, n) for a, n, t in pages if t and t.encode('utf-8') in data}); name = lambda a: urllib.parse.unquote(a.rsplit('/', 1)[1]).replace('_', ' ')
    return len(used), '''# Where the facts about games come from

The file `library.pack` holds names, makers, years, kinds and short descriptions of games.

- **Descriptions:** written by the contributors of the English Wikipedia, under the licence Creative Commons Attribution-ShareAlike 4.0 (https://creativecommons.org/licenses/by-sa/4.0/). Changed here: only the first sentences are kept, and the brackets behind a game's name are left out. These descriptions stay under that licence. The %d articles are listed below; each page's history names its authors.
- **Names, makers, years and kinds of games:** Wikidata, given free of all rights (CC0 1.0, https://creativecommons.org/publicdomain/zero/1.0/).
- **Names, authors and kinds of homebrew programs:** Universal-DB (https://db.universal-team.net), whose list is under the GNU General Public License 3.0.

Names of games belong to their owners. None of them has anything to do with this menu.

## The articles
''' % len(used) + ''.join('- [%s](%s), version %s\n' % (name(a), a, n) for a, n in used)

def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--card', type=Path); a.add_argument('--sources', type=Path, required=True); a.add_argument('--out', type=Path, required=True)
    a.add_argument('--corrections', type=Path); a.add_argument('--public', action='store_true'); o = a.parse_args()
    if o.out.exists(): sys.exit(f'library: {o.out} is there already; give a new folder')
    if not o.card and not o.public: sys.exit('library: --card is missing (only a --public pack is made without one)')
    if o.card and o.out.resolve().is_relative_to(o.card.resolve()): sys.exit('library: the new folder may not lie on the card')
    if o.card and not (o.card / 'roms').is_dir(): sys.exit(f'library: no roms folder on {o.card}')
    rows = read_card(o.card) if o.card else []; known = Known(o.sources); db = {} if o.public else gametdb(o.sources / 'gametdb.xml')
    verdict = identity.judge(rows, {i: f['TITLE'] for i, f in db.items()})
    said = {}
    for l in o.corrections.read_text('utf-8').splitlines() if o.corrections else ():
        p = l.split()
        if len(p) >= 3 and p[2] in ('own', 'copy', 'other'): said[p[0], int(p[1], 16)] = p[2]
    for r in rows:
        if r['path'] in verdict: verdict[r['path']] = said.get((r['id'], r['header_crc']), verdict[r['path']])
    to = o.out / '_nds/TWiLightMenu/gameinfo'; to.mkdir(parents=True)
    if o.card: (to / 'copies.txt').write_text(copies_text(rows, verdict), 'utf-8')
    ids, names = records(rows, verdict, known, db, o.public); own_made = homebrew(o.sources / 'universal-db/full.json', o.public)
    assert not own_made.keys() & names.keys(); names.update(own_made)
    data = pack.write(ids, names); (to / 'library.pack').write_bytes(data); pack.check(data, ids, names)
    if o.public:
        used, text = credits(known.pages, data); (to / 'library-credits.md').write_text(text, 'utf-8')
        lost = {f['DESCRIPTION'] for f in names.values() if f.get('SOURCE') == 'Wikipedia'} - {t for *_, t in known.pages}; assert not lost, ('a text without its article', lost)
        print(f'credits: {used} articles')
    if not o.card: print(f'pack {len(data):,} bytes, {len(names):,} names'); return
    n = collections.Counter(verdict.values()); lack = collections.Counter(); report = []
    for r in rows:
        v = 'damaged' if r.get('damaged') else verdict.get(r['path'], 'homebrew'); f = {}
        if v == 'own': f = ids.get(r['id']) or names.get(pack.title_key(r['title'])) or {}
        gone = [k for k in FIELDS[:5] if not f.get(k)] if v == 'own' else []
        if v == 'homebrew': f = own_made.get(pack.title_key(pack.homebrew_name(r['name']))) or {}; gone = [] if f.get('DESCRIPTION') else ['DESCRIPTION']
        if v == 'own': lack.update(gone)
        report.append((r['path'], v, gone))
    (o.out / 'WHAT-IS-MISSING.md').write_text('# What the games on this card still lack\n\n' + f"{len(rows)} files: {n['own']} games, {n['copy']} changed copies, {n['other']} with a borrowed ID, {sum(x[1] == 'homebrew' for x in report)} homebrew, {sum(x[1] == 'damaged' for x in report)} incomplete.\n\n"
        + '| File | Is | Lacks |\n|---|---|---|\n' + ''.join(f"| {Path(p).name} | {v} | {', '.join(g).lower()} |\n" for p, v, g in report if g or v != 'own'), 'utf-8')
    files = [p for p in sorted(o.out.rglob('*')) if p.is_file()]
    (o.out / 'FILES.txt').write_text(''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(o.out)}\n' for p in files), 'utf-8')
    print(f"{len(rows)} files: {n['own']} games, {n['copy']} changed copies, {n['other']} with a borrowed ID; pack {len(data):,} bytes, {len(ids):,} IDs, {len(names):,} names; games lacking: {dict(lack) or 'nothing'}")

if __name__ == '__main__': main()
