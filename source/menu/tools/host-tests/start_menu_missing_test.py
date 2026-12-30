#!/usr/bin/env python3
"""The menu's file is not on the card, or cut short: boot.nds says so itself, instead of the title program with its white screens for ever.
Run here: startMenuMissing() cut out of booter/arm9/source/startDirect.cpp with the real start_direct.h, on a card folder."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; B = R / 'booter/arm9/source'; t = (B / 'startDirect.cpp').read_text(); m = (B / 'main.cpp').read_text()
cut = lambda h: t[t.index(h):t.index('\n}\n', t.index(h)) + 3] if h in t else sys.exit('FAIL: not there: ' + h)
SRC = r"""
#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "start_direct.h"
#define MENU "sd:/_nds/TWiLightMenu/dsimenu.srldr"
#define SETTINGS_MAX 0x8000
enum { MENU_THERE, MENU_MISSING, MENU_CUT }; static uint8_t header[HOME_CLOSE_HEADER_BYTES];
static char settings[SETTINGS_MAX]; static unsigned held; static void scanKeys() {} static unsigned keysHeld() { return held; }
static unsigned REG_SCFG_MC = 0x11; static bool deaf; static int spy(const char *p, struct stat *s) { if (deaf) { errno = EIO; return -1; } return stat(p, s); }
#define stat(p, s) spy(p, s)
""" + cut('static int head(') + cut('static int menuFile(void) {') + cut('int startMenuMissing(void) {') + r"""
#undef stat
static int bad; static void is(bool ok, const char *s) { bad += !ok; printf("%s: %s\n", ok ? "PASS" : "FAIL", s); }
static void put(const char *p, const std::string &s) { FILE *f = fopen(p, "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static std::string ini(int theme, int classic, int game) { return "[SRLOADER]\r\nTHEME = " + std::to_string(theme) + "\r\nSHOW_MAIN_MENU = " + std::to_string(classic) + "\r\nAUTORUNGAME = " + std::to_string(game) + "\r\n"; }
static void seal(std::string &m) { unsigned c = 0xFFFF; for (int i = 0; i < 0x15E; i++) { c ^= (uint8_t)m[i]; for (int b = 0; b < 8; b++) c = c >> 1 ^ (c & 1 ? 0xA001 : 0); } m[0x15E] = c; m[0x15F] = c >> 8; }
static std::string menu(size_t bytes) {
    std::string m(bytes, 0); auto w = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) m[at + i] = v >> 8 * i; };
    m[0x12] = 2; uint32_t at = 0x1000; for (int p : {0x20, 0x30, 0x1C0, 0x1D0}) { w(p, at); w(p + 12, 0x2000); at += 0x2000; }
    seal(m); return m;
}
int main(int argc, char **argv) {
    const char *I = "sd:/_nds/TWiLightMenu/settings.ini";
    put(I, ini(0, 0, 0)); is(startMenuMissing(), "the file is not there: said");
    put(I, ini(4, 0, 0)); is(startMenuMissing(), "another look of the same file: said");
    deaf = true; is(!startMenuMissing(), "the card gives no answer: not called missing"); deaf = false;
    for (int l : {2, 3, 6}) { put(I, ini(l, 0, 0)); is(!startMenuMissing(), "a look with a file of its own: as ever"); }
    put(I, ini(4, 1, 0)); is(!startMenuMissing(), "the classic menu first: as ever"); put(I, ini(0, 1, 0)); is(startMenuMissing(), "the classic menu first on an older card with Porchlight: said"); put(I, ini(0, 0, 1)); is(!startMenuMissing(), "the last game first: as ever");
    put(I, ini(0, 0, 0) + "AUTORUNSLOT1 = 1\r\n"); is(startMenuMissing(), "the game card first, none is in: said"); REG_SCFG_MC = 0x18; is(!startMenuMissing(), "the game card first, one is in: as ever");
    put(I, ini(0, 0, 0)); is(startMenuMissing(), "a game card is in, but it is not first: said"); REG_SCFG_MC = 0x11;
    put(I, ini(0, 0, 0)); held = 2; is(!startMenuMissing(), "B held, the last game: as ever"); held = 4; is(!startMenuMissing(), "SELECT held, the settings: as ever"); held = 1; is(startMenuMissing(), "A held: said"); held = 0;
    remove(I); is(startMenuMissing(), "no settings either, a copy that broke off: said");
    put(I, ini(0, 0, 0)); const std::string m = menu(0x9000);
    put(MENU, m); is(startMenuMissing() == MENU_THERE, "the file is there, whole: as ever");
    int wrong = 0; for (size_t n : {size_t(0), size_t(1), size_t(0x1FF), size_t(0x200), size_t(0x201), m.size() / 2, m.size() - 1}) { put(MENU, m.substr(0, n)); wrong += startMenuMissing() != MENU_CUT; }
    is(!wrong, "cut short, seven lengths from nothing to one byte less: said, as damaged");
    held = 4; is(!startMenuMissing(), "cut short, SELECT held, the settings: as ever"); held = 0; put(I, ini(3, 0, 0)); is(!startMenuMissing(), "cut short, a look with a file of its own: as ever"); put(I, ini(0, 0, 0));
    deaf = true; is(!startMenuMissing(), "cut short, the card gives no answer: as ever"); deaf = false;
    std::string other = m.substr(0, 0x4000); other[0x20] ^= 1; put(MENU, other); is(!startMenuMissing(), "a header that is not right itself says nothing: as ever");
    std::string ds = m; ds[0x12] = 0; for (int i = 0x1C0; i < 0x1E0; i++) ds[i] = (char)0xFF; seal(ds); put(MENU, ds); is(!startMenuMissing(), "a DS program has no DSi parts: they are not asked");
    for (int i = 1; i < argc; i++) { FILE *f = fopen(argv[i], "rb"); std::string d; char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f))) d.append(b, n); fclose(f);
        put(MENU, d); const bool a = startMenuMissing() == MENU_THERE; put(MENU, d.substr(0, d.size() * 9 / 10)); is(a && startMenuMissing() == MENU_CUT, argv[i]); }
    return bad != 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    d = Path(d); (d / 'a.cpp').write_text(SRC); (d / 'sd:/_nds/TWiLightMenu').mkdir(parents=True)
    subprocess.run(['c++', '-std=c++17', '-w', '-I', str(R / 'romsel_dsimenutheme/arm9/include'), '-o', str(d / 'a'), str(d / 'a.cpp')], check=True)
    r = subprocess.run([str(d / 'a')] + [str(Path(x).resolve()) for x in sys.argv[1:]], cwd=d); bad = r.returncode
ok = m.index('startDirect();\t//') < m.index('menuMissing = startMenuMissing();\t') < m.index('menuMissing ? 1 : runNdsFile(') < m.index('} else if (menuMissing) {')
print(('PASS' if ok else 'FAIL') + ': wiring: asked after startDirect(), nothing is opened, the page is shown'); bad |= not ok
print('RESULT:', 'FAIL' if bad else 'PASS'); sys.exit(1 if bad else 0)
