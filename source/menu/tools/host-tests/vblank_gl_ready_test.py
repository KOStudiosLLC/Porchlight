#!/usr/bin/env python3
"""The VBlank handler does no GL work until every start-up texture exists.

The crash (owner's DSi, v59e41, 2026-09-26, the menu starting after Settings):
Guru Meditation "data abort" at glBindTexture+0x46, called by glBoxFilled, the
white start-up screen in vBlankHandler(). graphicsInit() installs the handler
before iconManagerInit() makes the icon banks and the transition copies, and
making them grows libnds's texture table (glGenTextures past name 32
reallocates it). The heap lock (heapLock.cpp) holds IME off for the whole
realloc, so a VBlank arriving during it is taken the moment the old table has
been freed and before the new one is stored; glBoxFilled unbinds through
texturePtrs[0], read a malloc free-list link as a texture and died on the
palette behind it. A VBlank a little later falls between a bank's bind and its
upload and leaves the upload on texture 0 (a transition copy without its
palette). Timing sweeps reproduce the missing palette on v59e41 and cand/v59e42
(ds/lanes-20260926/crash-settings-return).

Checks, on the real sources:
  1. graphics.cpp keeps the readiness flag false at start and sets it only in
     graphicsTexturesReady().
  2. vBlankHandler(): every call that reaches libnds's texture state - any gl*
     call, and every menu function that makes one, found by following calls
     through the menu's own sources - sits under a condition with glReady as a
     top-level conjunct (or before nothing: the handler reads the flag once).
  3. Normal main.cpp and the Home guest's hgMenuHome each publish readiness
     after their own graphicsInit() and iconManagerInit() calls. Home starts
     invoking vBlankHandler() before iconManagerInit(), so this second call
     site is required.
  4. No texture is made, deleted or reset once the handler may draw:
     glGenTextures/glLoadTileSet/glLoadSpriteSet/glDeleteTextures/
     glResetTextures appear only in ThemeTextures (whose texture-making
     functions are called through themeTexturesLoad() before either menu
     starts its VBlank handler), in graphicsInit() before it installs the
     handler, and in iconManagerInit(). The Home software-GL wrappers are
     definitions, not extra call sites. One more place: navInFolder.cpp's
     makeTexture(), by draw2d's names only. That table is fixed (MaxTex, none
     is moved while it grows), every change to it holds interrupts off, and
     the folder it fills is not the one on the screen (stand[to], browse after).
     So is the one that Home's giveBack() empties, once no row moves.
  5. A theme that comes while the menu runs (themeLiveChange) is the one
     exception to 4, in one order only: graphicsTexturesRest() (the flag is
     false again), a VBlank waited for, the old theme's textures released, the
     new ones made, the page told (graphicsThemeCame(): the row is drawn once
     more), the front of the folder one stands in made, graphicsTexturesReady().
     The other way round the row was drawn with the last theme's front and
     nothing asked for it again. Nothing may leave the function
     between the first and the last, and nobody else may rest the flag.
Negative controls: the original mutations, the Home-specific ones and the
theme change's of the real sources must each fail.
Run with a tree path to check another tree (the base must fail).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'

MAKERS = ('glGenTextures', 'glLoadTileSet', 'glLoadSpriteSet', 'glDeleteTextures', 'glResetTextures',
          'd2LoadTileSet', 'd2LoadTileSetKept', 'd2DeleteTexture')   # the last three: draw2d's own names for the same
GL_CALL = re.compile(r'\bgl[A-Z]\w*\s*\(')
KEYWORDS = {'if', 'for', 'while', 'switch', 'return', 'sizeof', 'catch', 'defined', 'alignof', 'decltype', '__attribute__'}
_ATTRIBUTE = re.compile(r'__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)')


_LITERAL = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
_CACHE = {}


def strip(text):
    """Comments and string/char literals blanked, offsets and newlines kept."""
    def blank(m):
        t = m.group(0)
        if t[0] in '"\'':
            return t[0] + ' ' * (len(t) - 2) + t[-1]
        return ''.join(c if c == '\n' else ' ' for c in t)
    return one_brace(_LITERAL.sub(blank, text))


def one_brace(text):
    """Two ways to begin the same block (#if A / if (x) { / #else / if (y) { / #endif) open one block, not two: the
    braces an #else or #elif part leaves open, or closes, beyond its own are blanked when the part before it left as many."""
    out, stack, at = list(text), [], 0

    def surplus(lo, hi):
        opened, closed = [], []
        for j in range(lo, hi):
            if out[j] == '{':
                opened.append(j)
            elif out[j] == '}':
                opened.pop() if opened else closed.append(j)
        return closed, opened

    for line in text.splitlines(True):
        word = re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b', line)
        if word:
            kind = word.group(1)
            if kind.startswith('if'):
                stack.append([at + len(line), None])
            elif stack:
                part = surplus(stack[-1][0], at)
                if stack[-1][1] is None:
                    stack[-1][1] = (len(part[0]), len(part[1]))
                elif (len(part[0]), len(part[1])) == stack[-1][1]:
                    for j in part[0] + part[1]:
                        out[j] = ' '
                stack[-1][0] = at + len(line)
                if kind == 'endif':
                    stack.pop()
        at += len(line)
    return ''.join(out)


def cached(kind, text, fn):
    key = (kind, hash(text), len(text))
    if key not in _CACHE:
        _CACHE[key] = fn(text)
    return _CACHE[key]


def match(text, i, open_, close):
    depth = 0
    for j in range(i, len(text)):
        depth += (text[j] == open_) - (text[j] == close)
        if depth == 0:
            return j
    raise AssertionError('unbalanced ' + open_)


def functions(text):
    """{name: [(start, body_start, body_end)]} for function definitions at file or namespace scope."""
    return cached('functions', text, _functions)


_DIRECTIVE = re.compile(r'^[ \t]*#(?:\\\n|[^\n])*', re.M)


def _functions(text):
    found = {}
    for no_head in (_DIRECTIVE, _ATTRIBUTE):               # a #define is not the head of the next function, nor what stands between a head and its body
        text = no_head.sub(lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text)

    def scope(lo, hi):
        i, head = lo, lo
        while i < hi:
            c = text[i]
            if c in ';}':
                head = i + 1
            elif c == '{':
                end = match(text, i, '{', '}')
                header = text[max(head, i - 600):i].strip()
                if re.match(r'(inline\s+)?namespace\b|extern\s*$|extern\s+"', header) or header.startswith('extern'):
                    scope(i + 1, end)
                else:
                    m = re.search(r'([A-Za-z_][\w:~]*)\s*\([^{};]*\)\s*(const\s*)?(noexcept\s*)?(override\s*)?$', header)
                    if m and not re.search(r'\b(struct|class|enum|union)\b', header.split('(')[0]) \
                            and m.group(1).split('::')[-1] not in KEYWORDS and '=' not in header.split('(')[0]:
                        found.setdefault(m.group(1).split('::')[-1], []).append((head, i, end))
                i, head = end, end + 1
            i += 1

    scope(0, len(text))
    return found


def is_decl(text, at):
    """A prototype (`void name();`), not a call."""
    return re.search(r'\bvoid\s+$', text[max(0, at - 16):at]) is not None


def calls(body):
    # x.begin(), x.end(), x.front() and x.back() are a container's, never a function of the menu's of that name
    body = re.sub(r'\.\s*(?:begin|end|front|back)\s*\(\s*\)', '', body)
    body = re.sub(r'\bstd::string\s+\w+\s*\(', '(', body)       # a string that is made, under whatever name, is no call
    full = {m.group(1) for m in re.finditer(r'\b((?:%s)::\w+)\s*\(' % '|'.join(sorted(set(OWN_NAMES.values()))), body)}
    return ({m.group(1) for m in re.finditer(r'\b([A-Za-z_]\w*)\s*\(', body)} - KEYWORDS) | full


# These files are one namespace each, and its functions have everyday names (tick, begin, open, paint) that other files use
# for functions of their own: they count under their full names, so a call elsewhere means them only when it says so. Files
# with the same namespace share their names: navFolderToss.h is a part of navFolderPop.cpp.
OWN_NAMES = {'navFolderPop.cpp': 'NavFolderPop', 'navFolderPop.h': 'NavFolderPop', 'navFolderToss.h': 'NavFolderPop',
             'navFolderContents.cpp': 'NavFolderContents',
             'navFolderContents.h': 'NavFolderContents', 'caseStage.h': 'CaseStage', 'gameCaseDrawn.cpp': 'GameCaseDrawn',
             'gameCaseDrawn.h': 'GameCaseDrawn', 'navUndo.cpp': 'NavUndo', 'navUndo.h': 'NavUndo'}


def load(tree_files):
    """{relpath: stripped text} for the menu's ARM9 sources."""
    return {p: cached('strip', t, strip) for p, t in tree_files.items()}


def private(path, text):
    """Functions nobody outside this file can call: static ones, and what stands in a namespace without a name. A name that
    is also defined for everybody in the same file stays everybody's."""
    if not path.endswith(('.cpp', '.c')):
        return set()
    hidden = [(m.start(), match(text, m.end() - 1, '{', '}')) for m in re.finditer(r'\bnamespace\s*\{', text)]
    return {name for name, spans in functions(text).items()
            if all(re.search(r'\bstatic\b', text[max(head, b - 600):b]) or any(lo < b < hi for lo, hi in hidden) for head, b, _ in spans)
            or (path.startswith('pages/') and name.islower())}       # a page's functions of one everyday word (says, form, back) are its classes' own


WAY = {}                                               # function -> the next one on its way to a gl* call, for the message


def way(name):
    out = [name if name in WAY else 'graphics/graphics.cpp::' + name]
    while out[-1] in WAY and len(out) < 12:
        out.append(WAY[out[-1]])
    return ' > '.join(out[1:])


def gl_reaching(texts):
    """Menu functions that reach a gl* call, following the menu's own calls. A file's private function counts for that file
    only (as FILE::name): another file's function of the same everyday name (show, stop, draw) is not the one it calls."""
    direct, callees, own = set(), {}, {}
    for path, space in OWN_NAMES.items():
        if path in texts:
            own.setdefault(space, set()).update(cached('bodies', texts[path], _bodies))
    for path, text in texts.items():
        space = OWN_NAMES.get(path)
        bodies = cached('bodies', text, _bodies)
        mine = set() if space else cached('private ' + path, text, lambda t: private(path, t))
        if path == 'quickSwapCard.h':                 # a part of quickSwapPage.cpp alone: its piece() is not navBurst.cpp's
            mine = mine | {'piece'}
        for name, (gl, called) in bodies.items():
            if space:
                called = {'%s::%s' % (space, c) if c in own[space] else c for c in called}
                name = '%s::%s' % (space, name)
            else:
                called = {'%s::%s' % (path, c) if c in mine else c for c in called}
                name = '%s::%s' % (path, name) if name in mine else name
            if gl:
                direct.add(name)
            callees.setdefault(name, set()).update(called)
    reach = set(direct)
    changed = True
    while changed:
        changed = False
        for n, called in callees.items():
            if n not in reach and called & reach:
                WAY[n] = min(called & reach); reach.add(n); changed = True
    # for the handler's own file: its private functions under their short names, and none of another file's
    G = 'graphics/graphics.cpp'
    mine = cached('private ' + G, texts[G], lambda t: private(G, t))
    return {n for n in reach if n not in mine} | {n for n in mine if '%s::%s' % (G, n) in reach}


def _bodies(text):
    out = {}
    for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+(\w+)\([^)\n]*\)((?:\\\n|[^\n])*)', text, re.M):   # a macro calls what stands in it
        gl, called = out.get(m.group(1), (False, set()))
        out[m.group(1)] = (gl or bool(GL_CALL.search(m.group(2))), called | calls(m.group(2)))
    for name, spans in functions(text).items():
        gl, called = False, set()
        for _, b, e in spans:
            body = text[b:e + 1]
            gl = gl or bool(GL_CALL.search(body))
            called |= calls(body)
        out[name] = (gl, called)
    return out


def conjuncts(cond):
    terms, depth, cur = [], 0, ''
    i = 0
    while i < len(cond):
        c = cond[i]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
        if depth == 0 and cond.startswith('&&', i):
            terms.append(cur.strip()); cur = ''; i += 2; continue
        cur += c; i += 1
    terms.append(cur.strip())
    return terms


def guarded_regions(body):
    """(lo, hi) spans governed by an `if` whose condition has glReady as a top-level conjunct."""
    regions = []
    for m in re.finditer(r'\bif\s*\(', body):
        p = m.end() - 1
        q = match(body, p, '(', ')')
        if 'glReady' not in conjuncts(body[p + 1:q]):
            continue
        k = q + 1
        while body[k].isspace():
            k += 1
        regions.append((k, match(body, k, '{', '}')) if body[k] == '{' else (k, body.index(';', k)))
    return regions


LIVE = 'themeLive.cpp'
LIVE_ORDER = (r'\bgraphicsTexturesRest\s*\(\s*\)\s*;', r'\bswiWaitForVBlank\s*\(\s*\)\s*;', r'\btex\s*\(\s*\)\s*\.\s*releaseAll\s*\(\s*\)\s*;',
              r'\bthemeTexturesLoad\s*\(\s*\)\s*;', r'\bgraphicsThemeCame\s*\(\s*\)\s*;', r'\bnavInFolderThemeCame\s*\(\s*\)\s*;', r'\bgraphicsTexturesReady\s*\(\s*\)\s*;')


def live_change(texts):
    """((lo, hi), failures): the stretch of themeLiveChange() in which the handler draws nothing, None if there is none or it is wrong."""
    fail = []
    rests = [(p, m.start()) for p, t in texts.items() for m in re.finditer(r'\bgraphicsTexturesRest\s*\(\s*\)\s*;', t) if not is_decl(t, m.start())]
    if LIVE not in texts:
        return None, ['5: graphicsTexturesRest() called without a theme change (%s)' % p for p, _ in rests]
    t = texts[LIVE]
    spans = functions(t).get('themeLiveChange', [])
    if len(spans) != 1:
        return None, ['5: themeLiveChange() not found once']
    _, b, e = spans[0]
    if any(p != LIVE or not b < at < e for p, at in rests):
        fail.append('5: graphicsTexturesRest() called outside themeLiveChange()')
    at = []
    for step in LIVE_ORDER:
        found = [b + m.start() for m in re.finditer(step, t[b:e])]
        if len(found) != 1:
            return None, fail + ['5: themeLiveChange() must have %s exactly once' % step.replace('\\s*', '').replace('\\b', '').replace('\\', '')]
        at += found
    if at != sorted(at):
        return None, fail + ['5: themeLiveChange() is not in the order rest, VBlank, release, load, page, open folder, ready']
    if re.search(r'\b(return|goto|throw)\b', t[at[0]:at[-1]]):
        return None, fail + ['5: themeLiveChange() can leave while the handler draws nothing']
    return (at[1], at[-1]), fail


def check(files):
    """Returns a list of failures (empty = pass)."""
    fail = []
    texts = load(files)
    live, live_fail = live_change(texts)
    fail += live_fail
    in_live = lambda p, at: p == LIVE and live is not None and live[0] < at <= live[1]
    g = texts['graphics/graphics.cpp']
    mainc = texts['main.cpp']
    guest = texts['homeGuest/menuHome.cpp']

    # 1. the flag
    flag = re.search(r'static\s+volatile\s+bool\s+vblankTexturesReady\s*=\s*(\w+)\s*;', g)
    if not flag or flag.group(1) != 'false':
        fail.append('1: graphics.cpp has no `static volatile bool vblankTexturesReady = false;`')
    setters = [m.start() for m in re.finditer(r'\bvblankTexturesReady\s*=(?!=)', g)]
    setter_fn = functions(g).get('graphicsTexturesReady', [])
    inside = [s for s in setters if any(b < s < e for _, b, e in setter_fn)]
    rest_fn = functions(g).get('graphicsTexturesRest', [])
    if rest_fn:
        if len(rest_fn) != 1 or not re.fullmatch(r'\s*vblankTexturesReady\s*=\s*false\s*;\s*', g[rest_fn[0][1] + 1:rest_fn[0][2]]):
            fail.append('1: graphicsTexturesRest() must only take readiness back')
        setters = [s for s in setters if not any(b < s < e for _, b, e in rest_fn)]
    if len(setters) != 2 or len(inside) != 1:
        fail.append('1: vblankTexturesReady is set somewhere other than its definition and graphicsTexturesReady()')
    if len(setter_fn) != 1 or not re.fullmatch(r'\s*vblankTexturesReady\s*=\s*true\s*;\s*',
                                             g[setter_fn[0][1] + 1:setter_fn[0][2]]):
        fail.append('1: graphicsTexturesReady() must publish readiness once initialization is complete')

    # 2. the handler
    handler = functions(g).get('vBlankHandler')
    if not handler:
        return fail + ['2: vBlankHandler() not found']
    _, b, e = handler[0]
    body = g[b:e + 1]
    if not re.search(r'const\s+bool\s+glReady\s*=\s*vblankTexturesReady\s*;', body):
        fail.append('2: vBlankHandler() does not read the flag into glReady')
    reach = gl_reaching(texts)
    regions = guarded_regions(body)
    for m in re.finditer(r'\b((?:(?:%s)::)?[A-Za-z_]\w*)\s*\(' % '|'.join(sorted(set(OWN_NAMES.values()))), body):
        name = m.group(1)
        if name in KEYWORDS or not (GL_CALL.match(body, m.start()) or name in reach):
            continue
        if not any(lo <= m.start() <= hi for lo, hi in regions):
            line = g.count('\n', 0, b + m.start()) + 1
            fail.append('2: vBlankHandler() calls %s (reaches GL) without glReady, graphics.cpp:%d; its way there: %s' % (name, line, way(name)))

    # 3. who says ready, and when
    ready_calls = [(p, m.start()) for p, t in texts.items() for m in re.finditer(r'\bgraphicsTexturesReady\s*\(\s*\)\s*;', t)
                   if not is_decl(t, m.start()) and not in_live(p, m.start())]
    if len(ready_calls) != 2 or {p for p, _ in ready_calls} != {'main.cpp', 'homeGuest/menuHome.cpp'}:
        fail.append('3: graphicsTexturesReady() must be called once in normal menu and once in Home (found %s)' % [p for p, _ in ready_calls])
    else:
        at = next(pos for p, pos in ready_calls if p == 'main.cpp')
        home_at = next(pos for p, pos in ready_calls if p == 'homeGuest/menuHome.cpp')
        gi = [m.start() for m in re.finditer(r'\bgraphicsInit\s*\(\s*\)\s*;', mainc)]
        im = [m.start() for m in re.finditer(r'\biconManagerInit\s*\(\s*\)\s*;', mainc)]
        if not gi or not im or not (max(gi) < at and max(im) < at):
            fail.append('3: graphicsTexturesReady() is not after both graphicsInit() and iconManagerInit()')
        dsi = functions(mainc).get('menuStartUp', [])
        if not any(bb < at < ee for _, bb, ee in dsi):
            fail.append('3: graphicsTexturesReady() is not in menuStartUp()')
        home_fn = functions(guest).get('hgMenuHome', [])
        home_gi = [m.start() for m in re.finditer(r'\bgraphicsInit\s*\(\s*\)\s*;', guest)]
        home_im = [m.start() for m in re.finditer(r'\biconManagerInit\s*\(\s*\)\s*;', guest)]
        start = [m.start() for m in re.finditer(r'\bs_menuVBlank\s*=\s*true\s*;', guest)]
        if len(home_gi) != 1 or len(home_im) != 1 or len(start) != 1 or not (
                home_gi[0] < start[0] < home_im[0] < home_at) or not any(
                bb < home_at < ee for _, bb, ee in home_fn):
            fail.append('3: Home readiness is not after graphicsInit(), VBlank hook start and iconManagerInit() in hgMenuHome()')

    # 4. no texture made after that point
    for p, t in texts.items():
        fns = functions(t)
        for m in re.finditer(r'\b(%s)\s*\(' % '|'.join(MAKERS), t):
            owner = [n for n, spans in fns.items() for _, bb, ee in spans if bb < m.start() < ee]
            where = '%s:%d %s' % (p, t.count('\n', 0, m.start()) + 1, m.group(1))
            if p == 'homeGuest/guestVideoStubs.cpp' and re.search(r'\b(?:void|int)\s+$', t[max(0, m.start() - 20):m.start()]) \
                    and re.match(r'\w+\s*\([^{};]*\)\s*\{', t[m.start():]):
                continue  # guest software-GL wrapper definition, not a call
            if p == 'graphics/ThemeTextures.cpp' or p in ('graphics/draw2d.h', 'graphics/draw2d.cpp'):
                continue  # draw2d defines them; whoever calls them is looked at under their own names
            if p == 'navInFolder.cpp' and owner in (['makeTexture'], ['giveBack']) and m.group(1).startswith('d2'):
                continue
            if p == 'graphics/iconHandler.cpp' and owner == ['iconManagerInit']:
                continue
            if p == 'graphics/graphics.cpp' and owner == ['graphicsInit']:
                gb = [s for s in fns['graphicsInit']][0]
                install = t.find('irqSet(IRQ_VBLANK', gb[1])
                if 0 <= m.start() < install:
                    continue
                fail.append('4: %s after graphicsInit() installs the VBlank handler' % where)
                continue
            fail.append('4: %s makes/deletes a texture outside the start-up loaders (%s)' % (where, owner))
    tt = texts['graphics/ThemeTextures.cpp']
    ttf = functions(tt)
    makers = {n for n, spans in ttf.items() if any(re.search(r'\b(%s)\s*\(' % '|'.join(MAKERS), tt[b2:e2]) for _, b2, e2 in spans)}
    changed = True
    while changed:
        changed = False
        for n, spans in ttf.items():
            if n not in makers and any(calls(tt[b2:e2]) & makers for _, b2, e2 in spans):
                makers.add(n); changed = True
    gi_main = [m.start() for m in re.finditer(r'\bgraphicsInit\s*\(\s*\)\s*;', mainc)]
    dsi = functions(mainc).get('menuStartUp', [(0, 0, 0)])[0]
    starts = [m.start() for m in re.finditer(r'\bmenuStartUp\s*\(\s*\w', mainc) if not dsi[0] <= m.start() < dsi[1]]
    whole = functions(mainc).get('dsiMenuTheme', [(0, 0, 0)])[0]
    if len(starts) != 1 or not whole[1] < starts[0] < mainc.find('while (1)', whole[1]):
        fail.append('4: menuStartUp() must run once, before the menu\'s loop')
    home = functions(guest).get('hgMenuHome', [(0, 0, 0)])[0]
    home_start = guest.find('s_menuVBlank = true;')
    theme_io = texts['graphics/themePackIo.cpp']
    theme_fn = functions(theme_io).get('themeTexturesLoad', [])
    theme_calls = [(p, m.start()) for p, t in texts.items() for m in re.finditer(r'\bthemeTexturesLoad\s*\(\s*\)\s*;', t)
                   if not is_decl(t, m.start()) and p != 'graphics/themePackIo.cpp' and not in_live(p, m.start())]
    if len(theme_calls) != 2 or {p for p, _ in theme_calls} != {'main.cpp', 'homeGuest/menuHome.cpp'}:
        fail.append('4: themeTexturesLoad() must be called only in the two menu startup paths')
    else:
        for p, pos in theme_calls:
            ok = (p == 'main.cpp' and dsi[1] < pos < dsi[2] and gi_main and pos < min(gi_main)) or (
                p == 'homeGuest/menuHome.cpp' and home[1] < pos < home_start)
            if not ok:
                fail.append('4: %s calls themeTexturesLoad() after VBlank GL can run' % p)
    for p, t in texts.items():
        if p == 'graphics/ThemeTextures.cpp':
            continue
        for m in re.finditer(r'\b(%s)\s*\(' % '|'.join(sorted(makers)), t):
            if re.match(r'\s*\(', t[m.end() - 1:]) and t[max(0, m.start() - 2):m.start()] in ('::',):
                continue
            ok = (p == 'main.cpp' and dsi[1] < m.start() < dsi[2] and gi_main and m.start() < min(gi_main)) or (
                p == 'homeGuest/menuHome.cpp' and home[1] < m.start() < home_start) or (
                p == 'graphics/themePackIo.cpp' and any(bb < m.start() < ee for _, bb, ee in theme_fn)) or in_live(p, m.start())
            decl = re.match(r'[^;{]*;', t[m.start():]) and re.search(r'\bvoid\s+$|\bunique_ptr<[^>]*>\s+$', t[max(0, m.start() - 40):m.start()])
            if not ok and not decl:
                fail.append('4: %s:%d calls texture maker %s outside start-up' % (p, t.count('\n', 0, m.start()) + 1, m.group(1)))
    for p, t in texts.items():
        for m in re.finditer(r'\biconManagerInit\s*\(\s*\)\s*;', t):
            if is_decl(t, m.start()):
                continue
            normal = p == 'main.cpp' and dsi[1] < m.start() < dsi[2]
            home_call = p == 'homeGuest/menuHome.cpp' and home[1] < m.start() < home[2]
            if not (normal or home_call):
                fail.append('4: iconManagerInit() called outside menu startup (%s)' % p)
    return fail


def read_tree(root):
    src = root / 'romsel_dsimenutheme/arm9/source'
    files = {}
    for f in sorted(src.rglob('*')):
        if f.suffix in ('.cpp', '.c', '.h', '.inl') and f.is_file():
            files[str(f.relative_to(src))] = f.read_text(errors='replace')
    return files


def mutate(files, path, old, new, count=1):
    t = files[path]
    assert t.count(old) >= 1, 'mutation anchor missing in %s: %r' % (path, old)
    out = dict(files)
    out[path] = t.replace(old, new, count)
    return out


def main():
    files = read_tree(ROOT)
    failures = check(files)
    if failures:
        print('FAIL (%s)' % ROOT)
        for f in failures:
            print('  ' + f)
        return 1
    print('PASS: the VBlank handler does no GL work before every start-up texture exists (%s)' % ROOT)

    G, M, H = 'graphics/graphics.cpp', 'main.cpp', 'homeGuest/menuHome.cpp'
    controls = [
        ('draw pass ungated', mutate(files, G, 'if (glReady && navTransitionCanRender()', 'if (navTransitionCanRender()')),
        ('icon uploads ungated', mutate(files, G, 'if (!carryIconsHeld && glReady) {', 'if (!carryIconsHeld) {')),
        ('transition snapshot ungated', mutate(files, G, 'if (glReady) navTransitionVBlank();', 'navTransitionVBlank();')),
        ('palette refresh ungated', mutate(files, G, '} else if (glReady && !showdialogbox) {', '} else if (!showdialogbox) {')),
        ('ready before iconManagerInit', mutate(mutate(files, M, 'graphicsTexturesReady();\n', ''), M,
                                                'iconManagerInit();', 'graphicsTexturesReady();\n\ticonManagerInit();')),
        ('flag starts true', mutate(files, G, 'vblankTexturesReady = false;', 'vblankTexturesReady = true;')),
        ('ready never published', mutate(files, G, 'vblankTexturesReady = true;', 'vblankTexturesReady = false;')),
        ('new GL helper called ungated', mutate(mutate(files, G, 'void vBlankHandler() {',
                                                       'static void navProbeGl() { glBindTexture(0, 0); }\nvoid vBlankHandler() {'),
                                                G, '\tvblankCount++;', '\tvblankCount++;\n\tnavProbeGl();')),
        ('GL behind another file\'s private function', mutate(mutate(files, 'navBurst.cpp', 'void navBurstVBlank() {',
                                                                     'static void stop() { glBindTexture(0, 0); }\nvoid navProbeBurst() { stop(); }\nvoid navBurstVBlank() {'),
                                                              G, '\tvblankCount++;', '\tvblankCount++;\n\tnavProbeBurst();')),
        ('GL in a function without static, of an everyday name', mutate(mutate(files, 'navBurst.cpp', 'void navBurstVBlank() {',
                                                                               'void navProbeDraw() { glBindTexture(0, 0); }\nvoid navBurstVBlank() {'),
                                                                        'navBurst.cpp', 'void navBurstVBlank() {', 'void navBurstVBlank() {\n    navProbeDraw();')),
        ('folder painted ungated', mutate(files, G, '\tvblankCount++;', '\tvblankCount++;\n\tNavFolderPop::tick();')),
        ('folder toss ungated', mutate(files, G, '\tvblankCount++;', '\tvblankCount++;\n\tNavFolderPop::launch();')),
        ('texture made at run time', mutate(files, 'iconTitle.cpp', 'void execDeferredIconUpdates() {',
                                            'void execDeferredIconUpdates() {\n\tint n = 0; glGenTextures(1, &n);')),
        ('theme loader called at run time', mutate(files, 'fileBrowse.cpp', 'void launchSettings(void) {',
                                                   'void launchSettings(void) {\n\ttex().loadFolderCardsImage();')),
        ('Home readiness absent', mutate(files, H, '\tgraphicsTexturesReady();', '')),
        ('Home ready before icons', mutate(mutate(files, H, '\tgraphicsTexturesReady();', ''), H,
                                           '\ticonManagerInit();', '\tgraphicsTexturesReady();\n\ticonManagerInit();')),
        ('Home theme load after VBlank start', mutate(mutate(files, H, '\tthemeTexturesLoad();', ''), H,
                                                     '\ts_menuVBlank = true;', '\ts_menuVBlank = true;\n\tthemeTexturesLoad();')),
        ('guest GL wrapper conceals runtime maker', mutate(files, 'homeGuest/guestVideoStubs.cpp',
                                                            'void glResetTextures(void) { hgGlResetTextures(); }',
                                                            'void glResetTextures(void) { hgGlResetTextures(); glGenTextures(1, nullptr); }')),
        ('theme change draws on', mutate(files, LIVE, '\tgraphicsTexturesRest();\n', '')),
        ('theme change does not wait', mutate(files, LIVE, '\tswiWaitForVBlank();', '\t')),
        ('theme released before the rest', mutate(mutate(files, LIVE, '\ttex().releaseAll();\n', ''), LIVE,
                                                  '\tgraphicsTexturesRest();', '\ttex().releaseAll();\n\tgraphicsTexturesRest();')),
        ('ready before the new theme', mutate(mutate(files, LIVE, '\tgraphicsTexturesReady();\n', ''), LIVE,
                                              '\tthemeTexturesLoad();', '\tgraphicsTexturesReady();\n\tthemeTexturesLoad();')),
        ('the open folder is made after the row was drawn', mutate(mutate(files, LIVE, '\tgraphicsTexturesReady();\n', ''), LIVE,
                                              '\tnavInFolderThemeCame();', '\tgraphicsTexturesReady();\n\tnavInFolderThemeCame();')),
        ('theme change leaves half way', mutate(files, LIVE, '\tthemeTexturesLoad();', '\tif (name.empty()) return false;\n\tthemeTexturesLoad();')),
        ('flag rested by somebody else', mutate(files, 'fileBrowse.cpp', 'void launchSettings(void) {',
                                                'void launchSettings(void) {\n\tgraphicsTexturesRest();')),
        ('theme released elsewhere', mutate(files, 'fileBrowse.cpp', 'void launchSettings(void) {',
                                            'void launchSettings(void) {\n\ttex().releaseAll();')),
    ]
    caught = 0
    for name, mutated in controls:
        got = check(mutated)
        if got:
            caught += 1
            print('  negative control caught: %s (%s)' % (name, got[0]))
        else:
            print('  NEGATIVE CONTROL MISSED: %s' % name)
    if caught != len(controls):
        print('FAIL: %d of %d negative controls caught' % (caught, len(controls)))
        return 1
    print('PASS: %d of %d negative controls caught' % (caught, len(controls)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
