#!/usr/bin/env python3
"""flat_cover_turns_test.py: one loader for flat covers, and two who use it: the row for the selected game, and the making of the row's own covers (gameCaseCoversMake, the real function).
  row first     the selected game's cover is being decoded: the making begins none, and the row gets its own picture
  making first  the row comes in between: it gets its own, and the game whose cover was begun is made later all the same, under its own name
Seen before: the selected game stood there in the cover of another. Controls: without either question it must be caught. Host only."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
S = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source"
text = (S / "gameCase.cpp").read_text(encoding="utf-8")
a = text.index("bool gameCaseCoversMake() {\n    constexpr u64 Leave"); REAL = text[a:text.index("\n}\n", a) + 3]
MAIN = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
namespace NavGameIdentity { constexpr int KeySize = 10; }
constexpr int FacePixels = 128 * 128; u16 *colorTable = nullptr; int CURPOS = 0; bool details = false, quickLaunch = false; u32 vblankCount = 1000, coversStoodVb = 0;
bool rowHasCases() { return true; } bool gameCaseArrives() { return false; } bool rideTo(int slot) { return slot < 4; }
struct CoverTile { bool known; u8 flat; char key[10], box[10]; }; std::unique_ptr<CoverTile[]> coverTile{new CoverTile[40]()};
CoverTile *tileOf(int slot) { return slot >= 0 && slot < 40 ? &coverTile[slot] : nullptr; }
const char *coverKey(int slot, bool &) { if (!rideTo(slot)) return ""; auto &t = coverTile[slot]; snprintf(t.key, sizeof t.key, "GAM%d", slot); t.known = true; return t.key; }
struct GameCaseSways { GameCaseSways(bool) {} };
namespace GameCaseDrawn { void path(char *, size_t, const char *) {} const char *keyFor(int) { return ""; } bool ready(int) { return false; } bool inHand(const char *) { return false; } }
// The loader: a picture is all of one colour, its number is the file's. One at a time; who begins drops the other.
struct CoverPixels { std::unique_ptr<unsigned char[]> at; size_t bytes = 0; unsigned char *data() const { return at.get(); } size_t size() const { return bytes; } };
enum class CoverLoad { Idle, Busy, Ready, Failed };
unsigned turn_ = 0; int loads = -1, left = 0;
unsigned coverLoadTurn() { return turn_; } void coverLoadCancel() { loads = -1; }
void coverLoadStart(const char *path, const unsigned char *, size_t) { ++turn_; loads = atoi(path + 1); left = 5; }
CoverLoad coverLoadStep() { return loads < 0 ? CoverLoad::Idle : left-- > 0 ? CoverLoad::Busy : CoverLoad::Ready; }
bool coverLoadTake(CoverPixels &p, unsigned &w, unsigned &h) { w = h = 128; p.bytes = 128 * 128 * 4; p.at.reset(new unsigned char[p.bytes]); memset(p.at.get(), (loads + 1) << 3, p.bytes); loads = -1; return true; }
bool rowOn = false; bool navFlatCoverComes() { return rowOn; } std::string navFlatCover(int slot, int n) { return n == 1 ? "f" + std::to_string(slot) : n == 0 ? "" : "none"; }
std::map<std::string, int> file;                               // what was made: whose, and which picture
namespace RowCovers {
bool makesOnCard() { return false; } bool makes(const char *, const char *, u32) { return false; } bool making() { return false; } bool lacks(const char *) { return false; }
bool inFile(const char *key) { return file.count(key); } bool wantsFlat(const char *key) { return *key && !inFile(key); }
bool makesFlat(const char *key, const u16 *front, u32) { file[key] = (front[0] & 31) - 1; return true; }
}
u32 coversRoom() { return 1 << 20; }
REAL
int row = -1;                                                  // the picture the selected game got
void rowBegins() { coverLoadStart(("f" + std::to_string(CURPOS)).c_str(), nullptr, 0); rowOn = true; row = -1; }
void pass() {                                                  // the row's own piece first, then the making, as the browse loop has them
    if (rowOn) { const CoverLoad is = coverLoadStep(); if (is == CoverLoad::Ready) { CoverPixels p; unsigned w, h; coverLoadTake(p, w, h); row = (p.data()[0] >> 3) - 1; rowOn = false; } }
    gameCaseCoversMake();
}
int main() {
    mkdir("sd:", 0700); for (int i = 0; i < 4; ++i) { FILE *f = fopen(("f" + std::to_string(i)).c_str(), "wb"); fclose(f); }
    for (int begins = 0; begins < 60; ++begins) {              // the row comes at any moment, on any of them
        file.clear(); for (int i = 0; i < 40; ++i) coverTile[i] = {}; rowOn = false; coverLoadCancel(); CURPOS = begins % 4;
        for (int i = 0; i < begins; ++i) pass();
        rowBegins(); for (int i = 0; i < 2000; ++i) pass();
        if (row != CURPOS) { printf("FAIL the selected game %d got the cover of %d (row began at pass %d)\n", CURPOS, row, begins); return 1; }
        for (int i = 0; i < 4; ++i) { const auto at = file.find("GAM" + std::to_string(i)); if (at == file.end() || at->second != i) { printf("FAIL game %d was made with %d (row began at pass %d)\n", i, at == file.end() ? -1 : at->second, begins); return 1; } }
    }
    puts("ok");
}
'''
def run(d, name, change=None):
    w = d / name; w.mkdir(); code = REAL
    if change: assert code.count(change[0]) == 1, change; code = code.replace(*change)
    (w / "main.cpp").write_text(MAIN.replace("\nREAL\n", "\n" + code.replace("extern u16 *colorTable;", "") + "\n"))
    subprocess.run(["c++", "-std=c++20", "-g", "-fsanitize=address,undefined", "-w", "-o", w / "t", w / "main.cpp"], check=True)
    q = subprocess.run([w / "t"], cwd=w, capture_output=True, text=True, timeout=120); return q.returncode == 0 and q.stdout.strip() == "ok", (q.stdout + q.stderr)[-600:]
with tempfile.TemporaryDirectory() as td:
    d = Path(td); good, said = run(d, "real")
    if not good: print(said)
    ok = good
    for name, change in {"the row is not asked": ("if (navFlatCoverComes()) return false;", ""), "what was begun is forgotten": ("was->flat = flatAt;", ";"), "whose load it is": ("if (coverLoadTurn() != turn) {", "if (false) {")}.items():
        missed, said = run(d, name.replace(" ", "-"), change); print(f"control: {name} ->", "NOT CAUGHT" if missed else "caught: " + said.strip()[:90]); ok &= not missed
    print("flat_cover_turns_test:", "PASS" if ok else "FAIL"); sys.exit(0 if ok else 1)
