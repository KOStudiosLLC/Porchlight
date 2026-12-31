#!/usr/bin/env python3
"""The part of Setup that makes a manual into a booklet: test_manuals.py [--measure]
Draws its own pages and invents its own game; the card is a folder of its own. Needs Pillow and numpy. What is not on this computer is
left out and said: the PDF part (pypdfium2, else Poppler's pdftoppm in its place), the menu's own reader (a C++ compiler and the menu's source).
--measure: also how long a booklet of 40 pages takes, and how large it is."""
import contextlib, io, os, re, shutil, struct, subprocess, sys, tempfile, time, types
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; sys.dont_write_bytecode = True
sys.path[:0] = [str(ROOT / 'desktop/helper'), str(ROOT / 'desktop/library')]
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import card as disk, helper, manuals
from card import Fail
for x in (sys.stdout, sys.stderr): x.reconfigure(errors='replace')
problems = []; left_out = []
def expect(ok, what, more=''):
    print('PASS' if ok else 'FAIL', what, '' if ok else more, flush=True)
    if not ok: problems.append(what)
def fails(what, *words):
    try: what()
    except Fail as e: return all(w in str(e) for w in words) and str(e)
    return False
def tree(d): return {p.relative_to(d).as_posix(): p.read_bytes() for p in d.rglob('*') if p.is_file()}

def draw(n, w=600, h=640, scan=0):
    """Page n: text, a tint, a picture, and its number as eight dark or light fields along the top, which number() reads back."""
    im = Image.new('RGB', (w, h), (250, 246, 236)); d = ImageDraw.Draw(im); u = w // 10
    for b in range(8): d.rectangle((u + b * u, h // 32, u * 2 + b * u - 4, h * 5 // 64), (30, 30, 60) if n >> b & 1 else (250, 200, 120))
    d.rectangle((u, h - 180, w - u, h - 60), (120 + n * 7 % 100, 180, 220)); d.ellipse((w // 3, h - 170, w // 3 + 130, h - 70), (230, 60 + n % 90, 40)); d.text((w // 2, h - 30), str(n), (0, 0, 0), ImageFont.load_default(26), 'mm')
    for i, y in enumerate(range(h // 9, h - 200, 18)): d.text((u, y), 'Page %d, line %d: press A to open the door and B to go back.' % (n, i), (20, 20, 20), ImageFont.load_default(14))
    return Image.fromarray(np.clip(np.asarray(im) + np.random.default_rng(n).normal(0, scan, (h, w, 3)), 0, 255).astype('u1')) if scan else im
def number(im):
    a = np.asarray(im.convert('L').resize((600, 640))); return sum(int(a[30:42, 75 + b * 60:100 + b * 60].mean() < 120) << b for b in range(8))
def beside(a, b): im = Image.new('RGB', (a.width + b.width, a.height)); im.paste(a, (0, 0)); im.paste(b, (a.width, 0)); return im

class StandIn(types.ModuleType):
    """pypdfium2's own names, as far as manuals.pdf() uses them, over pdftoppm: for tests on a computer without it."""
    class PdfiumError(RuntimeError): pass
    class PdfDocument:
        def __init__(self, path):
            r = subprocess.run(['pdfinfo', '-f', '1', '-l', '9999', path], capture_output=True, text=True, errors='replace'); self.path = path
            if r.returncode: raise StandIn.PdfiumError('Failed to load document (PDFium: %s).' % ('Incorrect password error' if 'assword' in r.stderr else 'Data format error'))
            self.sizes = [(float(w), float(h))[::-1 if int(turn) % 180 else 1] for w, h, turn in re.findall(r'^Page +\d+ size: +([\d.]+) x ([\d.]+).*\nPage +\d+ rot: +(\d+)', r.stdout, re.M)]      # PDFium's size is that of the page as it is seen
        def __len__(self): return len(self.sizes)
        def __getitem__(self, n):
            def render(scale=1):
                r = subprocess.run(['pdftoppm', '-cropbox', '-r', str(72 * scale), '-f', str(n + 1), '-l', str(n + 1), self.path], capture_output=True); assert not r.returncode, r.stderr
                return types.SimpleNamespace(to_pil=lambda: Image.open(io.BytesIO(r.stdout)))
            return types.SimpleNamespace(get_size=lambda: self.sizes[n], render=render)

def game(path, code, title, crc):
    """An invented game file, as far as library.read_card() looks at it."""
    b = bytearray(0x2000); b[0:4] = b'TEST'; b[12:16] = code.encode(); b[16:18] = b'XX'
    struct.pack_into('<8I', b, 0x20, 0x400, 0x2000000, 0x2000000, 0x100, 0x600, 0x2380000, 0x2380000, 0x100); struct.pack_into('<I', b, 0x68, 0x1000); struct.pack_into('<I', b, 0x80, 0x2000); struct.pack_into('<H', b, 0x15E, crc)
    struct.pack_into('<4I', b, 0x400, 0xE3A0C301, 0xE58CC208, 0xEB000000, 0xE3A00000); b[0x1240:0x1240 + 0x600] = (title + '\nNobody').encode('utf-16-le').ljust(256, b'\0') * 6
    path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(b)
def talk(card, *said):
    """The whole flow, as the person answers it: (what was on the screen, the pictures that were shown)."""
    menu = card / helper.MENU; made = helper.Made(menu); games, _ = helper.read(card, menu, made); answers = iter(said); seen = []; out = io.StringIO()
    def look(p, viewer): seen.append(Image.open(p).copy())
    was = helper.show; helper.show = look; manuals.input = lambda _: next(answers); helper.input = manuals.input
    try:
        with contextlib.redirect_stdout(out): manuals.ask(menu, made, games, 'none', card.parent / 'work', helper)
        assert next(answers, None) is None, 'not every answer was asked for'
    except StopIteration: raise AssertionError('asked more than expected:\n' + out.getvalue()) from None
    finally: helper.show = was; del manuals.input, helper.input
    return out.getvalue(), seen

READER = r'''
#include "manualTiles.h"
#include "navGameIdentity.h"
#include <cstdlib>
#include <string>
#include <vector>
typedef uint8_t u8; typedef uint32_t u32;
#define COVER_STAYS
struct Settings { bool secondaryDevice = false; }; static Settings &ms() { static Settings s; return s; }
struct NoBook { int pages = 0; FILE *page(int, FILE *, uint32_t &, uint32_t &) const { return nullptr; } }; static int CURPOS;
namespace GameCaseDrawn { static bool is(const char *) { return false; } static NoBook booklet(const char *) { return {}; } static NoBook bookletFor(int) { return {}; } }
%s
// In the folder that holds "sd:": key -> the pages the menu counts, then of each page: does it open, all four sizes to the last tile.
int main(int n, char **a) {
    const std::string id = a[1]; const unsigned pages = gameManualPages(id); printf("%%u", pages);
    for (unsigned p = 0; p < pages; ++p) {
        ManualPlace in; const char *code = nullptr; FILE *f = manualPage(id, p, nullptr, in, code); u8 h[32]; if (!f || fread(h, 1, 32, f) != 32) { printf(" %%u: missing", p); return 1; }
        std::vector<uint64_t> room(ManualTiles::MaxPageBytes / 8); ManualTiles t; if (!t.open(f, h, code, p, reinterpret_cast<u8 *>(room.data()), ManualTiles::MaxPageBytes, nullptr, 0, nullptr, in)) { printf(" %%u: %%s", p, t.error); return 1; }
        while (t.step()) {} if (t.error || !t.loaded[0] || !t.loaded[1] || !t.loaded[2] || !t.loaded[3]) { printf(" %%u: %%s", p, t.error ? t.error : "not all of it"); return 1; }
    }
    puts(" open");
}'''
def reader(t):
    """The menu's own code, built for this computer: (its packer, for "-u"; "key -> pages that open"; every way it reads a page), or None."""
    cc = shutil.which('clang++') or shutil.which('g++'); src = ROOT / 'menu/romsel_dsimenutheme/arm9'
    if not cc or not src.is_dir(): return None
    s = (src / 'source/gameCover.cpp').read_text('utf-8'); parts = [re.search(p + r'.*?\n}\n', s, re.S)[0] for p in (r'FILE \*manualPage\(', r'COVER_STAYS unsigned gameManualPages\(')]
    (t / 'reader.cpp').write_text(READER % '\n'.join(parts), 'utf-8'); jobs = []
    for name, of, how in (('pack', ROOT / 'menu/tools/manual-assets/pack.cpp', ['-O2']), ('reader', t / 'reader.cpp', ['-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']), ('ways', ROOT / 'menu/tools/host-tests/manual_packed_test.cpp', ['-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'])):
        jobs.append(subprocess.Popen([cc, '-std=c++17', '-w', *how, '-I', str(src / 'source'), '-I', str(src / 'include'), str(of), '-o', str(t / name)], stderr=subprocess.PIPE, text=True))
    for j in jobs:
        said = j.communicate()[1]
        if j.returncode: sys.exit('the menu\'s reader does not build here:\n' + said[-2000:])
    return t / 'pack', t / 'reader', t / 'ways'
def back(pack, data, size=0):
    """A page as the menu's own unpacker gives it."""
    w, h = (n + (1 << size) - 1 >> size for n in struct.unpack_from('<HH', data, 12)); return np.frombuffer(subprocess.run([str(pack), '-u', str(size)], input=data, capture_output=True, check=True).stdout, 'u1').reshape(h, w, 3)

def main(t):
    one = [draw(n) for n in range(1, 13)]
    # Pictures: order, letters, what is no page.
    d = t / 'Käthes Anleitung 日本'; d.mkdir()
    for n, im in enumerate(one, 1): im.save(d / ('Seite é日 %d.%s' % (n, 'jpg' if n % 3 == 0 else 'png')), **({'quality': 90} if n % 3 == 0 else {}))
    (d / '._Seite é日 1.png').write_bytes(b'no picture'); (d / 'note.txt').write_text('x'); book, words = manuals.pages(d)
    expect([number(p) for p in book] == list(range(1, 13)) and not words, 'pictures in natural order, 2 before 10', ([number(p) for p in book], words))
    expect({p.size for p in book} == {(600, 640)}, 'small pictures are not blown up')
    d = t / 'double'; d.mkdir(); beside(one[7], one[0]).save(d / '1.png')
    for n in (1, 3, 5): beside(one[n], one[n + 1]).save(d / ('%d.png' % (n + 1)))
    double, words = manuals.pages(d); expect([number(p) for p in double] == list(range(1, 9)) and '4 double pages' in words and 'cover' in words, 'double pages cut, the cover sheet gives front and back', ([number(p) for p in double], words))
    d = t / 'mixed'; d.mkdir(); one[0].save(d / '1.png'); beside(one[1], one[2]).save(d / '2.png'); one[3].resize((300, 640)).save(d / '3.png')
    mixed, words = manuals.pages(d); expect([number(p) for p in mixed[:3]] == [1, 2, 3] and {p.size for p in mixed} == {(600, 640)} and 'A double page' in words and 'number 2' in words and 'white margin' in words, 'single covers beside a double page; another shape gets a margin', words)
    d = t / 'side'; d.mkdir(); im = one[4].rotate(90, expand=True); e = Image.Exif(); e[0x0112] = 6; im.save(d / 'a.jpg', exif=e); expect(number(manuals.pages(d)[0][0]) == 5, 'a photo that lies on its side stands up')
    # What cannot be a manual says so.
    d = t / 'empty'; d.mkdir(); expect(fails(lambda: manuals.pages(d), 'no pictures'), 'an empty folder'); (d / '1.png').write_bytes(b'\x89PNG broken'); expect(fails(lambda: manuals.pages(d), '1.png', 'damaged'), 'a broken picture')
    whole = (t / 'double/1.png').read_bytes(); (d / '1.png').write_bytes(whole[:len(whole) // 2]); expect(fails(lambda: manuals.pages(d), '1.png'), 'a picture that breaks off')
    expect(fails(lambda: manuals.pages(t / 'nowhere.pdf'), 'no "') and fails(lambda: manuals.pages(t / 'empty/1.png'), 'no PDF and no folder'), 'a place that is not there, a single picture')
    # The PDF.
    source = t / 'Anleitung é 日.pdf'; hd = [draw(n, 900, 960) for n in range(1, 13)]; hd[0].save(source, save_all=True, append_images=hd[1:], resolution=200)
    if 'pypdfium2' not in sys.modules:
        try: import pypdfium2
        except ImportError:
            expect(fails(lambda: manuals.pages(source), 'Save the pages as pictures'), 'without a PDF reader it says what to do')
            if shutil.which('pdftoppm') and shutil.which('pdfinfo'): sys.modules['pypdfium2'] = StandIn('pypdfium2'); left_out.append('pypdfium2 itself (pdftoppm stood in for it)')
            else: left_out.append('PDFs (neither pypdfium2 nor pdftoppm is here)')
    pdfs = 'pypdfium2' in sys.modules
    if pdfs:
        got, words = manuals.pages(source); expect([number(p) for p in got] == list(range(1, 13)) and max(got[0].size) == 1024 and not words, 'a PDF, its pages in order and as large as a page may be', (got[0].size, words))
        d2 = [beside(hd[7], hd[0]), beside(hd[1], hd[2])]; d2[0].save(t / 'two.pdf', save_all=True, append_images=d2[1:]); expect([number(p) for p in manuals.pages(t / 'two.pdf')[0]] == [1, 2, 3, 8], 'a PDF of double pages')
        (t / 'broken.pdf').write_bytes(b'%PDF-1.4\n' + os.urandom(900)); expect(fails(lambda: manuals.pages(t / 'broken.pdf'), 'cannot be opened', 'damaged'), 'a broken PDF')
    # The sheet.
    s = manuals.sheet(book); w = 210 + 14; expect(s.width == 14 + 5 * w and number(s.crop((14, 14, 224, 14 + 224))) == 1 and number(s.crop((14 + w, 14 + 2 * (224 + 44), 224 + w, 14 + 2 * (224 + 44) + 224))) == 12, 'the sheet has them in order, front first and back last', s.size)
    if os.environ.get('SHEET'): s.save(os.environ['SHEET'])
    # The files, read back by the menu's own code.
    files = dict(manuals.booklet(book, 'TEST')); case = files['booklets/TEST/case.bin']; expect(list(files) == ['booklets/TEST/%03d.bin' % n for n in range(12)] + ['booklets/TEST/case.bin'] and len(case) == 32 + 65536 and case[:16] == b'TWBI\1\1\0\0TEST\x80\x80\x0c\0', 'the names and the case.bin the menu asks for')
    busy = [draw(n, 1024, 1010, 60) for n in (0, 1, 2)]; three = [d for n, d in manuals.booklet(busy, 'TEST')][:3]; expect(max(map(len, three)) <= manuals.MOST, 'a page full of grain stays within %d bytes' % manuals.MOST, [len(d) for d in three])
    menu_ = reader(t)
    if menu_:
        pack, opens, ways = menu_; far = []
        for n, im in enumerate(book):
            data = files['booklets/TEST/%03d.bin' % n]; c = subprocess.run([str(pack), 'TEST', str(n), str(manuals.MOST), *map(str, im.size)], input=im.tobytes(), capture_output=True, check=True).stdout; page = np.asarray(im).astype(int); mine, its = back(pack, data), back(pack, c); far.append((abs(mine - page).mean(), abs(its - page).mean(), len(data) / len(c)))
        expect(all(a < b + .05 and abs(r - 1) < .01 for a, b, r in far), 'as true to the page as the menu\'s own packer, and as small', far); expect([number(Image.fromarray(back(pack, files['booklets/TEST/%03d.bin' % n], 1))) for n in range(12)] == list(range(1, 13)), 'every packed page is the page it should be')
        names = []
        for n, data in enumerate([three[0], three[1], dict(manuals.booklet([one[0], one[1], one[2]], 'TEST'))['booklets/TEST/002.bin']]):
            f = t / ('p%d' % n); names.append(str(f)); (t / ('p%d.page' % n)).write_bytes(data)
            for l in range(4): (t / ('p%d.%d' % (n, l))).write_bytes(back(pack, data, l).tobytes())
        r = subprocess.run([str(ways), *names], capture_output=True, text=True); expect(r.returncode == 0, 'the menu\'s reader gives every dot of three pages by every way it has: ' + r.stdout.strip().splitlines()[0][:110] if r.stdout.strip() else 'the menu\'s reader', r.stdout + r.stderr[-1500:])
        # A long book: a page's file has only the lowest 8 bits of its number, the names have it whole.
        long = [draw(n, 300, 320) for n in range(1, manuals.PAGES + 1)]; d = t / 'long/sd:' / helper.MENU
        for name, data in manuals.booklet(long, 'TEST'): (d / name).parent.mkdir(parents=True, exist_ok=True); (d / name).write_bytes(data)
        r = subprocess.run([str(opens), 'TEST'], cwd=t / 'long', capture_output=True, text=True); expect(r.stdout.strip() == '%d open' % manuals.PAGES, 'the menu\'s own code opens a book of %d pages' % manuals.PAGES, r.stdout + r.stderr[-800:])
        expect([number(Image.fromarray(back(pack, (d / ('booklets/TEST/%03d.bin' % n)).read_bytes(), 1))) for n in (254, 255, 256, 299)] == [255, 0, 1, 300 & 255], 'pages 255, 256, 257 and 300 are the pages they should be')
    else: left_out.append('the menu\'s own reader (no C++ compiler, or no menu source)')
    expect(fails(lambda: manuals.booklet([one[0]] * (manuals.PAGES + 1), 'TEST'), '1 to %d pages' % manuals.PAGES), 'one page more is refused')
    # The questions, on a card of its own.
    card = t / 'Käthes Karte'; menu = card / helper.MENU; menu.mkdir(parents=True); game(card / 'Spiele/Pokémon é 日本.nds', 'ZZTE', 'Invented One', 0x1111); game(card / 'Spiele/Other Thing.nds', 'ZZXE', 'Other Thing', 0x2222); game(card / 'Spiele/Other Thing (changed).nds', 'ZZXE', 'Quite Different Words', 0x3333); (menu / 'gameinfo').mkdir(); (menu / 'gameinfo/copies.txt').write_text('ZZXE 3333 copy\n')
    start = tree(card); own = lambda: {n[len(helper.MENU) + 1:]: b for n, b in tree(card).items() if n.startswith(helper.MENU) and '/helper/' not in n and '/gameinfo/' not in n}; folder = str(t / 'Käthes Anleitung 日本')
    text, _ = talk(card, ''); expect(tree(card) == start and 'Which game?' in text, 'going back changes nothing')
    text, seen = talk(card, 'pokemon', '"%s"' % folder, 's', ''); expect(tree(card) == start and len(seen) == 1 and 'Is this right?' in text and '12 pages' in text and 'up to 5.' in text, 'it shows the sheet and the room it takes, and stops without a trace', text)
    text, _ = talk(card, 'pokemon', str(t / 'empty'), str(t / 'nowhere'), '', ''); expect(tree(card) == start and 'damaged' in text and 'There is no "' in text, 'a wrong file is said and asked for again', text)
    text, seen = talk(card, 'POKE\u0301MON', folder.replace(' ', '\\ ') if os.name != 'nt' else folder, 't', 't', 't', 'y', ''); mine = own(); expect(len(mine) == 13 and set(mine) == {'booklets/ZZTE/%03d.bin' % n for n in range(12)} | {'booklets/ZZTE/case.bin'} and len(seen) == 4 and number(seen[1].crop((14, 14, 224, 238))) == 12 and number(seen[2].crop((14, 14, 224, 238))) == 1, 'turned round and put on the card', (text, sorted(mine)))
    expect({k: v for k, v in tree(card).items() if k in start} == start and not list((t / 'work').iterdir()), 'the games are untouched, and no picture is left on the computer')
    made = helper.Made(menu); expect(all(made.ours(n) and made.files[n][2] == 'ZZTE' for n in mine), 'Setup knows them as its own')
    if menu_:
        pack, opens, _ = menu_; expect(number(Image.fromarray(back(pack, mine['booklets/ZZTE/000.bin']))) == 12, 'the order that was said yes to is the one on the card')
        os.symlink(card, t / 'sd:', target_is_directory=True); r = subprocess.run([str(opens), 'ZZTE'], cwd=t, capture_output=True, text=True); expect(r.stdout.strip() == '12 open', 'the menu\'s own code finds the booklet on the card and opens all 12 pages', r.stdout + r.stderr[-800:])
    text, _ = talk(card, ''); n = next(l.split(']')[0].split('[')[1] for l in text.splitlines() if 'has a manual' in l); text, _ = talk(card, n, 'n', ''); expect(own() == mine and 'already has a manual of 12 pages' in text, 'a manual that is there is not replaced without a yes', text)
    text, _ = talk(card, 'pokemon', 'y', str(t / 'mixed'), 's', ''); expect(own() == mine, 'nor before the new one is right')
    text, _ = talk(card, 'pokemon', 'y', str(t / 'mixed'), 'y', ''); four = own(); expect(len(four) == 5 and struct.unpack_from('<H', four['booklets/ZZTE/case.bin'], 14) == (4,), 'a shorter one takes its place, nothing of the longer is left', sorted(four))
    usage = shutil.disk_usage; tight = types.SimpleNamespace(total=1 << 30, free=1 << 20); shutil.disk_usage = lambda p: tight
    try: before = tree(card); text, _ = talk(card, 'pokemon', 'y', folder, 'y', ''); expect(tree(card) == before and 'The card is full' in text and 'Nothing was changed' in text, 'a full card: said, and the old manual is still there', text)
    finally: shutil.disk_usage = usage
    write = disk.write; done = []
    def breaks(c, name, data):
        done.append(name)
        if name.endswith('003.bin'): raise Fail('The card is full: 1.0 MB more are needed.')
        write(c, name, data)
    disk.write = breaks
    try: text, _ = talk(card, 'thing (ch', folder, 'y', '')
    finally: disk.write = write
    expect(own() == four and 'did not work' in text and not any('ZZX' in n for n in helper.Made(menu).files), 'when the card gives out on the way nothing half is left', (sorted(own()), text))
    # Where the menu looks for a changed copy's manual.
    text, _ = talk(card, 'thing (ch', str(t / 'mixed'), 'y', ''); expect('booklets/ZZXE/case.bin' in own() and 'the same manual for' in text, 'a changed copy without anything of its own shares the original\'s, and that is said', (text, sorted(own())))
    (menu / 'caseinside').mkdir(); (menu / 'caseinside/ZZXE-3333.bin').write_bytes(b'TWBI\1\2\0\0ZZXE\x80\x80\0\0' + bytes(16 + 98304)); talk(card, 'thing (ch', str(t / 'mixed'), 'y', ''); expect('booklets/ZZXE-3333/case.bin' in own(), 'one that has its own label gets its own manual')
    theirs = b'TWBI\1\1\0\0ZZTE\x80\x80\7\0' + bytes(16 + 98304); (menu / 'en/caseinside').mkdir(parents=True); (menu / 'en/caseinside/ZZTE.bin').write_bytes(theirs); before = tree(card); text, _ = talk(card, 'pokemon', ''); expect(tree(card) == before and 'English manual' in text, 'an English manual that would hide the new one is said', text)
    # A Japanese game may have its own manual and an English one beside it.
    game(card / 'Spiele/Nihon.nds', 'ZZYJ', 'Nihon', 0x4444); label = bytes(range(256)) * 128; (menu / 'caseinside/ZZYJ.bin').write_bytes(b'TWBI\1\2\0\0ZZYJ\x80\x80\0\0' + bytes(16) + b'\x11\x91' * 32768 + label); before = own()
    text, _ = talk(card, 'nihon', 'b', ''); expect(own() == before and 'Which manual' in text, 'a Japanese game: asked which of the two it is, and going back changes nothing', text)
    talk(card, 'nihon', 'o', folder, 'y', ''); japanese = {k: v for k, v in own().items() if k not in before}; expect(len(japanese) == 13 and not any(k.startswith('en/') for k in japanese), 'its own manual lies where it always did', sorted(japanese))
    talk(card, 'nihon', 'e', str(t / 'mixed'), 'y', ''); now = own(); extra = {k: v for k, v in now.items() if k not in before and k not in japanese}; mark = extra.get('en/caseinside/ZZYJ.bin', b'')
    expect(set(extra) == {'en/caseinside/ZZYJ.bin', 'en/booklets/ZZYJ/case.bin'} | {'en/booklets/ZZYJ/%03d.bin' % n for n in range(4)} and all(now[k] == v for k, v in {**before, **japanese}.items()), 'the English one lies beside it, and nothing else changed', sorted(extra))
    expect(len(mark) == 98336 and mark[:6] == b'TWBI\1\2' and mark[8:12] == b'ZZYJ' and mark[14:16] == b'\0\0' and mark[65568:] == label, 'the file that leads the menu to it has the card\'s label and no booklet of its own')
    if menu_: r = [subprocess.run([str(opens), k], cwd=t, capture_output=True, text=True).stdout.strip() for k in ('en/ZZYJ', 'ZZYJ')]; expect(r == ['4 open', '12 open'], 'the menu\'s own code opens the English one and the original', r)
    text, _ = talk(card, 'nihon', 'e', 'y', str(t / 'mixed'), 'y', ''); expect(own() == now and 'already has an English manual of 4 pages' in text, 'an English one is replaced only after a yes, and leaves nothing behind', text)
    text, _ = talk(card, 'nihon', 'o', 'n', ''); expect(own() == now and 'shows its English manual first' in text, 'for the original it says that the English one is shown first', text)
    if '--measure' in sys.argv:
        for what, book, scan in (('clean pages', [draw(n, 1024, 1010) for n in range(40)], 0), ('pages with the grain of a scan', [draw(n, 1024, 1010, 12) for n in range(40)], 12)):
            at = time.time(); files = manuals.booklet(book, 'TEST'); print('40 %s, 1024 x 1010: %.1f s to pack, %.1f MB, the largest page %d bytes' % (what, time.time() - at, sum(len(d) for _, d in files) / 1e6, max(len(d) for _, d in files)))
        if pdfs: hd = [draw(n, 1240, 1220, 12) for n in range(40)]; hd[0].save(t / '40.pdf', save_all=True, append_images=hd[1:]); at = time.time(); manuals.pages(t / '40.pdf'); print('40 pages out of a PDF: %.1f s (%s)' % (time.time() - at, 'the stand-in' if isinstance(sys.modules['pypdfium2'], StandIn) else 'pypdfium2'))

if __name__ == '__main__':
    begun = time.time()
    with tempfile.TemporaryDirectory(prefix='a manual & more ') as t: main(Path(t).resolve())
    for x in left_out: print('LEFT OUT', x)
    if problems: sys.exit('failed checks: ' + ', '.join(problems))
    print('PASS manuals, %.0f s, Python %s' % (time.time() - begun, sys.version.split()[0]))
