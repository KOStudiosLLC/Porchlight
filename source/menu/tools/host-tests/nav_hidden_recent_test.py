#!/usr/bin/env python3
"""Hidden games leave the Recent list (owner decision row 104, DSi menu).

The rule is proved against the menu's own header - navRecent.h, included as is,
not modelled - over a model card whose hidden set the test turns. A hidden
game is dropped from the visible row, the rest keep their order, unhiding
brings it back on the next snapshot, and an entry whose attribute the card
cannot answer (FAT_getAttr's -1, whose low bits carry the hidden flag) is
hidden - the same rule the Browse listing applies.

The cost is checked too: the hidden predicate is asked once per stored entry
and only when the list is (re)built - never per frame, and never for more than
the 20 the list holds (reading a file's FAT attribute is about 7.6 ms on the
DSi, so the snapshot's answers are cached until the next invalidation).

The host cannot run fileBrowse.cpp's toggle wiring, so that half gets tripwires
instead: the hide/unhide branch must call navLibraryOnHide(), and
navLibraryRecentEntries() must feed FAT_getAttr's hidden bit into the snapshot.

Then the negative control: the same test rebuilt against a copy of navRecent.h
with the hidden gate removed must FAIL the check that names it. A proof that
cannot fail is not a proof.

  python3 tools/host-tests/nav_hidden_recent_test.py

Writes only into a temporary directory. Exits non-zero on any failed check, any
negative control that passes, or any build problem.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
SRC = ARM9 / "source"

PROGRAM = r"""
#include "navRecent.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_set>

// ---------------------------------------------------------------- the card ---
// The card the snapshot asks: a hidden set the test turns, and a read counter
// so the cost rule is measured, not asserted.
struct Card {
    std::unordered_set<std::string> hidden;
    std::vector<std::string> existing{"sd:/games/a.nds", "sd:/games/b.nds", "sd:/games/c.nds",
                                      "sd:/games/d.nds", "sd:/games/e.nds"};
    long attrReads = 0;   // hidden predicate: one per stored entry, per (re)build
    long sizeReads = 0;   // the size read, which must never happen for a hidden file
    bool exists(const std::string &p, uint32_t &size) {
        size = 100;
        ++sizeReads;
        for (const auto &e : existing) if (e == p) return true;
        return false;
    }
    bool isHidden(const std::string &p) {
        ++attrReads;
        return hidden.count(p) != 0;   // the card answers
    }
    int attr(const std::string &p) {   // the real FAT_getAttr: -1 (bits set) when it cannot be read
        if (hidden.count(p)) return 0x02;
        for (const auto &e : existing) if (e == p) return 0x00;
        return -1;                      // unreadable: the hidden flag is on
    }
    void hide(const std::string &p) { hidden.insert(p); }
    void unhide(const std::string &p) { hidden.erase(p); }
};
static Card card;

static int failures = 0, checks = 0;
static void check(bool cond, const char *what) {
    ++checks;
    std::printf("%s: %s\n", cond ? "PASS" : "FAIL", what);
    if (!cond) ++failures;
}
static std::vector<std::string> paths(const std::vector<NavRecent::Entry> &e) {
    std::vector<std::string> out;
    for (const auto &x : e) out.push_back(x.path);
    return out;
}
static bool eq(const std::vector<std::string> &a, const std::vector<std::string> &b) {
    return a == b;
}
static const std::string &S(const std::string &s) { return s; }

int main() {
    // ------------------------------------------------------------ visible() --
    // A hidden path is dropped from visible(); the rest keep their stored order.
    // `exists` is the 1-arg predicate visible() takes (the size read is a
    // side effect of it on the device); `read` is the 2-arg one the Snapshot takes.
    auto exists = [](const std::string &p) { uint32_t s; return card.exists(p, s); };
    auto hid = [](const std::string &p) { return card.isHidden(p); };
    auto attr = [](const std::string &p) { return card.attr(p) & 0x02; };
    // The card's hidden set starts with b hidden: the checks below turn it.
    card.hide("sd:/games/b.nds");
    {
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/games/b.nds", "sd:/games/c.nds"};
        const std::vector<std::string> expect{"sd:/games/a.nds", "sd:/games/c.nds"};
        const std::vector<std::string> got = NavRecent::visible(stored, exists, hid);
        check(eq(got, expect), "visible(): a hidden path is dropped from the row");
    }
    // The dropped slot does not advance: the next visible entry takes its place in order.
    {
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/games/b.nds", "sd:/games/c.nds", "sd:/games/d.nds"};
        const std::vector<std::string> expect{"sd:/games/a.nds", "sd:/games/c.nds", "sd:/games/d.nds"};
        const std::vector<std::string> got = NavRecent::visible(stored, exists, hid);
        check(eq(got, expect), "visible(): the hidden slot is skipped; the rest keep their order");
    }
    card.unhide("sd:/games/b.nds");
    // The negative control inside visible(): an entry the card cannot answer (-1,
    // hidden bit set) is hidden - the same rule the Browse listing applies.
    {
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/gone.nds"};
        const std::vector<std::string> expect{"sd:/games/a.nds"};
        const std::vector<std::string> got = NavRecent::visible(stored, exists, attr);
        check(eq(got, expect), "visible(): an entry the card cannot answer (FAT_getAttr -1) is hidden");
    }
    // The hidden predicate is asked once per stored entry, no more; and it runs
    // before the size read, so a hidden file costs no second card read.
    {
        card.attrReads = 0;
        card.sizeReads = 0;
        card.hide("sd:/games/b.nds");
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/games/b.nds", "sd:/games/c.nds"};
        const std::vector<std::string> got = NavRecent::visible(stored, exists, hid);
        card.unhide("sd:/games/b.nds");
        check(card.attrReads == 3, "cost: the hidden predicate is asked once per stored entry (3)");
        check(card.sizeReads == 2, "cost: the hidden entry's size is never read (2, not 3)");
    }
    // The list never holds more than Limit: a 25-entry stored list is read for
    // its attribute at most Limit (20) times - never for the other five.
    {
        card.attrReads = 0;
        std::vector<std::string> stored;
        for (int i = 0; i < 25; ++i) stored.push_back(std::string("sd:/games/g") + std::to_string(i) + ".nds");
        const std::vector<std::string> got =
            NavRecent::visible(stored, [](const std::string &p) { return false; },
                               [](const std::string &p) { return card.isHidden(p); });
        check(card.attrReads == NavRecent::Limit, "cost: a 25-entry stored list is read at most Limit (20) times");
    }

    // ------------------------------------------------------------- Snapshot --
    // The snapshot drops hidden entries, caches the answer, and asks the card
    // again only when it is invalidated (hiding/unhiding, a launch, a reopen).
    {
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/games/b.nds", "sd:/games/c.nds"};
        card.attrReads = 0; card.sizeReads = 0;
        NavRecent::Snapshot snap;
        auto read = [](const std::string &p, uint32_t &s) { return card.exists(p, s); };
        auto hid  = [](const std::string &p) { return card.isHidden(p); };
        const std::vector<std::string> r1 = paths(snap.get(stored, read, hid));
        check(eq(r1, stored), "snapshot: a clean card shows all stored entries in order");
        const long a1 = card.attrReads, s1 = card.sizeReads;
        const std::vector<std::string> r1b = paths(snap.get(stored, read, hid));  // cached
        check(eq(r1b, stored) && card.attrReads == a1 && card.sizeReads == s1,
              "snapshot: a ready snapshot re-reads the card for nothing (row switches cost 0)");

        card.hide("sd:/games/b.nds");   // hidden on a computer
        const std::vector<std::string> r2 = paths(snap.get(stored, read, hid));  // still the cached row
        check(eq(r2, stored), "snapshot: a ready snapshot is not re-scanned per frame (the hide waits for the rebuild)");

        snap.invalidate();              // hide/unhide, launch or reopen rebuilds it
        const std::vector<std::string> r3 = paths(snap.get(stored, read, hid));
        check(eq(r3, {"sd:/games/a.nds", "sd:/games/c.nds"}),
              "snapshot: after a rebuild the hidden entry is dropped and the rest keep their order");
        const long a3 = card.attrReads;
        const std::vector<std::string> r4 = paths(snap.get(stored, read, hid));  // cached again
        check(eq(r4, r3) && card.attrReads == a3, "snapshot: the rebuilt row is cached until the next invalidation");

        card.unhide("sd:/games/b.nds");
        snap.invalidate();              // the next snapshot
        const std::vector<std::string> r5 = paths(snap.get(stored, read, hid));
        check(eq(r5, stored), "snapshot: unhiding brings the entry back on the next snapshot");
    }
    // A hidden entry's size is never read by the snapshot (the hidden gate runs
    // first), so a hidden file costs exactly one attribute read, not a second.
    {
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/games/b.nds"};
        card.attrReads = 0; card.sizeReads = 0;
        card.hide("sd:/games/b.nds");
        NavRecent::Snapshot snap;
        auto read = [](const std::string &p, uint32_t &s) { return card.exists(p, s); };
        auto hid  = [](const std::string &p) { return card.isHidden(p); };
        const std::vector<std::string> got = paths(snap.get(stored, read, hid));
        card.unhide("sd:/games/b.nds");
        check(eq(got, {"sd:/games/a.nds"}), "snapshot: a hidden entry is dropped");
        check(card.attrReads == 2 && card.sizeReads == 1,
              "snapshot: a hidden entry costs one attribute read, no size read (attr 2, size 1)");
    }

    // ------------------------------------------------------------- one file --
    // A card makes no difference between capitals and small letters: a program that the console's menu started is named
    // in small letters by the loader, in capitals by the card. One entry, in the spelling of the start.
    {
        const std::vector<std::string> stored{"sd:/games/a.nds", "sd:/TITLE/00030005/484E4441/CONTENT/00000001.APP", "sd:/games/b.nds"};
        const std::string started = "sd:/title/00030005/484e4441/content/00000001.app";
        check(eq(NavRecent::launched(stored, started), {started, "sd:/games/a.nds", "sd:/games/b.nds"}),
              "launched(): one file in two spellings is one entry, in the new spelling");
        const std::vector<std::string> twice{"sd:/games/a.nds", "sd:/GAMES/A.NDS", "sd:/games/ab.nds"};
        check(eq(NavRecent::visible(twice, exists, [](const std::string &) { return false; }), {"sd:/games/a.nds"}),
              "visible(): a stored second spelling does not show (and the card is asked for the rest)");
        check(!NavRecent::same("sd:/games/a.nds", "sd:/games/b.nds") && !NavRecent::same("sd:/a", "sd:/a/"), "same(): other files stay other files");
    }

    if (failures) { std::printf("\nFAIL: %d check(s) of %d\n", failures, checks); return 1; }
    std::printf("\nPASS (%d checks)\n", checks);
    return 0;
}
"""

WIRING = [
    # The hide/unhide branch in fileBrowse.cpp must drop the entry from Recent at the
    # moment it is hidden (and rebuild on unhide), and navLibrary.cpp must feed the
    # card's hidden bit into the snapshot. Tripwires, not proofs: each fails if the
    # code it names goes. (target file, name, pattern)
    ("fileBrowse.cpp",
     "the hide/unhide branch rebuilds the Recent snapshot on a file toggle",
     r"// A hidden game leaves the Recent list[\s\S]{0,1200}?navLibraryOnHide\(navHiddenPath\);"),
    ("navLibrary.cpp",
     "the snapshot asks the card for each entry's hidden attribute",
     r"return \(FAT_getAttr\(p\.c_str\(\)\) & ATTR_HIDDEN\) \|\| "),
    ("navLibrary.cpp",
     "the Recent snapshot is fed the hidden predicate",
     r"recentSnapshot\.get\(storedPaths\(\),"),
    ("navLibrary.cpp",
     "a hide does not delete the stored history (it stays, the snapshot rebuilds)",
     r"recentSnapshot\.invalidate\(\);"),
]

def wiring():
    files = {f: (SRC / f).read_text() for f in ("fileBrowse.cpp", "navLibrary.cpp")}
    print("\n== wiring (fileBrowse.cpp / navLibrary.cpp, which the host cannot run) ==")
    ok = True
    for target, name, pattern in WIRING:
        hit = re.search(pattern, files[target], re.DOTALL) is not None
        print(("PASS" if hit else "FAIL") + ": wiring: " + name)
        ok = ok and hit
    return ok

def build(src, exe, extra_inc=None):
    inc = ["-I", str(SRC)]
    if extra_inc:
        inc = ["-I", str(extra_inc)] + inc
    r = subprocess.run(["c++", "-std=gnu++17", "-O2", *inc, str(src), "-o", str(exe)],
                       capture_output=True, text=True)
    if r.returncode:
        print((r.stdout + r.stderr)[:4000])
        sys.exit("FAIL: test did not compile")

def main():
    wired = wiring()
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        cpp = td / "t.cpp"; cpp.write_text(PROGRAM)
        exe = td / "t"
        build(cpp, exe)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        sys.stdout.write(r.stdout + r.stderr)
        if r.returncode:
            sys.exit(r.returncode)

        # Negative control: the same test against navRecent.h with the hidden gate
        # removed must FAIL the check that names it.
        real = (SRC / "navRecent.h").read_text()
        gate = "&& !isHidden(p) && regularFileExists(p)"
        if real.count(gate) != 1:
            print("FAIL: negative control no longer applies to navRecent.h (gate moved?)")
            sys.exit(1)
        mdir = td / "mutant"; mdir.mkdir()
        # Drop the hidden gate: `!isHidden(p)` is gone, so a hidden entry survives.
        (mdir / "navRecent.h").write_text(real.replace(gate, "&& regularFileExists(p)"))
        exe_m = td / "t_mut"
        build(cpp, exe_m, extra_inc=mdir)
        m = subprocess.run([str(exe_m)], capture_output=True, text=True)
        hit = any(l.startswith("FAIL: ") and "hidden path is dropped" in l for l in m.stdout.splitlines())
        if m.returncode == 0 or not hit:
            print("FAIL: negative control was NOT caught (a hidden path must be dropped from visible())")
            sys.exit(1)
        print("PASS: negative control caught - the hidden gate is what drops a hidden path")
    if not wired:
        print("\nFAIL: the hide wiring in fileBrowse.cpp/navLibrary.cpp (see above)")
        sys.exit(1)

if __name__ == "__main__":
    main()
