#!/usr/bin/env python3
"""No new raw key read in the menu: a shortcut is a row, not a keysDown().

  python3 tools/host-tests/input_registry_guard_test.py [--print]

Every shortcut belongs in universal/include/common/navShortcutTable.h, where the
arbiter's collision check sees it against every other shortcut in every context
(input_arbitration_test.py). A shortcut written as its own keysDown() is
invisible to that check - that is how the collisions it was built for came
about (a held key reaching the next program, SELECT doing three things at once,
L+R paging on the way to the lock).

This guard counts the raw key reads - keysDown, keysDownRepeat, keysHeld,
keysUp, keysCurrent, scanKeys, touchRead, REG_KEYINPUT, REG_KEYXY - per file
and per call in romsel_dsimenutheme/arm9, outside the input layer itself
(navInput.cpp and navInput.h, where the VBlank samplers live), with comments and
string literals not counted. The counts must equal
tools/host-tests/input_registry_allowlist.txt exactly:

  more than listed  FAIL: a new raw key read. Add a row to navShortcutTable.h
                    instead (and read the intent it produces).
  fewer than listed FAIL: tighten the list to the new count, in the same
                    commit. The list only ever shrinks, so a read removed once
                    cannot quietly come back later.

--print writes the current counts in the list's format to stdout (it never
edits the list). Then the guard proves it can fail: a new read, a new file with
a read, and a removed read must each be reported; a read in a comment or a
string, or in the input layer, must not. Exit 0 only if all of that holds.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SCOPE = "romsel_dsimenutheme/arm9"
INPUT_LAYER = {
    "romsel_dsimenutheme/arm9/source/navInput.cpp",
    "romsel_dsimenutheme/arm9/source/navInput.h",
}
READS = ("keysDownRepeat", "keysDown", "keysHeld", "keysUp", "keysCurrent", "scanKeys",
         "touchRead", "REG_KEYINPUT", "REG_KEYXY")
PATTERN = re.compile(r"\b(" + "|".join(READS) + r")\b")
EXTS = {".c", ".cpp", ".h", ".hpp", ".inl"}
ALLOWLIST = HERE / "input_registry_allowlist.txt"
ALLOWLIST_REL = "tools/host-tests/input_registry_allowlist.txt"


def strip_comments_and_strings(text):
    """Blank out comments and string/char literals, keeping newlines (line numbers hold)."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c == "/" and nxt == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(" " * (j - i))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def source_files(root):
    """{relative path: text} for every source file in scope, build outputs excluded."""
    files = {}
    base = root / SCOPE
    if not base.is_dir():
        raise SystemExit("FAIL: %s/ is missing - is this the repository root?" % SCOPE)
    for p in sorted(base.rglob("*")):
        rel = p.relative_to(root).as_posix()
        if "/build/" in "/" + rel + "/" or not p.is_file() or p.suffix not in EXTS:
            continue
        files[rel] = p.read_text(encoding="utf-8", errors="replace")
    return files


def count_reads(files):
    """{(path, call): [line numbers]} outside the input layer."""
    found = {}
    for rel, text in files.items():
        if rel in INPUT_LAYER:
            continue
        clean = strip_comments_and_strings(text)
        for m in PATTERN.finditer(clean):
            line = clean.count("\n", 0, m.start()) + 1
            found.setdefault((rel, m.group(1)), []).append(line)
    return found


def read_allowlist(path):
    allowed = {}
    for no, raw in enumerate(path.read_text().splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        parts = line.split()
        if len(parts) != 3 or not parts[0].isdigit() or parts[1] not in READS:
            raise SystemExit("FAIL: %s:%d is not '<count> <call> <path>': %r" % (ALLOWLIST_REL, no, raw))
        key = (parts[2], parts[1])
        if key in allowed:
            raise SystemExit("FAIL: %s:%d lists %s %s twice" % (ALLOWLIST_REL, no, parts[1], parts[2]))
        allowed[key] = int(parts[0])
    return allowed


def compare(found, allowed):
    problems = []
    for key in sorted(set(found) | set(allowed)):
        have = len(found.get(key, []))
        may = allowed.get(key, 0)
        path, call = key
        if have > may:
            lines = ", ".join(str(l) for l in found[key])
            problems.append("NEW: %s: %d %s() (the list allows %d; lines %s). A shortcut is a row: add it to "
                            "universal/include/common/navShortcutTable.h instead and read the intent it produces"
                            % (path, have, call, may, lines))
        elif have < may:
            problems.append("TIGHTEN: %s: %d %s() now, the list allows %d. Lower it in %s in this same commit "
                            "(the list only shrinks)" % (path, have, call, may, ALLOWLIST_REL))
    return problems


def format_counts(found):
    rows = sorted(((path, call), len(v)) for (path, call), v in found.items())
    return "\n".join("%-3d %-15s %s" % (n, call, path) for (path, call), n in rows)


def self_test(files, allowed):
    """The guard must fail on what it guards against, and only on that."""
    ok = True
    fb = "romsel_dsimenutheme/arm9/source/fileBrowse.cpp"

    def check(name, mutated, want):
        nonlocal ok
        got = compare(count_reads(mutated), allowed)
        kinds = sorted({p.split(":", 1)[0] for p in got})
        if kinds != want:
            ok = False
            print("FAIL: guard control %s: reported %s, expected %s" % (name, kinds or "nothing", want or "nothing"))
            for p in got:
                print("   ", p)
        else:
            print("PASS: guard control %s: %s" % (name, ", ".join(want) if want else "not reported, as it must not be"))

    if fb not in files:
        print("FAIL: %s is missing, the controls need it" % fb)
        return False
    m = dict(files); m[fb] += "\nstatic unsigned newShortcut(void) { scanKeys(); return keysDown() & KEY_L; }\n"
    check("a new read in fileBrowse.cpp", m, ["NEW"])
    m = dict(files); m["romsel_dsimenutheme/arm9/source/newScreen.cpp"] = "void f() { if (keysHeld() & KEY_R) {} }\n"
    check("a new file with a read", m, ["NEW"])
    # The manual's loops are all listed, all under one owner. One more is neither.
    manual = "romsel_dsimenutheme/arm9/source/gameCover.cpp"
    if manual not in files:
        print("FAIL: %s is missing: the manual's reader moved" % manual)
        return False
    m = dict(files); m[manual] += "\nstatic int oneMoreLoop(void) { for (;;) { scanKeys(); int asked; if (navReaderInputPoll(asked)) return asked; } }\n"
    check("one more scanning loop in the manual", m, ["NEW"])
    before, after = len(scan_owner_problems(files)), len(scan_owner_problems(m))
    if before or after != 1:
        ok = False
        print("FAIL: guard control: the manual's loops name an owner (%d without), one more without one is reported (%d)" % (before, after))
    else:
        print("PASS: guard control: the manual's loops name their owner, one more without one is reported")
    clean = strip_comments_and_strings(files[fb])
    hit = PATTERN.search(clean)
    if not hit:
        print("FAIL: guard control: no read left in %s to remove" % fb)
        return False
    m = dict(files); m[fb] = files[fb][:hit.start()] + "noRead" + files[fb][hit.end():]
    check("a read removed", m, ["TIGHTEN"])
    m = dict(files); m[fb] += ('\n// keysDown() in a comment\n/* scanKeys(); keysHeld(); */\n'
                               'static const char *s = "keysDown() in a string"; static char c = \'"\';\n'
                               'static int keysDownAlike, myscanKeys; // look-alike names are not reads\n')
    check("reads in comments, strings and look-alike names", m, [])
    layer = "romsel_dsimenutheme/arm9/source/navInput.cpp"
    if layer in files:
        m = dict(files); m[layer] += "\nstatic unsigned layerRead(void) { return keysCurrent(); }\n"
        check("a read in the input layer", m, [])
    else:
        print("FAIL: %s is missing: the input layer moved; update INPUT_LAYER" % layer)
        ok = False
    return ok


# What names the pad's owner (input-arbitration PLAN step 7): a context the
# arbiter answers in, a modal's own scoped registry instance, the reader's
# buttons, the lid. navPadBackToRow() (navInput.cpp) names the row's; that it
# still does is asked in ownership_problems().
OWNER_CALL = (r"\bnavArbiterOwn\s*\(|\bNavDialogInput\s+\w+\s*\(\s*NavArb::Ctx\w+\s*[,)]"
              r"|\bnavArbiterEnter\s*\(|\bnavReaderInputBegin\s*\(|\bnavInputLidClose\s*\("
              r"|\bnavPadBackToRow\s*\(")
SCAN_TOKENS = re.compile(r"[{}]|\bscanKeys\s*\(|" + OWNER_CALL)


# Separate programs in this folder that link none of the menu's input layer, so
# there is no arbiter to name an owner to. Their raw reads are still counted
# against the allowlist (a new one fails); only the owner rule does not apply.
# The guest hello: `make guest-hello` (HOME_GUEST_HELLO=1) links
# source/homeGuest/hello and the guest runtime, none of the menu.
SEPARATE_PROGRAMS = {
    "romsel_dsimenutheme/arm9/source/homeGuest/hello/hgHello.cpp",
}


# The one scan that runs before anyone can own the pad: startMarkFirstStart() is called in main() before menuStartUp(), so before
# the menu has shown or loaded anything and before any loop. It asks what is held, hands nothing on, and a key still held stays
# visible to every later keysHeld(); the row's presses come from the key catcher, which reads the pad itself and counts from
# startMarkMenuIsThere() on. (By reading, 25 December 2026, not by a run. What it does change: libnds has then seen a key that
# was held since before the start, so the row's first keysDown() does not take it for a press.) One scan in this one function;
# early_scan_problems() holds the place it is called from.
BEFORE_THE_MENU = ("romsel_dsimenutheme/arm9/source/startMark.cpp", "void startMarkFirstStart(void) {")


def early_scan_problems(files):
    """The reason of BEFORE_THE_MENU, held: called once, in main.cpp, before menuStartUp(), and nothing there asks for new presses."""
    rel, signature = BEFORE_THE_MENU
    if rel not in files:
        return []
    name, main = signature.split("(")[0].split()[-1] + "(", SCOPE + "/source/main.cpp"
    calls = [r for r, text in files.items() for m in re.finditer(r"(?<!void )\b" + re.escape(name), strip_comments_and_strings(text))]
    code = strip_comments_and_strings(files.get(main, ""))
    at, menu = (re.search(p, code) for p in (r"(?<!void )\b" + re.escape(name), r"(?<!void )\bmenuStartUp\("))
    body = strip_comments_and_strings(files[rel])
    out = []
    if calls != [main] or not at or not menu or at.start() > menu.start():
        out.append("CONTEXT: %s) is not called once, in main.cpp before menuStartUp(): its scan needs an owner" % name)
    if re.search(r"\bkeys(Down|DownRepeat|Up)\s*\(", body):
        out.append("CONTEXT: %s asks for new presses: it may only ask what is held" % rel)
    return out


def scan_owner_problems(files):
    """Every loop that scans the pad itself names its owner first.

    For each scanKeys() outside the input layer, an owner call must come before
    it in a scope that encloses it (the same block or one around it, in the same
    function): an owner named in a sibling block, or after the scan, does not
    count. A modal that reads intents instead is held by the NavDialogInput
    scope check below; the raw-read counts keep new scanning loops out.
    """
    problems = []
    for rel, text in sorted(files.items()):
        if rel in INPUT_LAYER or rel in SEPARATE_PROGRAMS:
            continue
        code = strip_comments_and_strings(text)
        scopes = [0]   # owner calls seen so far in each open block
        early = code.find(BEFORE_THE_MENU[1]) if rel == BEFORE_THE_MENU[0] else -1   # its first scan needs no owner
        early_end = code.find("\n}", early) if early >= 0 else -1
        for m in SCAN_TOKENS.finditer(code):
            t = m.group(0)
            if t == "{":
                scopes.append(0)
            elif t == "}":
                if len(scopes) > 1:
                    scopes.pop()
            elif t.startswith("scanKeys"):
                if early <= m.start() < early_end:
                    early_end = -1
                elif not any(scopes):
                    line = code.count("\n", 0, m.start()) + 1
                    problems.append("CONTEXT: %s:%d scans the pad (scanKeys) before naming its owner: set a "
                                    "context first (NavDialogInput, navArbiterOwn, navReaderInputBegin, "
                                    "navInputLidClose)" % (rel, line))
            else:
                scopes[-1] += 1
    return problems


def ownership_problems(files):
    """Modal reads must be dominated by an explicit context in an enclosing scope.

    The remaining scanKeys loops are the Step 10 Browse/carry/reader adapters
    and the physical lid poll. Their current owner must also be explicit.
    Exact raw-read counts above prevent adding another loop under that cover.
    """
    problems = scan_owner_problems(files) + early_scan_problems(files)
    for rel, text in files.items():
        if rel in INPUT_LAYER or not rel.endswith('.cpp'):
            continue
        code = strip_comments_and_strings(text)
        scopes = [{}]
        tokens = re.compile(r'NavDialogInput\s+(\w+)\s*\(\s*NavArb::(Ctx\w+)\s*[,)]'
                            r'|\b(\w+Input)\.(take|shown)\s*\(|[{}]')
        for m in tokens.finditer(code):
            if m.group(0) == '{': scopes.append({})
            elif m.group(0) == '}':
                if len(scopes) > 1: scopes.pop()
            elif m.group(1): scopes[-1][m.group(1)] = m.group(2)
            elif not any(m.group(3) in scope for scope in scopes):
                line = code.count('\n', 0, m.start()) + 1
                problems.append('CONTEXT: %s:%d %s has no enclosing NavDialogInput with a named context'
                                % (rel, line, m.group(3)))
    owners = {
        'fileBrowse.cpp': [('void moveCursor(', 'navArbiterOwn('), ('std::string browseForFile(', 'navArbiterOwn(')],
        # The Details loop is the overview cold page's body (coldPages.h);
        # gameOverview() is only its gate.
        'gameOverview.cpp': [('bool gameOverviewPage(', 'navArbiterOwn(')],
        'gameCover.cpp': [('static void inspect(', 'navReaderInputBegin(')],
        'main.cpp': [('void customSleep(', 'navInputLidClose(')],
    }
    for name, functions in owners.items():
        rel = SCOPE + '/source/' + name
        code = strip_comments_and_strings(files.get(rel, ''))
        for signature, owner in functions:
            at = code.find(signature)
            if at < 0:
                problems.append('CONTEXT: missing audited scanning function ' + signature)
                continue
            scan = code.find('scanKeys(', at)
            claim = code.find(owner, at)
            if scan < 0 or claim < 0 or claim > scan:
                problems.append('CONTEXT: ' + signature + ' scans before naming its pad owner')
    browse = strip_comments_and_strings(files.get(SCOPE + '/source/fileBrowse.cpp', ''))
    if not re.search(r'if\s*\(!oneStep\)\s*navArbiterOwn\(', browse):
        problems.append('CONTEXT: a decided carry step must keep its existing owner')
    start = browse.find('static int navFileOpsQuestion(')
    end = browse.find('static bool navFileOpsQueue(', start)
    question = browse[start:end]
    if ('NavDialogInput dialogInput(NavArb::CtxDialog);' not in question
            or 'navModalButtons' in question or 'dialogInput.shown();' not in question
            or 'dialogInput.take();' not in question
            or question.find('dialogInput.shown();') < question.find('updateText(false);')):
        problems.append('CONTEXT: file-operation choices must own the registry and enable confirmation after publication')
    ni = strip_comments_and_strings(files.get(SCOPE + '/source/navInput.cpp', ''))
    helper = strip_comments_and_strings(files.get(SCOPE + '/source/navDialogInput.h', ''))
    if not re.search(r'void navPadBackToRow\(\)\s*\{[^}]*\bnavArbiterOwn\(', ni):
        problems.append('CONTEXT: navPadBackToRow() no longer names the pad\'s owner')
    if not re.search(r'void navArbiterEnter\([^}]+arb\.setContext\(', ni):
        problems.append('CONTEXT: each modal entry must force a new generation, including the same context')
    if not re.search(r'void shown\([^}]+navArbiterJudge\(\);\s*navArbiterConditions\((?:base \| )?extra \| NavArb::FPromptShown\)', helper):
        problems.append('CONTEXT: shown must sample under the old gate before enabling confirmation')
    return problems


def ownership_controls(files):
    checks = []
    carry = dict(files)
    fb = SCOPE + '/source/fileBrowse.cpp'
    carry[fb] = carry[fb].replace('if (!oneStep) navArbiterOwn(', 'navArbiterOwn(', 1)
    checks.append((any('decided carry step' in p for p in ownership_problems(carry)), 'carry-owner negative control fails'))
    rel = SCOPE + '/source/navLibrary.cpp'
    decl = 'NavDialogInput dialogInput(NavArb::CtxDialog);'
    broken = dict(files)
    broken[rel] = files[rel].replace(decl, '', 1)
    checks.append((broken[rel] != files[rel] and bool(ownership_problems(broken)),
                   'missing-context negative control fails even though the raw-read count is unchanged'))
    broken = dict(files)
    ni = SCOPE + '/source/navInput.cpp'
    broken[ni] = files[ni].replace('wiring.arb.setContext(ctx, conditions, keys & NavArb::Physical & ~behind, vblankCount);',
                                  'wiring.own(ctx, keys, vblankCount);')
    checks.append((broken[ni] != files[ni] and bool(ownership_problems(broken)),
                   'same-context reuse negative control fails'))
    broken = dict(files)
    broken[ni] = files[ni].replace('navArbiterOwn(navLibraryRecent() ?', 'navNoOwner(navLibraryRecent() ?', 1)
    checks.append((broken[ni] != files[ni] and any('navPadBackToRow' in p for p in ownership_problems(broken)),
                   'the way back to the row without its owner fails'))
    good = dict(files)
    good[rel] += '\n// NavDialogInput omittedInput(NavArb::CtxDialog);\n'
    checks.append((not ownership_problems(good), 'a context in a comment cannot change the audit'))
    # Every loop that scans the pad names its owner first. A new screen whose
    # loop scans with no owner is reported even with the raw-read list widened
    # for it; the same loop with a context named first is not.
    loop = ('\nvoid newScreenLoop() {\n    while (1) {\n        scanKeys();\n        if (keysDown() & KEY_B) break;\n'
            '        swiWaitForVBlank();\n    }\n}\n')
    fresh = SCOPE + '/source/newScreen.cpp'
    broken = dict(files); broken[fresh] = loop
    checks.append((any(fresh + ':' in p for p in scan_owner_problems(broken)),
                   'a new loop that scans the pad with no context named first fails'))
    owned = dict(files); owned[fresh] = loop.replace('{\n    while', '{\n    navArbiterOwn(NavArb::CtxDialog);\n    while', 1)
    checks.append((owned[fresh] != loop and not scan_owner_problems(owned),
                   'the same loop with its context named first passes'))
    sibling = dict(files)
    sibling[fresh] = loop.replace('{\n    while', '{\n    if (0) { navArbiterOwn(NavArb::CtxDialog); }\n    while', 1)
    checks.append((sibling[fresh] != loop and any(fresh + ':' in p for p in scan_owner_problems(sibling)),
                   'an owner named in a sibling block does not cover the loop'))
    late = dict(files)
    late[fresh] = loop.replace('        swiWaitForVBlank();', '        swiWaitForVBlank();\n        navArbiterOwn(NavArb::CtxDialog);', 1)
    checks.append((late[fresh] != loop and any(fresh + ':' in p for p in scan_owner_problems(late)),
                   'an owner named after the scan does not cover it'))
    # The start's one early scan: a second one in its function, one elsewhere in its file, its call moved behind the menu's start,
    # and a question for new presses are all reported.
    rel, signature = BEFORE_THE_MENU
    main = SCOPE + '/source/main.cpp'
    call = 'startMarkFirstStart();'
    for what, where, old, new in (
            ('a second scan in the start\'s own function', rel, '\tscanKeys();\n', '\tscanKeys();\n\tscanKeys();\n'),
            ('a scan elsewhere in the start\'s file', rel, signature, 'static void again(void) {\n\tscanKeys();\n}\n' + signature),
            ('a scan behind the start\'s own function', rel, None, '\nvoid later(void) {\n\tscanKeys();\n}\n'),
            ('the start\'s read after the menu\'s start', main, call, ';'),
            ('the start\'s read asking for new presses', rel, 'keysHeld() & START_KEYS', 'keysDown() & START_KEYS')):
        cut = dict(files)
        cut[where] = files[where] + new if old is None else files[where].replace(old, new, 1)
        if where == main:
            cut[where] = re.sub(r'(\n\tmenuStartUp\([^\n]*\n)', r'\1\t' + call + '\n', cut[where], count=1)
        checks.append((cut[where] != files[where] and not ownership_problems(files) and bool(ownership_problems(cut)), what + ' fails'))
    # Details names its owner twice (at entry, so its sheet's strip binds to
    # Details' rows, and every pass); the control takes every one away.
    for name, owner in (('gameOverview.cpp', 'navArbiterOwn('),
                        ('main.cpp', 'navInputLidClose();'),
                        ('gameCover.cpp', 'navReaderInputBegin('),
                        ('quickSwapPage.cpp', 'navPadBackToRow(')):
        rel2 = SCOPE + '/source/' + name
        cut = dict(files)
        cut[rel2] = files.get(rel2, '').replace(owner, 'navNoOwner(' if owner.endswith('(') else ';')
        checks.append((cut[rel2] != files.get(rel2, '') and any(rel2 + ':' in p for p in scan_owner_problems(cut)),
                       'the scanning loop in %s without its owner fails' % name))
    for ok, what in checks: print(('PASS: ' if ok else 'FAIL: ') + what)
    return all(ok for ok, _ in checks)


def main():
    files = source_files(ROOT)
    found = count_reads(files)
    if "--print" in sys.argv[1:]:
        print(format_counts(found))
        return 0
    if not ALLOWLIST.is_file():
        print("FAIL: %s is missing" % ALLOWLIST_REL)
        return 1
    allowed = read_allowlist(ALLOWLIST)
    problems = compare(found, allowed) + ownership_problems(files)
    total = sum(len(v) for v in found.values())
    ok = True
    if problems:
        ok = False
        for p in problems:
            print("FAIL:", p)
    else:
        print("PASS: %d raw key reads in %d files outside the input layer, exactly as listed in %s"
              % (total, len({p for p, _ in found}), ALLOWLIST_REL))
    # The controls are judged against the tree as it is, so they prove the
    # guard's logic whatever state the list is in.
    if not self_test(files, {k: len(v) for k, v in found.items()}):
        ok = False
    if not ownership_controls(files): ok = False
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
