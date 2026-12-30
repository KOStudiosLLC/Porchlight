#!/usr/bin/env python3
"""A folder with no games of its own shows its first sub-folder's picture.

The owner, 2026-09-23 (DECISIONS: "Folder tile for a folder with no games of its
own"): his card's roms holds only dsi, gba and nds, and its tile showed a stack
of blank cards. It must show the first sub-folder's own picture instead - that
sub-folder's first game icon on the card stack.

This builds the REAL navFolderPreview.cpp (with the row's navListing.h rules and
the product's CIniFile) for the host under ASan/UBSan, against a real directory
tree, and checks:

  picture   roms -> nds with games: nds's first game; an empty first sub-folder
            falls through to the next; a sub-folder with no games is looked into
            the same way (depth first) before the next one; three levels down is
            found, four is not; a folder's own game always wins and nothing
            below it is read
  like the row  (lead, 2026-09-24) the picture is what the row draws for that
            game: a GBA (GB, NES, ...) file gives the row's own per-system icon
            (roms -> dsi empty -> gba: the GBA icon); a game the row shows with
            no picture of its own (a DS ROM without a readable banner, the
            row's "?"; an .argv) is skipped - the next game, then the next
            folder; at most MaxBannerReads DS ROMs are opened; the per-system
            table is the row's own (checked against the row's old chain)
  order     the walk takes the sub-folders in the row's own order (a hand-made
            order puts "b" first: b's game); a hidden sub-folder is skipped
  cards     the cards count the folder's OWN items, sub-folders included, and lie only
            under a picture: without one the tile is the plain folder, never blank cards
  cost      no card access at page fill; each idle step reads at most
            EntriesPerTick entries, opens at most one folder or one file; at
            most MaxProbeFolders sub-folders per tile (a wide folder of empty
            sub-folders gives up: the plain tile); the answer is cached and the next
            page fill answers from memory, picture included
  true      the cached answer is dropped when a folder the walk read changes:
            the lending folder's first game, an empty first sub-folder gaining a
            game, the order of sub-folders in a folder it walked through, a
            forget() of any of them; and kept when nothing it read changed or an
            unrelated folder is listed

Negative controls (run every time, each must fail): no descent, the walk in
reverse order, no sub-folder budget, stopping at the first non-DS game (a06a33c06),
no skipping a DS ROM without a banner, reconcile() blind to walked folders, to
sub-folder order, and to game order.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, shutil, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"

PROGRAM = r"""
#include "navFolderPreview.h"
#include "navFolderCardsArt.h"
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>

#include <cstdarg>
// inifile.cpp's SetInt() formats through stringtool.cpp's formatString(); the
// host needs only the one function (as folder_tile_preview_test.cpp does).
std::string formatString(const char *fmt, ...) {
    char buf[512]; va_list ap; va_start(ap, fmt); std::vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap); return buf;
}
static int failures = 0;
static void check(bool ok, const std::string &what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}
static std::string g_root;
static std::set<std::string> g_hidden;
static std::map<std::string, std::vector<std::string>> g_order;   // folder -> hand-made order
static int attrCalls = 0;
static int fxAttributes(const char *path) { ++attrCalls; return g_hidden.count(path) ? NavListing::AttrHidden : 0x20; }
static bool fxSavedOrder(const char *folder, std::vector<std::string> &names) {
    auto it = g_order.find(folder);
    if (it == g_order.end()) return false;
    names = it->second; return true;
}
static bool fxDirInfo(const char *, int *, std::string *) { return false; }
static void mkdirp(const std::string &p) { ::mkdir((g_root + "/" + p).c_str(), 0777); }
static void writeFile(const std::string &p, const std::vector<uint8_t> &b) {
    FILE *f = std::fopen((g_root + "/" + p).c_str(), "wb");
    if (!f) { std::printf("FAIL: cannot write %s\n", p.c_str()); ++failures; return; }
    if (!b.empty()) std::fwrite(b.data(), 1, b.size(), f);
    std::fclose(f);
}
// A minimal .nds whose icon's first byte is `id` (so a tile names its source).
static void rom(const std::string &p, uint8_t id) {
    const uint32_t off = 0x4000;
    std::vector<uint8_t> r(off + 0x240, 0);
    r[0x68] = off & 0xFF; r[0x69] = (off >> 8) & 0xFF; r[off] = 1;
    for (int i = 0; i < 512; ++i) r[off + 0x20 + i] = (uint8_t)(i ? id + (i & 15) : id);
    writeFile(p, r);
}
static const std::string_view kExt[] = {".nds", ".dsi", ".gba", ".argv", ".nes"};
static NavFolderPreview::Policy policy(bool libraryView = false) {
    NavFolderPreview::Policy p;
    p.sortMethod = NavListing::SortAlphabetical; p.showHidden = false; p.showDirectories = true;
    p.libraryView = libraryView; p.extensions = kExt; p.extensionCount = 5;
    return p;
}
struct Answer { bool known = false; int items = 0, cards = 0, icon = -1, steps = 0; bool atFill = false; };
static Answer tile(const std::string &folder, bool libraryView = false, uint32_t stamp = 1000) {
    NavFolderPreview::resetPage();
    const uint8_t *icon = nullptr;
    Answer a;
    a.atFill = NavFolderPreview::queue(0, (g_root + "/" + folder).c_str(), stamp, 0, policy(libraryView), &icon);
    if (!a.atFill) {
        const uint32_t ab = NavFolderPreview::stats().abandoned;
        for (int i = 0; i < 5000; ++i) {
            const NavFolderPreview::Result r = NavFolderPreview::service(true, 0);
            ++a.steps;
            if (r.changed && r.slot == 0) { icon = r.icon; break; }
            if (NavFolderPreview::stats().abandoned != ab) break;
        }
    }
    a.known = NavFolderPreview::known(0);
    a.items = NavFolderPreview::itemCount(0);
    a.cards = NavFolderPreview::cardsBehind(0);
    a.icon = !a.known || !NavFolderPreview::hasIcon(0) ? -1
           : NavFolderPreview::systemIcon(0) ? 1000 + NavFolderPreview::systemIcon(0)   // the row's per-system icon
           : icon ? icon[0] : -1;
    return a;
}
static std::string show(const Answer &a) {
    char b[96]; std::snprintf(b, sizeof b, "known %d items %d cards %d icon %d", a.known, a.items, a.cards, a.icon); return b;
}
static uint64_t trailOf(std::vector<std::string> dirs) {
    std::vector<NavListing::Entry> row;
    for (auto &d : dirs) { NavListing::Entry e; e.name = d; e.isDirectory = true; row.push_back(e); }
    return NavFolderPreview::folderTrail(row);
}

int main() {
    char tmpl[] = "/tmp/folder-subart-XXXXXX";
    if (!mkdtemp(tmpl)) return 1;
    static std::string mine; mine = tmpl; atexit([] { std::error_code e; std::filesystem::remove_all(mine, e); });
    g_root = tmpl;
    NavFolderPreview::Source s;
    s.attributes = fxAttributes; s.savedOrder = fxSavedOrder; s.dirInfo = fxDirInfo;
    NavFolderPreview::setSource(s);

    // The owner's shape: roms holds only dsi (empty), gba (not DS ROMs), nds (category folders).
    mkdirp("roms"); mkdirp("roms/dsi"); mkdirp("roms/gba"); mkdirp("roms/nds");
    writeFile("roms/gba/Dummy A.gba", {1}); writeFile("roms/gba/Dummy B.gba", {1});
    mkdirp("roms/nds/Arcade"); rom("roms/nds/Arcade/Beta.nds", 22); rom("roms/nds/Arcade/Gamma.nds", 23);
    // roms -> nds with games first
    mkdirp("NdsFirst"); mkdirp("NdsFirst/nds"); rom("NdsFirst/nds/alpha.nds", 31); mkdirp("NdsFirst/snes");
    // first sub-folder empty: falls through to the next
    mkdirp("EmptyFirst"); mkdirp("EmptyFirst/a empty"); mkdirp("EmptyFirst/b games"); rom("EmptyFirst/b games/g.nds", 41);
    mkdirp("EmptyFirst/c games"); rom("EmptyFirst/c games/h.nds", 42);
    // depth first: a's own sub-folder before b
    mkdirp("DepthFirst"); mkdirp("DepthFirst/a"); mkdirp("DepthFirst/a/inner"); rom("DepthFirst/a/inner/x.nds", 43);
    mkdirp("DepthFirst/b"); rom("DepthFirst/b/y.nds", 44);
    // three levels down is found, four is not
    mkdirp("Deep3"); mkdirp("Deep3/L1"); mkdirp("Deep3/L1/L2"); mkdirp("Deep3/L1/L2/L3"); rom("Deep3/L1/L2/L3/g.nds", 51);
    mkdirp("Deep4"); mkdirp("Deep4/L1"); mkdirp("Deep4/L1/L2"); mkdirp("Deep4/L1/L2/L3"); mkdirp("Deep4/L1/L2/L3/L4");
    rom("Deep4/L1/L2/L3/L4/g.nds", 52);
    // wide: ten empty sub-folders, then one with a game
    mkdirp("Wide");
    for (int i = 0; i < 10; ++i) mkdirp("Wide/e" + std::to_string(i));
    mkdirp("Wide/z games"); rom("Wide/z games/g.nds", 53);
    // the first folder with a game decides, even when that game gives no picture
    mkdirp("GbaFirst"); mkdirp("GbaFirst/a gba"); writeFile("GbaFirst/a gba/x.gba", {1}); mkdirp("GbaFirst/b nds"); rom("GbaFirst/b nds/y.nds", 61);
    // a folder's own game always wins
    mkdirp("OwnGame"); mkdirp("OwnGame/sub"); rom("OwnGame/sub/z.nds", 71); rom("OwnGame/own.nds", 72);
    // hand-made order: b first
    mkdirp("Ordered"); mkdirp("Ordered/a"); rom("Ordered/a/a.nds", 81); mkdirp("Ordered/b"); rom("Ordered/b/b.nds", 82);
    g_order[g_root + "/Ordered"] = {"b", "a"};
    // a hidden first sub-folder is skipped
    mkdirp("Hidden"); mkdirp("Hidden/a hidden"); rom("Hidden/a hidden/h.nds", 91); mkdirp("Hidden/b"); rom("Hidden/b/v.nds", 92);
    g_hidden.insert(g_root + "/Hidden/a hidden");
    // nothing anywhere below
    mkdirp("NoneBelow"); mkdirp("NoneBelow/a"); mkdirp("NoneBelow/b"); mkdirp("NoneBelow/b/c");
    // games the row shows without a picture of their own are skipped
    const std::vector<uint8_t> noBanner(0x1000, 0);
    mkdirp("SkipBanner"); writeFile("SkipBanner/a broken.nds", noBanner); rom("SkipBanner/b good.nds", 93); rom("SkipBanner/c.nds", 98); rom("SkipBanner/d.nds", 99);
    mkdirp("AllBroken"); writeFile("AllBroken/a.nds", noBanner); mkdirp("AllBroken/sub"); rom("AllBroken/sub/s.nds", 94);
    mkdirp("ArgvFirst"); writeFile("ArgvFirst/a.argv", {'x'}); rom("ArgvFirst/b.nds", 95);
    mkdirp("NesFirst"); writeFile("NesFirst/a.nes", {1}); rom("NesFirst/b.nds", 96);
    mkdirp("Budget");
    for (int i = 0; i < 5; ++i) writeFile("Budget/0" + std::to_string(i) + ".nds", noBanner);
    rom("Budget/9 good.nds", 97);

    std::printf("-- picture, order, cards --\n");
    struct Case { const char *folder; int icon, items; bool library; const char *what; };
    const Case cases[] = {
        {"roms", 1001, 3, false, "roms (dsi empty, then gba): the row's own GBA icon"},
        {"roms/nds", 22, 1, false, "roms/nds: Arcade's first game, one item so no cards"},
        {"NdsFirst", 31, 2, false, "roms -> nds with games first: nds's first game, one card for two sub-folders"},
        {"EmptyFirst", 41, 3, false, "first sub-folder empty: falls through to the next one's first game"},
        {"DepthFirst", 43, 2, false, "a sub-folder with no games is looked into before the next sub-folder"},
        {"Deep3", 51, 1, false, "three levels down: found"},
        {"Deep4", -1, 1, false, "four levels down: beyond the limit - the plain tile"},
        {"Wide", -1, 11, false, "ten empty sub-folders first: the budget runs out - the plain tile"},
        {"GbaFirst", 1001, 2, false, "a gba-only first sub-folder lends the row's GBA icon"},
        {"SkipBanner", 93, 4, false, "a DS ROM without a banner (the row's \"?\") is skipped: the next game"},
        {"AllBroken", 94, 2, false, "no game with a picture of its own: its sub-folder's"},
        {"ArgvFirst", 95, 2, false, "an .argv is skipped: the next game"},
        {"NesFirst", 1004, 2, false, "a NES ROM first: the row's NES icon, not the DS game after it"},
        {"Budget", -1, 6, false, "five DS ROMs without banners: MaxBannerReads opened, then the plain tile"},
        {"OwnGame", 72, 2, false, "a folder's own game wins"},
        {"Ordered", 82, 2, true, "the row's hand-made order puts b first: b's game"},
        {"Hidden", 92, 1, false, "a hidden sub-folder is not walked (nor counted)"},
        {"NoneBelow", -1, 2, false, "nothing below: the plain tile, no blank cards"},
    };
    for (const Case &c : cases) {
        NavFolderPreview::forgetCache();
        const Answer a = tile(c.folder, c.library);
        check(a.known && a.icon == c.icon && a.items == c.items && a.cards == (c.icon == -1 ? 0 : nav_cards_behind(c.items)),
              std::string(c.what) + " [" + show(a) + "]");
    }

    std::printf("-- the row's per-system icon table --\n");
    {
        // fileBrowse.cpp's own chain before it moved to navListing.h (36d7d5eb2), written out again here.
        const std::pair<const char *, int> chain[] = {
            {"a.nds", 0}, {"a.dsi", 0}, {"a.ids", 0}, {"a.srl", 0}, {"a.app", 0}, {"a.argv", 0}, {"a.xex", 10}, {"a.atr", 10},
            {"a.a26", 10}, {"a.a52", 10}, {"a.a78", 10}, {"a.msx", 21}, {"a.col", 13}, {"a.m5", 14}, {"a.int", 12}, {"a.plg", 9},
            {"a.avi", 19}, {"a.rvid", 19}, {"a.fv", 19}, {"a.gif", 20}, {"a.bmp", 20}, {"a.png", 20}, {"a.agb", 1}, {"a.gba", 1},
            {"a.mb", 1}, {"a.gb", 2}, {"a.sgb", 2}, {"a.gbc", 3}, {"a.nes", 4}, {"a.fds", 4}, {"a.sg", 15}, {"a.sc", 15},
            {"a.sms", 5}, {"a.gg", 6}, {"a.gen", 7}, {"a.md", 7}, {"a.smc", 8}, {"a.sfc", 8}, {"a.pce", 11}, {"a.ws", 16},
            {"a.wsc", 16}, {"a.ngp", 17}, {"a.ngc", 17}, {"a.dsk", 18}, {"a.min", 22}, {"a.ntrb", 23}, {"a.xyz", 9},
            {"A.GBA", 1}, {"x.Nds", 0}, {".gba", 9}};
        int bad = 0;
        for (const auto &c : chain) if (NavListing::rowIconType(c.first) != c.second) { std::printf("  %s -> %d\n", c.first, NavListing::rowIconType(c.first)); ++bad; }
        check(bad == 0, "rowIconType() is the row's old chain, entry for entry");
    }

    std::printf("-- cost --\n");
    {
        NavFolderPreview::forgetCache(); NavFolderPreview::resetPage(); NavFolderPreview::resetStats(); attrCalls = 0;
        const uint8_t *icon = nullptr;
        const bool atFill = NavFolderPreview::queue(0, (g_root + "/EmptyFirst").c_str(), 1000, 0, policy(), &icon);
        const NavFolderPreview::Stats &st = NavFolderPreview::stats();
        check(!atFill && !icon && st.readdirCalls == 0 && st.filesOpened == 0 && st.probes == 0 && attrCalls == 0,
              "page fill: nothing read");
        int worstReaddir = 0, worstOpens = 0, worstProbes = 0, steps = 0; uint32_t lr = 0, lo = 0, lp = 0;
        NavFolderPreview::Result r;
        for (; steps < 2000; ++steps) {
            r = NavFolderPreview::service(true, 0);
            worstReaddir = std::max(worstReaddir, (int)(st.readdirCalls - lr)); lr = st.readdirCalls;
            worstOpens = std::max(worstOpens, (int)(st.filesOpened - lo)); lo = st.filesOpened;
            worstProbes = std::max(worstProbes, (int)(st.probes - lp)); lp = st.probes;
            if (r.changed) break;
        }
        check(r.changed && r.icon && r.icon[0] == 41, "the walk converges on idle calls");
        check(worstReaddir <= NavFolderPreview::EntriesPerTick && worstOpens <= 1 && worstProbes <= 1,
              "every step: at most EntriesPerTick entries, one file, one sub-folder");
        check(st.probes == 2 && st.filesOpened == 1, "EmptyFirst: two sub-folders opened (a empty, b games), one game file");
        const bool again = NavFolderPreview::queue(0, (g_root + "/EmptyFirst").c_str(), 1000, 0, policy(), &icon);
        check(again && icon && icon[0] == 41 && NavFolderPreview::known(0) && NavFolderPreview::hasIcon(0),
              "the next page fill answers from the cache, picture included, no card access");

        NavFolderPreview::forgetCache(); NavFolderPreview::resetStats();
        tile("Wide");
        check(st.probes == NavFolderPreview::MaxProbeFolders, "a wide folder opens exactly MaxProbeFolders sub-folders, no more");
        NavFolderPreview::forgetCache(); NavFolderPreview::resetStats();
        tile("OwnGame");
        check(st.probes == 0, "a folder with its own game reads nothing below it");
        NavFolderPreview::forgetCache(); NavFolderPreview::resetStats();
        tile("Deep4");
        check(st.probes == 3, "Deep4: L1, L2, L3 opened; L4 (depth 4) never");
        NavFolderPreview::forgetCache(); NavFolderPreview::resetStats();
        tile("Budget");
        check(st.filesOpened == NavFolderPreview::MaxBannerReads, "Budget: exactly MaxBannerReads DS ROMs opened");
        NavFolderPreview::forgetCache(); NavFolderPreview::resetStats();
        tile("roms");
        check(st.filesOpened == 0, "a per-system icon opens no file at all");
    }

    std::printf("-- the cache stays true --\n");
    {
        const std::string ef = g_root + "/EmptyFirst";
        auto cached = [&](const char *folder) {
            NavFolderPreview::resetPage();
            const uint8_t *icon = nullptr;
            return NavFolderPreview::queue(0, (g_root + "/" + folder).c_str(), 1000, 0, policy(), &icon);
        };
        auto fresh = [&]() { NavFolderPreview::forgetCache(); tile("EmptyFirst"); return cached("EmptyFirst"); };
        const uint64_t efTrail = trailOf({"a empty", "b games", "c games"});
        check(fresh(), "EmptyFirst cached");
        check(!NavFolderPreview::reconcile((ef + "/b games").c_str(), 1, "g.nds", &efTrail) && cached("EmptyFirst"),
              "the lending folder relisted unchanged: kept");
        check(NavFolderPreview::reconcile((ef + "/b games").c_str(), 1, "other.nds") && !cached("EmptyFirst"),
              "the lending folder's first game changed (hide, delete, reorder): dropped");
        check(fresh(), "cached again");
        const uint64_t none = trailOf({});
        check(!NavFolderPreview::reconcile((ef + "/a empty").c_str(), 0, nullptr, &none) && cached("EmptyFirst"),
              "the empty first sub-folder relisted still empty: kept");
        check(NavFolderPreview::reconcile((ef + "/a empty").c_str(), 1, "new.nds", &none) && !cached("EmptyFirst"),
              "the empty first sub-folder gained a game: dropped");
        check(fresh(), "cached again");
        check(!NavFolderPreview::reconcile(ef.c_str(), 3, nullptr, &efTrail) && cached("EmptyFirst"),
              "the folder itself relisted, same sub-folders in the same order: kept");
        const uint64_t swapped = trailOf({"b games", "a empty", "c games"});
        check(NavFolderPreview::reconcile(ef.c_str(), 3, nullptr, &swapped) && !cached("EmptyFirst"),
              "its sub-folders reordered (a hand-made order): dropped");
        check(fresh(), "cached again");
        check(!NavFolderPreview::reconcile((ef + "/c games").c_str(), 1, "zzz.nds") && cached("EmptyFirst"),
              "a sub-folder the walk never read changed: kept");
        check(!NavFolderPreview::reconcile((g_root + "/NdsFirst/nds").c_str(), 1, "zzz.nds") && cached("EmptyFirst"),
              "an unrelated folder listed: kept");
        NavFolderPreview::forget((ef + "/b games").c_str());
        check(!cached("EmptyFirst"), "forget() of a folder the walk read (listed from its dirInfo): dropped");
        // DepthFirst: a folder the walk passed THROUGH (a) reordering its own sub-folders
        NavFolderPreview::forgetCache(); tile("DepthFirst");
        check(cached("DepthFirst"), "DepthFirst cached");
        const uint64_t aTrail = trailOf({"inner", "other"});
        check(NavFolderPreview::reconcile((g_root + "/DepthFirst/a").c_str(), 2, nullptr, &aTrail) && !cached("DepthFirst"),
              "a folder walked through gained a sub-folder: dropped");
        // SkipBanner: the picture is the SECOND game, so the games' order matters
        NavFolderPreview::forgetCache(); tile("SkipBanner");
        const std::string sb = g_root + "/SkipBanner";
        const uint64_t noDirs = trailOf({});
        std::vector<NavListing::Entry> games(4);
        games[0].name = "a broken.nds"; games[1].name = "b good.nds"; games[2].name = "c.nds"; games[3].name = "d.nds";
        const uint64_t sbFiles = NavFolderPreview::fileTrail(games);
        check(!NavFolderPreview::reconcile(sb.c_str(), 4, "a broken.nds", &noDirs, &sbFiles) && cached("SkipBanner"),
              "a folder whose picture is its second game, relisted unchanged: kept");
        games.erase(games.begin() + 1);
        const uint64_t sbHidden = NavFolderPreview::fileTrail(games);
        check(NavFolderPreview::reconcile(sb.c_str(), 3, "a broken.nds", &noDirs, &sbHidden) && !cached("SkipBanner"),
              "its picture game hidden - same first game, same number of cards: dropped");
    }

    std::printf("%s: %d checks failed\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
"""

NEGATIVE = [
    ("if (scan.depth < MaxProbeDepth && !scan.dirs.empty()) {", "if (false && scan.depth < MaxProbeDepth && !scan.dirs.empty()) {", "no descent (v59e36's blank cards)"),
    ("scan.todo[scan.depth] = scan.dirs;", "scan.todo[scan.depth] = std::vector<std::string>(scan.dirs.rbegin(), scan.dirs.rend());", "the walk in reverse order"),
    ("while (!scan.todo[d].empty() && scan.probes < MaxProbeFolders) {", "while (!scan.todo[d].empty()) {", "no sub-folder budget"),
    ("if (type != 0) { finish(scan.items, nullptr, out, true, type); return; }", "if (type != 0) { finish(scan.items, nullptr, out); return; }", "stop at the first non-DS game (a06a33c06)"),
    ("if (!good) { skipFile(out); return out; }", "if (!good) { finish(scan.items, nullptr, out); return out; }", "a DS ROM without a banner is not skipped"),
    ("if (v.path != folderHash) continue;", "continue;", "reconcile() blind to walked folders"),
    ("(v.usesDirs && dirTrail && *dirTrail != v.trail)", "false", "reconcile() blind to sub-folder order"),
    ("|| (v.usesFiles && filesTrail && *filesTrail != v.files)", "", "reconcile() blind to game order"),
    ("return hasIcon(slot) ? nav_cards_behind(itemCount(slot)) : 0;", "return nav_cards_behind(itemCount(slot));", "a stack of blank cards"),
]


def build_and_run(src, out):
    inc = ["-I", str(ROOT / "tools/host-tests/shim"), "-I", str(src), "-I", str(ROOT / "romsel_dsimenutheme/arm9/include"),
           "-I", str(ROOT / "universal/include")]
    flags = ["-std=gnu++17", "-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-w"]
    cpp = out / "t.cpp"; cpp.write_text(PROGRAM)
    exe = out / "t"
    cc = subprocess.run(["c++", *flags, *inc, str(cpp), str(src / "navFolderPreview.cpp"),
                         str(ROOT / "universal/source/common/inifile.cpp"), "-o", str(exe)], capture_output=True, text=True)
    if cc.returncode:
        return 2, (cc.stdout + cc.stderr)[-4000:]
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def main():
    with tempfile.TemporaryDirectory() as td:
        rc, out = build_and_run(SRC, pathlib.Path(td))
    print(out, end="")
    if rc == 2:
        sys.exit("FAIL: the test did not build")
    bad = 0
    print("-- negative controls --")
    for old, new, what in NEGATIVE:
        with tempfile.TemporaryDirectory() as td:
            td = pathlib.Path(td)
            copy = td / "source"
            shutil.copytree(SRC, copy, ignore=shutil.ignore_patterns("*.o", "*.d"))
            f = copy / "navFolderPreview.cpp"
            text = f.read_text()
            if text.count(old) != 1:
                print(f"  negative control '{what}': mutation site not found"); bad += 1; continue
            f.write_text(text.replace(old, new, 1))
            nrc, nout = build_and_run(copy, td)
            if nrc == 0:
                print(f"  negative control '{what}': PASSED - the test does not guard it"); bad += 1
            elif nrc == 2:
                print(f"  negative control '{what}': did not build\n{nout}"); bad += 1
            else:
                first = next((l for l in nout.splitlines() if l.startswith("FAIL:") or "runtime error" in l or "ERROR" in l), "")
                print(f"  negative control '{what}': fails as it must ({first.strip()[:140]})")
    if rc or bad:
        print("FAIL" + (f": {bad} negative control(s) did not fail" if bad else ""))
        sys.exit(1)
    print(f"PASS: a folder with no games shows its first sub-folder's picture, as the row draws it, walked in the row's order within the limits, cached and kept true; {len(NEGATIVE)} negative controls fail as they must")


if __name__ == "__main__":
    main()
