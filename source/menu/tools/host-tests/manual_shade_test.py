#!/usr/bin/env python3
"""The turning leaf over the page on the lower screen (manualReading.h, leafOver()): every dot of it as told one by one, wherever the leaf was
and is and wherever both pages lie, also in strips; outside of its columns nothing is touched; and hardly more dots are told one by one than lie in
the shade: the rest is copied many at a time, or a leaf that jumps does not fit into the blank. Three broken ones must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import ast, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent; SRC = HERE.parents[1] / 'romsel_dsimenutheme/arm9/source'
STUBS = next(ast.literal_eval(n.value) for n in ast.parse((HERE / 'manual_pen_test.py').read_text()).body if isinstance(n, ast.Assign) and n.targets[0].id == 'STUBS')      # the reader's surroundings
STUBS['main.cpp'] = STUBS['main.cpp'][:STUBS['main.cpp'].index('int main() {')] + r'''
int main() {
    using namespace ManualLower; srand(3); int leaves = 0; long told = 0, dots = 0;
    for (int i = 0; i < 2; ++i) { room[i].resize(48 * 4096); for (auto &d : room[i]) d = u16(0x8000 | rand()); one[i] = room[i].data(); }
    static ManualPaper page[2]; ManualPaper::Size s[5]; const int many = ManualPaper::sizes(725, s); static u16 want[12 * 4096], all[2][12 * 4096];
    for (int round = 0; round < 1500; ++round) {
        for (int i = 0; i < 2; ++i) { page[i].room = {&one[i], 1, 48 * 8192}; page[i].open(725, 1000, s[rand() % many]); int n = 0; for (int c = 0; c < page[i].across * page[i].down && n < page[i].slots; ++c) if (rand() % 8) page[i].slotOf[c] = int16_t(n++); }
        screen.paper = &page[0]; screen.under = &page[1]; screen.ground = 0x1234; screen.x = rand() % 300 - 20; screen.y = rand() % 500 - 20; screen.underX = rand() % 300 - 20; screen.underY = rand() % 500 - 20;
        const int a = rand() % (ManualLeaf::Life + 1), step = rand() % 7 - 3, b = std::clamp(a + step, 0, int(ManualLeaf::Life)); screen.edgeWas = edgeAt(a); screen.edge = edgeAt(b);
        page[0].show(all[0], screen.x, screen.y, 0, 256, screen.ground); page[1].show(all[1], screen.underX, screen.underY, 0, 256, screen.ground);
        for (auto &d : blocks) d = u16(rand()); memcpy(want, blocks, sizeof want);
        const int now = screen.edge, from = std::clamp(std::min(screen.edgeWas, now) - Round - Near, 0, 256), to = std::clamp(std::max(screen.edgeWas, now) + Round + Shade, 0, 256);
        for (int row = 0; row < Rows; ++row) for (int c = from; c < to; ++c) {
            const int at = ((row >> 6) * 4 + (c >> 6)) * 4096 + (row & 63) * 64 + (c & 63), d = c - now;
            const auto in = [&](u16 dot, int light) { return dot == screen.ground ? dot : ManualLeaf::dim(dot, std::min(32, light)); };      // where there is no page there is no shade
            want[at] = d < -Round ? in(all[0][at], 32 - Near - Round - d) : d >= Round ? in(all[1][at], 32 - Shade + d - Round) : u16(0x8000 | (31 - (d < 0 ? d * d / 24 : d * d / 9)) * 0x421);
        }
        toldDots = 0; for (int r = 0, e; r < Rows; r = e) { e = std::min(Rows, r + 1 + rand() % 90); leafOver(blocks, r, e); }
        told += toldDots; dots += (to - from) * Rows; ++leaves;
        if (toldDots > (Near + Shade) * Rows) { printf("told dot by dot: %d, with %d in the shade (leaf %d to %d)\n", toldDots, (Near + Shade) * Rows, a, b); return 1; }
        for (int at = 0; at < 12 * 4096; ++at) if (blocks[at] != want[at]) { printf("leaf %d to %d: column %d, row %d is %04x, not %04x\n", a, b, (at >> 12) % 4 * 64 + at % 64, (at >> 14) * 64 + (at >> 6) % 64, blocks[at], want[at]); return 1; }
    }
    printf("manual_shade_test: %d leaves, every dot as told one by one; %ld %% of them were\n", leaves, told * 100 / dots); return 0;
}
'''
def run(reading):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        for n, t in STUBS.items(): (d / n).parent.mkdir(exist_ok=True); (d / n).write_text(t)
        paper = (SRC / 'manualPaper.h').read_text(); a = 'if (light) for (int k = 0; k < q.n; ++k) to[k]'; assert paper.count(a) == 1
        (d / 'manualPaper.h').write_text(paper.replace(a, 'if (light) toldDots += q.n; if (light) for (int k = 0; k < q.n; ++k) to[k]').replace('struct ManualPaper {', 'inline int toldDots = 0;\nstruct ManualPaper {', 1)); (d / 'manualReading.h').write_text(reading)
        subprocess.run(['c++', '-std=c++20', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', str(d), '-I', str(SRC), str(d / 'main.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
good = (SRC / 'manualReading.h').read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('all of the page told dot by dot (until 25 December)', 'near = std::clamp(now - Round - Near, from, left)', 'near = from'), ('its shade a dot short', 'clear = std::clamp(now + Round + Shade, right, to)', 'clear = std::clamp(now + Round + Shade - 6, right, to)'),
                   ('the page beside the leaf left out', 'if (clear < to) screen.under->show', 'if (clear < 0) screen.under->show')):
    assert good.count(a) == 1, name; b = run(good.replace(a, b)); assert b.returncode, name + ': not noticed'
print('three broken ones refused')
