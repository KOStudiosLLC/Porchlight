#!/usr/bin/env python3
"""The plain cover of a case (casePlain.h, make) is laid down row by row. Every dot of it (front, back, spine, and what the paper
keeps for the cover that runs over it) must be what the plain way of saying it gives, dot by dot, for icons of every kind: few
colours and many, holes, an own ground, a rim of one colour, all empty. Control: a maker that leaves the icon's second row out,
one that does not begin a new tint inside the icon, and one that forgets a colour of the rim must each be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess
import sys
import tempfile
from pathlib import Path

H = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source/casePlain.h"
MAIN = r'''
#include "casePlain.h"
#include <cstdio>
#include <cmath>
#include <memory>
using namespace CasePlain;
static void plainly(Paper &p, uint16_t *out) {
    int c[3] = {0, 0, 0}, w = 1;
    for (const uint16_t v : p.icon) if (v & 0x8000) { const int r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31, k = std::max({r, g, b}) - std::min({r, g, b}); c[0] += r * k; c[1] += g * k; c[2] += b * k; w += k; }
    for (int &v : c) v /= w;
    uint16_t rim[124], ground = 0; int there = 0, best = 0, second = 0;
    for (int m = 0; m < 31; ++m) { rim[m] = p.icon[m]; rim[31 + m] = p.icon[m * 32 + 31]; rim[62 + m] = p.icon[31 * 32 + 31 - m]; rim[93 + m] = p.icon[(31 - m) * 32]; }
    for (int k = 0; k < 124; ++k) { if (!(rim[k] & 0x8000)) continue; ++there; int same = 0; for (const uint16_t v : rim) same += v == rim[k]; if (same > best) { best = same; ground = rim[k]; } }
    for (int m = 1; m < 31; ++m) second += (p.icon[32 + m] == ground) + (p.icon[30 * 32 + m] == ground) + (p.icon[m * 32 + 1] == ground) + (p.icon[m * 32 + 30] == ground);
    const int g[3] = {ground & 31, ground >> 5 & 31, ground >> 10 & 31}; const bool own = there > 112 && best > 77 && second > 72 && 3 * g[0] * g[0] + 6 * g[1] * g[1] + g[2] * g[2] >= 2250; if (own) std::copy(g, g + 3, c);
    const auto tint = [&](int part) { if (own) part = 32; return rgb((c[0] * part + 31 * (32 - part)) / 32, (c[1] * part + 31 * (32 - part)) / 32, (c[2] * part + 31 * (32 - part)) / 32); };
    for (int k = 0; k < Side; ++k) p.across[k] = p.down[k] = k >= 32 && k < 96 ? (k - 32) / 2 : 32;
    p.bare = true; p.spine = tint(22); for (int y = 0; y < Side; ++y) p.row[y] = tint(5 + (y * 7 >> 7));
    for (int y = 0; y < Side; ++y) for (int x = 0; x < Side; ++x) { out[y * Side + x] = at(p, x, y); out[Side * Side + y * Side + x] = p.row[y]; }
    for (int i = 0; i < Side * Spine; ++i) out[Side * Side * 2 + i] = p.spine;
}
// The same for a game whose box is drawn from its icon: that one's colours, and the icon in beads' size where they will lie. Said with fractions.
static void grounded(Paper &p, const Ground &g, uint16_t *out) {
    for (int k = 0; k < Side; ++k) {
        const int u = int(std::floor(double(k - g.left) * g.d / g.n)), v = int(std::floor(double(k - g.top) * g.e / g.m));
        p.across[k] = u >= 0 && u < 32 ? u : 32; p.down[k] = v >= 0 && v < 32 && k < g.sunk + 4 ? v : 32; p.row[k] = k <= g.sunk ? g.own : k >= g.sunk + 8 ? g.deep : mix(g.own, g.deep, (k - g.sunk) * 4);
    }
    p.bare = p.pictured = false; p.spine = g.deep;
    for (int y = 0; y < Side; ++y) for (int x = 0; x < Side; ++x) {
        const uint16_t v = p.across[x] < 32 && p.down[y] < 32 ? p.icon[p.down[y] * 32 + p.across[x]] : 0;
        out[y * Side + x] = v & 0x8000 ? v : p.row[y]; out[Side * Side + y * Side + x] = p.row[y];
    }
    for (int i = 0; i < Side * Spine; ++i) out[Side * Side * 2 + i] = p.spine;
}
int main() {
    unsigned seed = 7; const auto any = [&](unsigned n) { seed = seed * 1664525u + 1013904223u; return (seed >> 12) % n; };
    constexpr int All = Side * Side * 2 + Side * Spine; auto a = std::make_unique<uint16_t[]>(All), b = std::make_unique<uint16_t[]>(All); int bad = 0, owns = 0;
    for (int n = 0; n < 3000; ++n) {
        uint16_t colours[16]; for (auto &v : colours) v = uint16_t(0x8000 | any(0x8000)); const unsigned kinds = 1 + any(15), holes = any(4), ground = any(3); static Paper p, q;
        for (int i = 0; i < 1024; ++i) { const int x = i & 31, y = i >> 5, in = std::min({x, y, 31 - x, 31 - y}); p.icon[i] = n % 50 == 0 || (holes == 1 && any(3) == 0) || (holes == 2 && in < 3) ? 0 : ground && in < 4 && any(40) ? colours[0] : colours[any(kinds)]; }
        q = p; make(p, a.get()); plainly(q, b.get()); bad += memcmp(a.get(), b.get(), All * 2) || memcmp(&p, &q, sizeof p); owns += p.row[0] == p.spine;
        static constexpr int Beads[3][4] = {{7, 2, 4, 1}, {13, 4, 11, 3}, {3, 1, 10, 3}}; const auto &size = Beads[any(3)]; Ground g{colours[0], colours[1], int(any(40)) - 14, int(any(30)) - 14, size[0], size[1], size[2], size[3], 86 + int(any(26))};
        q = p; make(p, a.get(), g); grounded(q, g, b.get()); bad += memcmp(a.get(), b.get(), All * 2) || memcmp(&p, &q, sizeof p);
        for (int i = 0; i < 64; ++i) { const int x = any(Side), y = any(Side); bad += at(p, x, y) != a[y * Side + x]; }   // (what the cover runs over)
        make(p, a.get()); q = p; plainly(q, b.get()); bad += memcmp(a.get(), b.get(), All * 2) != 0;                     // and nothing of it stays for the next game
    }
    std::printf("%d %d\n", bad, owns);
}
'''


def run(work, name, text):
    d = work / name
    d.mkdir()
    (d / "casePlain.h").write_text(text)
    (d / "iconCorners.h").write_text((H.parents[1] / "include/iconCorners.h").read_text())
    (d / "main.cpp").write_text(MAIN)
    subprocess.run(["c++", "-std=c++17", "-O1", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-o", str(d / "t"), str(d / "main.cpp")], check=True)
    bad, owns = map(int, subprocess.run([str(d / "t")], capture_output=True, text=True, check=True).stdout.split())
    return bad, owns


def main():
    text = H.read_text()
    with tempfile.TemporaryDirectory(prefix="case-plain-make.") as t:
        bad, owns = run(Path(t), "real", text)
        print(f"  3000 icons ({owns} with a ground of their own): {bad} covers differ")
        good = not bad and 100 < owns < 2900
        for name, old, new in (("half-the-icon", "(anew || !(y & 1))", "(anew || !(y & 3))"), ("tint-inside-the-icon", "(anew || !(y & 1))", "!(y & 1)"), ("the-icon-into-the-title", "|| k >= as.sunk + 4 ", ""), ("a-row-too-few", "p.down[y] != p.down[y - 1] ||", ""), ("one-colour-only", "if (kinds < 16) seen[kinds++] = rim[k];", "seen[kinds++] = rim[k]; if (kinds > 1) break;")):
            if text.count(old) != 1:
                raise SystemExit(f"case_plain_make_test: FAIL (casePlain.h no longer has: {old})")
            caught = run(Path(t), name, text.replace(old, new))[0]
            print(f"control: {name} -> {'caught' if caught else 'NOT CAUGHT'} ({caught})")
            good = good and caught
    print(f"case_plain_make_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
