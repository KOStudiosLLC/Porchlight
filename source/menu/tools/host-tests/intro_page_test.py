#!/usr/bin/env python3
"""intro_page_test.py : the settings page's lines for what comes at power-on. The two handlers are taken from the shared page as they stand and every sequence of up to five presses on the three lines is played, on a card where nobody has
chosen and on one where somebody has: auto-skip follows the DSi logo only at the first choice, never after the player has answered that line himself."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, tempfile
from pathlib import Path
source = Path(__file__).resolve().parents[2] / 'universal/include/settings'
P = (source / 'settingsIntro.inc').read_text() + (source / 'settingsRows.inc').read_text()
CODE = re.findall(r'(static struct \{ bool ours, was, theirs; \} logoSkip;.*?static void introSkipChanged[^\n]*\n)', P, re.S); assert len(CODE) == 1
assert 'porchlight ? Option::Int(&ms().dsiSplash, introLogoChanged) : Option::Int(&ms().dsiSplash)' in P and 'Option::Bool(&ms().dsiSplashAutoSkip, introSkipChanged)' in P
TEST = '''#include <cstdio>
struct S { int dsiSplash; bool dsiSplashAutoSkip, splashChosen; } s; static S &ms() { return s; }
%s
int main() {
	int bad = 0, checks = 0;
	for (int chosen = 0; chosen < 2; chosen++) for (int skip = 0; skip < 2; skip++) for (int logo = 0; logo < (chosen ? 4 : 1); logo++) for (int n = 0; n < 5 * 5 * 5 * 5 * 5; n++) {
		s = {logo, (bool)skip, (bool)chosen}; logoSkip = {}; int answered = -1;
		for (int k = n, i = 0; i < 5; i++, k /= 5) {
			const int press = k %% 5;                                  // 0 to 3: the logo's line; 4: auto-skip, the other way
			if (press < 4) { if (press == s.dsiSplash) continue; introLogoChanged(s.dsiSplash, press); s.dsiSplash = press; }
			else { const bool now = !s.dsiSplashAutoSkip; introSkipChanged(!now, now); s.dsiSplashAutoSkip = now; answered = now; }
			const bool want = answered >= 0 ? answered : chosen || !s.dsiSplash ? skip : true;
			++checks; if (s.dsiSplashAutoSkip != want && ++bad < 4) printf("chosen %%d skip %%d presses %%d step %%d: %%d\\n", chosen, skip, n, i, s.dsiSplashAutoSkip);
		}
	}
	printf("%%d checks, %%d wrong\\n", checks, bad); return bad != 0;
}'''
def run(code):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 't.cpp').write_text(TEST % code); subprocess.run(['clang++', '-std=c++17', '-Wall', '-Werror', '-fsanitize=address,undefined', '-o', d + '/t', d + '/t.cpp'], check=True); return subprocess.run([d + '/t'], capture_output=True, text=True)
r = run(CODE[0]); print(r.stdout.strip()); assert r.returncode == 0
wrong = [('ms().splashChosen || ', ''), ('logoSkip.theirs || ', ''), (' || logoSkip.ours == (now != 0)', ''), ('now ? true : logoSkip.was', 'true'), ('logoSkip.theirs = true;', '')]
for a, b in wrong: assert CODE[0].count(a) == 1, a; assert run(CODE[0].replace(a, b)).returncode == 1, 'not caught: ' + a
print('PASS: intro page; all %d broken versions caught' % len(wrong))
