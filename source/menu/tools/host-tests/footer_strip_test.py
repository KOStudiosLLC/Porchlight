#!/usr/bin/env python3
"""Footer B: every hint the footer shows comes from a registry row that acts.

    python3 tools/host-tests/footer_strip_test.py [--only CONTROL] [--verbose]

The footer never promises a button that does nothing (lane/footer-b; the
study's rule, ds/lanes-20260925/footer/README.md). Three halves:

  bar      footer_strip_test.cpp with the REAL navFooterStrip.h and the REAL
           registry (common/navShortcutTable.h): every Browse, Recent and carry
           state under every combination of the conditions (library, kiosk,
           deletion allowed, a hook's hold live, DSi brightness) and every other
           owner. Each hint's key is answered by a live row of the owner and
           its recorded action is that row's; Menu, Recent/Folders, the primary
           action and the carry's two words are there exactly when their rows
           are live; "Choose" only for a step that changes the verb; every place
           drawn in both weights of the system font inside its place, on the
           bar's axis, SELECT never moving, and every column of a place's ink
           answering that place's key on a tap; every word the bar can say, and
           every shipped translation of Open / Back / Play the system font
           carries, fits.
  sheets   every control row a sheet prints on the bottom screen (the rows
           navFooter.cpp moves into the sheet's strip: an A, B, X or Y mark, row
           150 or lower), found in the source with its owner (the enclosing
           NavDialogInput, or the screen's own context), bound by the REAL
           sheetStrip(): each mark maps to the key it names, and each bound
           action is consumed by the loop that prints it (NavArb::<Action>, or
           the key for a row its own sampler delivers). A printed key that no
           live row answers fails.
  controls the checks must fail on what they guard: a strip that keeps marks
           nothing answers, a bar that shows a word its key does not do, the A
           and B marks swapped, "Choose" on every step, a place too narrow for
           "Folders", a dialog that prints "Don't show again" but no longer reads
           it.

Needs a C++ compiler; nothing outside the tree.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse
import itertools
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = ROOT / "romsel_dsimenutheme/arm9/source"
GFX = SRC / "graphics"
TABLE = ROOT / "universal/include/common/navShortcutTable.h"
ARBITER = ROOT / "universal/include/common/navInputArbiter.h"
LANG = SRC / "language.inl"
LANGUAGES = ROOT / "romsel_dsimenutheme/nitrofiles/languages"
HARNESS = HERE / "footer_strip_test.cpp"

# The sheets. A print's owner is the innermost NavDialogInput in scope; where
# none is, the table names it: Details (and the case opened, whose prints run
# under either owner for a frame), the cover and manual reader, the cheat list.
# A helper that only draws names the loop that reads its keys.
SHEET_FILES = {
    "fileBrowse.cpp": {}, "navLibrary.cpp": {}, "perGameSettings.cpp": {},
    "cheat.cpp": {"drawCheatList": (["CtxCheats"], "selectCheats")},
    "gameOverview.cpp": {"*": (["CtxDetails", "CtxInterior"], None)},
    "gameCover.cpp": {"panel": (["CtxReader"], "inspect")},
}
# The reader's A and Y are delivered by its own sampler (navInput.h
# NavReaderButtons: A the next page, Y the previous; the rows' cites say so),
# not read as keys in gameCover.cpp.
SAMPLER_CONSUMED = {("gameCover.cpp", "KA"), ("gameCover.cpp", "KY")}
# The conditions a sheet runs under on the DSi theme's library, not in kiosk.
COND_NAMES = ["FLibrary", "FCanDelete", "FDsiBrightness"]
MARK_KEY = {0xE000: "KA", 0xE001: "KB", 0xE002: "KX", 0xE003: "KY", 0xE004: "KL", 0xE005: "KR",
            0xE079: "KUp", 0xE07A: "KDown", 0xE07B: "KLeft", 0xE07C: "KRight"}
KEY_BITS = {"KA": 1, "KB": 2, "KSelect": 4, "KStart": 8, "KRight": 16, "KLeft": 32, "KUp": 64, "KDown": 128,
            "KR": 256, "KL": 512, "KX": 1024, "KY": 2048}
LIBNDS = {"KA": "KEY_A", "KB": "KEY_B", "KX": "KEY_X", "KY": "KEY_Y", "KL": "KEY_L", "KR": "KEY_R",
          "KUp": "KEY_UP", "KDown": "KEY_DOWN", "KLeft": "KEY_LEFT", "KRight": "KEY_RIGHT"}


def strip_comments(text):
    out, i, n = [], 0, len(text)
    while i < n:
        c, nxt = text[i], text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            j = text.find("\n", i); j = n if j < 0 else j
            out.append(" " * (j - i)); i = j
        elif c == "/" and nxt == "*":
            j = text.find("*/", i + 2); j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j])); i = j
        elif c == '"':
            j = i + 1
            while j < n and text[j] != '"' and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1]); i = j + 1
        else:
            out.append(c); i += 1
    return "".join(out)


def enum_names(text, head):
    a = text.index(head)
    body = strip_comments(text[text.index("{", a) + 1:text.index("}", a)])
    return [w.strip().split("=")[0].strip() for w in body.split(",") if w.strip()]


def c_string(lit):
    """A C++ string literal's content (\\uXXXX, \\n, \\\\ and \\" decoded)."""
    s = lit[1:-1]
    out, i = [], 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            c = s[i + 1]
            if c == "u":
                out.append(chr(int(s[i + 2:i + 6], 16))); i += 6; continue
            out.append({"n": "\n", "t": "\t", "\\": "\\", '"': '"'}.get(c, c)); i += 2; continue
        out.append(s[i]); i += 1
    return "".join(out)


def language_strings():
    """STR_<NAME> -> the English text, with language.cpp's escapes turned into marks."""
    marks = {"A": "", "B": "", "X": "", "Y": "", "L": "", "R": ""}
    out = {}
    for m in re.finditer(r'STRING\((\w+),\s*("(?:[^"\\]|\\.)*")\)', LANG.read_text(encoding="utf-8")):
        text = c_string(m.group(2))
        text = re.sub(r"\\([ABXYLRabxylr])", lambda g: marks[g.group(1).upper()], text)
        out["STR_" + m.group(1)] = text
    return out


def translations():
    """(language, word) for every shipped translation of NAV_OPEN, BACK and NAV_PLAY."""
    rows = []
    for ini in sorted(LANGUAGES.glob("*/language.ini")):
        for line in ini.read_text(encoding="utf-8", errors="replace").splitlines():
            m = re.match(r"\s*(NAV_OPEN|BACK|NAV_PLAY)\s*=\s*(.*?)\s*$", line)
            if m and m.group(2):
                rows.append((ini.parent.name + ":" + m.group(1), m.group(2)))
    return rows


def split_top(expr, sep):
    parts, depth, cur, i = [], 0, "", 0
    in_str = False
    while i < len(expr):
        c = expr[i]
        if in_str:
            cur += c
            if c == "\\": cur += expr[i + 1]; i += 1
            elif c == '"': in_str = False
        elif c == '"': in_str = True; cur += c
        elif c in "([": depth += 1; cur += c
        elif c in ")]": depth -= 1; cur += c
        elif c == sep and depth == 0: parts.append(cur); cur = ""
        else: cur += c
        i += 1
    parts.append(cur)
    return parts


def alternatives(expr, strs, locals_):
    """Every string an argument expression can be, or None when it cannot be read."""
    expr = expr.strip()
    while expr.startswith("(") and expr.endswith(")") and len(split_top(expr[1:-1], ",")) == 1:
        inner = expr[1:-1]
        depth = 0; ok = True
        for k, c in enumerate(inner):
            depth += c == "("; depth -= c == ")"
            if depth < 0: ok = False; break
        if not ok: break
        expr = inner.strip()
    if expr == "navLaunchWarningHint()": expr = "STR_B_A_OK_X_DONT_SHOW"   # the stock line's three marks, "Back" put before them
    if expr.startswith("HG_GUEST_VALUE(") and expr.endswith(")"):   # the menu's own words, then Home's
        both = [alternatives(e, strs, locals_) for e in split_top(expr[15:-1], ",")]
        return None if len(both) != 2 or None in both else both[0] + both[1]
    q = split_top(expr, "?")
    if len(q) > 1:
        rest = "?".join(q[1:])
        branches = split_top(rest, ":")
        if len(branches) < 2:
            return None
        out = []
        for b in (branches[0], ":".join(branches[1:])):
            alt = alternatives(b, strs, locals_)
            if alt is None: return None
            out += alt
        return out
    terms = split_top(expr, "+")
    if len(terms) > 1:
        options = [alternatives(t, strs, locals_) for t in terms]
        if any(o is None for o in options): return None
        return ["".join(p) for p in itertools.product(*options)]
    if re.fullmatch(r'"(?:[^"\\]|\\.)*"', expr): return [c_string(expr)]
    m = re.fullmatch(r"([A-Z][A-Z0-9_]*_TEXT)", expr)   # a sentence of its own, not in the 34 languages: its #define
    if m:
        for f in SRC.glob("*.cpp"):
            d = re.search(r'#define %s ("(?:[^"\\]|\\.)*")' % m.group(1), f.read_text())
            if d: return [c_string(d.group(1))]
    m = re.fullmatch(r"(STR_\w+)(?:\.c_str\(\))?", expr)
    if m and m.group(1) in strs: return [strs[m.group(1)]]
    if expr in locals_: return locals_[expr]
    # These wrappers preserve control marks; sheet_viewport_test verifies
    # the real reflow and full words. Inspect both conditional alternatives.
    m = re.fullmatch(r"(?:std::string|FontGraphic::utf8to16|sheetFooterText)\((.*)\)", expr)
    if m: return alternatives(m.group(1), strs, locals_)
    return None


def y_value(expr, locals_int):
    """The row a print lands on in the DSi theme: a theme test's other branch."""
    expr = expr.strip()
    m = re.fullmatch(r"\(?\s*\(?\s*ms\(\)\.theme\s*==\s*[\w:]+\s*\)?\s*\?\s*(\d+)\s*:\s*(\d+)\s*\)?", expr)
    if m: return int(m.group(2))
    # A line under a large title: body text, well above the strip.
    if re.match(r"\d+\s*\+\s*calcLargeFontHeight\(", expr): return int(expr.split("+")[0]) + 60
    if re.fullmatch(r"[\d\s+\-]+", expr): return eval(expr)
    m = re.fullmatch(r"_visibleRows\s*==\s*7\s*\?\s*(\d+)\s*:\s*(\d+)", expr)
    # Audit the control row whenever either adaptive viewport places it in
    # the footer. Actual placement/clearance is checked by sheet_viewport_test.
    if m: return max(int(m.group(1)), int(m.group(2)))
    if expr in locals_int: return locals_int[expr]
    return None


def function_name(code, brace):
    """The name before the parameter list that ends just before `brace`."""
    k = brace - 1
    while k > 0 and code[k] in " \t\n": k -= 1
    if code[k:k + 1] != ")": return "?"
    depth = 0
    while k > 0:
        depth += code[k] == ")"; depth -= code[k] == "("
        if depth == 0: break
        k -= 1
    m = re.search(r"(\w+)\s*$", code[:k])
    return m.group(1) if m else "?"


def functions(code):
    """(name, start, end) of every function body at file or namespace level."""
    out, depth, start, name = [], 0, None, None
    ns = 0   # namespace braces do not make a function
    stack = []
    for m in re.finditer(r"[{}]", code):
        if m.group(0) == "{":
            head = code[max(0, m.start() - 80):m.start()]
            is_ns = re.search(r"namespace\s*\w*\s*$", head) is not None
            stack.append(is_ns)
            if is_ns: continue
            if depth == 0:
                name = function_name(code, m.start())
                start = m.start()
            depth += 1
        else:
            if stack and stack.pop(): continue
            depth -= 1
            if depth == 0 and start is not None:
                out.append((name, start, m.end())); start = None
    return out


def sheet_rows(files, strs, ctx_index):
    """[(id, file, function body, ctx names, row text)] for every bottom-screen control row."""
    rows, unresolved = [], []
    for name, table in SHEET_FILES.items():
        text = files[name]
        code = strip_comments(text)
        bodies = {f: code[a:b] for f, a, b in functions(code)}
        for fname, a, b in functions(code):
            body = code[a:b]
            defaults, consumer = table.get(fname, table.get("*", ([], None)))
            reader = bodies.get(consumer, body) if consumer else body
            locals_ = {}
            for m in re.finditer(r"std::string\s+(\w+)\s*=\s*([^;]+);", body):
                alt = alternatives(m.group(2), strs, {})
                if alt is not None: locals_[m.group(1)] = alt
            locals_int = {m.group(1): y_value(m.group(2), {}) for m in re.finditer(r"int\s+(\w+)\s*=\s*([^;]+);", body)}
            locals_int = {k: v for k, v in locals_int.items() if v is not None}
            # Scope walk: the innermost NavDialogInput names the owner.
            scopes = [[]]
            for m in re.finditer(r"[{}]|NavDialogInput\s+\w+\s*\(\s*NavArb::(Ctx\w+)|"
                                 r"\bprint(?:Small|Large)\s*\(\s*false\s*,|NavFooterSheetRow\s+\w+\s*\(", body):
                t = m.group(0)
                if t == "{": scopes.append([]); continue
                if t == "}":
                    if len(scopes) > 1: scopes.pop()
                    continue
                if m.group(1): scopes[-1].append(m.group(1)); continue
                # the call's arguments
                open_at = body.index("(", m.start())
                depth, k = 0, open_at
                while k < len(body):
                    depth += body[k] == "("; depth -= body[k] == ")"
                    if depth == 0: break
                    k += 1
                args = split_top(body[open_at + 1:k], ",")
                owner = [c for s in scopes for c in s]
                ctxs = [owner[-1]] if owner else defaults
                line = text.count("\n", 0, a + m.start()) + 1
                where = "%s:%d" % (name, line)
                if t.startswith("NavFooterSheetRow"):
                    msg, y = args[0].strip(), 999
                    alt = alternatives(msg.lstrip("u"), strs, locals_) if msg.startswith('u"') or " ? " in msg else None
                    if alt is None:
                        parts = [c_string(x) for x in re.findall(r'u?("(?:[^"\\]|\\.)*")', msg)]
                        alt = parts
                else:
                    if len(args) < 4: continue
                    y = y_value(args[2], locals_int)
                    alt = alternatives(args[3], strs, locals_)
                if alt is None:
                    if re.search(r"\\uE00[0-3]|STR_", args[3] if len(args) > 3 else ""):
                        unresolved.append(where + " " + (args[3].strip() if len(args) > 3 else ""))
                    continue
                for n, row in enumerate(alt):
                    if not any(0xE000 <= ord(c) <= 0xE003 for c in row): continue
                    if y is None:
                        unresolved.append(where + " y=" + args[2].strip()); continue
                    if y < 150: continue
                    if not ctxs:
                        unresolved.append(where + " prints a control row with no owner"); continue
                    for c in ctxs:
                        rows.append(("%s#%d:%s" % (where, n, c), name, consumer or fname, reader, c, row))
    return rows, unresolved


def build(scratch, strip_header=None, table=None, verbose=False, defines=()):
    src = scratch / "src"
    (src / "common").mkdir(parents=True, exist_ok=True)
    for f in ("navSystemFont.h", "navSystemFontData.h", "navButtonMarks.h", "navControlBar.h"):
        shutil.copy(GFX / f, src / f)
    shutil.copy(SRC / "navPlace.h", scratch / "navPlace.h")
    (src / "navFooterStrip.h").write_text(strip_header if strip_header is not None else (GFX / "navFooterStrip.h").read_text())
    (src / "common/navShortcutTable.h").write_text(table if table is not None else TABLE.read_text())
    shutil.copy(ARBITER, src / "common/navInputArbiter.h")
    cxx = shutil.which("clang++") or shutil.which("g++")
    if not cxx: raise SystemExit("FAIL: no C++ compiler")
    flags = ["-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-parameter",
             "-DNAVARB_NO_CITES=1", *defines]
    if cxx.endswith("clang++"): flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
    exe = scratch / "t"
    p = subprocess.run([cxx, *flags, "-I", str(src), str(HARNESS), "-o", str(exe)], capture_output=True, text=True)
    if p.returncode:
        print(p.stderr[:3000]); return None
    return exe


def run_home(scratch, strip_header=None, defines=("-DHOME_GUEST",)):
    """Home's three words in its own places (HOME_GUEST, or as the menu draws them ahead), both weights: the lines that failed, or None when it does not build."""
    exe = build(scratch, strip_header=strip_header, defines=list(defines))
    if not exe: return None
    p = subprocess.run([str(exe), "home", "-"], capture_output=True, text=True, timeout=600)
    fails = [l for l in p.stdout.splitlines() if l.startswith("FAIL")]
    return fails if fails or p.returncode == 0 else ["FAIL: [FIT] Home's words: " + (p.stdout + p.stderr)[-300:]]


def run_bar(exe, scratch):
    verbs = scratch / "verbs.txt"
    verbs.write_text("".join("%s\t%s\n" % (k, w) for k, w in translations()), encoding="utf-8")
    p = subprocess.run([str(exe), "bar", str(verbs)], capture_output=True, text=True, timeout=600)
    return p.returncode, p.stdout + p.stderr


def run_sheets(exe, scratch, rows, ctx_index, cond_bits, actions, files):
    """Returns (fails, info) for the sheet half."""
    fixture = [("fixture:L-in-Dialog#0:CtxDialog", None, None, None, "CtxDialog", " Prev   Back")]
    table = scratch / "rows.txt"
    table.write_text("".join("%s\t%d\t%d\t%s\n" % (rid, ctx_index[c], cond_bits, row.replace("\n", " "))
                             for rid, _, _, _, c, row in rows + fixture), encoding="utf-8")
    p = subprocess.run([str(exe), "sheet", str(table)], capture_output=True, text=True, timeout=600)
    out = p.stdout + p.stderr
    fails = [l for l in out.splitlines() if l.startswith("FAIL")]
    dropped = []
    by_id = {r[0]: r for r in rows}
    fixture_dropped = False
    for l in out.splitlines():
        f = l.split()
        if f[0] == "DROP":
            if f[1].startswith("fixture:"):
                fixture_dropped |= int(f[2], 16) == 0xE004
                continue
            # The sheet printed a key its owner does not answer there. The strip
            # leaves it out, which is the rule; the line says where it happens.
            dropped.append("INFO: %s prints the %s mark; no live row of its owner answers it there, so its strip "
                           "leaves it out" % (f[1], MARK_KEY.get(int(f[2], 16), f[2])))
        elif f[0] == "HINT":
            rid, mark, action, keys, legacy = f[1], int(f[2], 16), int(f[3]), int(f[4]), int(f[5])
            key = MARK_KEY.get(mark)
            if rid.startswith("fixture:"):
                if mark == 0xE004:
                    fails.append("FAIL: [ROW] the fixture's L mark in a dialog was kept: nothing there answers L")
                continue
            if key and not (keys & KEY_BITS[key]):
                fails.append("FAIL: [KEY] %s: the %s mark was bound to a row answering keys %d" % (rid, key, keys))
                continue
            _, fname, func, body, ctx, row = by_id[rid]
            aname = actions[action] if action < len(actions) else str(action)
            if legacy:
                ok = LIBNDS.get(key, "?") in strip_comments(files[fname]) or (fname, key) in SAMPLER_CONSUMED
            else:
                ok = re.search(r"NavArb::" + aname + r"\b", body) is not None
            if not ok:
                fails.append("FAIL: [CONSUMER] %s (%s): the strip shows %s for %s, but %s() never reads %s" %
                             (rid, ctx, key, aname, func, aname if not legacy else LIBNDS.get(key)))
    if not fixture_dropped and not any("fixture's L" in f for f in fails):
        fails.append("FAIL: [ROW] the fixture row was not read (its L mark neither dropped nor kept)")
    info = [l for l in out.splitlines() if l.startswith(("INFO", "SUMMARY"))] + dropped
    return fails, info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()
    table_text, arbiter = TABLE.read_text(), ARBITER.read_text()
    actions = enum_names(table_text, "enum Action : uint16_t")
    ctxs = enum_names(arbiter, "enum Ctx : uint8_t")
    ctx_index = {c: i for i, c in enumerate(ctxs)}
    cond_enum = strip_comments(arbiter[arbiter.index("// ---- Conditions"):arbiter.index("constexpr unsigned FCondCount")])
    cond_value = {m.group(1): 1 << int(m.group(2)) for m in re.finditer(r"(F\w+)\s*=\s*1u\s*<<\s*(\d+)", cond_enum)}
    cond_bits = sum(cond_value[c] for c in COND_NAMES)
    strs = language_strings()
    files = {n: (SRC / n).read_text(encoding="utf-8") for n in SHEET_FILES}
    ok = True
    scratch = Path(tempfile.mkdtemp(prefix="footer-strip-"))
    try:
        def half(tag, exe, files_):
            rows, unresolved = sheet_rows(files_, strs, ctx_index)
            code, bar = run_bar(exe, scratch)
            sheet_fails, info = run_sheets(exe, scratch, rows, ctx_index, cond_bits, actions, files_)
            guest_fails, guest_info = run_sheets(exe, scratch, rows, ctx_index, cond_bits | cond_value['FReadOnly'], actions, files_)
            sheet_fails += guest_fails
            info += ['READONLY ' + line for line in guest_info]
            fails = [l for l in bar.splitlines() if l.startswith("FAIL")] + sheet_fails
            fails += ["FAIL: [SOURCE] a control row the test cannot read: " + u for u in unresolved]
            return rows, fails, [l for l in bar.splitlines() if l.startswith(("INFO", "SUMMARY"))] + info

        if not args.only:
            exe = build(scratch / "real")
            if not exe:
                print("FAIL: the harness does not build"); return 1
            rows, fails, info = half("real", exe, files)
            for l in info: print(l)
            for l in fails[:60]: print(l)
            if fails:
                ok = False
            else:
                contexts = sorted({r[4] for r in rows})
                print("PASS: the bar (every Browse, Recent and carry state, all conditions, both weights) and %d sheet "
                      "rows in %d owners (%s): every hint is a live row that acts, and every sheet's loop reads it"
                      % (len(rows), len(contexts), ", ".join(contexts)))
                if args.verbose:
                    for r in rows: print("  row", r[0], repr(r[5]))
        strip_h = (GFX / "navFooterStrip.h").read_text()
        if not args.only:
            home = run_home(scratch / "home")
            narrow = run_home(scratch / "home-narrow", strip_h.replace("HomeMiddleX = 97;", "HomeMiddleX = 101;"))
            for l in home or []: print(l)
            if home == [] and strip_h.count("HomeMiddleX = 97;") == 1 and narrow and any("Resume" in l for l in narrow):
                print("PASS: Home's Close, Resume and Details fit whole in both weights; with the menu's own places Resume does not (caught)")
            else:
                ok = False; print("FAIL: Home's words: %r; with the menu's places: %r" % (home, narrow))
            # The menu draws the same three ahead for the picture of Home's page: the middle one stands at Home's place there and is cut to Home's width.
            ahead = run_home(scratch / "ahead", defines=())
            own = run_home(scratch / "ahead-own", strip_h.replace("{BarSlotX[0], middle, BarSlotX[2]}", "{BarSlotX[0], BarSlotX[1], BarSlotX[2]}"), defines=())
            asks = "barSlotWidth(i, in.paused ? NavFooter::HomeMiddleX : NavFooter::BarSlotX[1])" in (GFX / "navFooter.cpp").read_text()
            for l in ahead or []: print(l)
            if ahead == [] and asks and strip_h.count("{BarSlotX[0], middle, BarSlotX[2]}") == 1 and own and any("Resume" in l for l in own):
                print("PASS: the menu's picture of Home's bar cuts its words where Home does; cut to the menu's own place, Resume is not whole (caught)")
            else:
                ok = False; print("FAIL: Home's words drawn ahead: %r; cut to the menu's place: %r; navFooter.cpp asks for Home's width: %r" % (ahead, own, asks))
            # One set of places for both programs, and only the waiting game's own tile leaves it: where the word is "Resume", nowhere else.
            def places_wrong(strip_text, footer_text):
                bad = []
                if len(re.findall(r"\bBarSlotX\[3\] = ", strip_text)) != 1 or "constexpr int BarSlotX[3] = " not in strip_text: bad.append("two sets of places")
                if re.search(r"BarSlotX\[\d\] = [^=]", footer_text): bad.append("a place is moved")
                if len(re.findall(r"\bheld = ", footer_text)) != 1 or not re.search(r'if \(action == NavSelectionAction::Play && in\.paused\) \{[^\n]*\n[^\n]*u"Resume", ActActivate[^\n]*\n\s*out\.held = true;', footer_text): bad.append("not the waiting game's tile alone")
                if "next.held ? NavFooter::HomeMiddleX : NavFooter::barMiddleX(next.slot[0], w)" not in footer_text: bad.append("Resume is not drawn at its place")
                return bad
            footer = (GFX / "navFooter.cpp").read_text()
            wrong = [(strip_h, footer.replace("            out.held = true;\n", "")), (strip_h, footer.replace("    in.paused = homeMenuPausedSelection();", "    out.held = true; in.paused = homeMenuPausedSelection();")),
                     (strip_h.replace("constexpr int BarSlotX[3]", "inline int BarSlotX[3]"), footer), (strip_h, footer + "NavFooter::BarSlotX[1] = 97;")]
            seen = [bool(places_wrong(*w)) for w in wrong]
            if not places_wrong(strip_h, footer) and all(seen): print("PASS: beside a paused game every other tile has the menu's places (four wrong versions caught)")
            else: ok = False; print("FAIL: the middle word's place in Home: %r; wrong versions caught: %r" % (places_wrong(strip_h, footer), seen))
        fb = files["fileBrowse.cpp"]
        ram = fb[fb.index("bool dsiWareRAMLimitMsg("):]
        ram = ram[:ram.index("\n}\n")]
        controls = [
            ("strip-keeps-dead-marks", "navFooterStrip.h", strip_h,
             "        if (!a) continue;\n        if (!action) action = a;",
             "        if (!a) { out[kept++] = h.mark[i]; continue; }\n        if (!action) action = a;", "ROW",
             "a sheet's strip keeps a mark no live row answers (an L in a dialog)"),
            ("bar-word-not-its-action", "navFooterStrip.h", strip_h,
             "if (!bind(h, ctx, cond, rows, n) || h.action != want) return Hint{};",
             "if (!bind(h, ctx, cond, rows, n)) return Hint{};", "INTENT",
             "Up says Recent where Up lifts (outside the library): the word is not what the key does"),
            ("marks-swapped", "navFooterStrip.h", strip_h,
             "        case 0xE000: return KA;\n        case 0xE001: return KB;",
             "        case 0xE000: return KB;\n        case 0xE001: return KA;", "ROW",
             "the A and B marks bound to each other's rows"),
            ("choose-every-step", "navFooterStrip.h", strip_h,
             "s.settling && !(shown && *shown == settled)", "s.settling", "SETTLE",
             "the verb flickers to Choose on a step from game to game"),
            ("arrows-swapped", "navFooterStrip.h", strip_h, "hint.mark[hint.marks - 1] == 0xE079, ink);", "hint.mark[hint.marks - 1] != 0xE079, ink);", "ARROW",
             "the arrow points away from the row its key goes to"),
            ("no-way-out", "navFooterStrip.h", strip_h, "if (s.place != NavPlace::Kind::Top)", "if (false)", "INTENT",
             "a folder says SELECT Menu instead of the way out"),
            ("third-place-too-narrow", "navFooterStrip.h", strip_h,
             "BarSlotX[3] = {NAV_FOOTER_X + NAV_FOOTER_MARGIN, 101, 168}",
             "BarSlotX[3] = {NAV_FOOTER_X + NAV_FOOTER_MARGIN, 101, 175}", "FIT",
             "the third place as narrow as the study's: bold \"Folders\" does not fit"),
            ("long-word-stays", "navFooterStrip.h", strip_h, " && hintInk(h, weight) <= barSlotWidth(1) ? word", " ? word", "FIT",
             "a word too long for the middle place stays, and is cut (Finnish Back in the bold weight)"),
            ("dialog-stops-reading-x", "fileBrowse.cpp", fb, ram,
             ram.replace("NavArb::ActDialogDontShow", "NavArb::ActNone"), "CONSUMER",
             "a warning prints \"X Don't show again\" but its loop no longer reads it"),
        ]
        caught = 0
        chosen = [c for c in controls if not args.only or c[0] == args.only]
        for name, fname, text, old, new, tag, what in chosen:
            if text.count(old) != 1:
                print("FAIL: control %s: its text occurs %d times in %s" % (name, text.count(old), fname)); ok = False; continue
            mutated = text.replace(old, new)
            exe = build(scratch / name, strip_header=mutated if fname == "navFooterStrip.h" else None)
            if not exe:
                print("FAIL: control %s does not build" % name); ok = False; continue
            files_ = dict(files)
            if fname in files_: files_[fname] = mutated
            _, fails, _ = half(name, exe, files_)
            tags = sorted({re.match(r"FAIL: \[(\w+)\]", l).group(1) for l in fails if re.match(r"FAIL: \[(\w+)\]", l)})
            if tag in tags:
                caught += 1
                print("PASS: control %s caught by %s  (%s)" % (name, ", ".join(tags), what))
            else:
                ok = False
                print("FAIL: control %s (%s) not caught: failing %s, expected %s" % (name, what, tags or "none", tag))
        print("negative controls: %d of %d caught" % (caught, len(chosen)))
        if caught != len(chosen): ok = False
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
