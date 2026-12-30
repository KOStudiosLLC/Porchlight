#!/usr/bin/env python3
"""A folder that stands in the selected one shows what its own tile will.

25 Dec 2026, on the console: "cards that have blank cards, white cards with like a strip thing". The selected folder held
folders only, and those never got a picture, though their tiles have one.

The real navFolderPreview.cpp, navFolderContents.cpp and its coordinator, built under ASan/UBSan and driven as the menu's loop
does, against a card's tree with installed programs four folders deep:

  the games' pictures and the count are handed over first, one after the other as they are read; each folder's picture follows, one at a time, nothing else changed
  what is known already is there in the first hand-over, without the card
  a folder whose programs have no picture stays plain, and the reading ends
  the tile of such a folder then comes out of the cache, and a page of forty tiles loses none of its own answers to them
  another selection, or another page, in the middle of it: nothing late arrives, and the page's own tiles are read
  onlyFolders: said from the row's list alone
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme/arm9/source"
PROGRAM = r'''
#include "navFolderPreview.h"
#include "navFolderContents.h"
#include "navFolderContentsCoordinator.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
std::string formatString(const char *fmt, ...) { char b[512]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a); return b; }
static int failures = 0;
static void check(bool ok, const std::string &what) { std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str()); failures += !ok; }
static std::string root;
static void dir(const std::string &p) { std::filesystem::create_directories(root + "/" + p); }
static void file(const std::string &p, const std::vector<uint8_t> &b) { FILE *f = std::fopen((root + "/" + p).c_str(), "wb"); if (!f) { check(false, "write " + p); return; } std::fwrite(b.data(), 1, b.size(), f); std::fclose(f); }
static void app(const std::string &p, uint8_t id) { std::vector<uint8_t> r(0x4240, 0); r[0x69] = 0x40; r[0x4000] = 1; std::memset(&r[0x4020], id, 512); file(p, r); }
static const std::vector<std::string_view> ext = {".nds", ".app", ".gba"};
static NavFolderPreview::Policy policy() { NavFolderPreview::Policy p; p.extensions = ext.data(); p.extensionCount = int(ext.size()); return p; }
static int fxAttr(const char *) { return 0x20; }
static bool ordered = true; static int asks = 0;
static int order(const char *path, NavFolderContents::Named *out, int most, bool *only) {   // the row's list: by name, folders first
    if (!ordered) return -2;
    std::vector<std::pair<bool, std::string>> v; for (auto &e : std::filesystem::directory_iterator(path)) v.push_back({!e.is_directory(), e.path().filename().string()});
    std::sort(v.begin(), v.end()); *only = !v.empty(); int n = 0;
    for (auto &e : v) { *only &= !e.first; if (n < most) { std::snprintf(out[n].name, sizeof out[n].name, "%s", e.second.c_str()); out[n].isDir = !e.first; out[n].time = 1000; ++n; } }
    return n;
}
static int cardReads = 0; static bool asked = false;
static int standing(const char *folder, const NavFolderContents::Named &which, NavFolderContents::Child &c, bool read) {   // fileBrowse.cpp's, without a folder's own picture
    asked = true; ++asks; const uint8_t *icon; int sys;
    const int got = NavFolderPreview::beside((std::string(folder) + "/" + which.name).c_str(), which.time, which.size, policy(), &icon, &sys);
    if (got < 0 && read) cardReads += NavFolderPreview::besideStep();
    if (got <= 0) return got;
    if (sys) { std::memset(c.icon, 200 + sys, sizeof c.icon); return 1; }
    std::memcpy(c.icon, icon, sizeof c.icon); std::memcpy(c.palette, icon + 512, sizeof c.palette); return 1;
}
struct Got { uint32_t id; NavFolderContents::Sample s; }; static std::vector<Got> got;
static void publish(int, uint32_t id, uint32_t, const NavFolderContents::Sample &s) { got.push_back({id, s}); }
static void select(uint32_t id, const std::string &p) { NavFolderContentsCoordinator::announce(true, 0, id, id, (root + "/" + p).c_str(), nullptr, false, true, ext); }
static void pass() { asked = false; NavFolderContentsCoordinator::service(true, publish); if (!asked) NavFolderPreview::besideDrop(); }
static int run(int n) { const size_t was = got.size(); size_t last = was; int at = 0; for (int i = 1; i <= n; ++i) { pass(); if (got.size() != last) { last = got.size(); at = i; } } return at; }
static std::string icons(const NavFolderContents::Sample &s) { std::string r; for (int i = 0; i < s.count; ++i) r += (i ? " " : "") + (s.children[i].hasIcon ? std::to_string(s.children[i].icon[0]) : std::string("-")); return r; }
int main() {
    char t[] = "/tmp/folder-standing-XXXXXX"; if (!mkdtemp(t)) return 1; root = t; static std::string mine = t; atexit([] { std::error_code e; std::filesystem::remove_all(mine, e); });
    NavFolderPreview::Source s; s.attributes = fxAttr; NavFolderPreview::setSource(s); NavFolderContents::setAttributeReader(fxAttr);
    NavFolderContents::setOrderReader(order); NavFolderContents::setFolderReader(standing);
    for (const char *p : {"title/a/A2DE/content", "title/a/A5FE/content", "title/b/HNDA/content", "title/c/HNCA/content", "title/d/HNBE/content", "mixed/sub", "empty", "gba/x"}) dir(p);
    app("title/a/A2DE/content/00000000.app", 11); app("title/a/A5FE/content/00000000.app", 12); app("title/b/HNDA/content/00000001.app", 13); app("title/d/HNBE/content/00000003.app", 14);
    file("title/c/HNCA/content/00000002.app", std::vector<uint8_t>(0x1000, 0)); app("mixed/sub/x.nds", 21); app("mixed/y.nds", 22); file("gba/x/z.gba", {1});

    select(1, "title"); run(400);
    check(got.size() >= 2 && icons(got.front().s) == "- - -" && got.front().s.count == 3, "first the three folders themselves: " + (got.empty() ? "" : icons(got.front().s)));
    check(got.size() == 3 && icons(got[1].s) == "11 - -", "then one picture after the other, " + std::to_string(got.size()) + " hand-overs");
    check(!got.empty() && icons(got.back().s) == "11 13 -", "as their tiles: " + (got.empty() ? "" : icons(got.back().s)));
    check(!got.empty() && got.back().s.onlyFolders, "it holds folders only");
    const int reads = cardReads; run(100); check(cardReads == reads, "and the card is left alone, " + std::to_string(reads) + " steps read it");

    got.clear(); select(2, "mixed"); run(200);
    check(got.size() >= 2 && !got.front().s.ready && got.front().s.given == 1 && got.front().s.count == 2, "the folder in front need not wait for the game behind it");
    while (!got.empty() && !got.front().s.ready) { check(got.front().s.given < got.front().s.count, "not all of them yet"); got.erase(got.begin()); }
    check(!got.empty() && icons(got.front().s) == "- 22" && icons(got.back().s) == "21 22" && !got.back().s.onlyFolders, "a game and a folder: " + (got.empty() ? "" : icons(got.front().s) + " then " + icons(got.back().s)));
    got.clear(); select(3, "gba"); run(200); check(!got.empty() && icons(got.back().s) == "201", "a per-system picture");
    got.clear(); select(4, "empty"); run(200); check(got.size() == 1 && got[0].s.empty && !got[0].s.onlyFolders, "an empty folder");

    got.clear(); cardReads = 0; select(5, "title"); run(200);
    check(!got.empty() && icons(got.front().s) == "11 13 -" && !cardReads, "back on it: whole in the first hand-over, nothing read");
    const uint8_t *icon = nullptr;
    check(NavFolderPreview::queue(0, (root + "/title/a").c_str(), 1000, 0, policy(), &icon) && icon && icon[0] == 11, "and its tile in there comes out of the cache");

    // a page of forty tiles keeps its answers
    for (int i = 0; i < 45; ++i) { const std::string n = "page/" + std::to_string(100 + i); dir(n); app(n + "/g.nds", uint8_t(50 + i)); }
    NavFolderPreview::forgetCache(); NavFolderPreview::resetPage();
    for (int i = 0; i < 40; ++i) NavFolderPreview::queue(i, (root + "/page/" + std::to_string(100 + i)).c_str(), 1000, 0, policy(), &icon);
    for (int i = 0; i < 4000 && NavFolderPreview::pendingInRange(0, 40); ++i) NavFolderPreview::service(true, 0);
    got.clear(); select(6, "title"); run(400); check(!got.empty() && icons(got.back().s) == "11 13 -", "with the cache full of tiles they are read all the same");
    NavFolderPreview::resetPage(); int kept = 0; for (int i = 0; i < 40; ++i) kept += NavFolderPreview::queue(i, (root + "/page/" + std::to_string(100 + i)).c_str(), 1000, 0, policy(), &icon);
    check(kept == 40, "the page has all of its own: " + std::to_string(kept));

    // left at every point of the reading: nothing late, and the page's own tiles are read
    bool late = false, tiles = true;
    for (int stop = 1; stop < 60; ++stop) {
        NavFolderPreview::forgetCache(); NavFolderPreview::resetPage(); got.clear(); select(100 + stop, "title"); run(stop);
        got.clear(); if (stop % 2) select(200 + stop, "mixed"); else NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, ext);
        NavFolderPreview::resetPage(); NavFolderPreview::queue(0, (root + "/title/a").c_str(), 1000, 0, policy(), &icon); bool there = NavFolderPreview::known(0);
        for (int i = 0; i < 300; ++i) { pass(); there |= NavFolderPreview::service(true, 0).slot == 0; }
        for (const Got &g : got) late |= g.id != uint32_t(200 + stop); tiles &= there && NavFolderPreview::hasIcon(0); if (stop % 2) tiles &= !got.empty() && icons(got.back().s) == "21 22";
    }
    check(!late, "left in the middle: nothing late arrives"); check(tiles, "and both the tile and the next folder get theirs");

    // a folder that is gone when it is asked for, and a list the row does not know
    ordered = false; NavFolderPreview::forgetCache(); got.clear(); select(7, "title"); run(400);
    check(!got.empty() && got.back().s.count == 3 && got.back().s.pictures >= 1 && !got.back().s.onlyFolders, "without the row's list: " + (got.empty() ? "" : icons(got.back().s)));
    ordered = true; NavFolderPreview::forgetCache(); got.clear(); select(8, "title"); run(2); std::filesystem::remove_all(root + "/title/a"); run(400);
    check(!got.empty() && icons(got.back().s) == "- 13 -", "a folder gone in between stays plain, the next is read: " + (got.empty() ? "" : icons(got.back().s)));
    std::printf("%s\n", failures ? "FAIL" : "PASS"); return failures != 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td); (td / "t.cpp").write_text("#include <algorithm>\n" + PROGRAM)
    inc = ["-I", str(ROOT / "tools/host-tests/shim"), "-I", str(SRC), "-I", str(ROOT / "romsel_dsimenutheme/arm9/include"), "-I", str(ROOT / "universal/include")]
    cc = subprocess.run(["c++", "-std=gnu++20", "-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-w", *inc, str(td / "t.cpp"), *[str(SRC / f) for f in ("navFolderPreview.cpp", "navFolderContents.cpp", "navFolderContentsCoordinator.cpp")],
                         str(ROOT / "universal/source/common/inifile.cpp"), "-o", str(td / "t")], capture_output=True, text=True)
    if cc.returncode: sys.exit("FAIL: the test did not build\n" + cc.stderr[-3000:])
    sys.exit(subprocess.run([str(td / "t")]).returncode)
