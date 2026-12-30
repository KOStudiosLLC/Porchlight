#!/usr/bin/env python3
"""navGameIdentity.cpp itself, over files that change under it: an original is judged once and not again each time the selection comes back, and every answer
is the one a fresh judgement gives. Two controls that forget what the judgement hangs on, and one that remembers nothing, must fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
R = Path(__file__).resolve().parents[2]; A = R / 'romsel_dsimenutheme/arm9'; TEXT = (A / 'source/navGameIdentity.cpp').read_text()
STUB = {'nds/ndstypes.h': '#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;', 'common/inifile.h': '''#pragma once
#include <string>
extern int judged; extern std::string recordTitle(const std::string &);
struct CIniFile { std::string p; CIniFile(const std::string &q) : p(q) { ++judged; } std::string GetString(const char *, const char *, const char *) { return recordTitle(p); } };''',
 'common/systemdetails.h': '#pragma once\nstruct Sys { bool isRunFromSD() { return true; } }; inline Sys &sys() { static Sys s; return s; }',
 'common/twlmenusettings.h': '#pragma once\nstruct Ms { bool secondaryDevice = false; }; inline Ms &ms() { static Ms m; return m; }',
 'navTrace.h': '#pragma once\n#include <cstdint>\ninline uint32_t navTicks() { return 0; } inline uint32_t navTicksToUs(uint32_t t) { return t; }', 'navKeptNames.h': '#pragma once\nnamespace NavKeptNames { inline bool readDetails() { return false; } int says(const char *); }',
 'gamePreview.h': '#pragma once\ninline char gamePreviewBucket(const char *k) { return *k; }', 'iconTitle.h': '#pragma once\n#include <string>\nstd::string navFileOpsTitle(int);',
 'ndsheaderbanner.h': '#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;\nextern char gameTid[40][5]; extern u16 headerCRC[40]; extern int bnrRomType[40]; extern bool isHomebrew[40];'}
TEST = r'''
#include "ndsheaderbanner.h"
#include "navGameKey.h"
#include "iconTitle.h"
#include "navFacts.h"
#include "navArtwork.h"
#include "navKeptNames.h"
#include "ownBox.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
char gameTid[40][5]; u16 headerCRC[40]; int bnrRomType[40]; bool isHomebrew[40]; int judged; std::string title[40], file[40];
std::string recordTitle(const std::string &p) { return p.find("AMCE") != p.npos ? "Mario Kart DS" : p.find("ASPE") != p.npos ? "Super Princess Peach" : ""; }
std::string navFileOpsTitle(int i) { return title[i]; }
std::string navSlotFile(int i) { return file[i]; }
std::string navSlotPath(int i) { return "sd:/none/" + file[i]; }
unsigned page = 1; unsigned navPageNow() { return page; } bool navRowMoves() { return false; } bool navSlotReady[40];
int looked; extern "C" int covers(const char *p) { ++looked; return strstr(p, "with") ? 0 : -1; }
std::string navSlotBeside(int i, uint8_t) { return "sd:/none/" + std::string(i % 3 ? "without " : "box ") + std::to_string(i) + ".png"; }
// Two versions of a box, and what the card is known not to have: other checks' matter (nav_own_box_test, kept_names_test).
bool NavArtwork::original(const char *, u16) { return false; }
bool OwnBox::twice(const std::string &) { return false; }
int NavKeptNames::says(const char *) { return -1; }
extern void freshStart(); extern void slotsForgotten();
int main() {
    std::mt19937 r(7); const char *ids[] = {"AMCE", "ASPE", "AB3J"}, *names[] = {"Mario Kart DS", "Super Princess Peach", "Mario Kart Hacked Deluxe Wonder", "Zebra Quest"}; long n = 0, wrong = 0;
    const auto fill = [&](int i) { strcpy(gameTid[i], ids[r() % 3]); headerCRC[i] = 100 + r() % 3; title[i] = names[r() % 4]; file[i] = r() % 9 ? std::string(names[r() % 4]) + (r() % 2 ? " (Hack by Someone Else)" : "") + ".nds" : ""; isHomebrew[i] = r() % 8 == 0; };
    for (int i = 0; i < 40; ++i) { gameTid[i][0] = 0; bnrRomType[i] = 0; navSlotReady[i] = true; }
    for (int i = 0; i < 6; ++i) fill(i);
    // What was found before stays on the list of copies in both; so each step asks the module as it stands and then a fresh one.
    for (int k = 0; k < 60000; ++k) {
        if (r() % 5 == 0) fill(r() % 6);
        const int s = r() % 6; freshStart(); if (file[s].empty()) continue;
        extern int answer(int, bool); const int kept = answer(s, false), fresh = answer(s, true); ++n; wrong += kept != fresh;
    }
    for (int i = 0; i < 6; ++i) { strcpy(gameTid[i], i ? "ASPE" : "AMCE"); headerCRC[i] = 500 + i; isHomebrew[i] = false; title[i] = recordTitle(gameTid[i]); file[i] = title[i] + ".nds"; }
    headerCRC[1] = headerCRC[2] = headerCRC[3] = headerCRC[4] = headerCRC[5] = 501;
    judged = 0; for (int k = 0; k < 100; ++k) { slotsForgotten(); navGameKey(k % 2, Kept::Text); }
    printf("%ld answers, %ld other than a fresh one; to and fro a hundred times: %d judgements\n", n, wrong, judged);
    extern bool beside(int); looked = 0; int off = 0; for (int k = 0; k < 100; ++k) off += beside(k % 7) != (k % 7 % 3 != 0); const int first = looked; ++page; beside(0); const int again = looked - first;
    printf("seven covers a hundred times: %d looked for, %d wrong; on another page again: %d\n", first, off, again);
    return wrong || judged > 2 || first > 7 || off || again != 1;
}'''
# beside the module's own code, so that its unnamed parts can be reached: a fresh list each step, and the answer with and without what is remembered
HOOK = r'''
void freshStart() { list = List{}; listRead = true; navGameForget(); }
void slotsForgotten() { navGameForget(); for (Said &s : said) s.set = false; }   // as after a tile has come in, with other games asked about since
bool beside(int slot) { return coverIsBeside(navSlotBeside(slot, 0)); }
int answer(int slot, bool fresh) {
    u32 was[16]; memcpy(was, owns, sizeof(was)); const unsigned next = ownNext; if (fresh) memset(owns, 0, sizeof(owns));
    list = List{}; navGameForget(); know(slot); const int a = (int)last->is; navGameForget();
    if (fresh) { memcpy(owns, was, sizeof(was)); ownNext = next; }
    return a;
}'''
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    for p, s in STUB.items(): (t / p).parent.mkdir(exist_ok=True); (t / p).write_text(s)
    (t / 'navGameKey.h').write_text('#pragma once\n#include <cstdint>\n' + (A / 'source/navGameKey.h').read_text().replace('#pragma once', '')); (t / 'test.cpp').write_text(TEST)
    for name, old, new in (('real', '', ''), ('title forgotten', ' add(title.data(), title.size());', ''), ('the other files forgotten', 'add(file.data(), file.size());', ''), ('page forgotten', 'if (page != navPageNow())', 'if (false)'), ('one path only', 'nextOne++ % 16', '0'), ('there taken for not', 'there ? mark : mark & ~1u', 'mark & ~1u'), ('nothing remembered', 'if (o == mark)', 'if (o == mark && false)')):
        s = TEXT
        if old: assert s.count(old) == 1, (name, s.count(old)); s = s.replace(old, new)
        if name == 'the other files forgotten': s = s.replace('add(&i, sizeof(i)); add(&headerCRC[i], sizeof(headerCRC[i])); ', '')
        (t / 'module.cpp').write_text('extern "C" int covers(const char *);\n' + s.replace('access(path.c_str(), F_OK) == 0;\n\tbesides', 'covers(path.c_str()) == 0;\n\tbesides') + HOOK)
        subprocess.run(['c++', '-std=gnu++17', '-O1', '-g', '-fsanitize=address,undefined', '-w', '-I%s' % t, '-I%s' % (A / 'include'), '-I%s' % (A / 'source'), str(t / 'module.cpp'), str(t / 'test.cpp'), '-o', str(t / 'a')], check=True)
        r = subprocess.run([str(t / 'a')], capture_output=True, text=True); print('%-26s %s%s' % (name, r.stdout.strip(), r.stderr[-300:]))
        assert (r.returncode == 0) == (name == 'real'), name
print('nav_known_original_test: PASS')
