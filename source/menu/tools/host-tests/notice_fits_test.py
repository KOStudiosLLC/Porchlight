#!/usr/bin/env python3
"""Every line of a notice (the pill under the bar) fits its row: navHudNotice.cpp keeps 24 letters of it and drops the rest without a word.
On 25 Dec 2026 "You can unhide it in Settings" came up as "You can unhide it in Set". Read from the source; no compiler, no emulator."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
from pathlib import Path

S = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
WORD = r'"((?:[^"\\]|\\.)*)"'


def lines(text):
    """(line number, words) of all that is handed to a notice: in the call itself, and the refusals' two lines."""
    for m in re.finditer(r'\b(?:hudNotice|hudNoticeAsks|navOrderNotice)\s*\(', text):
        depth, i = 0, m.end() - 1
        while True:
            depth += (text[i] == '(') - (text[i] == ')'); i += 1
            if not depth: break
        for w in re.findall(WORD, text[m.start():i]): yield text.count('\n', 0, m.start()) + 1, w
    for m in re.finditer(r'\b(?:first|second) = ' + WORD, text): yield text.count('\n', 0, m.start()) + 1, m[1]


keeps = {int(n) for n in re.findall(r'strncpy\(m->text\[[01]\],[^;]*,(\d+)\);', (S / 'navHudNotice.cpp').read_text())}
assert len(keeps) == 1, 'the two rows keep different lengths, or navHudNotice.cpp was rewritten: %s' % keeps
room = keeps.pop(); seen = 0
for f in sorted(S.rglob('*.cpp')):
    for n, w in lines(f.read_text(errors='replace')):
        seen += 1; assert len(w) <= room, '%s:%d: %d letters, a notice shows %d: "%s"' % (f.name, n, len(w), room, w[:room])
assert seen > 20, 'only %d lines found: the notices are called in another way now' % seen
for planted in ('hudNotice(1, on ? "Folder hidden" : "Game hidden", "You can unhide it in Settings", P, false);', 'case X: first = "This line is one letter too long"; break;'):
    assert any(len(w) > room for _, w in lines(planted)), 'control: not seen: ' + planted
print('PASS notices: %d lines, none longer than %d letters; two planted ones caught' % (seen, room))
