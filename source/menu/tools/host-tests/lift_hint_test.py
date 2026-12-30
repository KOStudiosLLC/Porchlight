#!/usr/bin/env python3
"""lift_hint_test.py: "X Move" on a tile that has rested, until X has lifted once.

The rule itself (navLiftHint.h, the real file, compiled here) and the places in the source it hangs on. Planted faults have to be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
S = ROOT / 'romsel_dsimenutheme/arm9/source'
RULE = (S / 'navLiftHint.h').read_text()
HARNESS = r'''
#include "navLiftHint.h"
#include <cstdio>
static int bad = 0;
static void want(bool ok, const char *what) { if (!ok) { ++bad; std::printf("FAIL: %s\n", what); } }
int main() {
    const unsigned R = NavLiftHint::Rest;
    { NavLiftHint h;
      want(!h.due(5000, true), "nothing on screen, and yet due");
      want(!h.title("a.nds", 100, true, true), "said before the tile has rested");
      want(!h.due(100 + R - 1, true), "due before two seconds");
      want(h.due(100 + R, true), "not due after two seconds");
      want(h.title("a.nds", 100 + R, true, true), "the title written for it does not say it");
      want(!h.due(100 + 9 * R, true), "due a second time: the title would be written over and over");
      want(h.title("a.nds", 2000, true, true), "gone when the same tile's title is written again (a sheet has closed)");
      want(!h.title("b", 2100, true, true), "said at once on the next tile");
      want(!h.title("a.nds", 2110, true, true), "said at once on the way back, without resting");
      want(!h.due(2110 + R - 1, true) && h.due(2110 + R, true), "the rest does not begin anew with the tile"); }
    { NavLiftHint h;   // the row above and back: its titles do not lift
      h.title("a.nds", 0, true, true); h.due(R, true); h.title("a.nds", R, true, true);
      want(!h.title("c.nds", 300, true, false) && !h.due(300 + 5 * R, false), "said where X does not lift");
      want(h.title("a.nds", 1000, true, true), "gone after a look at the row above"); }
    { NavLiftHint h;   // a small line with something of its own
      h.title("a.nds", 0, true, true);
      want(!h.title("cut.nds", 10, false, true) && !h.due(10 + 5 * R, true), "said over a line that matters more");
      h.title("a.nds", 1000, true, true);
      want(h.due(1000 + R, true), "not said any more after such a line"); }
    { NavLiftHint h;   // X has lifted once: the caller says so
      h.title("a.nds", 0, true, true); h.due(R, true); h.title("a.nds", R, true, true);
      want(!h.title("a.nds", 900, true, false) && !h.due(900 + 5 * R, false), "still said after X has been used"); }
    { NavLiftHint h; h.title("a.nds", 0u - 20, true, true);   // the refresh counter goes over its end
      want(!h.due(R - 21, true) && h.due(R - 20, true), "wrong when the counter wraps"); }
    return bad != 0;
}
'''
def rule(text):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'navLiftHint.h').write_text(text); (d / 't.cpp').write_text(HARNESS)
        c = subprocess.run([shutil.which('clang++') or 'g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-I', str(d), str(d / 't.cpp'), '-o', str(d / 't')], capture_output=True, text=True)
        if c.returncode: sys.exit('FAIL: does not compile\n' + c.stderr[:2000])
        r = subprocess.run([str(d / 't')], capture_output=True, text=True); return r.stdout.splitlines()

def flat(s): return re.sub(r'\s+', ' ', re.sub(r'//[^\n]*', '', s))
def source(t):
    """What the rule is asked, and by whom."""
    out = []; title, browse, words, ini = (flat(t[k]) for k in ('title', 'browse', 'words', 'ini'))
    def want(ok, what): ok or out.append('FAIL: ' + what)
    m = re.search(r'static bool liftUnknown\(\) \{(.*?)\n?\} bool navLiftHintDue', title); body = m.group(1) if m else ''
    want('ms().liftKnown' in body, 'the setting is not asked')
    want(re.search(r'rowAction\(NavArb::KX, navArbiterContext\(\), navArbiterConditionBits\(\), .*\) == NavArb::ActLift', body), 'the registry is not asked whether X lifts')
    want(re.search(r'liftHint\.title\(name, vblankCount, !\(isDir \? name == "\.\." : isCutShort\[num\] \|\| titleTwice\(num\)\), liftUnknown\(\)\)', title), 'the way back, a cut file or two alike are not left alone')
    want(browse.count('navLiftHintDue(') == 1 and 'navLiftHintDue(navEntryHere(' in browse, 'the loop asks not once, or not whether this entry can be lifted')
    k = browse.find('ms().liftKnown = true; navDeferPreferencesSave();'); lift = browse.find('auto carryRun = ')
    want(0 <= lift < browse.find('case NavFolderOrder::Carry::Lift::Ok: break;') < k and 'if (!byTouch && !ms().liftKnown)' in browse, "X's first lift is not kept, or kept before anything was lifted")
    want(ini.count('"LIFT_KNOWN", liftKnown') == 2, 'the setting is not read and written')
    want('STRING(HINT_LIFT, ' in words, 'the words are gone')
    return out
T = dict(title=(S / 'iconTitle.cpp').read_text(), browse=(S / 'fileBrowse.cpp').read_text(), words=(S / 'language.inl').read_text(), ini=(ROOT / 'universal/source/common/twlmenusettings.cpp').read_text())

bad = rule(RULE) + source(T)
langs = sorted((ROOT / 'romsel_dsimenutheme/nitrofiles/languages').iterdir())
for l in langs:
    m = re.findall(r'^HINT_LIFT=(.*)$', (l / 'language.ini').read_text(encoding='utf-8'), re.M)
    if len(m) != 1 or not re.fullmatch(r'\\[xX] \S.*', m[0]): bad.append('FAIL: %s: %s instead of the X and one word' % (l.name, m))
print('\n'.join(bad))
def swap(s, a, b):
    if s.count(a) < 1: sys.exit('FAIL: a planted fault finds no place any more: ' + a)
    return s.replace(a, b, 1)
faults = {'said at once': lambda: rule(swap(RULE, 'now - at < Rest', 'now - at > 1u << 31')), 'over and over': lambda: rule(swap(RULE, 'said == shown || ', '')),
          'kept for the next tile': lambda: rule(swap(RULE, 'if (said != entry) said.clear();', '')), 'over a line that matters': lambda: rule(swap(RULE, 'if (!free || !lifts)', 'if (!lifts)').replace('free ? entry : std::string_view()', 'entry; (void)free')),
          'the setting forgotten': lambda: source(dict(T, title=swap(T['title'], 'ms().liftKnown || ', ''))), 'never ended': lambda: source(dict(T, browse=swap(T['browse'], 'ms().liftKnown = true; ', ''))),
          'on what stays': lambda: source(dict(T, browse=swap(T['browse'], 'navLiftHintDue(navEntryHere(', 'navLiftHintDue((')))}
missed = [n for n, f in faults.items() if not f()]
print('negative controls: %d of %d caught%s' % (len(faults) - len(missed), len(faults), ''.join('\n  MISSED: ' + n for n in missed)))
if bad or missed: sys.exit(1)
print('PASS lift_hint_test: %d languages' % len(langs))
