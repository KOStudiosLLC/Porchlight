#!/usr/bin/env python3
"""A title's letters from left to right (include/navTitleOrder.h), with the menu's own table of Arabic forms and one required failing control."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re, subprocess, tempfile
ARM9 = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9'
font = (ARM9 / 'source/graphics/FontGraphic.cpp').read_text(); header = (ARM9 / 'include/navTitleOrder.h').read_text()
part = lambda start: font[font.index(start):font.index('\n}' if '{\n' in font[font.index(start):font.index(start) + 200] else ';', font.index(start)) + 2]
table = font[font.index('std::map<char16_t, std::array<char16_t, 3>> FontGraphic::arabicPresentationForms'):]; table = table[:table.index('};') + 2]
BIDI = {'שלום': 'םולש', 'משחק (USA)': '(USA) קחשמ', 'משחק 2': '2 קחשמ', 'Super משחק 12 Go!': '!12 Go קחשמ Super', 'Plain (USA) 3': 'Plain (USA) 3', 'Игра': 'Игра'}
SHAPED = {'لعبة': 'ﻟﻌﺒﺔ', 'سلام': '\uFEB3\uFEFC\u0645', 'شَرِكة': 'ﺷﺮﻛﺔ'}
def run(h):
    with tempfile.TemporaryDirectory(prefix='order-') as t:
        t = Path(t); (t / 'navTitleOrder.h').write_text(h); u = lambda s: 'u"' + ''.join('\\u%04X' % ord(c) if ord(c) > 126 else c for c in s) + '"'
        rows = ''.join('{std::u16string l=%s; NavTitleOrder::arrange(l); if(l!=%s) return %d;}\n' % (u(a), u(b), i + 1) for i, (a, b) in enumerate(BIDI.items()))
        rows += ''.join('if(NavTitleOrder::shaped(%s, FontGraphic::arabicForm)!=%s) return %d;\n' % (u(a), u(b), i + 20) for i, (a, b) in enumerate(SHAPED.items()))
        (t / 'x.cpp').write_text('#include "navTitleOrder.h"\n#include <array>\n#include <map>\nstruct FontGraphic { static std::map<char16_t, std::array<char16_t, 3>> arabicPresentationForms; static bool isArabic(char16_t); static char16_t arabicForm(char16_t, char16_t, char16_t); };\n'
            + table + '\n' + part('bool FontGraphic::isArabic') + '\n' + part('char16_t FontGraphic::arabicForm') + '\nint main(){\n' + rows + 'return 0;}\n')
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-o', str(t / 'x'), str(t / 'x.cpp')], check=True); return subprocess.run([str(t / 'x')]).returncode
got = run(header); assert got == 0, f'case {got}'
a = '\t\tstd::reverse(line.begin() + i, line.begin() + end);\n'; assert header.count(a) == 1 and run(header.replace(a, '')) != 0, 'the control passed'
print('PASS title order')
