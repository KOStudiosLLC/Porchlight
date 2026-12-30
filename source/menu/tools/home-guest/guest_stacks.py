#!/usr/bin/env python3
"""Guest image check 5 (stacks): every stack a guest runs on fits, or cannot
overflow silently. Called by guest_image_check.py at every guest build; also
runnable on its own:

    guest_stacks.py <guest.elf>

A guest's stacks live in lent memory (universal/arm9/ds9_guest.ld), where an
overflow would write the guest's own data without a sound. So:

  main (SYS)  opens lent_hi: its lowest byte is HGA_LENT_HI_BASE, directly above
              the arena, which the session MPU makes read-only, so an overflow
              aborts instead of writing. It keeps at least the normal menu's
              floor (irq_stack_guard.MAIN_STACK_FLOOR: the deepest main-thread SP
              measured in the emulator plus 25%).
  IRQ         the interrupt handlers' worst case, bounded from the linked image
              by the analyzer of tools/host-tests/irq_stack_guard.py (the same
              rules, prunes and recursion bounds as the normal menu's guard),
              from the guest's IRQ entry (__hg_irq_entry) plus the BIOS frame the
              supervisor's tail dispatcher leaves on SP_irq (homeGuestAbi.h
              section 5: the BIOS pushes r0-r3, r12 and lr; the tail pushes
              nothing), plus the guard's headroom, must fit.
  SVC         at least SVC_FLOOR (Calico's own SVC stack is 64 bytes: the BIOS's
              SWI frames only; a thread switch loads SP_svc, it pushes nothing).
  order       SYS, SVC, IRQ, contiguous: an IRQ or SVC overflow reaches the
              runtime's canary first (hgStartup.c; HG_FAULT_STACK at exit).
  model       the IRQ entry calls the handler once, through a register, and
              changes no mode or interrupt state before it (the handlers run on
              the IRQ stack with interrupts off).

  presenter   (Stage 3, when the image has the display backend's presenter
              thread, hgVideo.c presenterMain): its worst case from its entry,
              with the analyzer's rules and prunes, plus the supervisor's
              present()/present2() it calls through the boot block (a fixed
              PRESENT_FRAME: the same analyzer measures 80/64 bytes on the
              s3f2 supervisor's hsvPresent/hsvPresent2), the thread-local
              storage attached from the stack top (Calico: the impure data's
              512 bytes while the image has no TLS segment), Calico's 16 bytes
              for BIOS calls and the headroom, must fit its stack
              (s_presenterStack, lent memory: an overflow would write the
              guest's own data without a sound).

Negative controls run every time and must each fail: Calico's stock 256-byte
IRQ stack; a leaf frame one word too big for the IRQ stack; a main stack below
its floor; a main stack moved off the arena's edge; the entry's handler call
left unresolved; the presenter's stack one word under what it needs; its
present() call left unresolved.
"""
import collections
import importlib.util
import re
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GUARD_PATH = ROOT / 'tools' / 'host-tests' / 'irq_stack_guard.py'
ABI_H = ROOT / 'universal' / 'home_guest' / 'include' / 'homeGuestAbi.h'

ENTRY = '__hg_irq_entry'
BIOS_IRQ_FRAME = 24    # the BIOS's push {r0-r3, r12, lr} before it calls [DTCM+3FFCh]
SVC_FLOOR = 256        # 4 x Calico's 64-byte SVC stack
LAYOUT_SYMBOLS = ['__hg_stack_sys_lo', '__hg_sp_usr', '__hg_stack_svc_lo', '__hg_sp_svc',
                  '__hg_stack_irq_lo', '__hg_sp_irq']
# The guest-only edge the normal guard prunes for Calico's own entry.
GUEST_PRUNES = {
    (ENTRY, 'armContextLoadFromSvc'): (
        'thread switch after the handler: the IRQ entry has dropped its frame and the BIOS frame, '
        'and armContextLoadFromSvc runs in SVC mode'),
    ('*', '__hg_leave'): (
        'leaving Home (hgExit, from any mode): loads the supervisor\'s saved SP of every mode and returns '
        'to the entry frame; nothing after it runs on a guest stack. hgExit\'s own frame is still counted'),
}


# navFolderPopWhole.cpp is built with far calls (its page lies 8 MB from the image). Two functions of it keep the address of
# a library function on their stack, where the analyzer does not follow it. Read from the code, 26 Dec 2026.
FOLDER_PAGE_CALLS = {
    '_ZN17NavFolderPopWhole5underEPtPKti': ['memcpy'],
    '_ZN17NavFolderPopWholeL7throughEPtPKtS2_S2_i': ['__divsi3'],
}

PRESENTER_ENTRY = 'presenterMain'
PRESENTER_STACK = 's_presenterStack'
PRESENT_CALLERS = ('hgTopPublish', 'hgOtherPublish')   # the call through boot->present / boot->present2
PRESENT_FRAME = 256      # the supervisor's present()/present2(): 80/64 bytes measured (s3f2), with margin
THREAD_TLS = 512         # threadGetLocalStorageSize(): the impure data (no TLS segment in the image)
THREAD_BIOS = 16         # Calico reserves 16 bytes of every thread stack for BIOS calls


def sym_sizes(symtext):
    out = {}
    for line in symtext.splitlines():
        p = line.split()
        if len(p) >= 8 and p[0].endswith(':'):
            try:
                out.setdefault(p[7], (int(p[1], 16), int(p[2], 0), p[4]))
            except ValueError:
                pass
    return out


def presenter_need(g, img, drop_present_rule=False):
    """Worst case of the presenter thread from its entry, in bytes (and problems)."""
    rules = dict(g.RULES)
    if not drop_present_rule:
        for n in PRESENT_CALLERS:
            rules[n] = (('supervisor-present', PRESENT_FRAME),
                        "the supervisor's present()/present2(), reached through the boot block")
    prunes = dict(g.PRUNES)
    prunes.update(GUEST_PRUNES)
    saved = dict(img.extra_frame)
    try:
        if not drop_present_rule:
            for n in PRESENT_CALLERS:
                if n in img.by_name:
                    img.extra_frame[n] = img.extra_frame.get(n, 0) + PRESENT_FRAME
        an = g.Analysis(img, rules, prunes, g.BOUNDED_RECURSION)
        total, path = an.worst(img.by_name[PRESENTER_ENTRY].start)
    finally:
        img.extra_frame.clear()
        img.extra_frame.update(saved)
    return total, path, sorted(an.problems)


def presenter_verdict(total, problems, stack_bytes):
    msgs = ['presenter: ' + p for p in problems]
    need = total + THREAD_TLS + THREAD_BIOS
    if need + 256 > stack_bytes:
        msgs.append('presenter thread worst case %d + TLS %d + BIOS %d + headroom 256 = %d > its stack %d bytes'
                    % (total, THREAD_TLS, THREAD_BIOS, need + 256, stack_bytes))
    return msgs


def load_guard():
    if not GUARD_PATH.is_file():
        raise SystemExit('guest_stacks: FAIL %s is missing (the IRQ-stack analyzer this check uses)' % GUARD_PATH)
    spec = importlib.util.spec_from_file_location('irq_stack_guard', GUARD_PATH)
    g = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(g)
    return g


def abi_const(name):
    m = re.search(r'#define\s+%s\s+(0x[0-9A-Fa-f]+|\d+)u?\b' % name, ABI_H.read_text())
    if not m:
        raise SystemExit('guest_stacks: FAIL %s not found in %s' % (name, ABI_H))
    return int(m.group(1), 0)


def layout(sym):
    missing = [n for n in LAYOUT_SYMBOLS if n not in sym]
    if missing:
        return None, ['layout symbols missing: %s (is this a guest ELF from ds9_guest.ld?)' % missing]
    L = {n: sym[n] for n in LAYOUT_SYMBOLS}
    L['main'] = L['__hg_sp_usr'] - L['__hg_stack_sys_lo']
    L['svc'] = L['__hg_sp_svc'] - L['__hg_stack_svc_lo']
    L['irq'] = L['__hg_sp_irq'] - L['__hg_stack_irq_lo']
    errs = []
    if not (L['__hg_sp_usr'] == L['__hg_stack_svc_lo'] and L['__hg_sp_svc'] == L['__hg_stack_irq_lo']):
        errs.append('the stacks are not SYS, SVC, IRQ back to back (%s)' % ', '.join(
            '%s=%#x' % (n, L[n]) for n in LAYOUT_SYMBOLS))
    for n in ('main', 'svc', 'irq'):
        if L[n] <= 0 or L[n] % 8:
            errs.append('the %s stack is %d bytes (must be positive and 8-byte aligned)' % (n, L[n]))
    return L, errs


def verdict(g, L, total, problems, arena_end):
    msgs = list(problems)
    if L['__hg_stack_sys_lo'] != arena_end:
        msgs.append('the main stack starts at %#x, not at %#x right above the read-only arena: '
                    'its overflow would write lent memory instead of aborting' % (L['__hg_stack_sys_lo'], arena_end))
    if L['main'] < g.MAIN_STACK_FLOOR:
        msgs.append('main stack %d bytes < floor %d' % (L['main'], g.MAIN_STACK_FLOOR))
    need = BIOS_IRQ_FRAME + total + g.HEADROOM
    if need > L['irq']:
        msgs.append('interrupt worst case %d + BIOS frame %d + headroom %d = %d > IRQ stack %d bytes'
                    % (total, BIOS_IRQ_FRAME, g.HEADROOM, need, L['irq']))
    if L['svc'] < SVC_FLOOR:
        msgs.append('SVC stack %d bytes < floor %d' % (L['svc'], SVC_FLOOR))
    return msgs


def entry_model(g, img):
    f = img.by_name.get(ENTRY)
    if f is None:
        return 'no %s in the image' % ENTRY
    lo = g.bisect.bisect_left(img.addrs, f.start)
    hi = g.bisect.bisect_left(img.addrs, f.end)
    seq = [img.ins[a] for a in img.addrs[lo:hi]]
    calls = [i for i, (mn, ops, t) in enumerate(seq) if mn.startswith('blx') and not g.R_TGT.match(ops)]
    if len(calls) != 1:
        return 'expected one register call to the handler in %s, found %d' % (ENTRY, len(calls))
    if any(mn in ('msr', 'cpsie', 'cpsid') for mn, ops, t in seq[:calls[0]]):
        return 'the IRQ entry changes mode or interrupt state before calling the handler: re-derive this model'
    return None


def analyse(g, img, drop_entry_rule=False, drop_audio_rule=False):
    """The normal guard's analysis, rooted at the guest's IRQ entry."""
    saved = dict(g.REGISTRARS)
    try:
        # In a guest the IRQ table is dispatched by __hg_irq_entry, not Calico's vector.
        for k, (argreg, disp) in list(g.REGISTRARS.items()):
            if disp == '__arm_excpt_irq':
                g.REGISTRARS[k] = (argreg, ENTRY)
        regs, problems = g.registered_handlers(img)
    finally:
        g.REGISTRARS.clear()
        g.REGISTRARS.update(saved)
    by_disp = collections.defaultdict(list)
    for reg_name, h, site, disp in regs:
        by_disp[disp].append(g.name_of(img, h))
    rules = dict(g.RULES)
    if not drop_audio_rule:
        # The DSP service is a leaf with one 16-byte push (musicWrite in
        # sv_music.h). Only this one-call boot adapter gets that bound.
        rules['hgWriteMusic'] = (('supervisor-audio', 128), 'boot musicWrite service')
    # Home's Settings is a cold page (coldPages.h). It gives its step for the volume pill by pointer once it is
    # loaded and takes the pointer back before it goes: homePage.cpp, blank().
    if '_ZN8HomePage5blankEv' in img.by_name:
        # Looked at with another page in its place the step is not there, and neither is the pointer.
        there = '_ZN8HomePage8settingsEv' in img.by_name
        rules['_ZN8HomePage5blankEv'] = (('names' if there else 'names-if-linked', ['_ZN8HomePage7Options5Level5blankEv']),
                                         "the open page's own step in the vertical blank")
    for disp, names in by_disp.items():
        rules[disp] = (('registered', sorted(set(names))), 'handlers registered in this image')
    for fn, targets in FOLDER_PAGE_CALLS.items():
        if fn in img.by_name:
            rules[fn] = (('names', targets), "the folder's page calls far; the address of this library function lies on its stack in between")
    if drop_entry_rule:
        rules.pop(ENTRY, None)
    prunes = dict(g.PRUNES)
    prunes.update(GUEST_PRUNES)
    an = g.Analysis(img, rules, prunes, g.BOUNDED_RECURSION)
    an.problems.update(problems)
    entry = img.by_name[ENTRY]
    saved_extra = dict(img.extra_frame)
    try:
        if not drop_audio_rule and 'hgWriteMusic' in img.by_name:
            img.extra_frame['hgWriteMusic'] = img.extra_frame.get('hgWriteMusic', 0) + 128
        total, path = an.worst(entry.start)
    finally:
        img.extra_frame.clear()
        img.extra_frame.update(saved_extra)
    return total, path, sorted(an.problems), regs, by_disp


def without(dis, hide, hidden=()):
    """The disassembly without these sections: pages that share an address with the one looked at. A door (__wrap_X,
    romsel_dsimenutheme/arm9/source/coldTiles.cpp) calls X only while X's page is there: with that page away its call
    is taken out. hidden: the names of the functions that are away. Any other call to such an address stays, and is
    then followed into whatever lies there: it fails."""
    if not hide:
        return dis
    out, on, door = [], True, None
    for line in dis.splitlines(True):
        f = re.match(r'^[0-9a-f]+ <(.+)>:$', line)
        if f:
            door = f.group(1)[7:] if f.group(1).startswith('__wrap_') and f.group(1)[7:] in hidden else None
        if door and re.search(r'\tbl?x?(\.n|\.w)?\t[0-9a-f]+ <' + re.escape(door) + r'>', line):
            line = re.sub(r'\tbl?x?(\.n|\.w)?\t.*', '\tnop', line)
        m = re.match(r'^Disassembly of section (\S+):$', line)
        if m:
            on = m.group(1) not in hide
        if on:
            out.append(line)
    return ''.join(out)


def hidden_numbers(g, elf_path, hide):
    text = g.run([g.READELF, '-SW', str(elf_path)])
    return {m.group(1) for m in re.finditer(r'^\s*\[\s*(\d+)\]\s+(\S+)', text, re.M) if m.group(2) in hide}


FRAME_AT = 24       # instructions: a function makes its frame at its start; a later "add sp, rN" gives it back


def large_frames(dis, limit):
    """Functions that set aside `limit` bytes or more in one go. The compiler does that at every call, also where the
    big thing is never made (NavFolderPop::here, 26 Dec 2026: 250 KB on this 32 KB stack)."""
    lines = dis.splitlines()
    words = {int(m[1], 16): int(m[2], 16) for m in
             (re.match(r'\s*([0-9a-f]+):\s+\.word\s+0x([0-9a-f]+)', l) for l in lines) if m}
    found, name, regs, n = [], '', {}, FRAME_AT + 1
    for l in lines:
        m = re.match(r'[0-9a-f]+ <(.*)>:', l)
        if m:
            name, regs, n = m[1], {}, 0
            continue
        n += 1
        if n > FRAME_AT:
            continue
        m = re.search(r'\bldr\s+(r\d+|ip), \[pc.*@ \(?(?:0x)?([0-9a-f]+)', l)
        if m:
            regs[m[1]] = words.get(int(m[2], 16), 0)
            continue
        size = 0
        m = re.search(r'\b(add|sub)\s+sp, (?:sp, )?(?:#(\d+)|(r\d+|ip))\b', l)
        if m:
            v = int(m[2]) if m[2] else regs.get(m[3], 0)
            size = v if m[1] == 'sub' else (1 << 32) - v if v >> 31 else 0
        if size >= limit:
            found.append((size, name))
    return found


def check_stacks(elf_path, out=print, hide=()):
    """Returns a list of failures (empty = pass); prints what it measured."""
    g = load_guard()
    for tool in (g.OBJDUMP, g.READELF, g.AS, g.LD):
        if not Path(tool).is_file():
            return ['devkitARM tool missing: %s' % tool]
    arena_end = abi_const('HGA_ARENA_END')
    if abi_const('HGA_LENT_HI_BASE') != arena_end:
        return ['homeGuestAbi.h: lent_hi no longer starts where the arena ends; the main stack guard needs re-deriving']
    fails = []
    tmp = Path(tempfile.mkdtemp(prefix='guest-stacks.'))
    try:
        err = g.selftest(tmp)
        if err:
            return ['analyzer self-test: ' + err]
        dis = g.run([g.OBJDUMP, '-d', '--no-show-raw-insn', '-w', str(elf_path)])
        symtext = g.run([g.READELF, '-sW', str(elf_path)])
        if hide:
            gone = hidden_numbers(g, elf_path, hide)
            away = {l.split()[7] for l in symtext.splitlines() if len(l.split()) > 7 and l.split()[6] in gone}
            dis = without(dis, hide, away)
            symtext = '\n'.join(l for l in symtext.splitlines() if len(l.split()) < 7 or l.split()[6] not in gone) + '\n'
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    img = g.Image(dis, symtext)
    L, lerr = layout(g.symbols(symtext))
    if L is None or lerr:
        return lerr
    merr = entry_model(g, img)
    if merr:
        return ['IRQ entry model: ' + merr]
    total, path, problems, regs, by_disp = analyse(g, img)
    out('stacks: main %d bytes at %#x (floor %d; below it the read-only arena), SVC %d bytes, IRQ %d bytes'
        % (L['main'], L['__hg_stack_sys_lo'], g.MAIN_STACK_FLOOR, L['svc'], L['irq']))
    out('stacks: handlers the IRQ entry dispatches: %s' % ', '.join(sorted(set(by_disp.get(ENTRY, [])))[:12]))
    need = BIOS_IRQ_FRAME + total + g.HEADROOM
    out('stacks: interrupt worst case %d bytes + BIOS frame %d + headroom %d = %d of %d -> %s'
        % (total, BIOS_IRQ_FRAME, g.HEADROOM, need, L['irq'], 'fits' if need <= L['irq'] else 'DOES NOT FIT'))
    for n, d in path[:14]:
        out('stacks:     %5d  %s' % (d, n[:96]))
    fails += verdict(g, L, total, problems, arena_end)
    fails += ['%s sets %d bytes aside, the main stack has %d' % (n[:96], size, L['main'])
              for size, n in large_frames(dis, L['main'])]

    # negative controls: each must fail
    controls = []
    controls.append(('stock 256-byte IRQ stack', bool(verdict(g, dict(L, irq=g.CALICO_STOCK_IRQ_STACK), total,
                                                             problems, arena_end))))
    leaf = path[-1][0]
    img.extra_frame[leaf] = max(4, L['irq'] - need + 4)
    t2, _, p2, _, _ = analyse(g, img)
    img.extra_frame.pop(leaf)
    controls.append(('a frame %d bytes bigger in %s' % (max(4, L['irq'] - need + 4), leaf[:40]),
                     bool(verdict(g, L, t2, p2, arena_end))))
    controls.append(('main stack one word below its floor',
                     bool(verdict(g, dict(L, main=g.MAIN_STACK_FLOOR - 4), total, problems, arena_end))))
    controls.append(('main stack moved 32 bytes off the arena',
                     bool(verdict(g, dict(L, __hg_stack_sys_lo=L['__hg_stack_sys_lo'] + 32), total, problems,
                                  arena_end))))
    t5, _, p5, _, _ = analyse(g, img, drop_entry_rule=True)
    controls.append(("the entry's handler call left unresolved", bool(verdict(g, L, t5, p5, arena_end))))
    if 'hgWriteMusic' in img.by_name:
        _, _, p, _, _ = analyse(g, img, drop_audio_rule=True)
        controls.append(('the audio service left unresolved', any('hgWriteMusic' in m for m in p)))
    # the presenter thread (Stage 3)
    sizes = sym_sizes(symtext)
    if PRESENTER_ENTRY in img.by_name:
        if PRESENTER_STACK not in sizes:
            fails.append('presenter: %s has no stack symbol %s' % (PRESENTER_ENTRY, PRESENTER_STACK))
        elif sizes.get('__tls_info', (0, 0, 'WEAK'))[0]:
            fails.append('presenter: the image has a TLS segment now: re-derive THREAD_TLS from '
                         'threadGetLocalStorageSize()')
        else:
            pstack = sizes[PRESENTER_STACK][1]
            ptotal, ppath, pprob = presenter_need(g, img)
            out('stacks: presenter thread worst case %d bytes + TLS %d + BIOS %d + headroom 256 = %d of %d -> %s'
                % (ptotal, THREAD_TLS, THREAD_BIOS, ptotal + THREAD_TLS + THREAD_BIOS + 256, pstack,
                   'fits' if not presenter_verdict(ptotal, pprob, pstack) else 'DOES NOT FIT'))
            for n, d in ppath[:10]:
                out('stacks:     %5d  %s' % (d, n[:96]))
            fails += presenter_verdict(ptotal, pprob, pstack)
            under = ptotal + THREAD_TLS + THREAD_BIOS + 256 - 4
            controls.append(('the presenter stack one word under its need',
                             bool(presenter_verdict(ptotal, pprob, under))))
            t7, _, p7 = presenter_need(g, img, drop_present_rule=True)
            controls.append(("the presenter's present() call left unresolved", bool(presenter_verdict(t7, p7, pstack))))
    big = '028baac0 <here>:\n 28baac0:\tpush\t{r4, lr}\n 28baacc:\tldr\tr4, [pc, #528]\t@ (28bace0 <here+0x220>)\n' \
          ' 28baad0:\tadd\tsp, r4\n 28bace0:\t.word\t0x%08x\n'
    controls.append(('a frame as large as the main stack', bool(large_frames(big % ((1 << 32) - L['main']), L['main']))
                     and not large_frames(big % ((1 << 32) - L['main'] + 8), L['main'])))
    missed = [c for c, caught in controls if not caught]
    out('stacks: negative controls: %d of %d caught' % (len(controls) - len(missed), len(controls)))
    if missed:
        fails.append('stacks: negative control not caught: %s' % missed)
    return fails


def main(argv):
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    fails = check_stacks(argv[1], out=lambda s: print('guest_stacks: ' + s))
    for f in fails:
        print('guest_stacks: FAIL ' + f)
    if fails:
        return 1
    print('guest_stacks: PASS %s' % argv[1])
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
