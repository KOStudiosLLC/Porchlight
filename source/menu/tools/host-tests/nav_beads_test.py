#!/usr/bin/env python3
"""The drawn box (source/gameCaseDrawn.cpp, include/navBeads.h, navBeadFront.h, navBeadInside.h, navBeadPrint.h) under sanitizers against its models in tools/beads,
byte for byte, with required failing controls. The back's model itself is held to the designer's own pictures by nav_beads_ref.json."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import base64, hashlib, json, os, shutil, struct, subprocess, sys, tempfile, types
from own_box_files import nds, png
ROOT = Path(__file__).resolve().parents[2]; ARM9 = ROOT / 'romsel_dsimenutheme/arm9'; ART = ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/beads'
for m in ('numpy', 'PIL', 'PIL.Image'):      # beads.py draws without them; only making the light map needs them
    try: __import__(m)
    except ImportError: sys.modules[m] = types.ModuleType(m)
if not hasattr(sys.modules['PIL'], 'Image'): sys.modules['PIL'].Image = sys.modules['PIL.Image']
sys.path.insert(0, str(ROOT / 'tools/beads')); import beads as B, box_model as M
REF = json.loads((ROOT / 'tools/host-tests/nav_beads_ref.json').read_text()); raw = lambda p: struct.pack(f'<{len(p)}H', *p)
empty = bytes(2048); one = struct.pack('<1024H', *[0x8000 | 77] * 1024); icon = {n: base64.b64decode(r['icon']) for n, r in REF.items()}
ring = struct.pack('<1024H', *[0 if (r := (i % 32 - 15) ** 2 + (i // 32 - 15) ** 2) > 190 or 40 < r < 90 or (r < 90 and i % 5 == 0) else 0x8000 | (77 if i % 3 else 900) for i in range(1024)])   # open inside
framed = struct.pack('<1024H', *[0xFFFF if i in (0, 31, 992, 1023) else 0x8000 if i % 32 in (0, 31) or i // 32 in (0, 31) else 0x8000 | (77 if i % 3 else 900) for i in range(1024)])   # drawn for a white ground: iconCorners.h
WHITE = {'framed': (0, 31, 992, 1023), 'radio': (0, 1, 31, 992, 993, 1023)}; bared = lambda n, i: bytes(0 if k // 2 in WHITE.get(n, ()) else b for k, b in enumerate(i))     # what the model gets of it (radio: the standard homebrew icon)
JOBS = {n: (r['title'], icon[n]) for n, r in REF.items()} | {'long': ('The Legend of the Very Long Homebrew Title That Goes On and On', icon['cam']), 'jp': ('ひみつのどうぶつ大図鑑', icon['nes']),
    'three': ('Rune Factory A Fantasy Harvest Moon', icon['cam']), 'threewide': ('LEGO® Indiana Jones™: The Original Adventures', icon['nes']), 'longword': ('A Supercalifragilisticexpialidocious Game', icon['ftp']),
    'ring': ('Pac Ring', ring), 'framed': ('Framed', framed), 'jpspace': ('ワンピース ギアスピリット', icon['god']), 'bare': ('no-icon-tool', empty), 'flat': ('Pocket World', one), 'kana': ('ポケット', empty), 'letter': ('x', empty), 'solid': ('Supercalifragilistic', icon['ftp']), 'tails': ('Gypsy quay', icon['nes']), 'uml': ('Übung 7', empty), 'caps': ('ABBA', empty)}
STUBS = {'nds/ndstypes.h': '#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;\n',
    'ndsheaderbanner.h': '#pragma once\n#include <nds/ndstypes.h>\nstruct sNDSBannerExt { u8 icon[512]; u16 palette[16]; };\nextern sNDSBannerExt bnriconTile[41]; extern bool isDirectory[40], isValid[40], isHomebrew[41]; extern int bnrRomType[41]; extern u16 headerCRC[41];\n',
    'screenClock.h': '#pragma once\n#include <nds/ndstypes.h>\nu32 navTicks(); namespace ScreenClock { inline u32 now() { return navTicks(); } inline u32 us(u32 from) { return (navTicks() - from) * 1000; } }\n',   # the same clock
    'iconTitle.h': '#pragma once\n#include <string>\nstd::string navFileOpsTitle(int); namespace NavHomebrewTitle { struct Said; } NavHomebrewTitle::Said navHomebrewSaid(int);\n',
    'coldPages.h': '#pragma once\n#define COLD_GATE\nenum ColdPage { ColdPageOwnBox }; inline bool coldPageEnsure(ColdPage) { return true; }\n',
    'navCatalogue.h': '#pragma once\nvoid navLogNote(const char *);\n', 'navTrace.h': '#pragma once\n#include <nds/ndstypes.h>\nbool navTrace(); u32 navTicks(); inline u32 navTicksToUs(u32 t) { return t * 1000; }\n', 'common/twlmenusettings.h': '#pragma once\nstruct Settings { bool secondaryDevice = false; }; inline Settings &ms() { static Settings s; return s; }\n',
    'common/systemdetails.h': '#pragma once\nstruct System { bool isRunFromSD() { return true; } }; inline System &sys() { static System s; return s; }\n',
    'graphics/FontGraphic.h': '''#pragma once
#include <nds/ndstypes.h>
#include <codecvt>
#include <locale>
#include <string>
struct FontGraphic {
	using Letter = u8[24 * 24 / 4];
	struct Glyph { const u8 *tile = nullptr; int w = 0, h = 0, left = 0, advance = 0; int level(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? 0 : 3; } };
	static char16_t arabicForm(char16_t c, char16_t, char16_t) { return c; }
	int asked = 0; u8 capCentreRow() { return 6; }
	bool glyph(char16_t c, Letter &, Glyph &g) { ++asked; if (c < 0x3000) return false; g = {nullptr, 10, 12, 1, 12}; return true; }
	static std::u16string utf8to16(std::string_view t) { return std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t>().from_bytes(t.data(), t.data() + t.size()); }
};
'''}
FLAGS = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-Wno-unused-function', '-Wno-deprecated-declarations', '-Wno-unknown-attributes', '-Daccess=cardAccess']
CONTROLS = [('white-corners-stay', 'gameCaseDrawn.cpp', '	IconCorners::clear(icon);', '	'), ('initials-not-loaded', 'gameCaseDrawn.cpp', 'title + initials(title)', 'title'), ('holes-stay-open', 'gameCaseDrawn.cpp', ' else fillHoles(icon);', ''), ('beads-forget-the-paper', 'navBeads.h', 'light >>= 3', 'light >>= 2'), ('first-paper-always', 'navBeads.h', 'title % 4', '0'), ('the-back-in-full-colour', 'gameCaseDrawn.cpp', '\t\t\toneColour(icon, own, picture.icon);\n', ''),
    ('one-deep-tone-for-all', 'navBeadPrint.h', 'while (k < 8 &&', 'while (k < 1 &&'), ('a-line-too-long', 'navBeadFront.h', 'fit(title, 224, Largest, 20, 18)', 'fit(title, 236, Largest, 20, 18)'), ('room-for-small-letters-only', 'navBeadPrint.h', 'LargestW = LetterW * Largest / Em + 6', 'LargestW = LetterW'), ('spine-letters-too-small', 'navBeadPrint.h', 'fit(title, 206, 24, 0, 18)', 'fit(title, 206, 24, 0, 12)'),
    ('no-shadow-under-the-title', 'navBeadFront.h', 'if (shade[x])', 'if (false)'), ('the-icon-at-the-upper-edge', 'navBeadFront.h', 'Top = 4;', 'Top = 0;'),
    ('one-size-of-bead', 'navBeadFront.h', '> 4) ++k;', '> 40) ++k;'), ('beads-without-a-shadow', 'navBeadFront.h', '{2, 2, 45}', '{2, 2, 64}'), ('neighbours-forgotten', 'navBeadFront.h', 'p < 2; ++p', 'p < 1; ++p'), ('initials-in-one-colour', 'navBeadPrint.h', 'Pairs[seed % 7][1]', 'Pairs[0][1]'),
    ('a-wide-icon-to-the-edge', 'navBeadInside.h', '> 28 ? 5 : 4', '> 28 ? 4 : 4'), ('the-label-fills-the-card', 'navBeadInside.h', '(lv - lu - 95 * 256)', '(lv - lu - 195 * 256)'),
    ('holes-in-the-card', 'gameCaseDrawn.cpp', 'fillHoles(opened->icon);', ';'), ('a-card-half-drawn', 'gameCaseDrawn.cpp', 'if (o.row < 128) return false;\n\topened.reset();', 'if (o.row < 112) return false;\n\topened.reset();'),
    ('spread-from-the-top', 'navBeadPrint.h', '115 - 128) >> 8; }', '115) >> 8; }'), ('kept-before-it-is-whole', 'gameCaseDrawn.cpp', 'cacheName(part, sizeof(part), finished.key, ".new")', 'cacheName(part, sizeof(part), finished.key, ".bin")'),
    ('icon-not-in-the-key', 'gameCaseDrawn.cpp', '	sum = crc({reinterpret_cast<const char *>(icon), 512}, sum);\n', ''), ('written-under-a-press', 'gameCaseDrawn.cpp', 'if (!quiet) return false;', ''),
    ('drawn-over-real-art', 'gameCaseDrawn.cpp', 'case Look::Art: r.has = Has::Art; break;', 'case Look::Art: r.has = Has::None; break;'), ('another-row-first', 'gameCaseDrawn.cpp', '((!job || strcmp(job->key, key)) && !begin(slot, key))', '(!job && !begin(slot, key))'),
    ('the-row-does-not-wait', 'gameCaseDrawn.cpp', 'job->apart = true;', ''), ('never-let-go', 'gameCaseDrawn.cpp', 'if (job && job->apart) job.reset();', ''),
    ('the-front-missing-and-still-a-box', 'gameCaseDrawn.cpp', 'if (!side) { brought.reset(); go(Do::Letters); return Step::Busy; }', ''), ('another-build-the-same-box', 'gameCaseDrawn.cpp', 'if (own) sum = crc(', 'if (false) sum = crc('),
    ('an-old-cover-beside', 'gameCaseDrawn.cpp', 'return !read || !memcmp(now, said.mark, 8);', 'return !read || now[0] != 1;'), ('the-label-not-taken', 'gameCaseDrawn.cpp', 'if (o.label) {', 'if (false) {'), ('the-sides-of-another-cover', 'ownBox.cpp', 'parts->side[1] = parts->side[2] = {};', ''),
    ('which-sides-it-brings-forgotten', 'gameCaseDrawn.cpp', 'head[24] = finished.sides;', ''), ('a-missing-side-left-as-it-was', 'gameCaseDrawn.cpp', 'std::fill_n(to, across * 128, plain);', 'std::fill_n(to, across * 128, u16(0x8000));'),
    ('the-back-waited-for', 'gameCaseDrawn.cpp', 'plain); early = !apart; }', 'plain); early = false; }'), ('a-drawn-back-waited-for', 'gameCaseDrawn.cpp', '<< 10)); early = !apart;', '<< 10)); early = false;'),
    ('the-close-up-in-the-title', 'gameCaseDrawn.cpp', '			spine = new (spineRoom) Spine(print, icon, title, own);\n', '			spine = new (spineRoom) Spine(print, icon, title, own); closeUp(icon, print.mask, picture.mx, picture.my);\n'), ('a-half-box-for-the-question', 'gameCaseDrawn.cpp', 'job->apart = true; job->early = false;', 'job->apart = true;'), ('a-front-alone-for-the-question', 'gameCaseDrawn.cpp', 'plain); early = !apart; }', 'plain); early = true; }'),
    ('the-back-said-to-be-there', 'gameCaseDrawn.cpp', 'r.sides = job->sides;   // (a drawn', 'r.sides = 3;   // (a drawn'), ('the-finished-box-not-used', 'gameCaseDrawn.cpp', 'brought->made() ? Do::Made : Do::Own', 'Do::Own'),
    ('the-flat-front-cut-off', 'gameCaseDrawn.cpp', '(2 * y + 1) * 128 * 256 / FlatHeight - 256', '(2 * y + 1) * 256 - 256'), ('a-drawn-front-as-a-cover', 'gameCaseDrawn.cpp', '	if (!(row(slot, key).sides & 1)) return Draw::No;\n', ''),
    ('drawn-whole-before-it-says-no', 'gameCaseDrawn.cpp', '		if (begun(key) && !job->brings()) return Draw::No;\n', ''),
    ('nothing-to-look-at-until-it-is-drawn', 'gameCaseDrawn.cpp', 'bookletFor(slot); return *keyFor(slot) ? bookletOf().sides : 0;', 'return brings(slot);'),
    ('the-boxart-folder-not-asked', 'gameCaseDrawn.cpp', '!access(named, F_OK) ? 2u : 0u', '0u'), ('the-boxart-folder-first', 'gameCaseDrawn.cpp', '!at.empty() && !access(at.c_str(), F_OK) ? 1u : !access(named, F_OK) ? 2u : 0u', '!access(named, F_OK) ? 2u : !at.empty() && !access(at.c_str(), F_OK) ? 1u : 0u'), ('no-name-asked-for', 'gameCaseDrawn.cpp', '!at.empty() && !access(', '!access('),
    ('a-locked-card-for-ever', 'gameCaseDrawn.cpp', 'unlink(part); learn(finished.key, Has::Art);   //', 'unlink(part);   //')]
# Programs that bring pictures of their own: every one a plain colour, so that each texel says where it came from.
flat = lambda w, h, *c: png(w, h, lambda x, y: c); RED, GREEN, BLUE, GOLD = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0)
whole = {'front.png': flat(512, 460, *RED), 'back.png': flat(512, 460, *GREEN), 'spine.png': flat(64, 460, *BLUE), 'label.png': flat(416, 416, *GOLD)}
SIDES = 'front.png', 'back.png', 'spine.png'
# A finished box (box.bin) for these three pictures, in other colours than theirs, so that it shows which was taken.
made = lambda *p: (b'TWBX\1\7\0\0' + b''.join(struct.pack('<I4s', len(d), d[-16:-12]) for d in p)).ljust(512, b'\0') + struct.pack('<16384H16384H2048H', *[0x83FF] * 16384, *[0xFC00] * 16384, *[0x801F] * 2048)
OWN = {n + '.nds': nds(t)[0] for n, t in {'whole': {'gamebox': whole}, 'front': {'x': b'1', 'gamebox': {'front.png': whole['front.png']}}, 'label': {'gamebox': {'label.png': whole['label.png']}}, 'none': {'x': b'1'},
    'broken-front': {'gamebox': dict(whole, **{'front.png': whole['front.png'][:900]})}, 'broken-back': {'gamebox': dict(whole, **{'back.png': b'no picture', 'label.png': whole['label.png'][:300]})},
    'tall': {'gamebox': {'front.png': flat(200, 400, *RED)}}, 'made': {'gamebox': dict(whole, **{'box.bin': made(*(whole[n] for n in SIDES))})}, 'made-for-others': {'gamebox': dict(whole, **{'box.bin': made(whole['back.png'] + b'more', whole['back.png'], whole['spine.png'])})}}.items()} | {'beside.png': flat(128, 115, *BLUE), 'beside2.png': flat(130, 117, *GREEN)}
def run(tmp, name, change=None):
    work = Path(tmp) / name; work.mkdir()
    for p, text in STUBS.items(): (work / 'inc' / p).parent.mkdir(parents=True, exist_ok=True); (work / 'inc' / p).write_text(text)
    (work / 'inc/common').mkdir(exist_ok=True); shutil.copy(ROOT / 'universal/include/common/firmFile.h', work / 'inc/common')
    for p in (ARM9 / 'include/iconCorners.h', ARM9 / 'source/casePlain.h', ARM9 / 'include/navBeads.h', ARM9 / 'include/navBeadPrint.h', ARM9 / 'include/navBeadFront.h', ARM9 / 'include/navBeadInside.h', ARM9 / 'include/navTitleOrder.h', ARM9 / 'include/navGameTitle.h', ARM9 / 'include/navHomebrewTitle.h', ARM9 / 'source/navGameKey.h', ARM9 / 'source/gameCaseDrawn.h', ARM9 / 'source/gameCaseDrawn.cpp', ARM9 / 'include/navBeside.h', ARM9 / 'include/navPng.h', ARM9 / 'include/navOwnBox.h', ARM9 / 'source/ownBox.h', ARM9 / 'source/navArtwork.h', ARM9 / 'include/navGameIdentity.h', ARM9 / 'source/ownBox.cpp', ARM9 / 'source/ownBoxPage.h', ARM9 / 'source/ownBoxGate.cpp'):
        text = p.read_text()
        if change and change[0] == p.name: assert text.count(change[1]) == 1, (name, text.count(change[1])); text = text.replace(change[1], change[2])
        (work / 'inc' / p.name).write_text(text)
    (work / 'sd:/_nds/TWiLightMenu').mkdir(parents=True); (work / 'nitro:/graphics').mkdir(parents=True); shutil.copytree(ART, work / 'nitro:/graphics/beads')
    for n, (_, i) in JOBS.items(): (work / f'{n}.icon').write_bytes(i)
    for n, d in OWN.items(): (work / n).write_bytes(d)
    (work / 'jobs').write_text(''.join(f'{n} {t}\n' for n, (t, _) in JOBS.items()))
    subprocess.run(['c++', *FLAGS, '-I' + str(work / 'inc'), str(ROOT / 'tools/host-tests/nav_beads_test.cpp'), str(work / 'inc/gameCaseDrawn.cpp'), str(work / 'inc/ownBox.cpp'), str(work / 'inc/ownBoxGate.cpp'), '-o', str(work / 'check')], check=True)
    r = subprocess.run([str(work / 'check')], cwd=work, capture_output=True, text=True); wrong = []
    if r.returncode == 0:
        for n in JOBS:
            box = (work / f'{n}.box').read_bytes(); got = {'front': box[:32768], 'back': box[32768:65536], 'spine': box[65536:], 'card': (work / f'{n}.card').read_bytes()}
            wrong += [f'{n}-{k}' for k, p in WANT[n].items() if p != got[k]]
    return r, wrong, work
with tempfile.TemporaryDirectory(prefix='beads-') as tmp:
    os.symlink(ART / 'map.bin', Path(tmp) / 'beads.bin'); os.chdir(tmp); L = M.Letters(ART / 'letters.bin'); WANT = {}
    for n, (t, i) in JOBS.items():
        ic = [(v & 31, v >> 5 & 31, v >> 10 & 31, v >> 15) for v in struct.unpack('<1024H', bared(n, i))]
        if n in REF:
            assert hashlib.sha256(raw(B.draw(ic, t))).hexdigest() == REF[n]['back'], (n, "the model is not the designer's any more")
        WANT[n] = dict(zip(('front', 'back', 'spine', 'card'), map(raw, M.box(B, L, ic, [ord(c) for c in t]))))
    print(f"PASS the model gives the designer's {len(REF)} pictures")
    r, wrong, work = run(tmp, 'real'); print(r.stdout, end=''); assert r.returncode == 0, r.stderr; assert not wrong, wrong; print(f'PASS {4 * len(JOBS)} faces byte for byte')
    if len(sys.argv) > 1: shutil.copytree(work, sys.argv[1])
    def control(c):
        name, *change = c; r, wrong, _ = run(tmp, name, change)
        return name, wrong or (r.returncode and ('ssertion' in r.stderr or 'Sanitizer' in r.stderr)), wrong[:2], r.stdout[-300:], r.stderr[-600:]
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 4)) as pool:   # each is a compiler of its own; a quarter of the machine
        for name, caught, faces, *said in pool.map(control, CONTROLS): assert caught, (name, *said); print('PASS caught negative control:', name, *faces, flush=True)
