#!/usr/bin/env python3
"""Details is left while the manual and the card's label are still being read (they come 8 KB a refresh, the label last).

Compiles the REAL contentsStep(), closeContents(), openFallbackLabel(), labelPiece() and gameCaseLaunchLabel() of gameCase.cpp, and what gameCaseSetDetails()
does on leaving, against a small card. After every number of steps: a start has to have this game's own label, not what the last game left in that place,
and Details, opened again, all three pictures. The same when Details is opened while the row still reads the label ahead (labelAhead).
A booklet may lie apart, in booklets/ID (its covers in case.bin), with a label in caseinside, without one, beside the older booklet there, or broken off:
then its place is empty and the card is whole.
Controls: without the line that forgets what was half read, both must be caught; without the one that forgets the label read ahead, the third."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9"
FORGETS = "if(contentsComing())contentsId[0]=0;"
AHEAD = "if (labelIs == Label::Runs) { closeContents(); contentsId[0] = 0; }"
MAIN = r'''
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "navGameIdentity.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
enum class Kept { Inside, Case, Cover };
constexpr size_t FacePixels = 128 * 128, ContentsBytes = 3 * FacePixels * 2;
constexpr u32 AheadRest = 20;
static int CURPOS = 0; static u32 vblankCount = 100, cardVb, selectedVb, contentsRevision, aheadVb;
static bool details, labelAlone, boxArtLoaded = true, unknownCard, askedDrawn, fallbackAttempted, fallbackLoading, fallbackReady;
static unsigned contentsFlags, manualPages; static size_t contentsRead, fallbackRead; static FILE *contentsFile, *asset; static char contentsId[NavGameIdentity::KeySize];
static u16 store_[3 * FacePixels], *contents = store_; static void *store = store_;
static const char *game = "ABCD"; static bool program; static bool boxDrawn() { return program; }                  // program: homebrew, its label is drawn and its manual its own
static struct { char id[NavGameIdentity::KeySize]; int flags; } current;
static struct { void invalidate() {} void reset() {} void clear() {} } trayCache, interior, caseOrigin;
struct Any {}; static Any settle, cartridgeLaunch, look, carryBeat;
static struct { bool secondaryDevice = false; } set_; static auto &ms() { return set_; }
static bool selectedCase() { return true; } static bool drawnWanted() { return true; } static bool navCoverBeside() { return false; } static bool gameCaseDrawnAwaited() { return false; }
static const char *navGameKey(int, Kept) { return program ? "" : game; } static const char *selectedKey() { return navGameKey(0, Kept::Case); }
static void closeAsset() {}
static int drawnRows;
namespace OwnBox { struct Booklet { std::string program; int pages = 0; explicit operator bool() const { return pages > 0; }
    bool cover(FILE *f, u32 done, void *to, u32 most) const { return !fseek(f, done, SEEK_SET) && fread(to, 1, most, f) == most; } }; }
namespace GameCaseDrawn { constexpr size_t KeySize = 13; enum class Whose { Menu };
    static bool is(const char *id) { return *id == '~'; } static bool ready(int) { return program; } static const char *keyFor(int) { return program ? "~12345678" : ""; }
    static bool openCase(int) { drawnRows = 0; return program; } static void shutCase(Whose) {}
    static OwnBox::Booklet booklet(const char *) { return {"booklet.bin", program ? 9 : 0}; }
    static bool drawn(u16 *card, int rows) { for (; rows > 0 && drawnRows < 128; ++drawnRows, --rows) std::fill_n(card + drawnRows * 128, 128, u16(0x3333)); return drawnRows == 128; }
    static bool inside(u16 *card, int rows, Whose) { return drawn(card, rows); }
    static bool inside(u16 *card, u16 *, int rows, Whose) { return drawn(card, rows); } }
@STATE@
enum class Label : u8 { Waits, Runs, Whole, None } labelIs = Label::Waits;
char aheadFor[NavGameIdentity::KeySize + 8] = {};
@CODE@
static void leaves() { const bool active = false; @LEAVES@ details = false; aheadFor[0] = 0; labelIs = Label::Waits; }
static void aheadOf() { @AHEAD@ }
static void opens(int steps) { details = true; for (; steps > 0; --steps) { ++vblankCount; aheadOf(); contentsStep(); } }
static void rests(int pieces) { char id[sizeof(aheadFor)]; labelOf(id); labelFor(id); for (; pieces > 0 && labelIs <= Label::Runs; --pieces) { ++vblankCount; labelPiece(); } }
static bool labelRight() { const u16 want = program ? 0x3333 : 0x2222; return std::all_of(contents + 2 * FacePixels, contents + 3 * FacePixels, [&](u16 v) { return v == want; }); }
int main() {
    int label = 0, again = 0, ahead = 0, all = 0;
    for (int kind = 0; kind < 2; ++kind) for (int steps = 0; steps < 24; ++steps) for (int way = 0; way < 3; ++way) {
        program = kind; strcpy(current.id, program ? "~12345678" : game); current.flags = 7;
        closeContents(); contentsId[0] = 0; contentsFlags = 0; contentsRead = 0; fallbackReady = false; std::fill_n(contents, 3 * FacePixels, u16(0x1111));   // the game before this one
        if (way < 2) { opens(steps); leaves(); } else rests(steps);
        ++all;
        if (!way) { gameCaseLaunchLabel(); if (!labelRight()) { ++label; if (label < 3) printf("%s left after %d steps and started: not its own label\n", program ? "a program" : "a game", steps); } }
        else { opens(60); const bool whole = contentsRead == ContentsBytes && !contentsComing() && (contentsFlags & 1) && contents[0] == 0x2222 && labelRight();
            if (!whole && (!program || @BOOKLET@)) { int &count = way == 1 ? again : ahead; if (++count < 3) printf("%s %s after %d steps and opened: its manual or card is missing\n", program ? "a program" : "a game", way == 1 ? "left" : "label read ahead", steps); } leaves(); }
    }
    // Where it lies apart. 1: no caseinside at all; 2: a label there and no booklet; 3: an older booklet and a label; 4: as 3, its own file breaks off; 5: as 2, its own file belongs to another game.
    // In English: 6: apart, in en/, with a label there, and another one as it was made; 7: only a label in en/, the booklet as it was made; 8: an older form in en/, which goes before one as it was made that lies apart;
    // 9: only a label in en/, the booklet as it was made in caseinside (five real games).
    static const char *const games[] = {"AP1E", "AP2E", "AP3E", "AP4E", "AP5E", "en/AP6J", "en/AP7J", "en/AP8J", "en/AP9J"}; int apart = 0; program = false;
    for (int g = 0; g < 9; ++g) for (int steps = 0; steps < 28; ++steps) for (int way = 0; way < 3; ++way) {
        game = games[g]; strcpy(current.id, game); closeContents(); contentsId[0] = 0; contentsFlags = 0; contentsRead = 0; fallbackReady = false; std::fill_n(contents, 3 * FacePixels, u16(0x1111));
        if (way < 2) { opens(steps); leaves(); } else rests(steps);
        const u16 card = g ? 0x2222 : 0x5555; const bool own = g < 3 || g > 4; const unsigned flags = (g ? 2 : 0) | (own ? 1 : 0), pages = own ? g == 7 ? 9 : 31 : 0; const u16 cover = g == 7 ? 0x1111 * 3 : 0x4444;
        const auto third = [&](int n, u16 v) { return std::all_of(contents + n * FacePixels, contents + (n + 1) * FacePixels, [&](u16 a) { return a == v; }); };
        if (!way) { gameCaseLaunchLabel(); if (!third(2, card)) { if (++apart < 4) printf("%s left after %d steps and started: not its own label\n", game, steps); } }
        else { opens(60); if (contentsComing() || contentsRead != ContentsBytes || contentsFlags != flags || manualPages != pages || !third(2, card) || (own && (!third(0, cover) || !third(1, cover)))) {
            if (++apart < 4) printf("%s %s after %d steps and opened: flags %u for %u, pages %u for %u, read %zu\n", game, way == 1 ? "left" : "label read ahead", steps, contentsFlags, flags, manualPages, pages, contentsRead); } leaves(); }
    }
    printf("booklets that lie apart: 756 ways, %d wrong\n", apart);
    printf("%d ways: %d starts with a wrong label, %d second visits and %d after a rest in the row with something missing\n", all, label, again, ahead);
    return (label != 0) | (again != 0) << 1 | (ahead != 0) << 2 | (apart != 0) << 3;
}
'''


def cut(text, pattern):
    found = re.search(pattern, text, re.S | re.M)
    if not found:
        sys.exit("case_left_early_test: not there: " + pattern)
    return found[0]


def run(state, code, leaves, booklet, ahead):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        inside = d / "sd:/_nds/TWiLightMenu/caseinside"; inside.mkdir(parents=True)
        inside.joinpath("ABCD.bin").write_bytes(b"TWBI\1\3\0\0ABCD\x80\x80\x09\0" + bytes(16) + b"\x22\x22" * (3 * 128 * 128))
        twbi = lambda tid, flags, pages, colours: b"TWBI\1" + bytes([flags]) + b"\0\0" + tid + b"\x80\x80" + bytes([pages, 0]) + bytes(16) + b"".join(bytes([c, c]) * (128 * 128) for c in colours)
        for n, tid in enumerate((b"AP1E", b"AP2E", b"AP3E", b"AP4E", b"AP5E")):
            if n:
                inside.joinpath(tid.decode() + ".bin").write_bytes(twbi(tid, 2 if n in (1, 4) else 3, 0 if n in (1, 4) else 9, (0x11, 0x11, 0x22)))
            own = inside.parent / "booklets" / tid.decode(); own.mkdir(parents=True)
            own.joinpath("case.bin").write_bytes(twbi(b"XXXX" if n == 4 else tid, 1, 31, (0x44, 0x44))[: 40000 if n == 3 else None])
        def lies(place, flags, pages, colours, tid):
            place.parent.mkdir(parents=True, exist_ok=True); place.write_bytes(twbi(tid, flags, pages, colours))
        menu = inside.parent
        for tid in (b"AP6J", b"AP7J", b"AP8J"):
            name = tid.decode()
            lies(menu / "booklets" / name / "case.bin", 1, 31 if tid == b"AP7J" else 44, (0x44, 0x44) if tid == b"AP7J" else (0x66, 0x66), tid)
            lies(menu / "caseinside" / (name + ".bin"), 2, 0, (0x11, 0x11, 0x77), tid)
            old = tid == b"AP8J"; lies(menu / "en/caseinside" / (name + ".bin"), 3 if old else 2, 9 if old else 0, (0x33, 0x33, 0x22) if old else (0x11, 0x11, 0x22), tid)
        lies(menu / "en/booklets/AP6J/case.bin", 1, 31, (0x44, 0x44), b"AP6J")
        lies(menu / "en/caseinside/AP9J.bin", 2, 0, (0x11, 0x11, 0x22), b"AP9J"); lies(menu / "caseinside/AP9J.bin", 3, 31, (0x44, 0x44, 0x77), b"AP9J")
        label = d / "nitro:/graphics/fallback-card-label.bin"; label.parent.mkdir(parents=True); label.write_bytes(b"\x55\x55" * (128 * 128))
        (d / "booklet.bin").write_bytes(b"\x22\x22" * (2 * 128 * 128))
        (d / "t.cpp").write_text(MAIN.replace("@STATE@", state).replace("@CODE@", code).replace("@LEAVES@", leaves).replace("@BOOKLET@", booklet).replace("@AHEAD@", ahead))
        built = subprocess.run(["c++", "-std=c++17", "-w", "-I", str(ROOT / "include"), "-o", str(d / "t"), str(d / "t.cpp")], capture_output=True, text=True)
        if built.returncode:
            sys.exit("case_left_early_test: does not compile\n" + built.stderr[:2500])
        r = subprocess.run([str(d / "t")], capture_output=True, text=True, cwd=d)
        return r.returncode, r.stdout


text = (ROOT / "source/gameCase.cpp").read_text()
state = cut(text, r"^bool insideDrawn = .*?^void closeContents\(\) \{.*?\}$")
code = "\n".join(cut(text, r"^" + re.escape(name) + r" \{\n.*?^\}\n") for name in
                 ("void openFallbackLabel()", "void contentsStep()", "void labelOf(char *to)", "void labelFor(const char *id)", "void labelPiece()", "bool gameCaseLaunchLabel()"))
leaves = cut(text, r"^    if\(!active\) \{ interior\.reset\(\);.*?\}(?=   //)").replace("settle={};", "").replace("cartridgeLaunch={};", "").replace("look={};carryBeat={};", "")
booklet = "true" if "bookletFile" in state else "false"
ahead = cut(text, r"^    if \(details\) \{ [^\n]*it reads its own.*?^    \}$|^    if \(details\) \{ labelIs = Label::Waits;[^\n]*?\}(?= )").replace("return;", "")
code_, said = run(state, code, leaves, booklet, ahead)
print(said, end="")
ok = code_ == 0
if leaves.count(FORGETS) == 1:
    caught = run(state, code, leaves.replace(FORGETS, ""), booklet, ahead)[0] == 3 | 8      # 8: the booklets that lie apart, too
    print(f"control: what was half read keeps its name -> {'caught' if caught else 'NOT CAUGHT'}")
    ok &= caught
else:
    print("the line that forgets what was half read is not there once"); ok = False
if ahead.count(AHEAD) == 1:
    caught = run(state, code, leaves, booklet, ahead.replace(AHEAD, ""))[0] == 4 | 8
    print(f"control: the label read ahead is taken for everything -> {'caught' if caught else 'NOT CAUGHT'}")
    ok &= caught
else:
    print("the line that forgets the label read ahead is not there once"); ok = False
for what, line, without in (("a menu that does not know the booklets' own folder", '"booklets","/case.bin"', '"nowhere","/case.bin"'),
                            ("the label is not fetched after the covers", 'if((contentsFlags&2) && (contentsFile=', 'if(false && (contentsFile='),
                            ("the older booklet of a game with an English label is lost", 'if(!own && key!=selectedId && !(contentsFlags&1)) own=open(key,"caseinside",".bin");', ""),
                            ("a booklet that breaks off counts as whole", "contentsFlags&=2;manualPages=0;contentsRead=covers;", "contentsRead=covers;")):
    caught = code.count(line) == 1 and run(state, code.replace(line, without), leaves, booklet, ahead)[0] == 8
    print(f"control: {what} -> {'caught' if caught else 'NOT CAUGHT'}")
    ok &= caught
print("case_left_early_test:", "PASS" if ok else "FAIL")
sys.exit(not ok)
