#!/usr/bin/env python3
"""The interrupt handlers' worst-case stack fits the stack they run on.

Calico (the SDK under libnds) runs every ARM9 interrupt handler in IRQ mode, on
the IRQ stack, with interrupts off (__arm_excpt_irq: push, then `blxne r3`, no
mode switch). Its ds9.ld gives that stack 256 bytes of DTCM directly above the
main thread's stack. The menu's VBlank handler needs 480-560 bytes on every
frame and 1,504 in macro mode (measured in the emulator, 2026-09-23), so until
lane/irq-stack it wrote up to 1.2 KB into the top of the main stack, nine
frames in ten. romsel_dsimenutheme/arm9/Makefile now gives it IRQ_STACK_SIZE.

This guard builds the menu's ARM9 image from this tree (in a temporary folder,
against an isolated copy of the pinned Calico) and checks, on the linked binary:

  layout    __sp_irq, __sp_svc and the BIOS IRQ words sit where Calico and the
            BIOS need them (IRQ flags at DTCM+3FF8h); the IRQ stack is
            __sp_irq - __sp_usr; the main stack keeps at least MAIN_STACK_FLOOR
  model     the IRQ entry still calls the handler on the IRQ stack (if Calico
            ever switches stacks or re-enables interrupts, this model is wrong
            and the guard says so instead of passing)
  bound     every handler the binary registers (irqSet, tickTaskStart,
            pxiSetHandler, fifoSetValue32Handler - found from the call sites,
            not from a list) plus the IRQ entry itself: the deepest call chain,
            from each function's own instructions (push/pop, sub/add sp, far
            branches, tail calls). Worst case + HEADROOM must fit the IRQ stack.
  closure   no indirect call on an interrupt path is left unresolved, no
            recursion beyond the declared bound, no dynamic stack adjustment

Indirect calls are resolved by the RULES below and edges that interrupt code
never takes are dropped by the PRUNES below; each carries its reason. A new
callback, handler or deep call from interrupt code makes this fail until it is
either removed or declared here with its reason.

  context   over the same reachable set, what interrupt code may not reach at
            all (CONTEXT_RULES: no-blocking-call, no-file-layer-call,
            no-bios-call, heap-lock), with declared cut points (CONTEXT_CUTS)
            that fail when stale. Lane/irq-context-work, 2026-09-23: the stop
            sound sent from VBlank froze the menu for good in the rig.

Negative controls run every time and must each FAIL: the stock 256-byte stack;
a 1 KB frame added to the deepest leaf; a dropped resolution rule; a broken
BIOS word; a main stack below its floor; the analyzer's own self-test on a
hand-assembled object with known frames; a call from vBlankHandler to mutexLock
and one to _open_r; the decompress exception dropped; a __malloc_lock that
leaves interrupts on.

Needs /opt/devkitpro (devkitARM, libnds, calico). Nothing outside this tree
otherwise. IRQ_STACK_GUARD_ELF=<elf> skips the build (for reruns only).
"""
import bisect
import collections
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DKP = Path(os.environ.get('DEVKITPRO', '/opt/devkitpro'))
BIN = DKP / 'devkitARM' / 'bin'
OBJDUMP, READELF = str(BIN / 'arm-none-eabi-objdump'), str(BIN / 'arm-none-eabi-readelf')
AS, LD = str(BIN / 'arm-none-eabi-as'), str(BIN / 'arm-none-eabi-ld')

HEADROOM = 256            # bytes the worst case must leave free on the IRQ stack
LOCALE_CONV = r'^__\w+_(mbtowc|wctomb)$'
MAIN_STACK_FLOOR = 13312  # deepest main-thread SP measured 10,488 bytes (emulator, 2026-09-23) + 25%
CALICO_STOCK_IRQ_STACK = 0x100

# ---------------------------------------------------------------------------
# Indirect calls on interrupt paths, resolved by name. Each entry: the function
# that makes the indirect call -> (how its targets are found, reason).
#   ('names', [...])        these functions
#   ('pattern', regex)      every function whose name matches
#   ('names-if-linked', [...]) these functions; one that is not in the image is no
#                           target: the link keeps every function whose address
#                           is taken, so nothing there can have registered it
#   ('none-if-uncalled', f) no targets, provided nothing in the image calls f
#   ('outside', bytes)      code of the loader's, which takes no more than these bytes of the stack
# ---------------------------------------------------------------------------
RULES = {
    '_Z19hudLayerPostFromIrqRK8HudEventm': (('pattern', r'^_ZL\d+hud_(\w+_event|key_post)P7HudCorePK8HudEventm$'),
                                           "hudPost()'s dispatch table (hudCore.h kPost): its hud_*_event handlers"),
    '_Z16hudLayerPostCoreP7HudCorePK8HudEventm': (('pattern', r'^_ZL\d+hud_(\w+_event|key_post)P7HudCorePK8HudEventm$'),
                                                  'the same table, for the menu and for the page over it (navHudLayer.cpp)'),
    '_Z9execQueuev': (('none-if-uncalled', '_Z5deferPFvvE'),
                      'runs what defer() queued; nothing calls defer(), so the queue is always empty'),
    '_ZN13NavKeyCatcher6sampleEjm': (('pattern', r'^_ZNK\w+6decideEN13NavKeyCatcher10DecideCodeEjh$'),
                                    "the key catcher's trace hook: every NavKeyCatcher::Decider::decide override"),
    '_Z22navKeyCatcherViewReadyv': (('pattern', r'^_ZNK\w+6decideEN13NavKeyCatcher10DecideCodeEjh$'),
                                    "the same trace hook, inlined here: the refresh that takes a closing B gives the pad back to the row"),
    '_sbrk_r': (('outside', 512), 'boot->lend (homeGuestAbi.h section 3c): HGA_LEND_STACK'),
    # The pages of wide tiles: one that draws itself has four functions the interrupt calls, by a pointer in the menu (tilePage.cpp OF_MENU)
    '_ZN8TilePage4keysEjii': (('pattern', r'^_ZN9(Cover|Write)Page4keysEjjii$'), 'the page that draws itself: TileSelfMenu::keys'),
    '_ZN8TilePage5sceneER9TileScene': (('pattern', r'^_ZNK?9(Cover|Write)Page(5sceneER9TileScene|4downEv)$'), 'the same page: TileSelfMenu::scene and down'),
    '_ZN12_GLOBAL__N_1L7selfLayERKNS_4ViewERiS3_.constprop.0': (('pattern', r'^_ZNK9(Cover|Write)Page3rowEi$'), 'the same page: TileSelfMenu::row'),
    '_Z13tilePageFrameRb': (('pattern', r'^_ZN12_GLOBAL__N_1L?5frameEv$'), 'tilePageAlso: more sprites of the large cover (coverPage.cpp)'),
    'melt': (('names', ['_Z13vBlankHandlerv']),
             "homePaper.c: the menu's own handler goes on under the paper (usual, a name fixed at link time)"),
    '_mmStreamRead': (('names-if-linked', ['on_stream_request']),
                      "maxmod's stream fill callback: sound.cpp sets stream.callback = on_stream_request in loadStream(), "
                      "which is empty in Home: no stream opens there"),
    '_mmPxiHandler': (('none-if-uncalled', 'mmSetEventHandler'),
                      "maxmod's song-event callback; nothing calls mmSetEventHandler, so it stays null"),
    'pthread_once': (('names', ['_ZN12_GLOBAL__N_1L4initEv']),
                     "libstdc++'s guard mutex init, run once by __cxa_guard_acquire (static locals in VBlank)"),
    # newlib, on the macro-mode clock path (strftime, localtime's tzset scan): its
    # calls through the locale's converters (__global_locale holds __utf8_wctomb
    # and __utf8_mbtowc, the only ones linked) and scanf's number converter
    '_mbrtowc_r': (('pattern', LOCALE_CONV), "the locale's mbtowc"),
    'get_arg': (('pattern', LOCALE_CONV), "printf's positional-argument scan: the locale's mbtowc"),
    '_svfiprintf_r': (('pattern', LOCALE_CONV), "printf: the locale's mbtowc and wctomb (shared call stubs)"),
    '_wcrtomb_r': (('pattern', LOCALE_CONV), "the locale's wctomb"),
    '_wcsnrtombs_l': (('pattern', LOCALE_CONV), "the locale's wctomb"),
    '__ssvfiscanf_r': (('pattern', LOCALE_CONV + r'|^_strtou?ll?_r$'),
                       "scanf: the locale's mbtowc and its integer converter (siscanf has no floats)"),
}
# Checked separately: every function registered through these gets analysed as
# an interrupt entry point, and the dispatcher that calls it is resolved to them.
REGISTRARS = {   # registration call -> (argument register, dispatcher that calls the handler)
    'irqSet': ('r1', '__arm_excpt_irq'),
    'irqSetAUX': ('r1', '__arm_excpt_irq'),
    'tickTaskStart': ('r1', '_tickTaskIsr'),
    'pxiSetHandler': ('r1', '_pxiRecvIrqHandler'),
    'fifoSetValue32Handler': ('r1', 'legacyFifoOnMessage'),
}

# A handler given back by a name the analyser loses on the way: (registration call, caller) -> the handler.
GIVEN_BACK = {('irqSet', 'homePaperEnd'): '_Z13vBlankHandlerv'}   # homePaper.c: irqSet(IRQ_VBLANK, usual)

# ---------------------------------------------------------------------------
# Edges interrupt code never takes: (caller or '*', callee) -> reason.
# ---------------------------------------------------------------------------
SINGLETONS = ['_ZN11TWLSettingsC1Ev', '_ZN11ThemeConfigC2Ev', '_ZN13ThemeTexturesC2Ev',
              '_ZN12SoundControlC1Ev', '_ZN13SystemDetailsC1Ev']
NORETURN = ['__cxa_throw', '__cxa_allocate_exception', '__cxa_rethrow', '_ZSt9terminatev', 'abort',
            '__assert_func', '_ZSt15get_new_handlerv', '_ZN9__gnu_cxx27__verbose_terminate_handlerEv',
            '_ZSt17__throw_bad_allocv', '_ZSt20__throw_length_errorPKc', '_ZSt20__throw_out_of_rangePKc',
            '_ZSt24__throw_out_of_range_fmtPKcz', '_ZSt19__throw_logic_errorPKc',
            '_ZSt28__throw_bad_array_new_lengthv', '_ZSt25__throw_bad_function_callv']
PRUNES = {}
for _c in SINGLETONS:
    PRUNES[('*', _c)] = ('constructed before interrupts reach it: ms()/sys() in main(), tc()/tex() in '
                         'graphicsInit() before irqSet, snd() before the browse loop arms playStop')
for _c in NORETURN:
    PRUNES[('*', _c)] = 'error path that never returns (throw, terminate, abort, assert)'
PRUNES[('*', '_ZN12_GLOBAL__N_1L7navStopEmmm')] = (
    'the menu stops for good (out of memory, a hung wait): it leaves this stack for the main one (navStopOnMainStack) '
    'and never returns')
PRUNES[('re:^_ZNK?11FontGraphic', 'fseek')] = (
    'per-glyph card read (FontGraphic::tileFor, inlined into print): only for a DS without DSi RAM; '
    'on a DSi fonts are resident - reported separately')
PRUNES[('re:^_ZNK?11FontGraphic', 'fread')] = PRUNES[('re:^_ZNK?11FontGraphic', 'fseek')]
PRUNES[('_ZNK11FontGraphic25diagnosticFontWidthsReadyEPKc', '_Z8logPrintPKcz')] = (
    'logs only when a font failed to load; print() then returns without drawing')
PRUNES[('_Z7sdFoundv', 'access')] = 'answer cached by the first call, in dsiMenuTheme() before graphicsInit()'
PRUNES[('_Z18bothSDandFlashcardv', 'access')] = (
    'sdFound() and flashcardFound() inlined: cached answers; the first flashcardFound() can land in a VBlank '
    'in the 3DS theme - reported separately')
PRUNES[('_Z14flashcardFoundv', 'access')] = (
    'answer cached by the first call; in the 3DS theme that first call can land in a VBlank - reported separately')
PRUNES[('__arm_excpt_irq', 'armContextLoadFromSvc')] = (
    'thread switch after the handler: the IRQ stack is already empty and it runs in SVC mode')
PRUNES[('threadSwitchTo', 'armContextLoad')] = (
    'Calico: in IRQ mode threadSwitchTo only records the next thread (it tests CPSR for mode 12h); '
    'the switch itself happens at the IRQ exit, in SVC mode')
for _c in ('_Unwind_Resume', '__cxa_end_cleanup', '__cxa_call_unexpected'):
    PRUNES[('*', _c)] = 'exception in flight: only after a throw, which never happens here (see NORETURN)'
PRUNES[('_Znwj', '*indirect*')] = 'new_handler: only when an allocation fails'
for _c in ('_Z17themePackGivesWayb', '_Z16navStoreGivesWayv', '_Z17themeLookGivesWayb', '_Z16tilePageGivesWayv'):
    PRUNES[('re:^_ZN12_GLOBAL__N_1L?9givesWay_Eb', _c)] = (
        'only the menu\'s own thread gives memory back: givesWay_() tests CPSR for System mode with interrupts on first, '
        'and Calico runs a handler in IRQ mode')
BOUNDED_RECURSION = {
    '_ZN11FontGraphic5printEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalettebb':
        (1, 'a centred or right-aligned multi-line string prints each line once; the lines hold no newline'),
    '__strftime.isra.0':
        (1, "newlib: %c %D %F %R %T %x %X format the locale's own strings, which hold no such specifier"),
}


def fail(msg):
    print('FAIL irq_stack_guard: ' + msg)
    sys.exit(1)


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        fail('command failed: %s\n%s' % (' '.join(str(c) for c in cmd[:6]), (r.stdout + r.stderr)[-3000:]))
    return r.stdout


# ---------------------------------------------------------------------------
# The analyzer: stack depth per instruction, from the linked image's own code.
# ---------------------------------------------------------------------------
COND = r'(?:eq|ne|cs|hs|cc|lo|mi|pl|vs|vc|hi|ls|ge|lt|gt|le|al)?'
REGN = {'sb': 'r9', 'sl': 'r10', 'fp': 'r11', 'ip': 'r12'}
R_LINE = re.compile(r'^\s*([0-9a-f]+):\t([^\t]+)\t?(.*)$')
R_TGT = re.compile(r'^([0-9a-f]+)(?:\s+<([^>]+)>)?')
R_PUSH = re.compile(r'push' + COND + '$')
R_STMDB = re.compile(r'stm(?:db|fd)' + COND + '$')
R_POP = re.compile(r'pop(' + COND + ')$')
R_LDMIA = re.compile(r'ldm(?:ia|fd)?(' + COND + ')$')
R_STM = re.compile(r'stm\w*$')
R_LDM = re.compile(r'ldm\w*$')
R_STR = re.compile(r'str[bhd]?' + COND + '$')
R_LDR = re.compile(r'ldr(' + COND + ')$')
R_SUB = re.compile(r'subs?' + COND + '$')
R_ADD = re.compile(r'adds?(' + COND + ')$')
R_MOV = re.compile(r'movs?(' + COND + ')$')
R_BL = re.compile(r'blx?' + COND + '$')
R_B = re.compile(r'b(' + COND + r')(?:\.n|\.w)?$')
R_BX = re.compile(r'bx(' + COND + ')$')
O_PRE = re.compile(r'\[sp, #-(\d+)\]!')
O_POST = re.compile(r'\[sp\], #(\d+)')
O_SPIMM = re.compile(r'^sp, (?:sp, )?#(-?\d+)$')
O_SPREG = re.compile(r'^sp, (?:sp, )?(r\d+|ip|fp|sl|sb)$')
O_MOVSP = re.compile(r'^sp, (r\d+|ip|fp|sl|sb)$')
O_FPSET = re.compile(r'^(r\d+|ip|fp|sl|sb), sp(?:, #(\d+))?$')
O_LIT = re.compile(r'^(r\d+|ip|fp|sl|sb|lr), \[pc, #-?\d+\]\s+@ \(?([0-9a-f]+)')
O_IMM = re.compile(r'^(r\d+|ip|fp|sl|sb|lr), #(-?\d+)')
O_RR = re.compile(r'^(r\d+|ip|fp|sl|sb|lr), (r\d+|ip|fp|sl|sb|lr)$')
O_LSL = re.compile(r'^(r\d+), (r\d+), #(\d+)$')
O_NEG = re.compile(r'^(r\d+), (r\d+)(?:, #0)?$')
O_DST = re.compile(r'^(r\d+|ip|fp|sl|sb|lr)\b')
O_RLIST = re.compile(r'\{([^}]*)\}')


def reg(r):
    r = r.strip().lower()
    return REGN.get(r, r)


def rlist(s):
    m = O_RLIST.search(s)
    out = []
    if not m:
        return out
    for part in m.group(1).split(','):
        part = part.strip()
        if '-' in part:
            a, b = (reg(x) for x in part.split('-'))
            out += ['r%d' % i for i in range(int(a[1:]), int(b[1:]) + 1)]
        elif part:
            out.append(reg(part))
    return out


def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v


class Func:
    def __init__(self, name, start, end):
        self.name, self.start, self.end = name, start, end
        self.frame, self.depth_at = 0, {}
        self.calls, self.indirect, self.issues, self.done = [], [], [], False


class Image:
    def __init__(self, dis_text, sym_text):
        self.funcs, self.by_name, self.ins, self.words, self.lit = {}, {}, {}, {}, {}
        self.labels = {}
        starts = set()
        for line in sym_text.splitlines():
            p = line.split()
            if len(p) < 8 or not p[0].endswith(':'):
                continue
            try:
                val, size = int(p[1], 16), int(p[2], 0)
            except ValueError:
                continue
            if p[3] == 'FUNC' and size > 0:
                start = val & ~1
                if start not in self.funcs or p[4] == 'GLOBAL':
                    self.funcs[start] = Func(p[7], start, start + size)
                starts.add(start)
            elif p[3] in ('NOTYPE', 'FUNC') and p[7] not in ('$a', '$t', '$d') and val:
                starts.add(val & ~1)
            if p[3] in ('NOTYPE', 'FUNC') and not p[7].startswith('$') and val:
                self.labels.setdefault(val & ~1, p[7])
        for f in self.funcs.values():
            self.by_name.setdefault(f.name, f)
        for line in dis_text.splitlines():
            m = R_LINE.match(line)
            if not m:
                continue
            a, mn, full = int(m.group(1), 16), m.group(2).strip(), m.group(3).strip()
            ops = full if full[:1].isdigit() else full.split('\t@')[0].split(' @ ')[0].strip()
            if mn == '.word':
                try:
                    self.words[a] = int(ops.split()[0], 16)
                except (ValueError, IndexError):
                    pass
                continue
            if mn.startswith('.'):
                continue
            self.ins[a] = (mn, ops, line.strip())
            if mn == 'ldr' and '[pc' in full:
                self.lit[a] = full
        self.addrs = sorted(self.ins)
        self.starts = sorted(starts | set(self.funcs))
        self.fstarts = sorted(self.funcs)
        self.extra_frame = {}   # negative control hook: name -> extra bytes

    def func_at(self, addr):
        i = bisect.bisect_right(self.fstarts, addr) - 1
        if i >= 0:
            f = self.funcs[self.fstarts[i]]
            if f.start <= addr < f.end:
                return f
        return None

    def get(self, addr):
        """The function starting at addr; a mid-function entry or symbol-less code
        gets a pseudo-function from addr to the end of its container."""
        f = self.funcs.get(addr)
        if f is None:
            host = self.func_at(addr)
            if host is not None:
                end = host.end
                name = self.labels.get(addr) or '%s+%#x' % (host.name, addr - host.start)
            else:
                j = bisect.bisect_right(self.starts, addr)
                end = self.starts[j] if j < len(self.starts) else addr + 4
                name = 'code_%08x' % addr
            if addr not in self.ins:
                return None
            f = Func(name, addr, end)
            self.funcs[addr] = f
        if not f.done:
            self._flow(f)
        return f

    def _flow(self, fn):
        fn.done = True
        lo, hi = bisect.bisect_left(self.addrs, fn.start), bisect.bisect_left(self.addrs, fn.end)
        body = self.addrs[lo:hi]
        if not body:
            fn.issues.append('no instructions')
            return
        idx = {a: i for i, a in enumerate(body)}
        inside = lambda t: fn.start <= t < fn.end
        depth_at, visits, fpd = {}, collections.Counter(), {}
        case_depths, st = [], {'maxd': 0}

        def pump(work):
            while work:
                a, d, cr = work.pop()
                while True:
                    if a not in idx:
                        break
                    if a in depth_at and depth_at[a] >= d:
                        break
                    visits[a] += 1
                    if visits[a] > 8:
                        fn.issues.append('UNSTABLE depth at %x' % a)
                        break
                    depth_at[a] = d
                    st['maxd'] = max(st['maxd'], d)
                    mn, ops, text = self.ins[a]
                    i = idx[a]
                    nxt = body[i + 1] if i + 1 < len(body) else None
                    fall, nd, cr = True, d, dict(cr)
                    # stack pointer
                    if R_PUSH.match(mn) or (R_STMDB.match(mn) and ops.startswith('sp!')):
                        nd = d + 4 * len(rlist(ops))
                    elif R_POP.match(mn) or (R_LDMIA.match(mn) and ops.startswith('sp!')):
                        m = R_POP.match(mn) or R_LDMIA.match(mn)
                        regs = rlist(ops)
                        if 'pc' in regs:
                            fall = m.group(1) not in ('', 'al')
                        else:
                            nd = d - 4 * len(regs)
                    elif (R_STM.match(mn) or R_LDM.match(mn)) and ops.startswith('sp!'):
                        fn.issues.append('SP write not modelled at %x: %s' % (a, text))
                    elif (R_STM.match(mn) or R_LDM.match(mn)) and ops.startswith('sp,'):
                        pass                                     # no writeback: SP unchanged
                    elif R_STR.match(mn) and O_PRE.search(ops):
                        nd = d + int(O_PRE.search(ops).group(1))
                    elif R_LDR.match(mn) and O_POST.search(ops) and ops.startswith('pc'):
                        fall = R_LDR.match(mn).group(1) not in ('', 'al')
                    elif R_LDR.match(mn) and O_POST.search(ops):
                        nd = d - int(O_POST.search(ops).group(1))
                    elif R_SUB.match(mn) and O_SPIMM.match(ops):
                        nd = d + int(O_SPIMM.match(ops).group(1))
                    elif R_ADD.match(mn) and O_SPIMM.match(ops):
                        nd = d - int(O_SPIMM.match(ops).group(1))
                    elif (R_ADD.match(mn) or R_SUB.match(mn)) and O_SPREG.match(ops):
                        r = reg(O_SPREG.match(ops).group(1))
                        if r in cr:
                            nd = d - s32(cr[r]) if R_ADD.match(mn) else d + s32(cr[r])
                        else:
                            fn.issues.append('DYNAMIC stack adjustment at %x: %s' % (a, text))
                    elif R_MOV.match(mn) and O_MOVSP.match(ops):
                        r = reg(O_MOVSP.match(ops).group(1))
                        if r in fpd:
                            nd = fpd[r]
                        else:
                            fn.issues.append('SP set from an unknown value at %x: %s' % (a, text))
                    elif ops.startswith('sp,') and not mn.startswith(('cmp', 'cmn', 'tst', 'teq', 'str', 'msr')):
                        fn.issues.append('SP write not modelled at %x: %s' % (a, text))
                    if mn in ('mov', 'movs', 'add', 'adds') and O_FPSET.match(ops):
                        mm = O_FPSET.match(ops)
                        fpd[reg(mm.group(1))] = d - int(mm.group(2) or 0)
                    # constants (literal loads, immediates, copies) for long calls and sp adjustments
                    if a in self.lit and O_LIT.match(self.lit[a]) and int(O_LIT.match(self.lit[a]).group(2), 16) in self.words:
                        mm = O_LIT.match(self.lit[a])
                        cr[reg(mm.group(1))] = self.words[int(mm.group(2), 16)]
                    elif mn in ('mov', 'movs') and O_IMM.match(ops):
                        mm = O_IMM.match(ops)
                        cr[reg(mm.group(1))] = int(mm.group(2)) & 0xffffffff
                    elif mn in ('mvn', 'mvns') and O_IMM.match(ops):
                        mm = O_IMM.match(ops)
                        cr[reg(mm.group(1))] = ~int(mm.group(2)) & 0xffffffff
                    elif mn in ('mov', 'movs') and O_RR.match(ops):
                        mm = O_RR.match(ops)
                        if reg(mm.group(2)) in cr:
                            cr[reg(mm.group(1))] = cr[reg(mm.group(2))]
                        else:
                            cr.pop(reg(mm.group(1)), None)
                    elif mn in ('lsls', 'lsl') and O_LSL.match(ops) and reg(O_LSL.match(ops).group(2)) in cr:
                        mm = O_LSL.match(ops)
                        cr[reg(mm.group(1))] = (cr[reg(mm.group(2))] << int(mm.group(3))) & 0xffffffff
                    elif mn in ('negs', 'rsbs') and O_NEG.match(ops) and reg(O_NEG.match(ops).group(2)) in cr:
                        mm = O_NEG.match(ops)
                        cr[reg(mm.group(1))] = -cr[reg(mm.group(2))] & 0xffffffff
                    else:
                        mm = O_DST.match(ops)
                        if mm and not mn.startswith(('str', 'push', 'stm', 'cmp', 'cmn', 'tst', 'teq', 'b')):
                            cr.pop(reg(mm.group(1)), None)
                    # control flow
                    if R_BL.match(mn):
                        m = R_TGT.match(ops)
                        if m:
                            t = int(m.group(1), 16)
                            if inside(t) and t != fn.start and not mn.startswith('blx'):
                                work.append((t, nd, cr))                # Thumb-1 far branch
                                fall = False
                            else:
                                fn.calls.append((t, nd, a, dict(cr)))
                                if (m.group(2) or '').startswith('__gnu_thumb1_case'):
                                    case_depths.append(nd)
                                    fall = False                        # case table follows
                        elif reg(ops) in cr and (cr[reg(ops)] & ~1) in self.ins:
                            fn.calls.append((cr[reg(ops)] & ~1, nd, a, dict(cr)))   # long call
                        else:
                            fn.indirect.append((a, nd, text))
                        cr = {k: v for k, v in cr.items() if k in ('r4', 'r5', 'r6', 'r7', 'r8', 'r9', 'r10', 'r11')}
                    elif R_B.match(mn):
                        m = R_TGT.match(ops)
                        cond = R_B.match(mn).group(1) not in ('', 'al')
                        if m:
                            t = int(m.group(1), 16)
                            if inside(t):
                                work.append((t, nd, cr))
                            else:
                                fn.calls.append((t, nd, a, dict(cr)))  # tail call, at the depth reached here
                            fall = cond
                    elif R_BX.match(mn):
                        cond = R_BX.match(mn).group(1) not in ('', 'al')
                        r = reg(ops)
                        if r == 'pc':
                            t = (a & ~3) + 4                            # Thumb -> ARM, same routine
                            if inside(t):
                                work.append((t, nd, cr))
                            else:
                                fn.calls.append((t, nd, a, dict(cr)))
                        elif r != 'lr':
                            ret = False
                            for k in range(1, 4):
                                if i - k < 0:
                                    break
                                pmn, pops, _ = self.ins[body[i - k]]
                                if R_POP.match(pmn) and r in rlist(pops):
                                    ret = True
                                    break
                                if not ((R_ADD.match(pmn) and pops.startswith('sp')) or R_MOV.match(pmn)):
                                    break
                            if not ret:
                                if r in cr and (cr[r] & ~1) in self.ins:
                                    fn.calls.append((cr[r] & ~1, nd, a, dict(cr)))
                                else:
                                    fn.indirect.append((a, nd, text))
                        fall = cond
                    elif R_MOV.match(mn) and ops.startswith('pc,'):
                        prev = self.ins[body[i - 1]] if i > 0 else ('', '', '')
                        src = ops.split(',')[1].strip()
                        if prev[0] == 'ldr' and re.match(r'^%s, \[\w+, \w+' % re.escape(src), prev[1]):
                            case_depths.append(nd)                      # jump table
                        elif ops.replace(' ', '') != 'pc,lr':
                            fn.indirect.append((a, nd, text))
                        fall = R_MOV.match(mn).group(1) not in ('', 'al')
                    elif R_LDR.match(mn) and ops.startswith('pc,'):
                        if a in self.lit and '[pc' in self.lit[a]:
                            la = re.search(r'@ \(?([0-9a-f]+)', self.lit[a])
                            if la and int(la.group(1), 16) in self.words:
                                fn.calls.append((self.words[int(la.group(1), 16)] & ~1, nd, a, dict(cr)))   # veneer
                            else:
                                fn.indirect.append((a, nd, text))
                        elif re.search(r'\[pc, r\d+', ops):
                            case_depths.append(nd)                      # jump table
                        else:
                            fn.indirect.append((a, nd, text))
                        fall = R_LDR.match(mn).group(1) not in ('', 'al')
                    elif R_ADD.match(mn) and ops.startswith('pc,'):
                        case_depths.append(nd)                          # jump table
                        fall = R_ADD.match(mn).group(1) not in ('', 'al')
                    elif R_LDM.match(mn) and 'pc' in rlist(ops) and not ops.startswith('sp!'):
                        fn.indirect.append((a, nd, text))
                        fall = False
                    if not fall or nxt is None:
                        break
                    a, d = nxt, nd
        pump([(body[0], 0, {})])
        # Code the flow did not reach: case-table bodies (entered at the depth of
        # their dispatch) and anything else, entered at the routine's deepest
        # depth so far - never lower than it can really be.
        while True:
            un = [x for x in body if x not in depth_at]
            if not un:
                break
            d0 = max(case_depths) if case_depths else st['maxd']
            pump([(un[0], d0, {})])
            if un[0] not in depth_at:
                depth_at[un[0]] = d0
        fn.depth_at, fn.frame = depth_at, st['maxd']


def name_of(img, addr):
    f = img.funcs.get(addr)
    if f is not None:
        return f.name
    if addr in img.labels:
        return img.labels[addr]
    f = img.func_at(addr)
    return '%s+%#x' % (f.name, addr - f.start) if f else 'code_%08x' % addr


class Analysis:
    def __init__(self, img, rules, prunes, recursion):
        self.img, self.rules, self.prunes, self.recursion = img, rules, prunes, recursion
        self.memo, self.problems, self.used_prunes = {}, set(), collections.Counter()

    def pruned(self, caller, callee):
        host = caller.split('+0x')[0]
        for key in ((caller, callee), (host, callee), ('*', callee)):
            if key in self.prunes:
                self.used_prunes[key] += 1
                return True
        for (c, t) in self.prunes:
            if c.startswith('re:') and t == callee and re.match(c[3:], host):
                self.used_prunes[(c, t)] += 1
                return True
        return False

    def targets(self, f):
        rule = self.rules.get(f.name) or self.rules.get(f.name.split('+0x')[0])
        if rule is None:
            if f.indirect and not self.pruned(f.name, '*indirect*'):
                for site, d, text in f.indirect:
                    self.problems.add('unresolved indirect call in %s at %x: %s' % (f.name, site, text))
            return []
        kind, arg = rule[0]
        if kind == 'names-if-linked':
            names = [n for n in arg if n in self.img.by_name]
        elif kind == 'names':
            names = arg
        elif kind == 'pattern':
            names = [n for n in self.img.by_name if re.match(arg, n)]
        elif kind == 'none-if-uncalled':
            callee = self.img.by_name.get(arg)
            if callee is not None and has_callers(self.img, callee.start):
                self.problems.add('%s is called now: declare what %s runs' % (arg, f.name))
            names = []
        elif kind == 'registered':
            names = arg
        else:
            names = []
        out = []
        for n in names:
            t = self.img.by_name.get(n)
            if t is None:
                self.problems.add('rule for %s names %s, which is not in the image' % (f.name, n))
                continue
            out.append(t.start)
        if not out and kind in ('names', 'pattern') and f.indirect:
            self.problems.add('rule for %s resolves to nothing' % f.name)
        return [(t, d) for (site, d, text) in f.indirect for t in out]

    def worst(self, addr, stack=()):
        img = self.img
        f = img.get(addr)
        if f is None:
            self.problems.add('call into non-code at %x' % addr)
            return 0, []
        depth_in = stack.count(addr)
        if depth_in:
            bound = self.recursion.get(f.name, (0, ''))[0]
            if depth_in > bound:
                if bound == 0:
                    self.problems.add('recursion through %s' % f.name)
                return 0, [(f.name + ' (recursion)', 0)]
        elif addr in self.memo:
            return self.memo[addr]
        for issue in f.issues:
            self.problems.add('%s: %s' % (f.name, issue))
        own = f.frame + img.extra_frame.get(f.name, 0)
        best, path = own, [(f.name, own)]
        edges = [(t, d) for (t, d, site, cr) in f.calls if not self.pruned(f.name, name_of(img, t))]
        edges += self.targets(f)
        for t, d in edges:
            w, p = self.worst(t, stack + (addr,))
            d += img.extra_frame.get(f.name, 0)
            if d + w > best:
                best, path = d + w, [(f.name, d)] + p
        rule = self.rules.get(f.name)
        if rule and rule[0][0] == 'outside':
            there = rule[0][1] + img.extra_frame.get("the loader's", 0)
            for site, d, text in f.indirect:
                d += img.extra_frame.get(f.name, 0)
                if d + there > best:
                    best, path = d + there, [(f.name, d), ("the loader's", there)]
        if not depth_in:
            self.memo[addr] = (best, path)
        return best, path


_CALLERS = {}


def has_callers(img, target):
    """Whether any code outside target branches or calls to it."""
    key = id(img)
    if key not in _CALLERS:
        c = collections.defaultdict(set)
        for a, (mn, ops, text) in img.ins.items():
            if R_BL.match(mn) or R_B.match(mn):
                m = R_TGT.match(ops)
                if m:
                    t = int(m.group(1), 16)
                    host = img.func_at(a)
                    if host is None or not (host.start <= t < host.end):
                        c[t].add(a)
        _CALLERS[key] = c
    return bool(_CALLERS[key].get(target))


def registered_handlers(img):
    """(registrar, handler address, call site) for every registration call in the image."""
    out, problems = [], []
    for reg_name, (argreg, dispatcher) in REGISTRARS.items():
        r = img.by_name.get(reg_name)
        if r is None:
            continue
        for caller in list(img.funcs.values()):
            if caller.start == r.start:
                continue
            lo, hi = bisect.bisect_left(img.addrs, caller.start), bisect.bisect_left(img.addrs, caller.end)
            if not any(R_TGT.match(img.ins[a][1]) and int(R_TGT.match(img.ins[a][1]).group(1), 16) == r.start
                       for a in img.addrs[lo:hi] if R_BL.match(img.ins[a][0]) or R_B.match(img.ins[a][0])):
                continue
            f = img.get(caller.start)
            for (t, d, site, cr) in f.calls:
                if t != r.start:
                    continue
                v = cr.get(argreg)
                if v is None and (reg_name, f.name) in GIVEN_BACK:
                    v = img.by_name[GIVEN_BACK[reg_name, f.name]].start
                if v is None or (v & ~1) not in img.ins:
                    problems.append('cannot tell which handler %s registers at %x (in %s)' % (reg_name, site, f.name))
                    continue
                out.append((reg_name, v & ~1, site, dispatcher))
    return out, problems


def analyse(img, rules=None, prunes=None, recursion=None):
    rules = dict(RULES if rules is None else rules)
    prunes = PRUNES if prunes is None else prunes
    recursion = BOUNDED_RECURSION if recursion is None else recursion
    regs, problems = registered_handlers(img)
    by_dispatcher = collections.defaultdict(list)
    for reg_name, h, site, disp in regs:
        by_dispatcher[disp].append(name_of(img, h))
    for disp, names in by_dispatcher.items():
        rules[disp] = (('registered', sorted(set(names))), 'handlers registered in this image')
    an = Analysis(img, rules, prunes, recursion)
    an.problems.update(problems)
    entry = img.by_name.get('__arm_excpt_irq')
    if entry is None:
        fail('no __arm_excpt_irq in the image')
    total = an.worst(entry.start)
    per = {}
    for disp, names in by_dispatcher.items():
        for n in sorted(set(names)):
            per[n] = an.worst(img.by_name[n].start)[0]
    return total, per, sorted(an.problems), an, regs


# ---------------------------------------------------------------------------
# Context rules: what interrupt code may not reach at all (lane/irq-context-work,
# 2026-09-23). A handler runs in IRQ mode with interrupts off, on whatever thread
# it interrupted - usually Calico's idle thread, whose SVC stack pointer is 0.
#   no-blocking-call    Calico's mutex, thread-wait and PXI-send primitives, newlib's
#                       locks and libstdc++'s static-init guard. mutexLock from an
#                       interrupt parks the interrupted thread on its own mutex when
#                       the main thread holds it (the menu never runs again), or
#                       spins in mutexUnlock's owner check with interrupts off.
#                       Constructed and seen in the rig: the stop sound,
#                       vBlankHandler -> playStop -> mmEffectEx -> pxiSendExtPacket.
#   no-file-layer-call  stdio, devoptab, FAT, the card: reads with interrupts off,
#                       unbounded stack, and on a DSi the wait for the ARM7.
#   no-bios-call        any svc/swi instruction on an interrupt path: the BIOS runs
#                       it on the SVC stack, which is 0 while the idle thread runs.
#   heap-lock           malloc/free from interrupt code is only safe because the
#                       tree's __malloc_lock (heapLock.cpp) turns interrupts off;
#                       while the allocator is reachable, that must still be so.
# CONTEXT_CUTS are declared exceptions: the named function is not entered (its
# callees are not explored) and the reason is printed. A cut that is no longer on
# any interrupt path is stale and fails the guard, so declarations cannot outlive
# the code they excuse.
# ---------------------------------------------------------------------------
CONTEXT_RULES = {
    'no-blocking-call': r'^(mutexLock|mutexUnlock|mutexTryLock|rmutex\w+|condvar\w+|threadBlock|threadIrqWait2?|'
                        r'threadSleep\w*|threadYield|threadJoin|threadTimerWait|pxiSendPacket|pxiSendExtPacket|'
                        r'pxiSendAndReceive\w*|pxiBeginReceive|pxiEndReceive|pxiWaitRemote|pxiWaitForPing|pthread_\w+|'
                        r'__libc_lock_acquire\w*|__syscall_lock_acquire\w*|__libc_cond_wait\w*|__cxa_guard_acquire|'
                        r'__cxa_guard_release|__cxa_guard_abort|fifoSend\w+|fifoWait\w+|swiWaitForVBlank|swiIntrWait\w*|'
                        r'swiWaitForIRQ|mailboxRecv\w*|blkDev\w+)$',
    'no-file-layer-call': r'^(_open_r|_close_r|_read_r|_write_r|_lseek_r|_fseeko_r|_fstat_r|_stat_r|_access_r|_unlink_r|'
                          r'_rename_r|_mkdir_r|access|stat|statvfs|fopen|_fopen_r|freopen\w*|fclose|_fclose_r|fread|'
                          r'_fread_r|fwrite|_fwrite_r|fgetc|_fgetc_r|fgets|_fgets_r|fputc|_fputc_r|fputs|_fputs_r|'
                          r'fseeko?|_fseek_r|ftello?|_ftello?_r|fflush|_fflush_r|__srefill_r|__sread|__swrite|__sseek|'
                          r'__sclose|__smakebuf_r|__swbuf_r|__sflush_r|opendir|readdir|closedir|rewinddir|chdir|getcwd|'
                          r'mkdir|rmdir|unlink|rename|truncate|ftruncate|FAT_\w+|f_\w+|disk_\w+|_DLDI_\w+|dldi\w*|'
                          r'my_sdio_\w+|__my_io\w*|sdmmc\w*|nitroFS\w*|_ZN\w*NitroFS\w*)$',
    'heap-lock': r'^(_malloc_r|_free_r|_realloc_r|_calloc_r|_memalign_r|malloc|free|realloc|calloc|memalign|_Znwj|'
                 r'_Znaj|_ZdlPv\w*|_ZdaPv\w*|_ZnwjRKSt9nothrow_t)$',
}
CONTEXT_CUTS = {}   # none today: every path the rules name was moved to the main thread
REG_IME = 0x04000208


def reach_interrupt_code(img, an, cuts=(), extra_edges=None):
    """Every function interrupt code can reach, as {address: parent}, under the analysis's
    rules and prunes; CUTS are not entered; EXTRA_EDGES {caller: [callee names]} are added."""
    root = img.by_name['__arm_excpt_irq'].start
    par, q, cutset = {root: None}, collections.deque([root]), set(cuts)
    while q:
        a = q.popleft()
        f = img.get(a)
        if f is None or f.name.split('+0x')[0] in cutset:
            continue
        outs = [t for (t, d, site, cr) in f.calls if not an.pruned(f.name, name_of(img, t))]
        outs += [t for (t, d) in an.targets(f)]
        for n in (extra_edges or {}).get(f.name, []):
            t = img.by_name.get(n)
            if t is not None:
                outs.append(t.start)
        for t in outs:
            if t not in par:
                par[t] = a
                q.append(t)
    return par


def chain_to(img, par, addr):
    out = []
    while addr is not None:
        out.append(name_of(img, addr))
        addr = par[addr]
    return ' <- '.join(out)


def heap_lock_disables_interrupts(img):
    """heapLock.cpp: __malloc_lock stores 0 to REG_IME (0x04000208) and remembers the old value."""
    f = img.by_name.get('__malloc_lock')
    if f is None:
        return False
    lo, hi = bisect.bisect_left(img.addrs, f.start), bisect.bisect_left(img.addrs, f.end)
    body = [img.ins[a] for a in img.addrs[lo:hi]]
    ime = any(f.start <= a < f.end and w == REG_IME for a, w in img.words.items())
    zero = any(mn in ('mov', 'movs') and re.match(r'^r\d+, #0$', ops) for mn, ops, t in body)
    store = any(mn.startswith('str') for mn, ops, t in body)
    return ime and zero and store


def context_check(img, an, cuts=None, extra_edges=None, heap_lock_ok=None):
    """(failures, report lines). Each failure names its rule."""
    cuts = CONTEXT_CUTS if cuts is None else cuts
    par = reach_interrupt_code(img, an, cuts, extra_edges)
    fails, lines = [], []
    for rule, rx in CONTEXT_RULES.items():
        crx = re.compile(rx)
        hits = sorted(a for a in par if crx.match(name_of(img, a).split('+0x')[0]))
        if rule == 'heap-lock':
            ok = heap_lock_disables_interrupts(img) if heap_lock_ok is None else heap_lock_ok
            callers = sorted({name_of(img, par[a]).split('+0x')[0] for a in hits if par[a] is not None})
            lines.append('  %-20s %s: %d allocator entries on interrupt paths from %d callers; __malloc_lock %s interrupts'
                         % (rule, 'PASS' if (ok or not hits) else 'FAIL', len(hits), len(callers),
                            'turns off' if ok else 'DOES NOT turn off'))
            if hits and not ok:
                fails.append('rule heap-lock: the allocator is reachable from interrupt code (%s) but __malloc_lock no '
                             'longer turns interrupts off' % chain_to(img, par, hits[0])[:200])
            continue
        lines.append('  %-20s %s: %d reachable' % (rule, 'FAIL' if hits else 'PASS', len(hits)))
        for a in hits[:6]:
            lines.append('      ' + chain_to(img, par, a)[:220])
        if hits:
            fails.append('rule %s: %s' % (rule, chain_to(img, par, hits[0])[:220]))
    # BIOS: any svc/swi instruction in reachable code
    users = []
    for a in sorted(par):
        f = img.funcs.get(a)
        if f is None:
            continue
        lo, hi = bisect.bisect_left(img.addrs, f.start), bisect.bisect_left(img.addrs, f.end)
        if any(img.ins[x][0].startswith(('svc', 'swi')) for x in img.addrs[lo:hi]):
            users.append(a)
    lines.append('  %-20s %s: %d functions with svc/swi on interrupt paths' % ('no-bios-call', 'FAIL' if users else 'PASS', len(users)))
    for a in users[:6]:
        lines.append('      ' + chain_to(img, par, a)[:220])
    if users:
        fails.append('rule no-bios-call: %s' % chain_to(img, par, users[0])[:220])
    # declared cuts must still be on an interrupt path
    for c, why in cuts.items():
        t = img.by_name.get(c)
        on_path = t is not None and t.start in par
        lines.append('  cut %-18s %s: %s' % (c, 'on an interrupt path' if on_path else 'STALE', why[:150]))
        if not on_path:
            fails.append('declared exception %s is no longer on any interrupt path: remove it' % c)
    return fails, lines


def check_entry_model(img):
    """Calico's IRQ entry must still call the handler in IRQ mode, interrupts off."""
    f = img.by_name['__arm_excpt_irq']
    lo, hi = bisect.bisect_left(img.addrs, f.start), bisect.bisect_left(img.addrs, f.end)
    seq = [img.ins[a] for a in img.addrs[lo:hi]]
    call = [i for i, (mn, ops, t) in enumerate(seq) if mn.startswith('blx') and not R_TGT.match(ops)]
    if len(call) != 1:
        return 'expected one register call to the handler in __arm_excpt_irq, found %d' % len(call)
    before = seq[:call[0]]
    if any(mn in ('msr', 'cpsie', 'cpsid') for mn, ops, t in before):
        return 'the IRQ entry now changes mode or interrupt state before calling the handler: re-derive this model'
    if not seq or not (R_PUSH.match(seq[1][0]) or R_STMDB.match(seq[1][0])):
        return 'the IRQ entry no longer starts with sub lr + push'
    return None


# ---------------------------------------------------------------------------
# The analyzer's own check: a hand-written object with known frames.
# ---------------------------------------------------------------------------
SELFTEST_S = r'''
    .syntax unified
    .text
    .arm
    .global a_leaf, a_frame, a_bigframe, a_tail, a_irq, t_calls
    .type a_leaf, %function
a_leaf:     push {r4, lr}                     @ 8
            pop {r4, pc}
    .size a_leaf, .-a_leaf
    .type a_frame, %function
a_frame:    push {r4-r7, lr}                  @ 20
            sub sp, sp, #100                  @ 120
            bl a_leaf                         @ 120 + 8 = 128
            add sp, sp, #100
            pop {r4-r7, pc}
    .size a_frame, .-a_frame
    .type a_bigframe, %function
a_bigframe: push {r4, lr}                     @ 8
            ldr r3, =-3000
            add sp, sp, r3                    @ 3008
            bl a_frame                        @ 3008 + 128 = 3136
            ldr r3, =3000
            add sp, sp, r3
            pop {r4, pc}
            .ltorg
    .size a_bigframe, .-a_bigframe
    .type a_tail, %function
a_tail:     push {r4, lr}
            pop {r4, lr}
            b a_bigframe                      @ tail: 0 + 3136
    .size a_tail, .-a_tail
    .thumb
    .type t_calls, %function
    .thumb_func
t_calls:    push {r4-r7, lr}                  @ 20
            mov r7, r11
            push {r7}                         @ 24
            sub sp, #40                       @ 64
            bl t_far                          @ far branch inside this function
            nop
t_far:      bl a_frame                        @ 64 + 128 = 192
            add sp, #40
            pop {r7}
            mov r11, r7
            pop {r4-r7, pc}
    .size t_calls, .-t_calls
    .arm
    .type a_irq, %function
a_irq:      sub lr, lr, #4
            push {r0-r3, r12, lr}             @ 24
            bl a_tail                         @ 24 + 3136
            ldmfd sp!, {r0-r3, r12, pc}^
    .size a_irq, .-a_irq
'''
SELFTEST_EXPECT = {'a_leaf': 8, 'a_frame': 128, 'a_bigframe': 3136, 'a_tail': 3136, 't_calls': 192, 'a_irq': 3160}


def selftest(tmp):
    s, o, e = tmp / 'selftest.s', tmp / 'selftest.o', tmp / 'selftest.elf'
    s.write_text(SELFTEST_S)
    run([AS, '-march=armv5te', '-mthumb-interwork', '-o', str(o), str(s)])
    run([LD, '-Ttext=0x02000000', '-e', 'a_irq', '-o', str(e), str(o)])
    img = Image(run([OBJDUMP, '-d', '--no-show-raw-insn', '-w', str(e)]), run([READELF, '-sW', str(e)]))
    got = {}
    for n in SELFTEST_EXPECT:
        an = Analysis(img, {}, {}, {})
        got[n] = an.worst(img.by_name[n].start)[0]
        if an.problems:
            return 'self-test %s reported problems: %s' % (n, sorted(an.problems))
    if got != SELFTEST_EXPECT:
        return 'self-test depths %s, expected %s' % (got, SELFTEST_EXPECT)
    return None


# ---------------------------------------------------------------------------
# Building the image from this tree.
# ---------------------------------------------------------------------------
def build_elf(tmp):
    work = tmp / 'tree'
    ign = shutil.ignore_patterns('build', 'build-*', '*.elf', '*.nds', '*.map', '.git')
    shutil.copytree(ROOT / 'universal', work / 'universal', ignore=ign)
    shutil.copytree(ROOT / 'romsel_dsimenutheme' / 'arm9', work / 'romsel_dsimenutheme' / 'arm9', ignore=ign)
    for d in ('gfx', 'music', 'musicShop'):
        if (ROOT / 'romsel_dsimenutheme' / d).is_dir():
            shutil.copytree(ROOT / 'romsel_dsimenutheme' / d, work / 'romsel_dsimenutheme' / d, ignore=ign)
    (work / 'tools' / 'host-tests').mkdir(parents=True)
    shutil.copy2(ROOT / 'tools' / 'host-tests' / 'wlan_diag_sdk.py', work / 'tools' / 'host-tests')
    # The ARM9 Makefile makes its linker script, packs the NitroFS cold pages
    # and checks the start page with scripts from this same tree: the isolated
    # build needs all of them, even though stack analysis reads only the ELF.
    (work / 'tools' / 'cold-pages').mkdir(parents=True)
    for f in (ROOT / 'tools' / 'cold-pages').iterdir():
        if f.is_file(): shutil.copy2(f, work / 'tools' / 'cold-pages')
    # The two blobs the top-level Makefile drops into data/ are opaque data to
    # the ARM9 (the legacy boot helper and the bootstub); their bytes move no
    # code and change no stack depth, so placeholders stand in for them.
    data = work / 'romsel_dsimenutheme' / 'data'
    data.mkdir()
    (data / 'load.bin').write_bytes(bytes(16))
    (data / 'bootstub.bin').write_bytes(bytes(16))
    # An isolated copy of the installed Calico; the build's own pin check
    # (tools/host-tests/wlan_diag_sdk.py) proves it is the pinned SDK.
    cal = tmp / 'calico'
    for d in ('include', 'lib', 'share'):
        shutil.copytree(DKP / 'calico' / d, cal / d)
    env = dict(os.environ, DEVKITPRO=str(DKP), DEVKITARM=str(DKP / 'devkitARM'),
               MAKEFLAGS='-j%d' % max(2, os.cpu_count() or 2))
    r = subprocess.run(['make', '-C', str(work / 'romsel_dsimenutheme' / 'arm9'), 'CALICO=' + str(cal), 'WIDE_TILES=1',
                        'DEVKITPRO=' + str(DKP)], capture_output=True, text=True, env=env)
    elf = work / 'romsel_dsimenutheme' / 'arm9' / 'romsel_dsimenutheme.elf'
    if r.returncode != 0 or not elf.is_file():
        said = (r.stdout + r.stderr).splitlines()
        fail('the ARM9 image did not build:\n' + '\n'.join([x for i, x in enumerate(said) if any('rror: ' in y or 'undefined' in y or '***' in y or 'Traceback' in y for y in said[i:i + 6]) and 'note: ' not in x][:60]))
    return elf


def symbols(sym_text):
    s = {}
    for line in sym_text.splitlines():
        p = line.split()
        if len(p) >= 8 and p[0].endswith(':'):
            try:
                s.setdefault(p[7], int(p[1], 16))
            except ValueError:
                pass
    return s


def layout(sym):
    need = ['__sp_usr', '__sp_irq', '__sp_svc', '__irq_flags', '__dtcm_start', '__dtcm_bss_end']
    missing = [n for n in need if n not in sym]
    if missing:
        return None, 'layout symbols missing: %s' % missing
    L = {n: sym[n] for n in need}
    errs = []
    if L['__sp_svc'] != L['__sp_irq'] + 0x40:
        errs.append('__sp_svc %#x is not __sp_irq + 0x40' % L['__sp_svc'])
    # __irq_vector is only defined when something uses it (Calico installs its
    # own vectors in ITCM); the IRQ flags word is what IntrWait and Calico share.
    if L['__irq_flags'] != L['__sp_svc'] + 0x38 or sym.get('__irq_vector', L['__sp_svc'] + 0x3c) != L['__sp_svc'] + 0x3c:
        errs.append('the BIOS IRQ words moved: flags %#x' % L['__irq_flags'])
    if L['__irq_flags'] != L['__dtcm_start'] + 0x3ff8:
        errs.append('__irq_flags %#x is not DTCM+3FF8h (%#x): the BIOS will not find it'
                    % (L['__irq_flags'], L['__dtcm_start'] + 0x3ff8))
    L['irq_stack'] = L['__sp_irq'] - L['__sp_usr']
    L['main_stack'] = L['__sp_usr'] - L['__dtcm_bss_end']
    return L, '; '.join(errs) or None


def verdict(total, problems, L):
    msgs = list(problems)
    if total + HEADROOM > L['irq_stack']:
        msgs.append('interrupt worst case %d + headroom %d > IRQ stack %d bytes' % (total, HEADROOM, L['irq_stack']))
    if L['main_stack'] < MAIN_STACK_FLOOR:
        msgs.append('main stack %d bytes < floor %d' % (L['main_stack'], MAIN_STACK_FLOOR))
    return msgs


def main():
    for tool in (OBJDUMP, READELF, AS, LD):
        if not Path(tool).is_file():
            fail('devkitARM tool missing: %s' % tool)
    tmp = Path(tempfile.mkdtemp(prefix='irq-stack-guard.'))
    try:
        err = selftest(tmp)
        if err:
            fail('analyzer self-test: ' + err)
        print('analyzer self-test: known frames measured exactly (%d functions)' % len(SELFTEST_EXPECT))
        elf = Path(os.environ['IRQ_STACK_GUARD_ELF']) if os.environ.get('IRQ_STACK_GUARD_ELF') else build_elf(tmp)
        dis = run([OBJDUMP, '-d', '--no-show-raw-insn', '-w', str(elf)])
        symtext = run([READELF, '-sW', str(elf)])
        img = Image(dis, symtext)
        L, lerr = layout(symbols(symtext))
        if L is None or lerr:
            fail('stack layout: ' + (lerr or 'unknown'))
        merr = check_entry_model(img)
        if merr:
            fail('IRQ entry model: ' + merr)
        (total, path), per, problems, an, regs = analyse(img)
        print('image: %s' % elf)
        print('IRQ stack %d bytes (%#x-%#x), main stack %d bytes (floor %d)'
              % (L['irq_stack'], L['__sp_usr'], L['__sp_irq'], L['main_stack'], MAIN_STACK_FLOOR))
        print('handlers registered in the image: %d' % len(regs))
        for reg_name, h, site, disp in sorted(regs, key=lambda x: (x[3], name_of(img, x[1]))):
            n = name_of(img, h)
            print('  %-22s %-60s worst %5d' % (reg_name, n[:60], per.get(n, 0)))
        print('interrupt worst case from the IRQ vector: %d bytes (+%d headroom) -> %s'
              % (total, HEADROOM, 'fits' if total + HEADROOM <= L['irq_stack'] else 'DOES NOT FIT'))
        for n, d in path:
            print('    %5d  %s' % (d, n[:100]))
        print('rules used: %d indirect-call resolutions, %d dropped edges (%d distinct)'
              % (len(RULES), sum(an.used_prunes.values()), len(an.used_prunes)))
        msgs = verdict(total, problems, L)

        # context rules: what interrupt code may not reach
        cfails, clines = context_check(img, an)
        print('context rules (what interrupt code may not reach):')
        for l in clines:
            print(l)
        msgs += cfails

        # negative controls: each must fail
        controls = []
        for rule, edge in (('no-blocking-call', 'mutexLock'), ('no-file-layer-call', '_open_r')):
            cf, _ = context_check(img, an, extra_edges={'_Z13vBlankHandlerv': [edge]})
            controls.append(('a call from vBlankHandler to %s (%s)' % (edge, rule), any(f.startswith('rule ' + rule) for f in cf)))
        cf, _ = context_check(img, an, extra_edges={'_Z13vBlankHandlerv': ['svcLZ77UncompWram']})
        controls.append(('a call from vBlankHandler to svcLZ77UncompWram (no-bios-call)', any(f.startswith('rule no-bios-call') for f in cf)))
        cf, _ = context_check(img, an, heap_lock_ok=False)
        controls.append(('a __malloc_lock that leaves interrupts on (heap-lock)', any(f.startswith('rule heap-lock') for f in cf)))
        L0 = dict(L, irq_stack=CALICO_STOCK_IRQ_STACK)
        controls.append(('stock 256-byte IRQ stack', bool(verdict(total, problems, L0))))
        leaf = path[-1][0]
        over = L['irq_stack'] - HEADROOM - total + 4     # 4 bytes past what the stack can take
        img.extra_frame[leaf] = over
        (t2, _), _, p2, _, _ = analyse(img)
        img.extra_frame.pop(leaf)
        controls.append(('%d bytes more in %s (4 over the slack)' % (over, leaf[:40]), bool(verdict(t2, p2, L))))
        rules3 = dict(RULES)
        rules3.pop('_ZN13NavKeyCatcher6sampleEjm')
        (t3, _), _, p3, _, _ = analyse(img, rules=rules3)
        controls.append(('the key-catcher hook left unresolved', bool(verdict(t3, p3, L))))
        sym4 = symbols(symtext)
        sym4['__sp_irq'] += 8
        L4, e4 = layout(sym4)
        controls.append(('__sp_irq moved by 8 (BIOS words off DTCM+3FF8h)', bool(e4)))
        L5 = dict(L, main_stack=L['main_stack'] - (0x1000 - L['irq_stack']))
        controls.append(('a 4 KB IRQ stack taken from the main stack', bool(verdict(total, problems, L5))))
        bad = [c for c, caught in controls if not caught]
        print('negative controls: %d of %d caught' % (len(controls) - len(bad), len(controls)))
        for c, caught in controls:
            print('  %s %s' % ('caught ' if caught else 'MISSED ', c))
        if bad:
            fail('negative control not caught: %s' % bad)
        if msgs:
            fail('; '.join(msgs))
        print('PASS irq_stack_guard: interrupt worst case %d bytes fits the %d-byte IRQ stack with %d to spare; '
              'main stack %d bytes' % (total, L['irq_stack'], L['irq_stack'] - total, L['main_stack']))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main()
