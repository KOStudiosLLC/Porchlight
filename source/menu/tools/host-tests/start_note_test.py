#!/usr/bin/env python3
"""start_note_test.py: why a start came to nothing, said in the title box on that game (navStartNote.h) instead of a page.

The rule (the real file, compiled here), the places in the source it hangs on, and its words in every language. Planted faults have to be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, shutil, struct, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
S = ROOT / 'romsel_dsimenutheme/arm9/source'
RULE = (S / 'navStartNote.h').read_text()
HARNESS = r'''
#include "navStartNote.h"
#include <cstdio>
static int bad = 0;
static void want(bool ok, const char *what) { if (!ok) { ++bad; std::printf("FAIL: %s\n", what); } }
int main() {
    using W = NavStartWhy;
    NavStartNote n;
    n.failed(W::Full);
    want(n.of("") == W::Nothing && n.of("a.nds") == W::Nothing, "a note without a start");
    n.starts("a.nds");
    want(n.of("a.nds") == W::Nothing, "a note before anything went wrong");
    n.failed(W::Full);
    want(n.of("a.nds") == W::Full, "the game does not say why");
    want(n.of("b.nds") == W::Nothing, "another game says it");
    want(n.of("a.nds") == W::Full, "gone after a look at another game");
    { NavStartNote p; p.starts("sd:/roms/nds/A/x.nds"); p.failed(W::Full);
      want(p.any() && p.of("sd:/roms/nds/A/x.nds") == W::Full && p.of("sd:/roms/nds/B/x.nds") == W::Nothing && p.of("x.nds") == W::Nothing && p.of("") == W::Nothing, "a game of the same file name in another folder says it"); }
    n.starts("b.nds");
    want(n.of("a.nds") == W::Nothing && n.of("b.nds") == W::Nothing, "still said when another game is started");
    n.failed(W::Gone); n.starts("b.nds");
    want(n.of("b.nds") == W::Nothing, "still said while it is tried again");
    want(n.written().empty(), "nothing went wrong and something is written down");
    for (int w = 1; w <= int(W::Failed); ++w) {
        NavStartNote a, b;
        a.starts("5 = Two; words.nds"); a.failed(W(w)); b.read(a.written());
        want(b.of("5 = Two; words.nds") == W(w), "lost when the menu starts anew");
    }
    for (const char *line : {"", "8", "8 ", "0 a.nds", "9 a.nds", "x a.nds", "88a.nds"}) {
        NavStartNote b; b.read(line);
        want(b.of("a.nds") == W::Nothing && b.of("") == W::Nothing && b.written().empty(), "nonsense in the settings is said");
    }
    return bad != 0;
}
'''
def rule(text):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'navStartNote.h').write_text(text); (d / 't.cpp').write_text(HARNESS)
        c = subprocess.run([shutil.which('clang++') or 'g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-I', str(d), str(d / 't.cpp'), '-o', str(d / 't')], capture_output=True, text=True)
        if c.returncode: sys.exit('FAIL: does not compile\n' + c.stderr[:2000])
        return subprocess.run([str(d / 't')], capture_output=True, text=True).stdout.splitlines()

def flat(s): return re.sub(r'\s+', ' ', re.sub(r'//[^\n]*', '', s))
WHYS = [w for w in re.search(r'enum class NavStartWhy[^{]*\{([^}]*)\}', RULE).group(1).replace(' ', '').split(',') if w != 'Nothing']
ALONE = ('SaveUnread', 'Failed')     # one just presses A again: no line under it
def source(t):
    out = []; title, browse, main, words = (flat(t[k]) for k in ('title', 'browse', 'main', 'words'))
    def want(ok, what): ok or out.append('FAIL: ' + what)
    keys = []
    for w in WHYS:
        m = re.search(r'case NavStartWhy::%s: head = &STR_(\w+); line = &(?:STR_(\w+)|none); return true;' % w, title)
        want(m and m.group(2) == (None if w in ALONE else m.group(1) + '_WHY'), w + ' has no words of its own')
        if m: keys += [k for k in m.groups() if k]
        want('NavStartWhy::' + w in main + browse, w + ' is said by nobody')
    want(len(set(keys)) == len(keys), 'two reasons share their words')
    a = main.find('static void saveRefused(SaveFile::Made made) {'); body = main[a:main.find('startRefused(); }', a)]
    want(a >= 0 and 'if (navStartNoteShows()) {' in body and '} else' in body and body.rstrip().endswith('saveRefusedSheet(made);'), 'a look without the title box has no page any more')
    want('sys().cardsAreReadOnly() ? NavStartWhy::CardCheck' in body, 'a card that needs a check is taken for a save that cannot be read')
    a = browse.find('auto prepareGameLaunch = '); b = browse.find('if (!readable) {', a)
    want(0 <= a < browse.find('navStartNoteFor(', a) < b, 'a start does not take the last note away')
    want('navStartNoteFor(navSlotPath(CURPOS));' in browse and 'startNote.of(navSlotPath(num))' in title and 'if (alone) navStartNoteFor(navLibraryLaunched());' in main, 'the game is known by its file name alone')
    part = browse[b:b + 420]
    want('navStartNoteShows() && !gameCaseInDetails()' in part and 'navStartFailed(NavStartWhy::Gone)' in part and 'bannerTextShown = false; return false;' in part, 'a file that is gone: the title is not written again, or Details has lost its page')
    want(all('STRING(%s, ' % k in words for k in keys), 'words are missing in language.inl')
    # a start that comes back with a number: written down before anything else, the menu starts anew before the page, and reads it once
    fails = [m.start() for m in re.finditer(r'const bool kept = err != 0 && startFailedKept\(straightOn, ', main)]
    want(len(fails) == 4, 'one of the four starts keeps no note')
    for f in fails:
        rest = main[f:f + 900]; leave = rest.find('if (kept) startFailedLeaves();'); page = rest.find('STR_START_FAILED_ERROR'); alone = rest.find('if (straightOn) unlaunchRomBoot')
        want(0 < leave < page and leave > rest.find('launchCardOver();') > 0, 'the page comes although the game says it, or the card is left flying')
        want(alone < leave, 'a start without a menu never restarts it')
    want('if (wasRefused(err) || !navStartNoteShows()) return false;' in main and 'if (!straightOn) navStartNoteBack();' in main, 'the note is not asked for at the menu\'s start, or the page is gone elsewhere')
    want('ms().startNote.clear(); extern void navDeferPreferencesSave(); navDeferPreferencesSave();' in title and 'return !ms().startNote.empty() && ms().saveSettings();' in title, 'the note comes back at every start, or a card that did not take it is trusted')
    want('GetString("SRLOADER", "START_NOTE", startNote)' in t['keep'] and 'SetString("SRLOADER", "START_NOTE", startNote)' in t['keep'], 'the settings do not keep the note')
    return out, keys
T = {k: (S / f).read_text() for k, f in dict(title='iconTitle.cpp', browse='fileBrowse.cpp', main='main.cpp', words='language.inl').items()}
T['keep'] = (ROOT / 'universal/source/common/twlmenusettings.cpp').read_text()
# The small line's font (fontHandler.cpp compactFont): character -> its advance
def advances(d):
    out, wide, i = {}, {}, 0x10; parts = []
    while i < len(d): n = struct.unpack_from('<I', d, i + 4)[0]; parts.append((d[i:i + 4], i)); i += n or 1
    for tag, i in parts:
        if tag == b'HDWC':
            a, b = struct.unpack_from('<HH', d, i + 8)
            for g in range(a, b + 1): wide[g] = d[i + 16 + (g - a) * 3 + 2]
    for tag, i in parts:
        if tag != b'PAMC': continue
        a, b, kind = struct.unpack_from('<HHH', d, i + 8); o = i + 0x14
        if kind == 0: s = struct.unpack_from('<H', d, o)[0]; pairs = [(c, s + c - a) for c in range(a, b + 1)]
        elif kind == 1: pairs = [(c, struct.unpack_from('<H', d, o + 2 * (c - a))[0]) for c in range(a, b + 1)]
        else: pairs = [struct.unpack_from('<HH', d, o + 2 + 4 * k) for k in range(struct.unpack_from('<H', d, o)[0])]
        for c, g in pairs:
            if g != 0xffff: out[c] = wide.get(g, 0)
    return out
ADV = advances((ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr').read_bytes())
ROOM = 224      # writeBannerText: min(224, the theme's own title width)
def width(s):
    s = re.sub(r'\\[aA]', '\ue000', re.sub(r'\\[xX]', '\ue002', s))
    return sum(ADV[ord(c)] for c in s) if all(ord(c) in ADV for c in s) else None     # None: written in the theme's own font

bad = rule(RULE); more, keys = source(T); bad += more; widest = (0, ''); own = 0
if not width('\\A Press') or width('\\A Press' * 9) <= ROOM: bad.append('FAIL: the small font is not measured')
langs = sorted((ROOT / 'romsel_dsimenutheme/nitrofiles/languages').iterdir())
new = [k for k in keys if not any(re.search(r'^%s=' % k, (l / 'language.ini').read_text(encoding='utf-8'), re.M) for l in langs if l.name != 'en')]   # a new word, or one whose English has another meaning now: English until all languages have it at once
keys = [k for k in keys if k not in new]; small = [k for k in keys if k.endswith('_WHY')] + ['HINT_LIFT']
if new: print('not translated anywhere yet: ' + ', '.join(new))
for l in langs:
    ini = (l / 'language.ini').read_text(encoding='utf-8')
    for k in keys:
        m = re.findall(r'^%s=(.*)$' % k, ini, re.M)
        if len(m) != 1 or not m[0].strip() or '\\n' in m[0]: bad.append('FAIL: %s: %s is there %d times, or empty, or two lines' % (l.name, k, len(m)))
    for k in small:
        m = re.findall(r'^%s=(.*)$' % k, ini, re.M); w = width(m[0]) if m else 0
        if w is None: own += 1; continue
        widest = max(widest, (w, l.name + ' ' + k))
        if w > ROOM: bad.append('FAIL: %s: %s is %d wide, the title box has %d' % (l.name, k, w, ROOM))
print('\n'.join(bad))
def swap(s, a, b):
    if s.count(a) < 1: sys.exit('FAIL: a planted fault finds no place any more: ' + a)
    return s.replace(a, b, 1)
faults = {'by the name alone': lambda: source(dict(T, title=swap(T['title'], 'startNote.of(navSlotPath(num))', 'startNote.of(name)')))[0],
          'on every game': lambda: rule(swap(RULE, 'entry == game', '(entry == game || true)')), 'never taken away': lambda: rule(swap(RULE, 'game = entry; why = NavStartWhy::Nothing;', 'game = entry;')),
          'without a start': lambda: rule(swap(RULE, 'if (!game.empty()) why = what;', 'why = what;').replace('!game.empty() && entry == game', 'entry == game')),
          'no page elsewhere': lambda: source(dict(T, main=swap(T['main'], 'if (navStartNoteShows()) {', 'if (true) {')))[0],
          'the old title stays': lambda: source(dict(T, browse=swap(T['browse'], 'bannerTextShown = false;   // the title box says it', '')))[0],
          'the note at every start': lambda: source(dict(T, title=swap(T['title'], 'ms().startNote.clear();', '')))[0],
          'the page after all': lambda: source(dict(T, main=swap(T['main'], 'if (kept) startFailedLeaves();', '')))[0],
          'nonsense is said': lambda: rule(swap(RULE, 'what > 0 && what <= int(NavStartWhy::Failed)', 'line.size() > 2')),
          'a reason without words': lambda: source(dict(T, title=swap(T['title'], 'case NavStartWhy::Gone:', 'case NavStartWhy::Nothing:')))[0]}
missed = [n for n, f in faults.items() if not f()]
print('negative controls: %d of %d caught%s' % (len(faults) - len(missed), len(faults), ''.join('\n  MISSED: ' + n for n in missed)))
if bad or missed: sys.exit(1)
print('PASS start_note_test: %d reasons, %d languages; the widest small line %d of %d (%s), %d in the theme\'s own font' % (len(WHYS), len(langs), widest[0], ROOM, widest[1], own))
