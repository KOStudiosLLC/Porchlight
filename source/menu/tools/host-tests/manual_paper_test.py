#!/usr/bin/env python3
"""The manual's page on the lower screen, and thirteen broken ones that must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def run(text):
    with tempfile.TemporaryDirectory() as d:
        for n in ('manualLeaf.h', 'manualTiles.h', 'manualPacked.h', 'manualPack.h', 'gameCoverView.h', 'manualPageRaster.h'): (Path(d) / n).write_text((SRC / n).read_text())
        (Path(d) / 'manualPaper.h').write_text(text); test = (ROOT / 'tools/host-tests/manual_paper_test.cpp').read_text().replace('../../romsel_dsimenutheme/arm9/source/', ''); (Path(d) / 't.cpp').write_text(test)
        subprocess.run(['c++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', d, d + '/t.cpp', '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
good = SRC.joinpath('manualPaper.h').read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('a seam between two cells', 'cell - ix, width - p', 'cell - ix + 1, width - p'), ('a cell in view is given away', 'if ((keep || cells[i].state != Ready) && b.has(cells[i].at, across)) continue;', ''), ('dots left out when the page gets smaller', 'h[j][1] = (f + g) * 2;', 'h[j][1] = f * 4;'),
    ('a new page gets clear in patches', 'seen && fresh ? take(x, y, -1, true) : -1', '-1'),
    ('a page gets clear in patches as it slides, where there is little room', '(waits && find(x, y, -1, true) < 0) || ', ''),
    ('the soft page lies beside the sharp one', 'px * du + s.x * 256', 'px * du'), ('the step across is too coarse', 's.wide * 256 / width', '(s.wide / width) * 256'), ('what is beside the page gets into it', 's.x > 0 ? 65536 : 0', '0'),
    ('the pieces of a cell lie on each other', ': tile + partGot', ': tile'), ('a piece is read from the wrong place', '* ManualTiles::TilePixels + partGot)', '* ManualTiles::TilePixels)'),
    ('the page keeps its colours under a filter', 'ManualTiles::seen(to, n, filter);', ''),
    ('half a cell of one page is finished with another', 'if (next < 0) { partAt = -1; partGot = 0; return 0; }', 'if (next < 0) return 0;'),
    ('a page opens in the middle of its lines', '(sum[s.width] + 49) / 50', 'sum[s.width] / 3')):
    assert good.count(a) == 1, name; assert run(good.replace(a, b)).returncode, name + ': not noticed'
print('thirteen broken ones refused')
