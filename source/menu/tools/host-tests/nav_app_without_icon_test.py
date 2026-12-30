#!/usr/bin/env python3
"""A program without a picture gets a case in the theme's colour, never a black one.

A program with no banner has an icon of nothing but transparent texels and an
all-zero palette. The app case takes its colour from the icon's own;
with no opaque texel that was palette entry 1 of the empty palette:
black, a black square on the top screen. This stages the REAL NavObject slot
(navObjectMotion.h, included, not modelled) and checks:

  no picture   the case keeps exactly the theme's material (base, dark, edge),
               with the built-in material and with a theme tile's, and its base
               is not black
  a picture    an icon with opaque texels gives the case that icon's own colour:
               one it uses much, and a colour rather than the grey it uses most
               (navObjectMotion.h, plateOf), a little calmer than on the icon

Every run also breaks the source on purpose (NEGATIVE): each break must make it fail.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, shutil, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#include "navObjectMotion.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace NavObject;
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)
static Slot slot;
static uint8_t tile[64 * 64 / 2]; static uint16_t tilePal[16];

static const Materials &staged(const Source &src) {
    slot = Slot{}; slot.kind = Kind::App; slot.source = src;
    for (int i = 0; i < 64 && !stage(slot, 32); ++i) {}
    CHECK(slot.ready, "the slot never became ready");
    return slot.m;
}
int main() {
    // a theme tile whose bottom rows are colour 5
    std::memset(tile, 0x55, sizeof tile); for (int i = 0; i < 16; ++i) tilePal[i] = uint16_t(0x0421 * i); tilePal[5] = 0x2E7B;
    for (int themed = 0; themed < 2; ++themed) {
        Source src; if (themed) { src.material = tile; src.materialPalette = tilePal; src.materialColours = 16; }
        const Materials want = materialsFrom(src.material, src.materialPalette, src.materialColours);
        src.hasIcon = true; std::memset(src.iconBytes, 0, sizeof src.iconBytes); std::memset(src.iconPal, 0, sizeof src.iconPal);
        const Materials got = staged(src);
        CHECK(got.base == want.base && got.dark == want.dark && got.edge == want.edge,
              "no picture (%s material): base %04x dark %04x edge %04x, the theme's are %04x %04x %04x",
              themed ? "theme" : "built-in", got.base, got.dark, got.edge, want.base, want.dark, want.edge);
        CHECK((got.base & 0x7FFF) != 0, "no picture (%s material): the case is black", themed ? "theme" : "built-in");
        if (themed) CHECK(got.base == (0x8000 | 0x2E7B), "the theme tile's colour was not read: %04x", got.base);
        // a real icon: mostly colour 7, a grey; some colour 3, a brown; some transparent
        std::memset(src.iconBytes, 0x77, 250); std::memset(src.iconBytes + 250, 0x33, 150); std::memset(src.iconBytes + 400, 0, 112);
        src.iconPal[3] = 0x1234; src.iconPal[7] = 0x4210;
        const Materials own = staged(src);
        const int r = own.base & 31, g = own.base >> 5 & 31, b = own.base >> 10 & 31;   // the brown is 20 17 4
        CHECK(own.base >> 15 && std::abs(r - 20) <= 3 && std::abs(g - 17) <= 3 && std::abs(b - 4) <= 3 && r > g && g > b + 6, "a picture (%s material): base %04x (%d %d %d), the icon's own colour is 9234 (20 17 4)", themed ? "theme" : "built-in", own.base, r, g, b);
        CHECK(own.dark == GameCaseRaster::light(own.base, 20, 0) && own.edge == GameCaseRaster::light(own.base, 14, 0), "a picture: dark and edge do not follow the icon's colour");
    }
    return failures ? 1 : 0;
}
"""
NEGATIVE = [("navObjectMotion.h", "if (!all) return false; ", "", "the guard removed", "no picture ("),
            ("navObjectMotion.h", "dots[i] * unsigned(1 + strong * strong)", "dots[i]", "the most used colour, a grey or not", "the icon's own colour is")]


def run_program(arm9):
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w", "-I", str(arm9 / "source"), "-I", str(arm9 / "include"),
                             "-o", str(exe), str(cpp)], capture_output=True, text=True)
        if cc.returncode: return 2, (cc.stdout + cc.stderr)[:4000]
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


def main():
    rc, out = run_program(ARM9)
    print(out, end="")
    if rc: print("FAIL" if rc == 1 else "FAIL: test program did not compile"); sys.exit(1)
    bad = 0   # the breaks belong to every run: a round of the checks passes no switch
    for fname, old, new, what, says in NEGATIVE:
        with tempfile.TemporaryDirectory() as td:
            copy = pathlib.Path(td) / "arm9"
            shutil.copytree(ARM9 / "source", copy / "source", ignore=shutil.ignore_patterns("*.o", "*.d"))
            shutil.copytree(ARM9 / "include", copy / "include")
            f = copy / "source" / fname; text = f.read_text()
            if old not in text: print(f"  negative control '{what}': mutation site not found in {fname}"); bad += 1; continue
            f.write_text(text.replace(old, new, 1))
            rc, out = run_program(copy)
            if rc == 1 and says in out: print(f"  negative control '{what}': fails as it must")
            else: print(f"  negative control '{what}': did not fail on it (exit {rc})\n{out}"); bad += 1
    print("negative controls: all fail as they must" if not bad else f"FAIL: {bad} negative controls did not fail")
    if bad: sys.exit(1)
    print("PASS: a program without a picture keeps the theme's material; a program with one keeps its own colour")


if __name__ == "__main__":
    main()
