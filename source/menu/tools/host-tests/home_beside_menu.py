"""Home's case beside the menu's, from the harness's lines (case_power_tap/harness.cpp): used by home_case_store_test.py and home_case_preparation_test.py.

The state is compared at every tick. Not in it: how far the contents are read (the menu reads ahead, Home has no memory for that), and what
is marked and available inside a case that is closed. The picture is compared at every tick with the case closed: the menu draws the open
case straight on the stage (gameCase.cpp, bodyStageOpen), which this harness has not, so its arena is no picture of it then; Home's must
move there. The open case itself, menu and Home, is compared on the console's own code by the emulator's checks."""

def ready_sleeve(directory, harness):
    """Give both renderers the same full sleeve on the same tick. On a cold
    read the menu uses 8 KiB chunks alongside its music, Home uses 24 KiB.
    Exercise both cold readers separately without changing their clocks."""
    stub = directory / 'gameCaseHost.h'
    code = stub.read_text()
    before = 'const u16 *inHand(const char *) { return nullptr; }'
    assert code.count(before) == 1
    stub.write_text(code.replace(before, r"""
bool readySleeve = false;
const u16 *inHand(const char *key) {
    if (!readySleeve) return nullptr;
    static u16 pixels[TexturePixels];
    char file[96]; path(file, sizeof file, key);
    FILE *f = fopen(file, "rb");
    assert(f && !fseek(f, 32, SEEK_SET));
    assert(fread(pixels, sizeof pixels, 1, f) == 1 && fgetc(f) == EOF);
    fclose(f);
    return pixels;
}"""))

    before = 'const std::string spec = argv[4];'
    assert harness.count(before) == 1
    return harness.replace(before, 'GameCaseDrawn::readySleeve = argc == 6 && !strcmp(argv[5], "ready"); ' + before)


def cold_arrivals(run):
    """Real file reads, including a second selection while the first case stands.
    Count the wait separately and compare the whole entrance scale curve."""
    curves = {}
    for label, limit in [('menu', 11), ('home', 5)]:
        rc, log = run(label, 'browse-next-game')
        assert rc == 0, (label, rc, log[-400:])
        frames = [state(line)[0] for line in lines(log, 'U')]
        assert len(frames) == 260
        for tid, start, stop in [('ABCE', 0, 170), ('CRDE', 170, 260)]:
            row = frames[start:stop]
            first = next(i for i, f in enumerate(row) if f['cur'] == tid and int(f['scale']))
            # The first case takes 13 ticks to get out of the way.
            assert first <= limit + (13 if start else 0), (label, tid, first)
            sizes = [int(f['scale']) for f in row[first:]]
            end = sizes.index(4096)
            assert 0 < end <= 16 and sizes == sorted(sizes) and sizes[-1] == 4096, (label, tid, sizes)
            assert all(f['cur'] == tid for f in row[first:])
            curves[label, tid] = sizes[:end + 1]
            print('cold', label, tid, 'arrives', first, 'settled', first + end)
    assert len(set(map(tuple, curves.values()))) == 1, curves


def lines(text, tag): return [l for l in text.splitlines() if l.startswith(tag + ' ')]

def state(line):
    s = dict(x.split('=', 1) for x in line.split()[2:]); s.pop('contents'); inside = s['interior'].split('/')
    is_open = inside[0] != '0' or inside[3] != '0'                 # a view, or the lid on its way
    if not is_open: inside[1] = inside[2] = '-'
    s['interior'] = '/'.join(inside); return s, is_open

def compare(menu, home, scenario):
    """ticks, and at how many of them the pictures were compared"""
    states = [[state(l) for l in lines(t, 'U')] for t in (menu, home)]; pictures = [lines(t, 'V') for t in (menu, home)]
    assert len(states[0]) == len(states[1]) == len(pictures[0]) == len(pictures[1]) > 0, scenario
    closed = moving = 0; seen = set()
    for t, (a, b, p, q) in enumerate(zip(*states, *pictures)):
        assert a == b, ('state mismatch between Home and the menu', scenario, t, {k: (a[0][k], b[0][k]) for k in a[0] if a[0][k] != b[0][k]})
        if a[1]: moving += 1; seen.add(q.split(' ', 2)[2]); continue
        assert p == q, ('picture mismatch between Home and the menu', scenario, t); closed += 1
    assert not moving or len(seen) * 2 > moving, ('the open case stands still in Home', scenario, len(seen), moving)
    return len(pictures[0]), closed
