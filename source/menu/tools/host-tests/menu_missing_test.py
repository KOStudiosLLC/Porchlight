#!/usr/bin/env python3
"""The menu's own file is not on the card (a copy that broke off, a file deleted by mistake): words, not white screens for ever.

title fades to white, starts dsimenu.srldr (akmenu, r4menu for the other looks) and stopped there when that came back. Run here:
loadROMselect() itself, cut out of title, once with the file there and once without, for every look."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; t = (R / 'title/arm9/source/main.cpp').read_text()
def fn(head, must=True):
    m = re.findall(r'^(?:static )?void ' + head + r'\([^\n]*\)\n\{\n.*?^}\n', t, re.M | re.S)
    if must and len(m) != 1: sys.exit('FAIL: not once: ' + head)
    return m[0] if m else ''
SRC = r"""
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using std::vector;
static std::string screen; static bool console, fadeColor, controlTopBright, controlBottomBright, fadeType; static int theme, there, tried;
#define FIFO_USER_01 1
static void fifoSendValue32(int, int) {} static void swiWaitForVBlank() {} static void logPrint(const char *, ...) {}
static void consoleDemoInit() { console = true; screen.clear(); }
static int iprintf(const char *f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a); if (console) screen += b; return 0; }
struct MS { int theme; }; static MS &ms() { static MS m; m.theme = ::theme; return m; } struct Sys { bool isRunFromSD() { return true; } }; static Sys &sys() { static Sys s; return s; }
struct Stopped {}; struct Started {}; static void stop() { throw Stopped(); }
static std::string wanted; static int runNdsFile(const char *f, int, const char **, bool, bool, bool, bool, bool, bool, bool, int) { ++tried; wanted = f; if (there) throw Started(); return 1; }
""" + fn('menuMissing', False) + fn('loadROMselect') + r"""
int main() {
    int bad = 0; auto is = [&](bool ok, const char *what) { bad += !ok; printf("%s: look %d: %s\n", ok ? "PASS" : "FAIL", theme, what); };
    for (int l : {0, 2, 3, 6}) {
        theme = l; there = 1; console = fadeType = false; screen.clear(); bool started = false; try { loadROMselect(); } catch (Started) { started = true; } catch (Stopped) {}
        is(started && screen.empty(), "the file is there: the menu starts, without a word");
        there = 0; console = fadeType = false; bool stopped = false; try { loadROMselect(); } catch (Stopped) { stopped = true; }
        is(stopped && screen.size() > 40, "the file is missing: it is said");
        is(fadeType, "the file is missing: the screens come back from white, so that it can be read");
        is(screen.find(wanted.substr(0, wanted.rfind('/') + 1) + "\n" + wanted.substr(wanted.rfind('/') + 1) + "\n") != std::string::npos, "the file is missing: it is named");
        is(screen.find("Copy") != std::string::npos && screen.find("POWER") != std::string::npos, "the file is missing: what to do, and the way out");
        // The console has 32 letters a line and 24 lines.
        size_t lines = 1, w = 0, widest = 0; for (char c : screen) if (c == '\n') { ++lines; w = 0; } else widest = std::max(widest, ++w);
        is(widest && widest < 32 && lines <= 24, "the file is missing: it fits on the screen");
    }
    return bad != 0;
}
"""
failed = 0
def build(d, src, name):
    (d / (name + '.cpp')).write_text(src); subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-o', str(d / name), str(d / (name + '.cpp'))], check=True)
    r = subprocess.run([str(d / name)], capture_output=True, text=True, timeout=30); return r.returncode, r.stdout
with tempfile.TemporaryDirectory() as x:
    d = Path(x); code, out = build(d, SRC, 'test'); print(out, end=''); failed |= code != 0
    for i, (name, old, new, says) in enumerate((('it stops without a word', '\tmenuMissing(argarray[0]);\n', '\tstop();\n', 'it is said'), ('the words stay under the white', '\tfadeType = true;\n', '', 'come back from white'))):
        if SRC.count(old) != 1: failed = 1; print('FAIL: control, not there once: ' + name); continue
        c, o = build(d, SRC.replace(old, new), 'control%d' % i); ok = c and any(l.startswith('FAIL') and says in l for l in o.splitlines()); failed |= not ok; print(('PASS' if ok else 'FAIL') + ': control caught: ' + name)
print('RESULT:', 'FAIL' if failed else 'PASS'); sys.exit(1 if failed else 0)
