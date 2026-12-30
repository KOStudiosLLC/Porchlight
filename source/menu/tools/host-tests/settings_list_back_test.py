#!/usr/bin/env python3
"""The lists of Settings that set a name while the cursor moves (theme, font, border, background, colour filter): A keeps the new one, B puts back the one from when the list was opened.
Until 25 Dec 2026 B took the choice as A did: one B turned the whole menu orange. The old way must be caught. And no language says any more that B sets something."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, sys
from pathlib import Path
import desk_gate  # noqa: F401  (one at a time on a Mac)
ROOT = Path(__file__).resolve().parents[2]
gui = (ROOT / 'universal/include/settings/settingsControls.inc').read_text()
def body(text, head):
    a = text.index(head); return text[a:text.index('\n}\n', a)]
# Since 26 Dec the cursor in a list moves a number of the page's own (_choice); the setting itself is written in one place, and only when A left the list.
def right(text):
    enter, leave = body(text, 'void SettingsGUI::enterChoice()'), body(text, 'void SettingsGUI::leaveChoice(bool take)')
    return ('_subOption = std::make_unique<Option>(option);' in enter and '_subOption->action() = Option::Int(&_choice);' in enter and '.choose(' not in enter
            and re.search(r'if \(take && [^\n]*\) \{\n\t\toption\.choose\(_choice\);', leave) and leave.count('.choose(') == 1
            and 'leaveChoice(!(pressed & KEY_B));' in text)
if not right(gui): sys.exit('FAIL: B does not put the old value back')
for name, a, b in (('B takes it', 'leaveChoice(!(pressed & KEY_B));', 'leaveChoice(true);'), ('taken either way', 'if (take && ', 'if ('), ('the setting itself moves', '_subOption->action() = Option::Int(&_choice);', '')):
    if gui.count(a) != 1 or right(gui.replace(a, b)): sys.exit('FAIL: not caught: ' + name)
wrong = [f'{f.parent.name}: {l}' for f in sorted((ROOT / 'settings/nitrofiles/languages').glob('*/language.ini')) for l in f.read_text(encoding='utf-8').splitlines() if re.search(r'\\A\s*/\s*\\B', l)]
if wrong: sys.exit('FAIL: A and B are said to do the same\n  ' + '\n  '.join(wrong))
print('PASS: B leaves the old name, A takes the new one; three wrong ways are caught; no language promises otherwise')
