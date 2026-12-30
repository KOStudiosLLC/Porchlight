#!/usr/bin/env python3
"""The 3D folder's face follows its bottom tile: in step, rigid, still when the
art is still, and at a measured cost.

The owner, 2026-09-19: the bottom tile animates while the 3D folder's face stays
on its first frame. 2026-09-22: the 2D folder tile asset on the side of the 3D
folder, "ideally animated". His standing rules for it: 2D art on a 3D object is
placed, never warped; a flip is not an animation ("extremely lazy", 09-19); and
the menu stays fast.

nav_folder_face_test.cpp runs the product's own code - the banner sequencer,
the sidecar decision in getGameInfo(), navPageReset(), the scene's faceFrame(),
NavFolderFace and NavObject - under ASan/UBSan and checks:

  in step   on every tick, at 1, 2 and 3 VBlanks a tick, the face shows exactly
            the picture the tile draws (bitmap, palette line, H/V flips), and
            changes exactly as often as the tile does; a folder staged behind
            another one is on its tile's frame the moment it is visible
  placed    at idle, Enter and Back poses the face drawn from an animated frame
            is pixel for pixel the still-art path drawing that picture; with a
            texture of texel coordinates every pixel the art face writes is one
            texel, never blended, never running backwards (nearest, rigid)
  whole     at rest, through a whole idle cycle, all 32 x 32 texels are drawn,
            each exactly 1 px across and down (X16: restoring the projected UV
            mapping gives uneven 1/2-pixel runs - the negative control)
  plaque    the App plaque's icon follows the same whole-icon rule: all 32 x 32
            texels at rest through a whole idle cycle (its old projected
            grid is a negative control too)
  centred   at rest the art's centre, carried back into the leaf's own units
            through the leaf face's projection, is the leaf face's centre within
            one texel, and the art is 32 x 32 units there; it stays so through
            arrival, Enter and Back (the old place - two units high, one right,
            standing a unit off the leaf - is the negative control)
  still     a flip-only sidecar, a bad CRC, a short file, an .argv PNG and
            animation switched off each leave the face on the still icon for
            600 VBlanks; a genuine ROM flip still plays on its own tile
  reuse     an entry clear, a page reset or a new sequence in the slot lets the
            face go before anything of the new entry can reach it
  back      the charge stays placement only (no render for a new frame); the
            folder stood back up catches up at once; a folder arriving behind
            the hop follows its own tile
  restart   a new frame changes no spring, paper or latch, and asks for a
            repaint; the same picture at another index does not
  reset     another owner takes the top screen and gives it back: the face
            picks up again with no new announcement
  repaints  at the DSi's cadence (a paint every 2nd VBlank) the face adds none
  look      where the tree has lane/power-huh's POWER-tap look: the face stays on
            the tile through a look, adds no paint, and the folder comes back
            pixel for pixel (a tree with navObjectLook.h must run this, not skip it)

Then the product glue it stands in for is checked against navObjectScene.cpp's
text, eleven mutants of the product code must each make it FAIL, and the cost
is MEASURED on the ARM9's own instruction set: the refresh and the paint are
compiled with devkitARM as the ROM compiles them and run in the tree's
ARM946E-S simulator (case_raster/armsim). The budget it holds them to is the
cost this change states:

  a tick with no new tile frame   <= 150 cycles       (measured 69)
  a tick where the tile stepped   <= 15,000 cycles    (measured ~10.7-12.8k)
  the paint that shows the frame  identical to the still face's, cycle for cycle

Needs clang++ and devkitARM (/opt/devkitpro); nothing outside this tree.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import contextlib, io, pathlib, random, shutil, struct, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ARM9 = ROOT / 'romsel_dsimenutheme' / 'arm9'
CXX_ARM = '/opt/devkitpro/devkitARM/bin/arm-none-eabi-g++'
ARM_FLAGS = ['-O2', '-march=armv5te', '-mtune=arm946e-s', '-marm', '-fomit-frame-pointer', '-ffast-math',
             '-fno-rtti', '-fno-exceptions', '-std=gnu++17', '-fpermissive', '-DARM9',
             '-nostartfiles', '-nostdlib', '-Wl,--no-warn-rwx-segments']
CLOCK = 133.056e6
BUDGET_IDLE, BUDGET_STEP = 150, 15000


def fail(msg):
    print(f'FAIL nav_folder_face_test: {msg}')
    sys.exit(1)


def braced(text, opener):
    """From `opener` to the brace that closes the first one it opens."""
    start = text.index(opener)
    begin = text.index('{', start)
    depth = 0
    for i in range(begin, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    fail(f'unterminated block after {opener!r}')


def extract(src):
    banner = (src / 'ndsheaderbanner.cpp').read_text()
    banner = banner[banner.index('void grabBannerSequence(int iconnum)'):]
    banner = banner.replace(braced(banner, 'void bannerSlotsInOrder(const SlotOrder &order) {'), '')   # the row in another order: nav_row_order_test
    icons = (src / 'iconTitle.cpp').read_text()
    keep = braced(icons, 'static void keepBanner(int num, int language) {')
    info = braced(icons, 'void getGameInfo(')
    side = braced(info, 'if (!argvHadPng && ms().animateDsiIcons && read == NDS_BANNER_SIZE_DSi) {')
    scene = (src / 'navObjectScene.cpp').read_text()
    frame = braced(scene, 'NavFolderFace::Frame faceFrame(int slot)')
    reset = braced((src / 'fileBrowse.cpp').read_text(), 'void navPageReset(int entries)')
    return (banner + '\n' + keep + '\nvoid sidecarDecision(int num, bool argvHadPng, size_t read) {\n'
            '    sNDSBannerSlot &banner = bnriconTile[num];\n' + side + '\n}\n' + frame + '\n' + reset + '\n')


HELD_ACTIONS = ('void navHeldSelect(const u16 *other)', 'void navHeldLand(const u16 *other, bool whole)', 'void navHeldDrop()')


def glue_checks(src):
    """The test's sceneSelect()/sceneTick() must be what the product does."""
    scene = (src / 'navObjectScene.cpp').read_text()
    select = braced(scene, 'void navObjectSelect(')
    block = ('    if (slotOk && boxOk && !flatArtShown && ((k == NavObject::Kind::Folder && customIcon) || k == NavObject::Kind::App)) {\n'
             '        const NavFolderFace::Frame f = faceFrame(iconSlot);\n'
             '        src.icon = f.bytes; src.iconPalette = f.palette; src.iconFlipX = f.flipX; src.iconFlipY = f.flipY;\n'
             '        folderFace.bind(id, iconSlot, f.epoch);\n'
             '    } else folderFace.clear();\n')
    if block not in select:
        fail("navObjectSelect()'s face block is not the one this test stands in for")
    if select.index(block) > select.index('state.select(k, id, src, flatArtShown);'):
        fail('navObjectSelect() binds the face after selecting')
    tick = braced(scene, 'bool navObjectTick(')
    # Since the POWER-tap look (lane/power-huh-v2), navObjectTick() records the VBlank
    # the object owned the arena and leaves the tick itself to objectTick().
    body = 'static bool objectTick(int elapsed, u16 *frame, u8 *alpha) {'
    if 'objectTick(elapsed, frame, alpha);' in tick and body in scene:
        tick = braced(scene, body)
    refresh = 'if (folderFace.bound()) folderFace.refresh(state, faceFrame(folderFace.slot));'
    if refresh not in tick or tick.index(refresh) > tick.index('const bool active = state.tick(elapsed, backdropReady && !topBoxBusy());'):
        fail("navObjectTick() does not refresh the face before the tick")
    if 'folderFace.clear();' not in braced(scene, 'void navObjectRelease()'):
        fail('navObjectRelease() keeps the face bound')
    if 'void navObjectReset() { state.reset(); topBoxUnready(); }' not in scene:
        fail('navObjectReset() changed; this test expects it to keep the face bound')
    for held in HELD_ACTIONS:   # the held game's card has no face: let go before the object changes
        body = braced(scene, held)
        if not 0 <= body.find('folderFace.clear();') < body.find('state.'):
            fail(f'the held card keeps the face bound: {held}')
    if 'void navObjectTaken() {\n    folderFace.clear(); state.unwant(); state.reset();' not in scene:   # the picture left by itself: released, like navObjectRelease()
        fail('navObjectTaken() keeps the face bound')
    # The folder of 24 December 2026 (navFolderPop.h) takes its tile's picture by the same binding, in one line of its own.
    pop = 'if (folderFace.bound() && NavFolderPop::wanted()) { NavFolderPop::Face pop; folderFace.refresh(pop, faceFrame(folderFace.slot)); }'
    uses = scene.replace(pop, '', 1).count('folderFace.')
    if uses != 10:
        fail(f'the scene uses the face binding {uses} times, this test stands in for 10')


def glue_controls(work):
    """The held card's three ways, each with its clear() taken out: glue_checks() must name it."""
    src = ARM9 / 'source'
    for signature in HELD_ACTIONS:
        held = signature.split('(')[0].split()[1]
        copy = work / ('glue-' + held)
        copy.mkdir()
        for f in src.iterdir():
            if f.name != 'navObjectScene.cpp':
                (copy / f.name).symlink_to(f)
        scene = (src / 'navObjectScene.cpp').read_text()
        body = braced(scene, signature)
        if scene.count(body) != 1 or body.count('folderFace.clear();') != 1:
            fail(f'control: {held}() clears the face {body.count("folderFace.clear();")} times, wanted once')
        (copy / 'navObjectScene.cpp').write_text(scene.replace(body, body.replace('folderFace.clear();', '')))
        said = io.StringIO()
        try:
            with contextlib.redirect_stdout(said):
                glue_checks(copy)
        except SystemExit:
            pass
        if f'the held card keeps the face bound: {signature}' not in said.getvalue():
            fail(f'control not caught: {held}() keeps the face bound ({said.getvalue().strip()})')
        print(f'control caught: {held}() keeps the face bound')


def build_and_run(arm9, work, name, sanitize=True):
    src, inc = arm9 / 'source', arm9 / 'include'
    d = work / name
    d.mkdir(parents=True, exist_ok=True)
    (d / 'face_extract.inc').write_text(extract(src))
    flags = ['-std=c++17', '-g', '-w', '-I', str(d), '-I', str(HERE / 'shim'), '-I', str(src), '-I', str(inc)]
    # A tree with the POWER-tap look must run the look section (J), not skip it.
    if (src / 'navObjectLook.h').exists():
        flags.append('-DFACE_EXPECT_LOOK=1')
    flags += ['-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'] if sanitize else ['-O1']
    exe = d / 'face_test'
    r = subprocess.run(['clang++', *flags, str(HERE / 'nav_folder_face_test.cpp'), '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, r.stderr
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


# Each must make the test fail: the property it breaks is named.
MUTANTS = [
    ('the face ignores the tile\'s vertical flip', 'source/navObjectMotion.h',
     'const int sy = src.iconFlipY ? Icon - 1 - y : y;', 'const int sy = y;'),
    ('the face ignores the tile\'s horizontal flip', 'source/navObjectMotion.h',
     'if (!src.iconFlipX) {', 'if (true) {'),
    ('the face also changes during Back\'s charge', 'source/navObjectMotion.h',
     'if (target == &current() && leaving) return false;', ''),
    ('a refilled slot keeps its binding', 'include/navFolderFace.h',
     'if (f.epoch != epoch) { clear(); return false; }', ''),
    ('a new frame asks for no repaint', 'source/navObjectMotion.h',
     'k ^= current().iconRevision * 2146121005u;', ''),
    ('a flip-only sidecar animates', 'source/iconTitle.cpp',
     'bannerRead.crc[3] == crc16 && sidecarBannerChangesImage(banner.dsi_seq)', 'bannerRead.crc[3] == crc16'),
    ('the face plays frames the tile does not', 'include/navFolderFace.h',
     'if (playing && dsiIcon && dsiPalette', 'if (dsiIcon && dsiPalette'),
    ('a reset loses the tile\'s frame', 'source/navObjectMotion.h',
     '        take(wantedSource);\n', ''),
    # 2026-12-17: the folder's face is printed on its leaf, one picture pixel per
    # screen pixel at the rest size. At the leaf's own 1.5 px a unit it is half as big again.
    ('the folder\'s face is 48 pixels again', 'source/navObjectMotion.h',
     'h = IconArtHalf * Sub * Max / RestScale;', 'h = IconArtHalf * Sub;'),
    # Removing the plaque's native-grid call reproduces v59e42's alternating 1/2-pixel runs.
    ('the App plaque rests on the old projected UV grid', 'source/navObjectMotion.h',
     'if (b.count > before) nativeIconGrid(b.faces[before], projectV({0,0,-1}, pose, 0, 0), pose.presence);', ''),
    # The negative control for the centring: the old place, a unit in front of the
    # leaf, centred at (1, 1) - two units high of the leaf's centre, one right.
    ('the art sits where it did (top aligned, one unit right)', 'source/navObjectMotion.h',
     '        const int cx = FaceArtCentreX * Sub, cy = FaceArtCentreYSub - NAV_FOLDER_FACE_LIFT, h = IconArtHalf * Sub * Max / RestScale;\n'
     '        auto FA = [&](int x, int y) { return hingeX(V{x, y, FrontOuterZ * Sub}, CreaseY * Sub, InnerZ * Sub, a[0], a[1]); };',
     '        const int cx = 1 * Sub, cy = 1 * Sub, h = IconArtHalf * Sub * Max / RestScale;\n'
     '        auto FA = [&](int x, int y) { return hingeX(V{x, y, (FrontOuterZ - 1) * Sub}, CreaseY * Sub, InnerZ * Sub, a[0], a[1]); };'),
]


def mutants(work):
    caught = 0
    for i, (what, rel, old, new) in enumerate(MUTANTS):
        m = work / f'mutant{i}'
        shutil.copytree(ARM9 / 'source', m / 'arm9' / 'source')
        shutil.copytree(ARM9 / 'include', m / 'arm9' / 'include')
        f = m / 'arm9' / rel
        text = f.read_text()
        if text.count(old) != 1:
            fail(f'mutant "{what}": its target text is not in {rel} exactly once (update MUTANTS)')
        f.write_text(text.replace(old, new))
        rc, out = build_and_run(m / 'arm9', m, 'run', sanitize=False)
        if rc is None:
            fail(f'mutant "{what}" does not build:\n{out[-2000:]}')
        if rc == 0:
            fail(f'mutant "{what}" PASSED: the test does not catch it')
        caught += 1
        first = next((l.strip() for l in out.splitlines() if 'FAIL:' in l), '')
        print(f'  mutant: {what} - fails as it must ({out.count("FAIL:")} failing checks; first: {first[6:150]})')
    return caught


def cost(work):
    """The refresh and the paint on the ARM9 (armsim, ARM946E-S cycle model)."""
    if not pathlib.Path(CXX_ARM).exists():
        fail(f'devkitARM not found at {CXX_ARM}: the cost cannot be measured')
    sys.dont_write_bytecode = True   # nothing written into the tree
    sys.path.insert(0, str(HERE / 'case_raster' / 'armsim'))
    import armsim
    elf_path = work / 'face.elf'
    r = subprocess.run([CXX_ARM, *ARM_FLAGS, '-I', str(ARM9 / 'source'), '-I', str(ARM9 / 'include'), '-I', str(HERE / 'case_raster'),
                        '-T', str(HERE / 'case_raster' / 'armsim' / 'link.ld'), str(HERE / 'nav_folder_face_armcost.cpp'), '-lgcc',
                        '-o', str(elf_path)], capture_output=True, text=True)
    if r.returncode:
        fail('the ARM9 cost driver does not build:\n' + r.stderr[-3000:])
    elf = armsim.ELF(str(elf_path))
    sim = armsim.Sim(elf)
    stack = 0x021F0000
    for nm, addr, data in elf.sections:
        if nm == '.init_array':
            for (fp,) in struct.iter_unpack('<I', data):
                sim.call(fp, [], stack)
    ART, PAL, FRAME, PX, AL = 0x02300000, 0x02302000, 0x02303000, 0x02400000, 0x02420000
    rnd = random.Random(20260922)
    for f in range(8):
        sim.write(ART + f * 512, bytes(rnd.randrange(256) for _ in range(512)))
        sim.write(PAL + f * 32, b''.join(struct.pack('<H', 0x8000 | rnd.randrange(0x8000)) for _ in range(16)))

    def call(name, args):
        sim.cycles = sim.instructions = 0
        sim.call(elf.symbol(name), args, stack)
        return sim.cycles, sim.instructions, sim.r[0]

    def offer(bitmap, line, fx=0, fy=0):
        sim.write(FRAME, struct.pack('<IIIbbBB', ART + bitmap * 512, PAL + line * 32, 1, bitmap, line, fx, fy))
        return call('faceRefresh', [FRAME])

    call('faceSetup', [ART, PAL])
    if not call('faceVisible', [])[2]:
        fail('the cost driver\'s folder never reached the stage')
    rows = []
    rows.append(('bound: first offer, same picture', *offer(0, 0)))
    rows.append(('a tick, the tile has not stepped', *offer(0, 0)))
    rows.append(('the tile stepped: new bitmap', *offer(1, 0)))
    rows.append(('the tile stepped: palette line only', *offer(1, 2)))
    rows.append(('the tile stepped: a flip', *offer(1, 2, 1, 0)))
    rows.append(('the tile stepped: H+V flip, new bitmap', *offer(4, 5, 1, 1)))
    rows.append(('a tick, the tile has not stepped', *offer(4, 5, 1, 1)))
    k0 = call('faceKey', [])[2]
    call('facePaint', [PX, AL])   # the soft shadow is worked out with the first picture and kept: the two that are compared both find it there
    p1 = call('facePaint', [PX, AL])
    frame1 = sim.read(PX, 192 * 152 * 2)
    rows.append(('the tile stepped: new bitmap', *offer(6, 1)))
    if call('faceKey', [])[2] == k0:
        fail('the ARM build of a new frame did not change the paint key')
    p2 = call('facePaint', [PX, AL])
    if sim.read(PX, 192 * 152 * 2) == frame1:
        fail('the ARM build painted the same picture for two different frames')
    print(f'  cost on the ARM9 (armsim, ARM946E-S, cache-hit memory, {CLOCK / 1e6:.0f} MHz):')
    for what, cyc, ins, _ in rows:
        print(f'    {what:<40} {cyc:7d} cycles {ins:7d} instructions {cyc / CLOCK * 1e6:7.1f} us')
    print(f'    {"the paint, frame A / frame B":<40} {p1[0]:7d} / {p2[0]} cycles ({p1[1]} / {p2[1]} instructions)')
    idle = max(c for w, c, *_ in rows if 'not stepped' in w)
    step = max(c for w, c, *_ in rows if 'stepped:' in w)
    if idle > BUDGET_IDLE:
        fail(f'a tick with no new frame costs {idle} cycles (budget {BUDGET_IDLE})')
    if step > BUDGET_STEP:
        fail(f'a tile step costs {step} cycles (budget {BUDGET_STEP})')
    if p1[0] != p2[0]:
        fail(f'the paint costs {p1[0]} cycles for one frame and {p2[0]} for another: the face is not the still-art path')
    return idle, step, p1[0], max(ins for w, c, ins, _ in rows if 'stepped:' in w), p1[1]


def main():
    work = pathlib.Path(tempfile.mkdtemp(prefix='folder-face-'))
    try:
        glue_checks(ARM9 / 'source')
        glue_controls(work)
        rc, out = build_and_run(ARM9, work, 'main')
        if rc is None:
            fail('the test does not build:\n' + out[-4000:])
        sys.stdout.write(out)
        if rc != 0:
            fail('see the checks above')
        repaints = [l for l in out.splitlines() if l.startswith('REPAINTS ')]
        caught = mutants(work)
        idle, step, paint, stepIns, paintIns = cost(work)
        print(f'PASS nav_folder_face_test: face in step with its tile at every cadence, placed like the still art, '
              f'whole and centred, the App plaque whole, still for flip-only and every still case, slot reuse and Back held, {caught} mutants caught; '
              f'cost {idle} cycles a tick, {step} cycles ({stepIns} instructions) when the tile steps, paint unchanged '
              f'({paint} cycles either frame)')
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == '__main__':
    main()
