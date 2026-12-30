#!/usr/bin/env python3
"""The explanation above a setting (SettingsGUI::setTopText): it wraps at 240 dots, and a line break in the words ends a line there, so that what stands behind it wraps by itself.
Until 25 Dec 2026 a word with a break in it was measured as one word: "You'll hear it the next time / you open / Settings." The function is built from its source; the old way must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
src = (ROOT / 'universal/include/settings/settingsControls.inc').read_text(); a = src.index('void SettingsGUI::setTopText('); body = src[a:src.index('\n}\n', a) + 3]
MAIN = r"""
#include <cstdio>
#include <string>
#include <vector>
struct FontGraphic { static std::u16string utf8to16(const std::string &t) { return std::u16string(t.begin(), t.end()); } };
static int calcSmallFontWidth(const std::u16string &t) { return 7 * t.size(); }   // 34 signs a line
struct SettingsGUI { std::u16string _topText; int _topTextLines = 0; void setTopText(const std::string &); };
BODY
static int bad;
static void is(const char *in, const char *want, int lines) {
	SettingsGUI g; g.setTopText(in); std::string out(g._topText.begin(), g._topText.end());
	if (out != want || g._topTextLines != lines) { ++bad; printf("  [%s]\n   is   [%s] %d\n   want [%s] %d\n", in, out.c_str(), g._topTextLines, want, lines); }
}
int main() {
	is("You'll hear it the next time\nyou open Settings.", "You'll hear it the next time\nyou open Settings.", 2);
	is("\"Default\" keeps the start screen\nand sound.", "\"Default\" keeps the start screen\nand sound.", 2);
	is("Games were made for 32.73 kHz. This doesn't affect game cards.", "Games were made for 32.73 kHz.\nThis doesn't affect game cards.", 2);
	is("One line that is too long for the box\nand a second.", "One line that is too long for the\nbox\nand a second.", 3);
	is("Short.", "Short.", 1);
	is("One\n\ntwo", "One\n\ntwo", 3);
	is("Hold two or more buttons.\nDefault: L\nHold B to cancel", "Hold two or more buttons.\nDefault: L\nHold B to cancel", 3);
	is("", "", 0);
	return bad != 0;
}
"""
def run(b):
    with tempfile.TemporaryDirectory() as d:
        c = Path(d) / 't.cpp'; c.write_text(MAIN.replace('BODY', b)); subprocess.run(['c++', '-std=c++17', '-w', '-o', d + '/t', str(c)], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
r = run(body); print(r.stdout, end='')
if r.returncode: sys.exit('FAIL: the explanation does not wrap as it should')
old = body.replace("rest.find(u'\\n')", 'std::u16string::npos'); assert old != body
if not run(old).returncode: sys.exit('FAIL: a word with a break in it, measured as one word, was not caught')
print('PASS: 8 texts wrap at the box and at their own breaks; the old way is caught')
