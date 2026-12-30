#!/usr/bin/env python3
"""The start-up sound of a theme is heard, where it is due. libmm9's mmStreamOpen locks sound channel 0 (libmm7: StopActiveChannel),
and the first effect after a start is always given that channel: played before the stream opens, the sound is cut off at once.
Where it is not due (every way back, a start with the scene) nothing is played and nothing waited for."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, sys
from pathlib import Path
s = (Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source/sound.cpp').read_text()
def body(s):
    s = re.sub(r'//[^\n]*', '', s); a = s.index('void SoundControl::menuShows()'); return s[a:s.index('\n}\n', a)]
def right(s):
    b = body(s); w = ['if (startup) setStreamDelay(', 'beginStream();', 'if (startup) playStartup();']
    return all(b.count(x) == 1 for x in w) and b.count('playStartup()') == 1 and b.count('setStreamDelay(') == 1 and b.index(w[0]) < b.index(w[1]) < b.index(w[2])
if not right(s): sys.exit('FAIL: the silence, the stream, then the start-up sound, each only where it is due')
for a, b in (('	beginStream();\n	if (startup) playStartup();\n', '	if (startup) playStartup();\n	beginStream();\n'), ('	if (startup) playStartup();\n', '	playStartup();\n')):
    bad = s.replace(a, b)
    if bad == s or right(bad): sys.exit('FAIL: a wrong order is not caught')
print('PASS: the start-up sound is played behind the opened stream, only where it is due')
