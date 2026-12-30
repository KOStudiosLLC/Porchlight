#!/usr/bin/env python3
"""page_your_dsi_test.py: "Your DSi", its themes and its languages as pages of wide tiles (pages/pageYourDsi.cpp, pageThemes.cpp, pageLanguages.cpp).

Each line is changed through the page and, on the same card, as today's Settings changes it: settings.ini has to be the same, byte for byte, by the real
twlmenusettings.cpp and inifile.cpp. The rules of Settings are cut out of its main.cpp, its list of languages too. Then the hard cases: one theme and eighty, a
name without a letter we have, no room for a theme, a card that takes nothing, a reset. ASan + UBSan. Planted faults have to be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
T = Path(__file__).resolve().parent; R = T.parents[1]; U = R / 'universal'; A = R / 'romsel_dsimenutheme/arm9/source'
HEADS = {
 'nds.h': '#pragma once\n#include <nds/ndstypes.h>\n#include <cstring>\n#include <cstdlib>\nstruct Personal { int language; }; extern Personal *PersonalData; static inline bool isDSiMode() { return true; }\nunsigned keysHeld();\n'
          '#define BIT(n) (1 << (n))\nenum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32, KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048 };\n'
          'static inline char *itoa(int v, char *s, int) { snprintf(s, 8, "%x", v); return s; }\n',
 'nds/ndstypes.h': '#pragma once\n#include <cstdint>\n#include <cstdio>\ntypedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef int32_t s32; typedef int64_t s64; typedef uint64_t u64; typedef volatile u16 vu16; typedef volatile u32 vu32;\n',
 'nds/arm9/dldi.h': '#pragma once\nstruct Dldi { struct { unsigned features; } disc, ioInterface; char iface_name[16], friendlyName[48]; }; extern Dldi *io_dldi_data;\n#define FEATURE_SLOT_NDS 1\n#define FEATURE_SLOT_GBA 2\n',
 'fat.h': '#pragma once\n#include <unistd.h>\nstatic inline int FAT_getAttr(const char *) { return 0; }\nstatic inline int FAT_setAttr(const char *, int) { return 0; }\n',
 'myDSiMode.h': '#pragma once\nstatic inline bool dsiFeatures() { return true; }\n',
 'common/dldiInternal.h': '#pragma once\n#include <nds/arm9/dldi.h>\n',
 'common/homeGuestFixed.h': '#pragma once\n#include <cstddef>\n#define HG_RELOC(x) ((size_t)(x))\n#define HG_GUEST_VALUE(a, b) (a)\n#define HG_UNWRITTEN_RETURN(v)\n',
 'malloc.h': '#include <stdlib.h>\n',
 'common/cardMount.h': '#pragma once\nbool cardLost();\n',
 'common/systemdetails.h': '#pragma once\nstruct SystemDetails { bool isRunFromSD() { return true; } bool isRegularDS() { return false; } bool arm7SCFGLocked() { return false; } };\nstatic inline SystemDetails &sys() { static SystemDetails s; return s; }\n',
 'source/language.h': '#pragma once\n#include <string>\n#define STRING(what, def) extern std::string STR_##what;\n#include "language.inl"\n#undef STRING\n',
 'source/graphics/FontGraphic.h': '#pragma once\n#include <string>\nstruct FontGraphic { int last; bool covers(std::u16string_view t, bool = false) { for (char16_t c : t) if (c > last) return false; return true; } };\n',   # what the real one is asked for
 'source/graphics/themeCircle.h': '#pragma once\nbool themeCircleCan();\n',
 'source/navInput.h': '#pragma once\nbool navBrightnessThere(); void navBrightnessAsk(); int navBrightness(); void navBrightnessSet(int);\n',
 'source/gameCase.h': '#pragma once\nconstexpr bool gameCaseAvailable() { return true; }\n',
 'source/navArtwork.h': (A / 'navArtwork.h').read_text(encoding='utf-8'),
 'source/navLibrary.h': '#pragma once\nconst char *navLibraryGroupLabel(); void navLibraryGroupTurn(int); bool navLibraryBrowseGames(); bool navLibraryCaseArt(); bool navLibraryNoRoom(); int navLibraryOpensOn(int to = -1); void navLibraryBrowseSet(bool); void navLibraryCaseArtSet(bool);\n',
}
def today():
    m = (R / 'settings/arm9/source/main.cpp').read_text(encoding='utf-8')
    for part in re.findall(r'^#include "(settings/settings\w+\.inc)"', m, re.M): m = m.replace('#include "%s"' % part, (R / 'universal/include' / part).read_text(encoding='utf-8'), 1)      # shared with Home
    a = m.index('static struct { bool ours, was, theirs; } logoSkip;'); rule = m[a:m.index('static void introSkipChanged', a)]
    a = m.index('.option(STR_(LANGUAGE),'); part = m[a:m.index('.again()', a)]
    names = re.findall(r'"([^"]+)"', part); values = re.findall(r'TLanguage::(ELang\w+)', part)
    assert 'introLogoChanged' in rule and len(names) == 34 and len(values) == 35 and values[0] == 'ELangDefault', 'Settings has changed: read it again'
    return '#pragma once\n#include <string>\n#include "common/twlmenusettings.h"\n' + rule + 'struct Lang { int is; std::string name; };\nstatic const Lang settingsLanguages[] = {' + ', '.join('{TWLSettings::%s, "%s"}' % (v, n) for v, n in zip(values, [''] + names)) + '};\n'
FLAGS = ['-std=gnu++17', '-g', '-O1', '-DWIDE_TILES', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Dvasiprintf=vasprintf']
def run(d, change=()):
    files = {'source/pages/' + n: (A / 'pages' / n).read_text(encoding='utf-8') for n in ('pageYourDsi.cpp', 'pageThemes.cpp', 'pageLanguages.cpp', 'yourDsi.h', 'pageWords.h')}
    files.update({'source/' + n: (A / n).read_text(encoding='utf-8') for n in ('navOrder.h', 'navThemeLine.h')}); files['language.inl'] = (A / 'language.inl').read_text(encoding='utf-8')
    live = (A / 'themeLive.h').read_text(encoding='utf-8'); files['source/themeLive.h'] = live if 'void themeLiveMusic()' in live else live + '\nvoid themeLiveMusic();\n'
    files.update(HEADS); files['today.h'] = today()
    for n in ('twlmenusettings.cpp', 'inifile.cpp', 'stringtool.cpp'): files[n] = ('#include <cstdio>\n#include <unistd.h>\n' + ('FILE *spy_fopen(const char *, const char *);\n#define fopen spy_fopen\n' if n == 'inifile.cpp' else '')) + (U / 'source/common' / n).read_text(encoding='utf-8')
    if change:
        where, old, new = change; assert files[where].count(old) == 1, 'the planted fault finds no place any more: ' + old
        files[where] = files[where].replace(old, new)
    for n, t in files.items(): (d / n).parent.mkdir(parents=True, exist_ok=True); (d / n).write_text(t, encoding='utf-8')
    own = [d / 'source/pages' / n for n in ('pageYourDsi.cpp', 'pageThemes.cpp', 'pageLanguages.cpp')] + [U / 'source/tilepage/tilePages.cpp', U / 'source/tilepage/tileAsk.cpp', T / 'page_your_dsi/test.cpp']; cc = os.environ.get('CXX', 'c++')
    for srcs, warn in ((own, ['-Wall', '-Wextra', '-Werror', '-Wno-missing-field-initializers', '-fno-exceptions', '-fno-rtti']), ([d / n for n in ('twlmenusettings.cpp', 'inifile.cpp', 'stringtool.cpp')], ['-w'])):
        c = subprocess.run([cc, *FLAGS, *warn, '-c', *map(str, srcs), '-I', str(d), '-I', str(U / 'include')], cwd=d, capture_output=True, text=True)
        if c.returncode: return c.returncode, 'DOES NOT COMPILE\n' + c.stderr[:6000]
    c = subprocess.run([cc, *FLAGS, *map(str, sorted(d.glob('*.o'))), *(['-Wl,-undefined,dynamic_lookup'] if sys.platform == 'darwin' else []), '-o', 't'], cwd=d, capture_output=True, text=True)
    if c.returncode: return c.returncode, 'DOES NOT LINK\n' + c.stderr[:4000]
    r = subprocess.run(['./t'], cwd=d, capture_output=True, text=True, timeout=120); return r.returncode, r.stdout + r.stderr[-3000:]
P, L, K = 'source/pages/pageYourDsi.cpp', 'source/pages/pageThemes.cpp', 'source/pages/pageLanguages.cpp'
FAULTS = {
 'the music comes back as the theme\'s': (P, 'ms().dsiMusic ? 0 : had.music', 'ms().dsiMusic ? 0 : 3'),
 'the DSi\'s picture comes back as the first one': (P, 'ms().dsiSplash = dsi ? had.splash : 0', 'ms().dsiSplash = dsi ? 1 : 0'),
 'it stands at "Touch the Touch Screen"': (P, 'ms().dsiSplashAutoSkip = dsi ? true : skip.was;', ''),
 'an own answer to that is written over': (P, 'if (dsi == was || ms().splashChosen || skip.ours == dsi) return;', 'if (dsi == was) return;'),
 'the clip takes the case\'s answer along': (P, 'navLibraryCaseArtSet(to ? to == 1 : had.art)', 'navLibraryCaseArtSet(to == 1)'),
 'the sound comes back as another one': (P, 'ms().gameSfx ? 0 : had.sfx', 'ms().gameSfx ? 0 : 2'),
 'the row does not hear of hidden games': (P, ' rowIsAnew();', ''),
 'a new folder where none can be': (P, 'case Folder: return newFolderHere();', 'case Folder: return true;'),
 'a card that does not answer is started': (P, 'card == Slot::In && !slotAnswers()', 'false'),
 'the menu goes, and the choice with it': (P, 'due ? keep() : Kept::Yes;\n\t\tif (k == Kept::Yes || told)', 'Kept::Yes;\n\t\tif (k == Kept::Yes || told)'),
 'the old card is written over the reset': (P, 'ms().unread = true;', ''),
 'a choice before the reset is saved after it': (P, 'due = false; ms().unread', 'ms().unread'),
 'changes lost without a word': (P, 'if (k == Kept::Yes || told)', 'if (k == Kept::Yes || refused)'),
 'the games stay behind': (K, 'to.game = to.title = TWLSettings::languageForGames', 'to.title = TWLSettings::languageForGames'),
 'refused, and it says otherwise': (P, '	was.set();', '	'),
 'a prepared theme is let go as it comes': (L, 'if (asked >= 0 && !taken)', 'if (asked >= 0)'),
 'nothing says that it restarts': (L, 'refused = i;', ''),
 'a theme that is not on the card is in use': (L, 's.take(std::move(found), themeStands());', 's.take(std::move(found), ms().dsi_theme);'),
}
if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); rc, out = run(t / 'real'); print(out[:9000], end='')
        if rc: sys.exit('page_your_dsi_test: FAIL')
        with ThreadPoolExecutor(4) as pool: got = list(pool.map(lambda x: run(t / ('f%d' % x[0]), x[1]), enumerate(FAULTS.values())))
    missed = [n for n, (rc, out) in zip(FAULTS, got) if not rc or 'DOES NOT' in out]
    print('planted faults: %d of %d caught%s' % (len(FAULTS) - len(missed), len(FAULTS), ''.join('\n  MISSED: ' + n for n in missed)))
    sys.exit('page_your_dsi_test: FAIL' if missed else print('page_your_dsi_test: PASS'))
