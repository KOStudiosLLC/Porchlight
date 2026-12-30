#!/usr/bin/env python3
"""The picture of Home's page that the loader shows at the next tap (graphics/pageCompose.h), on the host.

40 invented screens (sprites of every shape, size, turn, colour kind and priority, over each other and over every edge; both layers,
scrolled; the base picture as rows or as sprites) against a second model of the hardware's rules, dot by dot; what it refuses to paint;
the number that tells two pictures apart, the same as the loader's. ASan and UBSan.
Negative controls: copies of the header with one rule wrong each must fail the same test.
Needs a host C++ compiler only."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
HEADER = HERE.parents[1] / 'romsel_dsimenutheme/arm9/source/graphics/pageCompose.h'
ABI = HERE.parents[1] / 'universal/home_guest/include'
MUTANTS = [
    ('the last sprite in front', 'for (int i = 127; i >= 0; --i)', 'for (int i = 0; i < 128; ++i)'),
    ('the text under the marks', 'if (priority == 0) {', 'if (priority == 1) {'),
    ('no sprite upside down', 'if (p.flip & 2) v = p.h - 1 - v;', ''),
    ('no sprite turned round', 'back = p.flip & 1;', 'back = 0;'),
    ('nothing comes in from the left', 'if (p.x >= 256) p.x -= 512;', ''),
    ('nothing comes in from above', 'if (p.y + high > 256) p.y -= 256;', ''),
    ('a bitmap at blend 0 is seen', 'if (p.row == 0) continue;', 'if (p.row == 0) p.row = 15;'),
    ('a zoomed sprite is painted as it is', 'if ((a0 & 0x0100) || (a0 & 0x1000)', 'if ((a0 & 0x1000)'),
    ('a double-size sprite is only as big as its picture', '(a0 & 0x0300) == 0x0300 ? 2 : 1', '1'),
    ('the text is not scrolled', '(y + s.textDown)', '(y)'),
    ('the panel is not turned', 'entry & 0x0800 ? 7 - (v & 7) : v & 7', 'v & 7'),
    ('the holes of the base picture are black', 'base && (base[x] & 0x8000) ? base[x] : plain', 'base ? base[x] | 0x8000 : plain'),
    ('a sum that forgets the order', '(from << 5 | from >> 27) * 5 + dots[i]', 'from + dots[i]'),
    ('another sum than the loader makes', '(from << 5 | from >> 27) * 5 + dots[i]', '(from << 5 | from >> 27) * 3 + dots[i]'),
]
def run(d, text):
    (d / 'pageCompose.h').write_text(text)
    subprocess.run(['c++', '-std=c++20', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', d, '-I', ABI, '-o', d / 't', HERE / 'page_compose_test.cpp'], check=True)
    r = subprocess.run([d / 't'], capture_output=True, text=True)
    return r.returncode, r.stdout.strip()
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    source = HEADER.read_text()
    code, said = run(t, source)
    if code: sys.exit('FAIL page_compose_test: ' + said)
    for name, old, new in MUTANTS:
        if source.count(old) != 1: sys.exit(f'FAIL page_compose_test: the control "{name}" finds its line {source.count(old)} times')
        code, said = run(t, source.replace(old, new))
        if not code: sys.exit(f'FAIL page_compose_test: nobody sees "{name}"')
print(f'page compose: ok, {len(MUTANTS)} controls seen')
