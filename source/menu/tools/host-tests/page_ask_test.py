#!/usr/bin/env python3
"""The menu's questions and messages on the lower screen (romsel_dsimenutheme/arm9/source/pages/pageAsk.cpp): every row with a short, a very long and no name, measured in the menu's own thin letters; "Switch games?" and when it was last saved; a page wherever today's dialog of a file change has a sentence; the wait for the answer; no memory. ASan + UBSan. With a word behind it, every row is printed."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, re, shutil, struct, subprocess, sys, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[1]; MENU = ROOT / 'romsel_dsimenutheme/arm9'
exec(re.search(r'^def advances.*?^    return out$', (HERE / 'start_note_test.py').read_text(), re.S | re.M).group(0))     # a font file's widths, as that test reads them
adv = advances((ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr').read_bytes())
# The old words go first: TilePage::open() writes the page's own into the hidden page of letters, and a page that is emptied after that has no title and no bar.
host = (MENU / 'source/graphics/tilePageMenu.cpp').read_text(encoding='utf-8'); host = host[host.index('\nbool tilePageOpen('):]; host = host[:host.index('\n}\n')]
assert host.count('wordsClear()') == 1 and host.index('wordsClear()') < host.index('!row') + 60 and host.index('wordsClear()') < host.index('TilePage::open(table'), 'tilePageOpen: the old words go before the page writes its own'
with tempfile.TemporaryDirectory() as d:
    d = Path(d); (d / 'pages').mkdir(); (d / 'graphics').mkdir()
    for f in ('pageAsk.cpp', 'pageAsk.h'): shutil.copy(MENU / 'source/pages' / f, d / 'pages')
    shutil.copy(MENU / 'source/language.inl', d)
    (d / 'language.h').write_text('#pragma once\n#include <string>\n#define STRING(what, def) extern std::string STR_##what;\n#include "language.inl"\n#undef STRING\n')
    (d / 'graphics/FontGraphic.h').write_text('#pragma once\n#include <string>\nstruct FontGraphic { static std::u16string utf8to16(std::string_view s) { std::u16string o; for (const char c : s) o += char16_t(static_cast<unsigned char>(c)); return o; } };\n')
    (d / 'graphics/navFooter.h').write_text('#pragma once\nstruct NavFooterListHold { NavFooterListHold() {} ~NavFooterListHold() {} };\n')
    (d / 'common').mkdir()
    (d / 'common/twlmenusettings.h').write_text('#pragma once\nstruct TWLSettings { enum { EThemeDSi = 0 }; int theme = EThemeDSi; }; inline TWLSettings settings; inline TWLSettings &ms() { return settings; }\n')
    (d / 'navDialogInput.h').write_text('#pragma once\ninline int held = 0;\nnamespace NavArb { enum { CtxDialog }; }\nstruct NavDialogInput { NavDialogInput(int) { ++held; } ~NavDialogInput() { --held; } void shown() {} unsigned take() { return 0; } };\n')
    (d / 'sound.h').write_text('#pragma once\ninline int wrongs = 0;\nstruct Sound { void playWrong() { ++wrongs; } };\ninline Sound snd() { return {}; }\n')
    (d / 'graphics/launchCard.h').write_text('#pragma once\ninline bool cardGone = false; inline bool launchCardGone() { return cardGone; }\n')
    (d / 'homeSwitch.h').write_text('#pragma once\ninline bool homeHidden = false; inline int reveals = 0;\ninline bool homeSwitchMenuHidden() { return homeHidden; }\ninline void homeSwitchRevealMenu() { homeHidden = false; ++reveals; }\ninline bool homeChecks = false; inline bool homeSwitchAsks() { return homeChecks; }\n')
    (d / 'widths.h').write_text('static const int thin[128] = {%s};\n' % ','.join(str(adv.get(c, 0)) for c in range(128)))
    exe = d / 'page_ask'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-missing-field-initializers', '-Wno-unknown-pragmas', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', d, '-I', d / 'pages', '-I', HERE / 'tile_page', '-I', ROOT / 'universal/include', '-I', ROOT / 'universal/source/tilepage', '-I', MENU / 'include', HERE / 'page_ask/test.cpp', '-o', exe], check=True)
    subprocess.run([exe] + sys.argv[1:], check=True, timeout=60)
