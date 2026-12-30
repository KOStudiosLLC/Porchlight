#!/usr/bin/env python3
"""
thumb_count.py - counts the ARM9 Thumb instructions one hudTick() call
executes, and turns the counts into a labelled cycle and microsecond ESTIMATE.

An ARMv5TE Thumb interpreter (all 19 Thumb-1 formats, plus BLX and BKPT) for
the bare-metal ELF files tools/hud/hud-arm9-cost.sh builds from
tools/hud/hud_arm9_driver.c. Standard library only.

  thumb_count.py selftest --elf ST.elf --host ST.txt --label NAME
                          [--objdump OBJDUMP] [--coverage-out COV.json]
  thumb_count.py measure  --elf HUD.elf --host HUD.txt --label NAME --flags TEXT
                          --objdump OBJDUMP --coverage COV.json [...]
                          --json OUT.json --csv OUT.csv [--header-sha SHA]
  thumb_count.py report   --json A.json [--json B.json ...]

The interpreter never guesses: an undefined or UNPREDICTABLE encoding, a switch
to ARM state, an unaligned or out-of-range access, a write to code or
constants, or executing a literal pool stops the run with the address and the
halfword. Every instruction it executes is also checked against
arm-none-eabi-objdump's disassembly (mnemonic, and target for branches).

Counting: from the BL into tick_once() (the BL pair counted) until the
instruction that returns to the caller, including everything it calls.
"""
import argparse
import bisect
import json
import re
import struct
import subprocess
import sys

MASK = 0xFFFFFFFF
MAIN_BASE = 0x02000000          # DS main RAM, where the bare-metal image is linked
MAIN_SIZE = 0x00400000
STACK_LO = MAIN_BASE + MAIN_SIZE - 0x10000
STACK_TOP = MAIN_BASE + MAIN_SIZE - 0x100
HALT_IMM = 0xAB                 # BKPT 0xAB: the driver finished
HALT = -1
LINE = 32                       # ARM946E-S cache line, bytes
MAX_STEPS = 60_000_000

MHZ_NTR = 67.03                 # DS mode ARM9 clock
MHZ_TWL = 134.06                # DSi mode ARM9 clock
FILL_NTR = 60                   # assumed ARM9 cycles per 32-byte line fill from main RAM
FILL_TWL = 120
BUDGET_ANIM_US = 60.0           # spec: VBlank interrupt, animating: at most 60 us placement
BUDGET_IDLE_US = 5.0            # spec: VBlank interrupt, idle: at most 5 us


class ThumbError(Exception):
    """The interpreter refuses to guess; the message says where and why."""


# ---------------------------------------------------------------------------
# Instruction kinds: name, cost class, the mnemonics objdump may print for it.
# ---------------------------------------------------------------------------
COND_NAMES = ['eq', 'ne', 'cs', 'cc', 'mi', 'pl', 'vs', 'vc', 'hi', 'ls', 'ge', 'lt', 'gt', 'le']
_KINDS = [
    ('lsl_imm0', 'alu', {'movs', 'lsls'}), ('lsl_imm', 'alu', {'lsls'}), ('lsr_imm', 'alu', {'lsrs'}),
    ('asr_imm', 'alu', {'asrs'}), ('add_reg', 'alu', {'adds'}), ('sub_reg', 'alu', {'subs'}),
    ('add_imm3', 'alu', {'adds'}), ('sub_imm3', 'alu', {'subs'}), ('mov_imm8', 'alu', {'movs'}),
    ('cmp_imm8', 'alu', {'cmp'}), ('add_imm8', 'alu', {'adds'}), ('sub_imm8', 'alu', {'subs'}),
    ('and', 'alu', {'ands'}), ('eor', 'alu', {'eors'}), ('lsl_reg', 'alu_rs', {'lsls'}),
    ('lsr_reg', 'alu_rs', {'lsrs'}), ('asr_reg', 'alu_rs', {'asrs'}), ('adc', 'alu', {'adcs'}),
    ('sbc', 'alu', {'sbcs'}), ('ror_reg', 'alu_rs', {'rors'}), ('tst', 'alu', {'tst'}),
    ('neg', 'alu', {'negs', 'rsbs'}), ('cmp_reg', 'alu', {'cmp'}), ('cmn', 'alu', {'cmn'}),
    ('orr', 'alu', {'orrs'}), ('mul', 'mul', {'muls'}), ('bic', 'alu', {'bics'}), ('mvn', 'alu', {'mvns'}),
    ('hi_add', 'alu', {'add'}), ('hi_cmp', 'alu', {'cmp'}), ('hi_mov', 'alu', {'mov', 'nop'}),
    ('hi_add_pc', 'pcw', {'add'}), ('hi_mov_pc', 'pcw', {'mov'}), ('bx', 'bx', {'bx'}),
    ('blx_reg', 'bx', {'blx'}), ('ldr_lit', 'ld_lit', {'ldr'}),
    ('str_rr', 'st_w', {'str'}), ('strb_rr', 'st_b', {'strb'}), ('ldr_rr', 'ld_w', {'ldr'}),
    ('ldrb_rr', 'ld_b', {'ldrb'}), ('strh_rr', 'st_h', {'strh'}), ('ldrsb_rr', 'ld_b', {'ldrsb'}),
    ('ldrh_rr', 'ld_h', {'ldrh'}), ('ldrsh_rr', 'ld_h', {'ldrsh'}),
    ('str_imm', 'st_w', {'str'}), ('ldr_imm', 'ld_w', {'ldr'}), ('strb_imm', 'st_b', {'strb'}),
    ('ldrb_imm', 'ld_b', {'ldrb'}), ('strh_imm', 'st_h', {'strh'}), ('ldrh_imm', 'ld_h', {'ldrh'}),
    ('str_sp', 'st_w', {'str'}), ('ldr_sp', 'ld_w', {'ldr'}),
    ('add_rd_pc', 'alu', {'add', 'adr'}), ('add_rd_sp', 'alu', {'add'}),
    ('add_sp', 'alu', {'add'}), ('sub_sp', 'alu', {'sub'}),
    ('push', 'stm', {'push'}), ('pop', 'ldm', {'pop'}), ('pop_pc', 'ldm', {'pop'}),
    ('stmia', 'stm', {'stmia', 'stm'}), ('ldmia', 'ldm', {'ldmia', 'ldm'}), ('ldmia_nowb', 'ldm', {'ldmia', 'ldm'}),
] + [('b' + c, 'bcond', {'b' + c}) for c in COND_NAMES] + [
    ('b', 'b', {'b'}), ('bl_prefix', 'bl_pre', {'bl'}), ('bl', 'bl', {'bl'}), ('bkpt', 'sys', {'bkpt'}),
]
KIND_NAMES = [k[0] for k in _KINDS]
KIND_CLASS = [k[1] for k in _KINDS]
KIND_MNEM = [k[2] for k in _KINDS]
K = {name: i for i, name in enumerate(KIND_NAMES)}
BCOND0 = K['beq']

# The condition codes, on F = [N, Z, C, V].
COND = [
    lambda F: F[1], lambda F: not F[1], lambda F: F[2], lambda F: not F[2],
    lambda F: F[0], lambda F: not F[0], lambda F: F[3], lambda F: not F[3],
    lambda F: F[2] and not F[1], lambda F: (not F[2]) or F[1],
    lambda F: F[0] == F[3], lambda F: F[0] != F[3],
    lambda F: (not F[1]) and F[0] == F[3], lambda F: F[1] or F[0] != F[3],
]


def _sx(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


def _regs(mask):
    return [r for r in range(16) if mask >> r & 1]


# ---------------------------------------------------------------------------
# ELF32
# ---------------------------------------------------------------------------
SHF_WRITE, SHF_ALLOC, SHF_EXECINSTR = 1, 2, 4
STT_OBJECT, STT_FUNC = 1, 2


class Elf:
    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as fh:
            data = fh.read()
        if data[:4] != b'\x7fELF' or data[4] != 1 or data[5] != 1:
            raise ThumbError(f'{path}: not a 32-bit little-endian ELF file')
        (_type, machine, _ver, entry, phoff, shoff, _flags, _ehsize, phentsize, phnum,
         shentsize, shnum, shstrndx) = struct.unpack_from('<HHIIIIIHHHHHH', data, 16)
        if machine != 40:
            raise ThumbError(f'{path}: not an ARM ELF file (e_machine {machine})')
        self.entry = entry
        self.segments = []
        for i in range(phnum):
            p_type, p_off, p_vaddr, _pa, p_filesz, p_memsz, p_flags, _al = struct.unpack_from('<8I', data, phoff + i * phentsize)
            if p_type == 1 and p_memsz:
                self.segments.append((p_vaddr, p_memsz, data[p_off:p_off + p_filesz], p_flags))
        raw = [struct.unpack_from('<10I', data, shoff + i * shentsize) for i in range(shnum)]

        def cstr(base, off):
            end = data.index(b'\0', base + off)
            return data[base + off:end].decode('ascii', 'replace')
        shstr = raw[shstrndx][4]
        self.sections = [dict(name=cstr(shstr, r[0]), type=r[1], flags=r[2], addr=r[3], offset=r[4], size=r[5], link=r[6])
                         for r in raw]
        self.symbols = []
        for s in self.sections:
            if s['type'] != 2:          # SHT_SYMTAB
                continue
            strtab = self.sections[s['link']]['offset']
            for off in range(s['offset'], s['offset'] + s['size'], 16):
                st_name, value, size, info, _other, shndx = struct.unpack_from('<IIIBBH', data, off)
                if st_name:
                    self.symbols.append((cstr(strtab, st_name), value, size, info & 15, info >> 4, shndx))

    def sym(self, name):
        for s in self.symbols:
            if s[0] == name and s[3] in (STT_OBJECT, STT_FUNC):
                return s
        raise ThumbError(f'{self.path}: no symbol {name}')


# ---------------------------------------------------------------------------
# The machine.
# ---------------------------------------------------------------------------
class Machine:
    def __init__(self, elf):
        self.elf = elf
        self.mem = bytearray(MAIN_SIZE)
        self.perm = bytearray(MAIN_SIZE >> 2)      # per word: 1 readable, 2 writable
        for vaddr, memsz, blob, _flags in elf.segments:
            if vaddr < MAIN_BASE or vaddr + memsz > STACK_LO:
                raise ThumbError(f'segment {vaddr:#x}+{memsz:#x} is not inside main RAM below the stack')
            self.mem[vaddr - MAIN_BASE:vaddr - MAIN_BASE + len(blob)] = blob
        for s in elf.sections:
            if s['flags'] & SHF_ALLOC and s['size']:
                self._grant(s['addr'], s['size'], 1 | (2 if s['flags'] & SHF_WRITE else 0))
        self._grant(STACK_LO, MAIN_BASE + MAIN_SIZE - STACK_LO, 3)
        self.exec_ranges = [(s['addr'], s['addr'] + s['size']) for s in elf.sections
                            if s['flags'] & SHF_EXECINSTR and s['size']]
        maps = sorted((v & ~1, n[1]) for (n, v, _sz, _t, _b, _sh) in elf.symbols
                      if n[:1] == '$' and n[1:2] in ('a', 't', 'd') and (len(n) == 2 or n[2] == '.'))
        self.map_addr = [a for a, _k in maps]
        self.map_kind = [k for _a, k in maps]
        self.R = [0] * 16
        self.F = [0, 0, 0, 0]                    # N Z C V
        self.cache = {}
        self.taken = set()                       # conditional branches seen taken / not taken
        self.not_taken = set()
        self.halted = False
        self.trace = []
        self._fast = self._make_mem(None)
        self._traced = self._make_mem(self.trace)
        self._use(self._fast)

    def _grant(self, addr, size, p):
        for w in range((addr - MAIN_BASE) >> 2, (addr + size - MAIN_BASE + 3) >> 2):
            self.perm[w] |= p

    # ---- memory: every access aligned, in range and permitted ----
    def _bad(self, a, size, what):
        o = a - MAIN_BASE
        if a & (size - 1):
            raise ThumbError(f'unaligned {size}-byte {what} at {a:#010x}')
        if o < 0 or o >= MAIN_SIZE:
            raise ThumbError(f'{size}-byte {what} at {a:#010x} is outside main RAM')
        raise ThumbError(f'{size}-byte {what} at {a:#010x} is not permitted (unmapped, or code/constants)')

    def _make_mem(self, trace):
        mem, perm, base, size = self.mem, self.perm, MAIN_BASE, MAIN_SIZE
        g32, p32 = struct.Struct('<I').unpack_from, struct.Struct('<I').pack_into
        g16, p16 = struct.Struct('<H').unpack_from, struct.Struct('<H').pack_into
        bad = self._bad
        app = trace.append if trace is not None else None

        def ld32(a):
            o = a - base
            if a & 3 or o < 0 or o >= size or not perm[o >> 2] & 1:
                bad(a, 4, 'load')
            if app:
                app((a, 4, 0))
            return g32(mem, o)[0]

        def ldlit(a):
            o = a - base
            if a & 3 or o < 0 or o >= size or not perm[o >> 2] & 1:
                bad(a, 4, 'literal load')
            if app:
                app((a, 4, 2))
            return g32(mem, o)[0]

        def ld16(a):
            o = a - base
            if a & 1 or o < 0 or o >= size or not perm[o >> 2] & 1:
                bad(a, 2, 'load')
            if app:
                app((a, 2, 0))
            return g16(mem, o)[0]

        def ld8(a):
            o = a - base
            if o < 0 or o >= size or not perm[o >> 2] & 1:
                bad(a, 1, 'load')
            if app:
                app((a, 1, 0))
            return mem[o]

        def st32(a, v):
            o = a - base
            if a & 3 or o < 0 or o >= size or not perm[o >> 2] & 2:
                bad(a, 4, 'store')
            if app:
                app((a, 4, 1))
            p32(mem, o, v)

        def st16(a, v):
            o = a - base
            if a & 1 or o < 0 or o >= size or not perm[o >> 2] & 2:
                bad(a, 2, 'store')
            if app:
                app((a, 2, 1))
            p16(mem, o, v & 0xFFFF)

        def st8(a, v):
            o = a - base
            if o < 0 or o >= size or not perm[o >> 2] & 2:
                bad(a, 1, 'store')
            if app:
                app((a, 1, 1))
            mem[o] = v & 0xFF
        return (ld32, ldlit, ld16, ld8, st32, st16, st8)

    def _use(self, fns):
        self.ld32, self.ldlit, self.ld16, self.ld8, self.st32, self.st16, self.st8 = fns

    def peek32(self, a):
        return struct.unpack_from('<I', self.mem, a - MAIN_BASE)[0]

    def halfword(self, pc):
        return struct.unpack_from('<H', self.mem, pc - MAIN_BASE)[0]

    # ---- decode: one closure per instruction address ----
    def _check_code(self, pc):
        if pc & 1 or not any(lo <= pc < hi for lo, hi in self.exec_ranges):
            raise ThumbError(f'instruction fetch at {pc:#010x} is outside the code')
        i = bisect.bisect_right(self.map_addr, pc) - 1
        kind = self.map_kind[i] if i >= 0 else '?'
        if kind != 't':
            what = {'d': 'a literal pool or data', 'a': 'ARM code'}.get(kind, 'unmarked bytes')
            raise ThumbError(f'execution reached {what} at {pc:#010x}')

    def decode(self, pc):
        self._check_code(pc)
        hw = self.halfword(pc)
        try:
            d = self._decode(pc, hw)
        except ThumbError as e:
            raise ThumbError(f'at {pc:#010x} (halfword {hw:#06x}): {e}') from None
        self.cache[pc] = d
        return d

    def _decode(self, pc, hw):   # (fn, kind, reads mask, load dest, register count, static target,
                                 #  (registers, immediates) as objdump prints them)
        R, F, M = self.R, self.F, self
        t = hw >> 13
        if t == 0:
            op = (hw >> 11) & 3
            rs, rd = (hw >> 3) & 7, hw & 7
            if op == 3:                                           # format 2: add/subtract
                isimm, sub, x = (hw >> 10) & 1, (hw >> 9) & 1, (hw >> 6) & 7
                if isimm:
                    b = x
                    if sub:
                        def f(pc):
                            a = R[rs]; r = (a - b) & MASK; R[rd] = r
                            F[0] = r >> 31; F[1] = r == 0; F[2] = a >= b; F[3] = ((a ^ b) & (a ^ r)) >> 31
                            return pc + 2
                        return (f, K['sub_imm3'], 1 << rs, -1, 0, None, ((rd, rs), (b,)))

                    def f(pc):
                        a = R[rs]; s = a + b; r = s & MASK; R[rd] = r
                        F[0] = r >> 31; F[1] = r == 0; F[2] = s >> 32; F[3] = ((a ^ r) & (b ^ r)) >> 31
                        return pc + 2
                    return (f, K['add_imm3'], 1 << rs, -1, 0, None, ((rd, rs), (b,)))
                rn = x
                if sub:
                    def f(pc):
                        a = R[rs]; b = R[rn]; r = (a - b) & MASK; R[rd] = r
                        F[0] = r >> 31; F[1] = r == 0; F[2] = a >= b; F[3] = ((a ^ b) & (a ^ r)) >> 31
                        return pc + 2
                    return (f, K['sub_reg'], (1 << rs) | (1 << rn), -1, 0, None, ((rd, rs, rn), ()))

                def f(pc):
                    a = R[rs]; b = R[rn]; s = a + b; r = s & MASK; R[rd] = r
                    F[0] = r >> 31; F[1] = r == 0; F[2] = s >> 32; F[3] = ((a ^ r) & (b ^ r)) >> 31
                    return pc + 2
                return (f, K['add_reg'], (1 << rs) | (1 << rn), -1, 0, None, ((rd, rs, rn), ()))
            imm = (hw >> 6) & 31                                  # format 1: move shifted register
            if op == 0:
                if imm == 0:
                    def f(pc):
                        v = R[rs]; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
                        return pc + 2
                    return (f, K['lsl_imm0'], 1 << rs, -1, 0, None, ((rd, rs), ()))
                back = 32 - imm

                def f(pc):
                    v = R[rs]; F[2] = (v >> back) & 1; v = (v << imm) & MASK; R[rd] = v
                    F[0] = v >> 31; F[1] = v == 0
                    return pc + 2
                return (f, K['lsl_imm'], 1 << rs, -1, 0, None, ((rd, rs), (imm,)))
            n = imm or 32                                         # LSR/ASR #0 encode #32
            if op == 1:
                def f(pc):
                    v = R[rs]; F[2] = (v >> (n - 1)) & 1; v >>= n; R[rd] = v
                    F[0] = v >> 31; F[1] = v == 0
                    return pc + 2
                return (f, K['lsr_imm'], 1 << rs, -1, 0, None, ((rd, rs), (n,)))

            def f(pc):
                v = R[rs]
                if v & 0x80000000:
                    v -= 0x100000000
                F[2] = (v >> (n - 1)) & 1; v = (v >> n) & MASK; R[rd] = v
                F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['asr_imm'], 1 << rs, -1, 0, None, ((rd, rs), (n,)))

        if t == 1:                                                # format 3: immediate
            op, rd, imm = (hw >> 11) & 3, (hw >> 8) & 7, hw & 0xFF
            if op == 0:
                z = imm == 0

                def f(pc):
                    R[rd] = imm; F[0] = 0; F[1] = z
                    return pc + 2
                return (f, K['mov_imm8'], 0, -1, 0, None, ((rd,), (imm,)))
            if op == 1:
                def f(pc):
                    a = R[rd]; r = (a - imm) & MASK
                    F[0] = r >> 31; F[1] = r == 0; F[2] = a >= imm; F[3] = ((a ^ imm) & (a ^ r)) >> 31
                    return pc + 2
                return (f, K['cmp_imm8'], 1 << rd, -1, 0, None, ((rd,), (imm,)))
            if op == 2:
                def f(pc):
                    a = R[rd]; s = a + imm; r = s & MASK; R[rd] = r
                    F[0] = r >> 31; F[1] = r == 0; F[2] = s >> 32; F[3] = ((a ^ r) & (imm ^ r)) >> 31
                    return pc + 2
                return (f, K['add_imm8'], 1 << rd, -1, 0, None, ((rd,), (imm,)))

            def f(pc):
                a = R[rd]; r = (a - imm) & MASK; R[rd] = r
                F[0] = r >> 31; F[1] = r == 0; F[2] = a >= imm; F[3] = ((a ^ imm) & (a ^ r)) >> 31
                return pc + 2
            return (f, K['sub_imm8'], 1 << rd, -1, 0, None, ((rd,), (imm,)))

        if t == 2:
            if hw >> 10 == 0x10:                                  # format 4: ALU operations
                return self._alu(hw)
            if hw >> 10 == 0x11:                                  # format 5: hi registers, BX/BLX
                return self._hireg(pc, hw)
            if hw >> 11 == 0x09:                                  # format 6: PC-relative load
                rd, off = (hw >> 8) & 7, (hw & 0xFF) << 2

                def f(pc):
                    R[rd] = M.ldlit(((pc + 4) & ~3) + off)
                    return pc + 2
                return (f, K['ldr_lit'], 0, rd, 0, None, ((rd, 15), (off,)))
            ro, rb, rd = (hw >> 6) & 7, (hw >> 3) & 7, hw & 7    # formats 7/8: register offset
            if not (hw >> 9) & 1:
                ld, byte = (hw >> 11) & 1, (hw >> 10) & 1
                if ld and byte:
                    def f(pc):
                        R[rd] = M.ld8((R[rb] + R[ro]) & MASK)
                        return pc + 2
                    return (f, K['ldrb_rr'], (1 << rb) | (1 << ro), rd, 0, None, ((rd, rb, ro), ()))
                if ld:
                    def f(pc):
                        R[rd] = M.ld32((R[rb] + R[ro]) & MASK)
                        return pc + 2
                    return (f, K['ldr_rr'], (1 << rb) | (1 << ro), rd, 0, None, ((rd, rb, ro), ()))
                if byte:
                    def f(pc):
                        M.st8((R[rb] + R[ro]) & MASK, R[rd])
                        return pc + 2
                    return (f, K['strb_rr'], (1 << rb) | (1 << ro) | (1 << rd), -1, 0, None, ((rd, rb, ro), ()))

                def f(pc):
                    M.st32((R[rb] + R[ro]) & MASK, R[rd])
                    return pc + 2
                return (f, K['str_rr'], (1 << rb) | (1 << ro) | (1 << rd), -1, 0, None, ((rd, rb, ro), ()))
            hs = (hw >> 10) & 3                                   # bit 11 H, bit 10 S
            if hs == 0:
                def f(pc):
                    M.st16((R[rb] + R[ro]) & MASK, R[rd])
                    return pc + 2
                return (f, K['strh_rr'], (1 << rb) | (1 << ro) | (1 << rd), -1, 0, None, ((rd, rb, ro), ()))
            if hs == 2:
                def f(pc):
                    R[rd] = M.ld16((R[rb] + R[ro]) & MASK)
                    return pc + 2
                return (f, K['ldrh_rr'], (1 << rb) | (1 << ro), rd, 0, None, ((rd, rb, ro), ()))
            if hs == 1:
                def f(pc):
                    v = M.ld8((R[rb] + R[ro]) & MASK)
                    R[rd] = (v | 0xFFFFFF00) if v & 0x80 else v
                    return pc + 2
                return (f, K['ldrsb_rr'], (1 << rb) | (1 << ro), rd, 0, None, ((rd, rb, ro), ()))

            def f(pc):
                v = M.ld16((R[rb] + R[ro]) & MASK)
                R[rd] = (v | 0xFFFF0000) if v & 0x8000 else v
                return pc + 2
            return (f, K['ldrsh_rr'], (1 << rb) | (1 << ro), rd, 0, None, ((rd, rb, ro), ()))

        if t == 3:                                                # format 9: immediate offset
            byte, ld, imm, rb, rd = (hw >> 12) & 1, (hw >> 11) & 1, (hw >> 6) & 31, (hw >> 3) & 7, hw & 7
            if byte:
                if ld:
                    def f(pc):
                        R[rd] = M.ld8((R[rb] + imm) & MASK)
                        return pc + 2
                    return (f, K['ldrb_imm'], 1 << rb, rd, 0, None, ((rd, rb), (imm,)))

                def f(pc):
                    M.st8((R[rb] + imm) & MASK, R[rd])
                    return pc + 2
                return (f, K['strb_imm'], (1 << rb) | (1 << rd), -1, 0, None, ((rd, rb), (imm,)))
            off = imm << 2
            if ld:
                def f(pc):
                    R[rd] = M.ld32((R[rb] + off) & MASK)
                    return pc + 2
                return (f, K['ldr_imm'], 1 << rb, rd, 0, None, ((rd, rb), (off,)))

            def f(pc):
                M.st32((R[rb] + off) & MASK, R[rd])
                return pc + 2
            return (f, K['str_imm'], (1 << rb) | (1 << rd), -1, 0, None, ((rd, rb), (off,)))

        if t == 4:
            if not (hw >> 12) & 1:                                # format 10: halfword
                ld, off, rb, rd = (hw >> 11) & 1, ((hw >> 6) & 31) << 1, (hw >> 3) & 7, hw & 7
                if ld:
                    def f(pc):
                        R[rd] = M.ld16((R[rb] + off) & MASK)
                        return pc + 2
                    return (f, K['ldrh_imm'], 1 << rb, rd, 0, None, ((rd, rb), (off,)))

                def f(pc):
                    M.st16((R[rb] + off) & MASK, R[rd])
                    return pc + 2
                return (f, K['strh_imm'], (1 << rb) | (1 << rd), -1, 0, None, ((rd, rb), (off,)))
            ld, rd, off = (hw >> 11) & 1, (hw >> 8) & 7, (hw & 0xFF) << 2   # format 11: SP-relative
            if ld:
                def f(pc):
                    R[rd] = M.ld32((R[13] + off) & MASK)
                    return pc + 2
                return (f, K['ldr_sp'], 1 << 13, rd, 0, None, ((rd, 13), (off,)))

            def f(pc):
                M.st32((R[13] + off) & MASK, R[rd])
                return pc + 2
            return (f, K['str_sp'], (1 << 13) | (1 << rd), -1, 0, None, ((rd, 13), (off,)))

        if t == 5:
            if not (hw >> 12) & 1:                                # format 12: load address
                sp, rd, off = (hw >> 11) & 1, (hw >> 8) & 7, (hw & 0xFF) << 2
                if sp:
                    def f(pc):
                        R[rd] = (R[13] + off) & MASK
                        return pc + 2
                    return (f, K['add_rd_sp'], 1 << 13, -1, 0, None, ((rd, 13), (off,)))

                def f(pc):
                    R[rd] = ((pc + 4) & ~3) + off
                    return pc + 2
                return (f, K['add_rd_pc'], 0, -1, 0, None, ((rd, 15), (off,)))
            return self._misc(pc, hw)

        if t == 6:
            if not (hw >> 12) & 1:                                # format 15: multiple load/store
                return self._ldmstm(hw)
            cond = (hw >> 8) & 15
            if cond == 15:                                        # format 17: SWI
                raise ThumbError(f'SWI {hw & 0xFF:#x}: the driver makes no system calls')
            if cond == 14:
                raise ThumbError('conditional branch with condition 1110 is UNDEFINED')
            off = 4 + (_sx(hw & 0xFF, 8) << 1)                    # format 16: conditional branch
            test, T, N = COND[cond], self.taken, self.not_taken

            def f(pc):
                if test(F):
                    T.add(pc)
                    return pc + off
                N.add(pc)
                return pc + 2
            return (f, BCOND0 + cond, 0, -1, 0, pc + off, ((), ()))

        # t == 7: format 18 (B) and format 19 (BL/BLX halves)
        h = (hw >> 11) & 3
        if h == 0:
            off = 4 + (_sx(hw & 0x7FF, 11) << 1)

            def f(pc):
                return pc + off
            return (f, K['b'], 0, -1, 0, pc + off, ((), ()))
        if h == 2:                                                # BL/BLX prefix: LR = PC + (offset << 12)
            hi = _sx(hw & 0x7FF, 11) << 12
            nxt = self.halfword(pc + 2) if any(lo <= pc + 2 < end for lo, end in self.exec_ranges) else 0
            target = ((pc + 4 + hi + ((nxt & 0x7FF) << 1)) & MASK) if nxt >> 11 == 0x1F else None

            def f(pc):
                R[14] = (pc + 4 + hi) & MASK
                return pc + 2
            return (f, K['bl_prefix'], 0, -1, 0, target, ((), ()))
        lo = (hw & 0x7FF) << 1
        if h == 3:                                                # BL suffix
            def f(pc):
                tgt = (R[14] + lo) & MASK
                R[14] = (pc + 2) | 1
                return tgt
            return (f, K['bl'], 1 << 14, -1, 0, None, ((), ()))
        if lo & 2:                                                # BLX suffix, odd offset
            raise ThumbError('BLX (immediate) suffix with bit 0 set is UNDEFINED')

        def f(pc):
            raise ThumbError(f'BLX (immediate) to {(R[14] + lo) & ~3 & MASK:#010x} would enter ARM state')
        return (f, K['bl'], 1 << 14, -1, 0, None, ((), ()))

    def _alu(self, hw):
        R, F = self.R, self.F
        op, rs, rd = (hw >> 6) & 15, (hw >> 3) & 7, hw & 7
        both = (1 << rs) | (1 << rd)
        if op == 0:
            def f(pc):
                v = R[rd] & R[rs]; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['and'], both, -1, 0, None, ((rd, rs), ()))
        if op == 1:
            def f(pc):
                v = R[rd] ^ R[rs]; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['eor'], both, -1, 0, None, ((rd, rs), ()))
        if op == 2:                                               # LSL by register: bottom byte
            def f(pc):
                v, n = R[rd], R[rs] & 0xFF
                if n:
                    if n < 32:
                        F[2] = (v >> (32 - n)) & 1; v = (v << n) & MASK
                    else:
                        F[2] = (v & 1) if n == 32 else 0; v = 0
                    R[rd] = v
                F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['lsl_reg'], both, -1, 0, None, ((rd, rs), ()))
        if op == 3:
            def f(pc):
                v, n = R[rd], R[rs] & 0xFF
                if n:
                    if n < 32:
                        F[2] = (v >> (n - 1)) & 1; v >>= n
                    else:
                        F[2] = (v >> 31) if n == 32 else 0; v = 0
                    R[rd] = v
                F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['lsr_reg'], both, -1, 0, None, ((rd, rs), ()))
        if op == 4:
            def f(pc):
                v, n = R[rd], R[rs] & 0xFF
                if n:
                    if n < 32:
                        s = v - 0x100000000 if v & 0x80000000 else v
                        F[2] = (s >> (n - 1)) & 1; v = (s >> n) & MASK
                    else:
                        F[2] = v >> 31; v = MASK if v >> 31 else 0
                    R[rd] = v
                F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['asr_reg'], both, -1, 0, None, ((rd, rs), ()))
        if op == 5:
            def f(pc):
                a, b = R[rd], R[rs]; s = a + b + (1 if F[2] else 0); r = s & MASK; R[rd] = r
                F[0] = r >> 31; F[1] = r == 0; F[2] = s >> 32; F[3] = ((a ^ r) & (b ^ r)) >> 31
                return pc + 2
            return (f, K['adc'], both, -1, 0, None, ((rd, rs), ()))
        if op == 6:                                               # a - b - !C = a + ~b + C
            def f(pc):
                a, b = R[rd], R[rs]; s = a + (b ^ MASK) + (1 if F[2] else 0); r = s & MASK; R[rd] = r
                F[0] = r >> 31; F[1] = r == 0; F[2] = s >> 32; F[3] = ((a ^ b) & (a ^ r)) >> 31
                return pc + 2
            return (f, K['sbc'], both, -1, 0, None, ((rd, rs), ()))
        if op == 7:
            def f(pc):
                v, n = R[rd], R[rs] & 0xFF
                if n:
                    k = n & 31
                    if k:
                        F[2] = (v >> (k - 1)) & 1; v = ((v >> k) | (v << (32 - k))) & MASK
                    else:
                        F[2] = v >> 31
                    R[rd] = v
                F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['ror_reg'], both, -1, 0, None, ((rd, rs), ()))
        if op == 8:
            def f(pc):
                v = R[rd] & R[rs]; F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['tst'], both, -1, 0, None, ((rd, rs), ()))
        if op == 9:
            def f(pc):
                b = R[rs]; r = (-b) & MASK; R[rd] = r
                F[0] = r >> 31; F[1] = r == 0; F[2] = b == 0; F[3] = (b & r) >> 31
                return pc + 2
            return (f, K['neg'], 1 << rs, -1, 0, None, ((rd, rs), ()))
        if op == 10:
            def f(pc):
                a, b = R[rd], R[rs]; r = (a - b) & MASK
                F[0] = r >> 31; F[1] = r == 0; F[2] = a >= b; F[3] = ((a ^ b) & (a ^ r)) >> 31
                return pc + 2
            return (f, K['cmp_reg'], both, -1, 0, None, ((rd, rs), ()))
        if op == 11:
            def f(pc):
                a, b = R[rd], R[rs]; s = a + b; r = s & MASK
                F[0] = r >> 31; F[1] = r == 0; F[2] = s >> 32; F[3] = ((a ^ r) & (b ^ r)) >> 31
                return pc + 2
            return (f, K['cmn'], both, -1, 0, None, ((rd, rs), ()))
        if op == 12:
            def f(pc):
                v = R[rd] | R[rs]; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['orr'], both, -1, 0, None, ((rd, rs), ()))
        if op == 13:                                              # MULS: C and V unchanged on ARMv5
            def f(pc):
                v = (R[rd] * R[rs]) & MASK; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['mul'], both, -1, 0, None, ((rd, rs), ()))
        if op == 14:
            def f(pc):
                v = R[rd] & ~R[rs] & MASK; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
                return pc + 2
            return (f, K['bic'], both, -1, 0, None, ((rd, rs), ()))

        def f(pc):
            v = R[rs] ^ MASK; R[rd] = v; F[0] = v >> 31; F[1] = v == 0
            return pc + 2
        return (f, K['mvn'], 1 << rs, -1, 0, None, ((rd, rs), ()))

    def _hireg(self, pc, hw):
        R, F = self.R, self.F
        op, h1, h2 = (hw >> 8) & 3, (hw >> 7) & 1, (hw >> 6) & 1
        rm, rd = ((hw >> 3) & 7) | (h2 << 3), (hw & 7) | (h1 << 3)
        if op == 3:
            if hw & 7:
                raise ThumbError('BX/BLX with non-zero bits 2:0 is UNPREDICTABLE')
            if h1 and rm == 15:
                raise ThumbError('BLX pc is UNPREDICTABLE')
            if h1:                                                # BLX Rm (ARMv5T)
                def f(pc):
                    t = R[rm]
                    if not t & 1:
                        raise ThumbError(f'BLX to {t:#010x} would enter ARM state')
                    R[14] = (pc + 2) | 1
                    return t & ~1
                return (f, K['blx_reg'], 1 << rm, -1, 0, None, ((rm,), ()))

            def f(pc):
                t = pc + 4 if rm == 15 else R[rm]
                if not t & 1:
                    raise ThumbError(f'BX to {t:#010x} would enter ARM state')
                return t & ~1
            return (f, K['bx'], 1 << rm, -1, 0, None, ((rm,), ()))
        if not h1 and not h2:
            raise ThumbError('hi-register ADD/CMP/MOV with two low registers is UNPREDICTABLE on ARMv5TE')
        if op == 1:
            if rd == 15 or rm == 15:
                raise ThumbError('CMP with the PC is UNPREDICTABLE')

            def f(pc):
                a, b = R[rd], R[rm]; r = (a - b) & MASK
                F[0] = r >> 31; F[1] = r == 0; F[2] = a >= b; F[3] = ((a ^ b) & (a ^ r)) >> 31
                return pc + 2
            return (f, K['hi_cmp'], (1 << rd) | (1 << rm), -1, 0, None, ((rd, rm), ()))
        if op == 0:
            if rd == 15:                                          # a branch; bit 0 ignored, no state change
                def f(pc):
                    b = pc + 4 if rm == 15 else R[rm]
                    return ((pc + 4) + b) & MASK & ~1
                return (f, K['hi_add_pc'], 1 << rm, -1, 0, None, ((rd, rm), ()))

            def f(pc):
                b = pc + 4 if rm == 15 else R[rm]
                R[rd] = (R[rd] + b) & MASK
                return pc + 2
            return (f, K['hi_add'], (1 << rd) | (1 << rm), -1, 0, None, ((rd, rm), ()))
        if rd == 15:
            def f(pc):
                b = pc + 4 if rm == 15 else R[rm]
                return b & MASK & ~1
            return (f, K['hi_mov_pc'], 1 << rm, -1, 0, None, ((rd, rm), ()))

        def f(pc):
            R[rd] = pc + 4 if rm == 15 else R[rm]
            return pc + 2
        return (f, K['hi_mov'], 1 << rm, -1, 0, None, ((rd, rm), ()))

    def _misc(self, pc, hw):                                      # 1011 xxxx
        R, M = self.R, self
        sub = (hw >> 8) & 15
        if sub == 0:                                              # format 13: ADD/SUB SP, #imm7 << 2
            off = (hw & 0x7F) << 2
            if hw & 0x80:
                def f(pc):
                    R[13] = (R[13] - off) & MASK
                    return pc + 2
                return (f, K['sub_sp'], 1 << 13, -1, 0, None, ((13,), (off,)))

            def f(pc):
                R[13] = (R[13] + off) & MASK
                return pc + 2
            return (f, K['add_sp'], 1 << 13, -1, 0, None, ((13,), (off,)))
        if sub in (4, 5):                                         # PUSH {rlist[, lr]}
            regs = _regs(hw & 0xFF) + ([14] if sub == 5 else [])
            if not regs:
                raise ThumbError('PUSH with an empty register list is UNPREDICTABLE')
            n = len(regs)

            def f(pc):
                a = (R[13] - 4 * n) & MASK
                for i, r in enumerate(regs):
                    M.st32(a + 4 * i, R[r])
                R[13] = a
                return pc + 2
            rmask = (1 << 13)
            for r in regs:
                rmask |= 1 << r
            return (f, K['push'], rmask, -1, n, None, (tuple(regs), ()))
        if sub in (12, 13):                                       # POP {rlist[, pc]}
            regs = _regs(hw & 0xFF)
            if not regs and sub == 12:
                raise ThumbError('POP with an empty register list is UNPREDICTABLE')
            n = len(regs) + (1 if sub == 13 else 0)
            last = regs[-1] if regs else -1
            if sub == 13:
                def f(pc):
                    a = R[13]
                    for i, r in enumerate(regs):
                        R[r] = M.ld32(a + 4 * i)
                    t = M.ld32(a + 4 * len(regs))
                    R[13] = (a + 4 * n) & MASK
                    if not t & 1:                                 # ARMv5T: POP {pc} interworks
                        raise ThumbError(f'POP {{pc}} of {t:#010x} would enter ARM state')
                    return t & ~1
                return (f, K['pop_pc'], 1 << 13, last, n, None, (tuple(regs) + (15,), ()))

            def f(pc):
                a = R[13]
                for i, r in enumerate(regs):
                    R[r] = M.ld32(a + 4 * i)
                R[13] = (a + 4 * n) & MASK
                return pc + 2
            return (f, K['pop'], 1 << 13, last, n, None, (tuple(regs), ()))
        if sub == 14:                                             # BKPT (ARMv5T)
            imm = hw & 0xFF
            if imm != HALT_IMM:
                raise ThumbError(f'BKPT {imm:#x} (only BKPT {HALT_IMM:#x} ends a run)')

            def f(pc):
                M.halted = True
                return HALT
            return (f, K['bkpt'], 0, -1, 0, None, None)
        raise ThumbError('this 1011 encoding is UNDEFINED on ARMv5TE (ARMv6 or later)')

    def _ldmstm(self, hw):
        R, M = self.R, self
        ld, rb, rlist = (hw >> 11) & 1, (hw >> 8) & 7, hw & 0xFF
        regs = _regs(rlist)
        if not regs:
            raise ThumbError('LDMIA/STMIA with an empty register list is UNPREDICTABLE')
        n = len(regs)
        if ld:
            wb = not (rlist >> rb) & 1                            # base in the list: the loaded value stays

            def f(pc):
                a = R[rb]
                for i, r in enumerate(regs):
                    R[r] = M.ld32(a + 4 * i)
                if wb:
                    R[rb] = (a + 4 * n) & MASK
                return pc + 2
            return (f, K['ldmia'] if wb else K['ldmia_nowb'], 1 << rb, regs[-1], n, None, ((rb,) + tuple(regs), ()))
        if (rlist >> rb) & 1 and regs[0] != rb:
            raise ThumbError('STMIA storing its base register when it is not the lowest is UNPREDICTABLE')
        rmask = 1 << rb
        for r in regs:
            rmask |= 1 << r

        def f(pc):
            a = R[rb]
            for i, r in enumerate(regs):
                M.st32(a + 4 * i, R[r])
            R[rb] = (a + 4 * n) & MASK
            return pc + 2
        return (f, K['stmia'], rmask, -1, n, None, ((rb,) + tuple(regs), ()))

    # ---- run ----
    def start(self, entry):
        if not entry & 1:
            raise ThumbError(f'entry point {entry:#010x} is ARM state')
        self.R[13] = STACK_TOP
        self.R[14] = 0
        return entry & ~1

    def run(self, pc, hooks=None, on_region=None):
        """Run to BKPT 0xAB. hooks: {entry address: name}; every BL into one of
        them is counted until it returns, and on_region(Region) gets the result."""
        R, cache, decode = self.R, self.cache, self.decode
        hooks = hooks or {}
        region = None
        steps = 0
        while True:
            d = cache.get(pc)
            if d is None:
                d = decode(pc)
            try:
                npc = d[0](pc)
            except ThumbError as e:
                raise ThumbError(f'at {pc:#010x} (halfword {self.halfword(pc):#06x}): {e}') from None
            steps += 1
            if region is not None:
                region.seq.append((pc, d, npc))
                if npc == region.ret and R[13] == region.sp:
                    self._use(self._fast)
                    region.dacc = list(self.trace)
                    self.trace.clear()
                    on_region(region)
                    region = None
                elif npc in hooks:
                    raise ThumbError(f'{hooks[npc]} called from inside a counted call (at {pc:#010x})')
            elif npc in hooks:
                region = self._open(pc, d, npc, hooks[npc])
            if npc == HALT:
                return steps
            if steps > MAX_STEPS:
                raise ThumbError(f'no BKPT {HALT_IMM:#x} after {MAX_STEPS} instructions (at {pc:#010x})')
            pc = npc

    def _open(self, pc, d, npc, name):
        if d[1] != K['bl']:
            raise ThumbError(f'{name} entered at {npc:#010x} by {KIND_NAMES[d[1]]}, not by a BL (at {pc:#010x})')
        pre = self.cache.get(pc - 2)
        if pre is None or pre[1] != K['bl_prefix']:
            raise ThumbError(f'the BL into {name} at {pc:#010x} has no prefix half before it')
        region = Region(name, self.R[14] & ~1, self.R[13], self.R[:4])
        region.seq.append((pc - 2, pre, pc))                     # the caller's BL pair
        region.seq.append((pc, d, npc))
        region.caller = {pc - 2, pc}
        self.trace.clear()
        self._use(self._traced)
        return region


class Region:
    """One counted call: every instruction from the BL to the return."""
    __slots__ = ('name', 'ret', 'sp', 'args', 'seq', 'dacc', 'caller', 'scenario', 'frame', 'stats')

    def __init__(self, name, ret, sp, args):
        self.name, self.ret, self.sp, self.args = name, ret, sp, args
        self.seq, self.dacc, self.caller = [], [], set()
        self.scenario = self.frame = None
        self.stats = None


# ---------------------------------------------------------------------------
# Counting and the cycle ESTIMATE.
# ---------------------------------------------------------------------------
CLASS_ROWS = [
    ('alu', 'ALU / data processing'), ('alu_rs', 'ALU, shift by register'), ('mul', 'MUL (MULS)'),
    ('ld_w', 'LDR word'), ('ld_h', 'LDRH/LDRSH'), ('ld_b', 'LDRB/LDRSB'), ('ld_lit', 'LDR literal (PC)'),
    ('st_w', 'STR word'), ('st_h', 'STRH'), ('st_b', 'STRB'),
    ('ldm', 'LDM/POP'), ('stm', 'STM/PUSH'),
    ('b_taken', 'branch taken (B, Bcc)'), ('b_not', 'branch not taken (Bcc)'),
    ('bl_pre', 'BL first half'), ('bl', 'BL second half'), ('bx', 'BX/BLX (register)'), ('pcw', 'data op writing PC'),
]
LOAD_CLASSES = ('ld_w', 'ld_h', 'ld_b', 'ld_lit')


class Placement:
    """Which placement unit (a function with its literal pool, a data object,
    the stack) an address belongs to, for the line counts at every alignment."""

    def __init__(self, elf, tcm_data=(), tcm=False):
        units = []
        self.writable = set()
        for (name, value, size, typ, _bind, shndx) in elf.symbols:
            if typ in (STT_OBJECT, STT_FUNC) and size and not name.startswith('$'):
                units.append(((value & ~1) if typ == STT_FUNC else value, size, name, typ))
                if typ == STT_OBJECT and 0 < shndx < len(elf.sections) and elf.sections[shndx]['flags'] & 1:   # SHF_WRITE
                    self.writable.add(name)
        units.sort()
        self.starts = [u[0] for u in units]
        self.units = units
        # The menu's placement (HUD step 2, navHudTick.itcm.cpp): the tick's code with
        # its literal pools and hudCore.h's constant tables in ITCM, the core object
        # (named here) and the VBlank interrupt's stack in DTCM. A line there is never
        # filled from main RAM. Empty: every line is main RAM, as the driver links it.
        self.tcm_data = set(tcm_data)
        self.tcm = tcm or bool(self.tcm_data)

    def in_tcm(self, name, kind):
        if not self.tcm:
            return False
        return kind == 'code' or name == 'stack' or name in self.tcm_data or (kind == 'data' and name not in self.writable
                                                                                and not name.startswith('?'))

    def unit(self, a):
        if STACK_LO <= a < MAIN_BASE + MAIN_SIZE:
            return ('stack', STACK_LO, 'stack')
        i = bisect.bisect_right(self.starts, a) - 1
        if i >= 0:
            start, size, name, typ = self.units[i]
            if a < start + size:
                return (name, start, 'code' if typ == STT_FUNC else 'data')
        return ('?%08x' % (a & ~31), a & ~31, 'data')


def _lines(accs, shift):
    s = set()
    for off, size in accs:
        a = off + shift
        s.add(a >> 5)
        s.add((a + size - 1) >> 5)
    return len(s)


def analyse(region, place):
    """Counts, class breakdown, the warm-cache cycle ESTIMATE and the line
    counts of one counted call."""
    seq = region.seq
    cls = dict.fromkeys([c for c, _ in CLASS_ROWS], 0)
    kinds = {}
    ldm_regs = ldm_pc = stm_regs = 0
    interlock = interlock_bh = interlock_bh2 = ldm_interlock = 0
    loads = 0
    n = len(seq)
    for i, (pc, d, npc) in enumerate(seq):
        k = d[1]
        kinds[KIND_NAMES[k]] = kinds.get(KIND_NAMES[k], 0) + 1
        c = KIND_CLASS[k]
        if c == 'bcond':
            cls['b_taken' if npc != pc + 2 else 'b_not'] += 1
        elif c == 'b':
            cls['b_taken'] += 1
        elif c == 'ldm':
            cls['ldm'] += 1
            ldm_regs += d[4]
            if k == K['pop_pc']:
                ldm_pc += 1
            if d[3] >= 0 and i + 1 < n and seq[i + 1][1][2] >> d[3] & 1:
                ldm_interlock += 1
        elif c == 'stm':
            cls['stm'] += 1
            stm_regs += d[4]
        elif c == 'sys':
            raise ThumbError('BKPT inside a counted call')
        else:
            cls[c] += 1
        if c in LOAD_CLASSES:
            loads += 1
            if i + 1 < n and seq[i + 1][1][2] >> d[3] & 1:
                interlock += 1
                if c in ('ld_h', 'ld_b'):
                    interlock_bh += 1
            elif c in ('ld_h', 'ld_b') and i + 2 < n and seq[i + 2][1][2] >> d[3] & 1:
                interlock_bh2 += 1
    # The assumed ARM946E-S model (see ASSUMPTIONS): 1 per data op, 3 per MULS,
    # 1 per load (+1 when the next instruction reads the loaded register), 1
    # per store, n per LDM/POP (+2 with PC), n per STM/PUSH, 3 per taken
    # branch and BL second half and BX/BLX, 1 per untaken branch, 1 per BL
    # first half.
    base = (cls['alu'] + cls['alu_rs'] + 3 * cls['mul'] + sum(cls[c] for c in LOAD_CLASSES)
            + cls['st_w'] + cls['st_h'] + cls['st_b'] + ldm_regs + 2 * ldm_pc + stm_regs
            + 3 * cls['b_taken'] + cls['b_not'] + cls['bl_pre'] + 3 * cls['bl'] + 3 * cls['bx'] + 3 * cls['pcw'])
    warm = base + interlock
    # Refinements the ARM9E-S TRM describes, not in the brief's model: byte and
    # halfword loads return a cycle later, a register-specified shift takes 2
    # cycles, and an LDM's last register interlocks like a load.
    refined = warm + interlock_bh + interlock_bh2 + cls['alu_rs'] + ldm_interlock
    total = sum(cls.values())
    if total != n:
        raise ThumbError(f'class breakdown {total} != {n} instructions')

    # Lines: instructions (not the caller's BL pair) and data, as linked and at
    # the worst alignment of each placement unit.
    iaddr = {pc for pc, _d, _n in seq if pc not in region.caller}
    ilines = {a >> 5 for a in iaddr}
    dl_all, dl_read, dl_stack, dl_lit = set(), set(), set(), set()
    per_unit = {}
    for (a, size, how) in region.dacc:
        ls = {a >> 5, (a + size - 1) >> 5}
        dl_all |= ls
        if how != 1:
            dl_read |= ls
        if how == 2:
            dl_lit |= ls
        name, start, ukind = place.unit(a)
        if name == 'stack':
            dl_stack |= ls
        u = per_unit.setdefault(name, {'start': start, 'kind': ukind, 'i': [], 'd': [], 'gran': 1})
        u['d'].append((a - start, size))
        u['gran'] = max(u['gran'], size)
    for a in iaddr:
        name, start, ukind = place.unit(a)
        u = per_unit.setdefault(name, {'start': start, 'kind': ukind, 'i': [], 'd': [], 'gran': 2})
        u['i'].append((a - start, 2))
        u['gran'] = max(u['gran'], 2)
    worst = main_worst = 0
    worst_units = {}
    for name, u in per_unit.items():
        gran = 4 if name == 'stack' else (2 if u['kind'] == 'code' else u['gran'])
        best = 0
        for shift in range(0, LINE, gran):
            best = max(best, _lines(u['i'], shift) + _lines(u['d'], shift))
        worst += best
        worst_units[name] = best
        if not place.in_tcm(name, u['kind']):
            main_worst += best
    region.stats = dict(
        n=n, classes=cls, kinds=kinds, ldm_regs=ldm_regs, ldm_pc=ldm_pc, stm_regs=stm_regs, loads=loads,
        interlock=interlock, warm=warm, warm_no_interlock=base, warm_all_loads_stall=base + loads,
        refined=refined, ilines=len(ilines), dlines=len(dl_all), dlines_read=len(dl_read),
        dlines_stack=len(dl_stack), dlines_lit=len(dl_lit), lines_linked=len(ilines) + len(dl_all),
        lines_worst=worst, lines_main=main_worst, worst_units=worst_units)
    return region.stats


def cold(stats, fill, lines_key='lines_worst'):
    return stats['warm'] + fill * stats[lines_key]


def us(cycles, mhz):
    return cycles / mhz


# ---------------------------------------------------------------------------
# objdump cross-check: every executed address decodes as objdump says.
# ---------------------------------------------------------------------------
_OBJ_LINE = re.compile(r'^\s*([0-9a-f]+):\s+([0-9a-f]{4})(?: ([0-9a-f]{4}))?\s+(\S+)\s*(.*)$')


def objdump_map(objdump, elf_path):
    out = subprocess.run([objdump, '-d', elf_path], check=True, capture_output=True, text=True).stdout
    table = {}
    for line in out.splitlines():
        m = _OBJ_LINE.match(line)
        if not m:
            continue
        addr = int(m.group(1), 16)
        hw1 = int(m.group(2), 16)
        mnem = m.group(4).split('.')[0]
        ops = m.group(5)
        table[addr] = (hw1, mnem, ops)
    return table


def objdump_check(machine, table):
    bad = []
    for pc, d in sorted(machine.cache.items()):
        k = d[1]
        name = KIND_NAMES[k]
        if name == 'bl':                                          # the pair is one objdump line
            ent = table.get(pc - 2)
            if ent is None or ent[1] != 'bl':
                bad.append(f'{pc:#010x}: BL second half, objdump has no bl at {pc - 2:#010x}')
            continue
        ent = table.get(pc)
        if ent is None:
            bad.append(f'{pc:#010x}: executed, but objdump shows no instruction there')
            continue
        hw1, mnem, ops = ent
        if hw1 != machine.halfword(pc):
            bad.append(f'{pc:#010x}: halfword {machine.halfword(pc):#06x} but objdump shows {hw1:#06x}')
        if mnem not in KIND_MNEM[k]:
            bad.append(f'{pc:#010x}: decoded as {name}, objdump says {mnem} {ops}')
            continue
        if d[5] is not None:
            m = re.match(r'([0-9a-f]+)', ops)
            if not m or int(m.group(1), 16) != d[5]:
                bad.append(f'{pc:#010x}: {name} target {d[5]:#010x}, objdump says {ops}')
        if d[6] is not None:                                      # the fields the closure uses, as objdump reads them
            want = ((8, 8), ()) if mnem == 'nop' else _obj_operands(ops)
            if (tuple(d[6][0]), tuple(d[6][1])) != want:
                bad.append(f'{pc:#010x}: {name} decoded registers {d[6][0]} immediates {d[6][1]}, '
                           f'objdump says {mnem} {ops.strip()}')
    return bad


_REG_NAMES = {'sb': 9, 'sl': 10, 'fp': 11, 'ip': 12, 'sp': 13, 'lr': 14, 'pc': 15}


def _obj_operands(ops):
    """Registers and immediates in objdump's operand text, in order (comments and symbol names dropped)."""
    ops = re.sub(r'<[^>]*>', '', ops.split('@')[0])
    regs = tuple(_REG_NAMES[t] if t in _REG_NAMES else int(t[1:])
                 for t in re.findall(r'\b(r1[0-5]|r[0-9]|sb|sl|fp|ip|sp|lr|pc)\b', ops))
    imms = tuple(int(x, 0) for x in re.findall(r'#(-?(?:0x[0-9a-fA-F]+|\d+))', ops))
    return regs, imms


# ---------------------------------------------------------------------------
# Negative tests: what must stop the interpreter.
# ---------------------------------------------------------------------------
def negative_tests():
    """Tiny programs the interpreter must refuse, each with the address."""
    class FakeElf:
        pass
    base = MAIN_BASE + 0x1000
    cases = [
        ('conditional branch cond 1110', [0xDE00], 'UNDEFINED'),
        ('ARMv6 CPS/SXTH space (0xB6xx)', [0xB660], 'UNDEFINED'),
        ('MOV hi-form with two low registers', [0x4601], 'UNPREDICTABLE'),
        ('BX to an even address', [0x2000, 0x4700], 'ARM state'),
        ('BLX (immediate) suffix', [0xF000, 0xE800], 'ARM state'),
        ('SWI', [0xDF00], 'SWI'),
        ('BKPT other than 0xAB', [0xBE01], 'BKPT'),
        # movs r0,#1; ldr r3,=0x02002000; adds r0,r0,r3; ldr r0,[r0]
        ('unaligned word load', [0x2001, 0x4B02, 0x18C0, 0x6800, 0xBEAB, 0x0000, 0x2000, 0x0200], 'unaligned'),
        ('store into code', [0x4B01, 0x601B, 0xBEAB, 0xBEAB, 0x1000, 0x0200], 'not permitted'),
        ('empty POP list', [0xBC00], 'UNPREDICTABLE'),
        ('execute a literal pool', [0xE7FF, 0x0000], 'literal pool'),
    ]
    results = []
    for what, code, want in cases:
        fe = FakeElf()
        blob = b''.join(struct.pack('<H', h) for h in code)
        fe.segments = [(base, 0x1000, blob, 7)]
        fe.sections = [dict(name='.text', type=1, flags=SHF_ALLOC | SHF_EXECINSTR, addr=base, size=0x1000, offset=0, link=0),
                       dict(name='.data', type=1, flags=SHF_ALLOC | SHF_WRITE, addr=base + 0x1000, size=0x100, offset=0, link=0)]
        syms = [('$t', base, 0, 0, 0, 1)]
        if what == 'execute a literal pool':
            syms.append(('$d', base + 2, 0, 0, 0, 1))
        fe.symbols = syms
        m = Machine(fe)
        try:
            m.run(m.start(base | 1))
            results.append((what, False, 'ran to the end without stopping'))
        except ThumbError as e:
            msg = str(e)
            ok = want in msg and ('0x0200' in msg)
            results.append((what, ok, msg))
    return results


def cost_model_test():
    """The counting and pricing, on a hand-assembled call whose numbers are
    worked out by hand in the comments. Returns a list of problems."""
    class FakeElf:
        pass
    base, data = MAIN_BASE + 0x1000, MAIN_BASE + 0x2000
    code = [
        0xF000, 0xF81E,     # 1000 bl 1040          BL first half 1, second half 3 (the caller's pair)
        0xBEAB,             # 1004 bkpt 0xab
    ] + [0] * 29 + [        # 1006-103f unused: the caller's line is not the callee's
        0xB510,             # 1040 push {r4, lr}    2 (2 registers)
        0x4B06,             # 1042 ldr r3, [pc, #24] -> 105c; 1, +1: the next instruction reads r3
        0x781C,             # 1044 ldrb r4, [r3, #0] 1, +1: the next reads r4 (+2 in the refined model)
        0x3401,             # 1046 adds r4, #1       1
        0x2C00,             # 1048 cmp r4, #0        1
        0xD000,             # 104a beq 104e          not taken: 1
        0xE000,             # 104c b 1050            taken: 3
        0x4364,             # 104e muls r4, r4       (skipped)
        0x4364,             # 1050 muls r4, r4       3
        0xF000, 0xF805,     # 1052 bl 1060           1 + 3
        0xBC10,             # 1056 pop {r4}          1 (1 register)
        0xBC08,             # 1058 pop {r3}          1 (the refined model: +1, bx reads r3 next)
        0x4718,             # 105a bx r3             3 (back to 1004)
        0x2000, 0x0200,     # 105c .word 0x02002000
        0xB500,             # 1060 push {lr}         1
        0xBD00,             # 1062 pop {pc}          1 + 2 for PC (back to 1056)
    ]
    # 17 instructions; 4+2+2+2+1+1+1+3+3+4+1+3+1+1+3 = 32 cycles, refined 34; code lines 1040 and 1060
    # (the caller's pair, in line 1000, not counted); data lines: the literal (1040), the byte, the stack.
    fe = FakeElf()
    fe.segments = [(base, 0x1000, b''.join(struct.pack('<H', h) for h in code), 7),
                   (data, 0x100, bytes([5, 0, 0, 0]), 6)]
    fe.sections = [dict(name='', type=0, flags=0, addr=0, size=0, offset=0, link=0),   # index 0, as in a real ELF
                   dict(name='.text', type=1, flags=SHF_ALLOC | SHF_EXECINSTR, addr=base, size=0x1000, offset=0, link=0),
                   dict(name='.data', type=1, flags=SHF_ALLOC | SHF_WRITE, addr=data, size=0x100, offset=0, link=0)]
    fe.symbols = [('$t', base, 0, 0, 0, 1), ('$d', base + 0x5C, 0, 0, 0, 1), ('$t', base + 0x60, 0, 0, 0, 1),
                  ('func', (base + 0x40) | 1, 0x20, STT_FUNC, 1, 1), ('leaf', (base + 0x60) | 1, 4, STT_FUNC, 1, 1),
                  ('data', data, 4, STT_OBJECT, 1, 2)]
    m = Machine(fe)
    place = Placement(fe)
    got = []

    def on_region(r):
        got.append(analyse(r, place))
    m.run(m.start(base | 1), {base + 0x40: 'func'}, on_region)
    # Worst alignment, by hand: func 3 (its 28 code bytes and the literal straddle two lines at some
    # shift), leaf 2 (4 bytes at shift 30), the data byte 1, the stack 2 (12 bytes at shift 4) = 8.
    want = dict(n=17, warm=32, interlock=2, refined=34, ilines=2, dlines=3, dlines_lit=1, dlines_stack=1,
                dlines_read=3, lines_linked=5, lines_worst=8, ldm_regs=3, ldm_pc=1, stm_regs=3, loads=2)
    want_cls = dict(alu=2, mul=1, ld_lit=1, ld_b=1, ldm=3, stm=2, b_not=1, b_taken=1, bl_pre=2, bl=2, bx=1)
    if len(got) != 1:
        return [f'cost model: {len(got)} counted calls, expected 1']
    st = got[0]
    bad = [f'cost model: {k} {st[k]}, expected {v}' for k, v in want.items() if st[k] != v]
    bad += [f'cost model: class {c} {st["classes"][c]}, expected {want_cls.get(c, 0)}'
            for c in st['classes'] if st['classes'][c] != want_cls.get(c, 0)]
    # The menu's placement: with no TCM every line is main RAM; with the data object
    # in DTCM (and the code and stack in TCM) none is; with another object named,
    # only the data byte's line is left (1).
    for tcm, lines in (((), 8), (('data',), 0), (('other',), 1)):
        got.clear()
        place = Placement(fe, tcm)
        m = Machine(fe)
        m.run(m.start(base | 1), {base + 0x40: 'func'}, on_region)
        if len(got) != 1 or got[0]['lines_main'] != lines:
            bad.append(f"cost model: TCM {tcm or 'none'}: {got[0]['lines_main'] if got else '?'} main-RAM lines, expected {lines}")
    return bad


# ---------------------------------------------------------------------------
# selftest
# ---------------------------------------------------------------------------
def cmd_selftest(args):
    elf = Elf(args.elf)
    m = Machine(elf)
    steps = m.run(m.start(elf.entry))
    if m.peek32(elf.sym('g_done')[1]) != 0x600D:
        raise ThumbError('selftest program did not finish (g_done)')
    host = open(args.host).read().splitlines()
    if not host or host[0] != 'hud-arm9-driver host selftest':
        raise ThumbError(f'{args.host}: not the host selftest output')
    alu_a = elf.sym('g_st_alu')[1]
    alu_n = m.peek32(elf.sym('g_st_alu_n')[1])
    mem_a = elf.sym('g_st_mem')[1]
    c_a = elf.sym('g_st_c')[1]
    c_n = m.peek32(elf.sym('g_st_c_n')[1])
    fails = []
    n_alu = n_mem = n_c = 0
    oracle = '?'
    names = None
    for line in host[1:]:
        p = line.split()
        if p[0] == 'alu':
            i = int(p[1])
            want = [int(p[2]), int(p[3], 16), int(p[4], 16), int(p[5]), int(p[6], 16), int(p[7], 16)]
            got = [m.peek32(alu_a + 24 * i + 4 * j) for j in range(6)]
            n_alu += 1
            if got != want:
                fails.append(f'alu case {i}: op {want[0]} a={want[1]:08x} b={want[2]:08x} flags-in {want[3]}: '
                             f'host result {want[4]:08x} mask {want[5]:014b}, interpreted {got[4]:08x} mask {got[5]:014b}')
        elif p[0] == 'mem':
            i = int(p[1])
            n_mem += 1
            got = m.peek32(mem_a + 4 * i)
            if got != int(p[2], 16):
                fails.append(f'memory form {i}: host {p[2]}, interpreted {got:08x}')
        elif p[0] == 'c':
            i = int(p[1])
            n_c += 1
            got = m.peek32(c_a + 4 * i)
            if got != int(p[2], 16):
                fails.append(f'compiled C check {i}: host {p[2]}, interpreted {got:08x}')
        elif p[0] == 'oracle':
            oracle = ' '.join(p[1:])
    if n_alu != alu_n or n_c != c_n or n_mem != elf.sym('g_st_mem')[2] // 4:
        fails.append(f'case counts differ: host alu {n_alu} c {n_c} mem {n_mem}, interpreted alu {alu_n} c {c_n}')
    conds_t = {COND_NAMES[m.cache[a][1] - BCOND0] for a in m.taken}
    conds_n = {COND_NAMES[m.cache[a][1] - BCOND0] for a in m.not_taken}
    missing = [c for c in COND_NAMES if c not in conds_t or c not in conds_n]
    if missing:
        fails.append('condition codes not seen both taken and not taken: ' + ' '.join(missing))
    neg = negative_tests()
    for what, ok, msg in neg:
        if not ok:
            fails.append(f'negative test "{what}": {msg}')
    cost_bad = cost_model_test()
    fails += cost_bad
    obj_bad = []
    if args.objdump:
        obj_bad = objdump_check(m, objdump_map(args.objdump, args.elf))
        fails += obj_bad[:20]
    kinds = sorted({KIND_NAMES[d[1]] for d in m.cache.values()})
    print(f'selftest [{args.label}]: {steps} instructions interpreted; {n_alu} ALU cases (53 instructions x 400 operand '
          f'pairs, 4 entry flag states), {n_mem} memory-form checks, {n_c} compiled-C checks; host oracle: {oracle}')
    print(f'  condition codes seen taken and not taken: {14 - len(missing)}/14; negative tests refused with the '
          f'address: {sum(ok for _w, ok, _m in neg)}/{len(neg)}; objdump agreed (mnemonic, registers, immediates, '
          f'targets) on {len(m.cache) - len(obj_bad)}/{len(m.cache)} executed addresses; {len(kinds)} instruction kinds '
          f'exercised; hand-worked cost-model call: {"agrees" if not cost_bad else "DISAGREES"}')
    if args.coverage_out:
        with open(args.coverage_out, 'w') as fh:
            json.dump({'kinds': kinds, 'taken': sorted(conds_t), 'not_taken': sorted(conds_n)}, fh)
    if fails:
        print(f'SELFTEST FAIL [{args.label}]: {len(fails)} problem(s)')
        for f in fails[:40]:
            print('  ' + f)
        return 1
    print(f'SELFTEST PASS [{args.label}]')
    return 0


# ---------------------------------------------------------------------------
# measure
# ---------------------------------------------------------------------------
SCEN_NAMES = ['IDLE', 'SINGLE', 'WORST', 'WORST6']
WORST_SCENS = (2, 3)


def cmd_measure(args):
    elf = Elf(args.elf)
    m = Machine(elf)
    place = Placement(elf, args.tcm_data or (), args.tcm)
    for name in args.tcm_data or ():
        elf.sym(name)                                             # the object named must exist
    tick = elf.sym('tick_once')[1] & ~1
    post = elf.sym('post_once')[1] & ~1
    g_scen = elf.sym('g_scenario')[1]
    regions = []

    def on_region(r):
        r.scenario = m.peek32(g_scen)
        r.frame = r.args[0] if r.name == 'tick' else r.args[1]
        analyse(r, place)
        if r.name == 'tick' and r.scenario == 0 and r.frame == 5:
            r.stats['trace'] = [pc for pc, _d, _n in r.seq]
        r.seq = None
        r.dacc = None
        regions.append(r)
    steps = m.run(m.start(elf.entry), {tick: 'tick', post: 'post'}, on_region)
    fails = []
    if m.peek32(elf.sym('g_done')[1]) != 0x600D:
        fails.append('the driver did not finish (g_done)')

    # 1. Every frame's digest must equal the host build's.
    host = open(args.host).read().splitlines()
    if not host or host[0] != 'hud-arm9-driver host digests':
        raise ThumbError(f'{args.host}: not the host digest output')
    nscen = elf.sym('g_digest')[2] // 4
    if nscen != len(SCEN_NAMES):
        raise ThumbError(f'the driver runs {nscen} scenarios; this script knows {len(SCEN_NAMES)}')
    fd = elf.sym('g_frame_digest')[1]
    maxf = elf.sym('g_frame_digest')[2] // (4 * nscen)
    dg = elf.sym('g_digest')[1]
    frames_a = elf.sym('g_frames')[1]
    digest_ok = digest_frames = 0
    host_digest = {}
    for line in host[1:]:
        p = line.split()
        if p[0] == 'scenario':
            s = int(p[1])
            host_digest[s] = p[5]
            if m.peek32(frames_a + 4 * s) != int(p[3]):
                fails.append(f'scenario {SCEN_NAMES[s]}: frame count differs from the host')
            got = m.peek32(dg + 4 * s)
            if got != int(p[5], 16):
                fails.append(f'scenario {SCEN_NAMES[s]}: interpreted digest {got:08x} != host {p[5]}')
        elif p[0] == 'frame':
            s, f = int(p[1]), int(p[2])
            got = m.peek32(fd + 4 * (s * maxf + f))
            digest_frames += 1
            if got == int(p[3], 16):
                digest_ok += 1
            elif len(fails) < 30:
                fails.append(f'scenario {SCEN_NAMES[s]} frame {f}: interpreted frame digest {got:08x} != host {p[3]}')
    if len(host_digest) != nscen:
        fails.append(f'the host output has {len(host_digest)} scenarios, the driver {nscen}')
    digest_all = ' '.join(f'{SCEN_NAMES[s]}={host_digest.get(s, "?")}' for s in range(nscen))

    # 2. Every executed instruction decodes as objdump says.
    obj_bad = objdump_check(m, objdump_map(args.objdump, args.elf))
    fails += obj_bad[:20]

    # 3. Every instruction kind the counted calls execute was exercised by the unit tests.
    covered = set()
    for path in args.coverage or []:
        with open(path) as fh:
            covered |= set(json.load(fh)['kinds'])
    used = set()
    for r in regions:
        used |= set(r.stats['kinds'])
    uncovered = sorted(used - covered)
    if not args.coverage:
        fails.append('no selftest coverage given')
    elif uncovered:
        fails.append('instruction kinds used by the counted calls but not unit-tested: ' + ' '.join(uncovered))

    ticks = [r for r in regions if r.name == 'tick']
    posts = [r for r in regions if r.name == 'post']
    by_scen = {s: sorted((r for r in ticks if r.scenario == s), key=lambda r: r.frame) for s in range(nscen)}
    for s in range(nscen):
        want = m.peek32(frames_a + 4 * s)
        if len(by_scen[s]) != want or [r.frame for r in by_scen[s]] != list(range(want)):
            fails.append(f'scenario {SCEN_NAMES[s]}: {len(by_scen[s])} hudTick calls counted, {want} frames run')

    with open(args.csv, 'w') as fh:
        cols = [c for c, _ in CLASS_ROWS]
        fh.write('call,scenario,frame,instructions,warm_cycles,interlocks,refined_cycles,i_lines,d_lines,d_lines_read,'
                 'd_lines_stack,lines_linked,lines_worst,cold_ntr_cycles,cold_twl_cycles,ldm_regs,stm_regs,'
                 + ','.join(cols) + '\n')
        for r in regions:
            st = r.stats
            fh.write(f"{r.name},{SCEN_NAMES[r.scenario]},{r.frame},{st['n']},{st['warm']},{st['interlock']},{st['refined']},"
                     f"{st['ilines']},{st['dlines']},{st['dlines_read']},{st['dlines_stack']},{st['lines_linked']},"
                     f"{st['lines_worst']},{cold(st, FILL_NTR)},{cold(st, FILL_TWL)},{st['ldm_regs']},{st['stm_regs']},"
                     + ','.join(str(st['classes'][c]) for c in cols) + '\n')

    idle, single = by_scen[0], by_scen[1]
    idle_counts = sorted({r.stats['n'] for r in idle})
    idle_r = next(r for r in idle if r.frame == 5)                # the traced one; every idle frame is checked equal
    if len(idle_counts) != 1 or len({(r.stats['warm'], r.stats['lines_worst']) for r in idle}) != 1:
        fails.append(f'IDLE frames differ in cost: {idle_counts}')
    entry = [r for r in single if 10 <= r.frame <= 19]
    single_max = max(entry, key=lambda r: (r.stats['n'], r.stats['warm']))
    worst_pool = [r for s in WORST_SCENS for r in by_scen[s]]
    worst_r = max(worst_pool, key=lambda r: (r.stats['n'], r.stats['warm']))
    worst_cold = max(worst_pool, key=lambda r: (cold(r.stats, FILL_TWL) / MHZ_TWL, cold(r.stats, FILL_NTR) / MHZ_NTR))
    worst_warm = max(worst_pool, key=lambda r: r.stats['warm'])
    settle = single[0]                                            # the tick after a quiet seed: full path, nothing shown
    post_r = max(posts, key=lambda r: r.stats['n']) if posts else None

    def tag(r):
        return r.stats | {'frame': r.frame, 'scenario': SCEN_NAMES[r.scenario]}
    summary = dict(
        label=args.label, flags=args.flags, header_sha=args.header_sha, steps=steps,
        tcm=(sorted(place.tcm_data) or ['none: main RAM']) if place.tcm else [],
        digest_frames=digest_frames, digest_ok=digest_ok, digests=digest_all,
        objdump_checked=len(m.cache), objdump_bad=len(obj_bad), uncovered=uncovered,
        idle=tag(idle_r), idle_counts=idle_counts, idle_trace=idle_r.stats.get('trace', []),
        single_entry=[(r.frame, r.stats['n'], r.stats['warm']) for r in entry],
        single_max=tag(single_max), single_all=[(r.frame, r.stats['n']) for r in single],
        settle=tag(settle),
        worst=tag(worst_r), worst_cold=tag(worst_cold), worst_warm=tag(worst_warm),
        scen_frames={SCEN_NAMES[s]: [(r.frame, r.stats['n'], r.stats['warm'], r.stats['lines_worst']) for r in by_scen[s]]
                     for s in WORST_SCENS},
        post_max=tag(post_r) if post_r else None,
        fails=fails)
    for key in ('idle', 'single_max', 'settle', 'worst', 'worst_cold', 'worst_warm'):
        summary[key].pop('trace', None)
    with open(args.json, 'w') as fh:
        json.dump(summary, fh, indent=1, default=list)
    try:
        print_build(summary, args)
    except Exception as e:                                        # the failures below matter more than the report
        fails.append(f'the report could not be printed: {e!r}')
    if fails:
        print(f'\nMEASURE FAIL [{args.label}]: {len(fails)} problem(s)')
        for f in fails[:40]:
            print('  ' + f)
        return 1
    return 0


def _fmt_frames(pairs, per_line=10):
    out, line = [], []
    for f, n in pairs:
        line.append(f'{f:>3}:{n:<5}')
        if len(line) == per_line:
            out.append('    ' + ' '.join(line))
            line = []
    if line:
        out.append('    ' + ' '.join(line))
    return '\n'.join(out)


def _short(name):
    """A readable name for a (C++ mangled) symbol: _ZL11hud_advanceP7HudCorem.constprop.0 ->
    hud_advance.constprop.0, _ZZL14hudCurveFramesiE7kFrames -> hudCurveFrames::kFrames."""
    base, dot, suffix = name.partition('.')
    out = base
    m = re.match(r'_ZZL?(\d+)', base)
    if m:
        func = base[m.end():m.end() + int(m.group(1))]
        v = re.search(r'E(\d+)', base[m.end() + int(m.group(1)):])
        var = v.string[v.end():v.end() + int(v.group(1))] if v else '?'
        out = f'{func}::{var}'
    else:
        m = re.match(r'_ZL?(\d+)', base)
        if m:
            out = base[m.end():m.end() + int(m.group(1))]
    return out + (dot + suffix if dot else '')


def _units(st, top=6):
    items = sorted(st['worst_units'].items(), key=lambda kv: -kv[1])
    shown = ', '.join(f'{_short(name)} {n}' for name, n in items[:top])
    rest = sum(n for _name, n in items[top:])
    return shown + (f', others {rest}' if rest else '')


def print_build(s, args):
    w = s['worst']
    print()
    print(f"=== hudTick() per call, {s['label']} build ({s['flags']}) ===")
    print(f"hudCore.h sha256 {s['header_sha']}; {s['steps']} instructions interpreted in all")
    print('Counted: from the BL into tick_once() (the BL pair included) to its return, with everything it calls.')
    print()
    ic = s['idle_counts']
    print(f"IDLE    {'/'.join(map(str, ic))} instructions, every one of 200 frames (the quiet path)")
    print(f"SINGLE  the 10-frame entry (frames 10-19): " +
          ' '.join(str(n) for _f, n, _w in s['single_entry']) + f"   max {s['single_max']['n']} (frame {s['single_max']['frame']})")
    busy = [n for _f, n in s['single_all'] if n > max(ic)]
    print(f"        whole run: {len(busy)} of {len(s['single_all'])} frames above the quiet path, max {max(busy, default=0)}; the tick "
          f"after an event that shows nothing (frame 0, after the quiet seed) runs the full path once: {s['settle']['n']}")
    print(f"WORST   max {w['n']} instructions: {w['scenario']} frame {w['frame']} (the maximum over WORST and WORST6)")
    for name, frames in s['scen_frames'].items():
        top = sorted(frames, key=lambda x: -x[1])[:6]
        print(f"  {name}, every frame (frame:instructions); heaviest " + ', '.join(f'{f} ({n})' for f, n, _w, _l in top))
        print(_fmt_frames([(f, n) for f, n, _w, _l in frames]))
    print()
    print(f"Class breakdown, WORST ({w['scenario']} frame {w['frame']}, {w['n']} instructions):")
    c = w['classes']
    for key, label in CLASS_ROWS:
        extra = ''
        if key == 'ldm' and c[key]:
            extra = f"  ({w['ldm_regs']} registers, {w['ldm_pc']} loading PC)"
        if key == 'stm' and c[key]:
            extra = f"  ({w['stm_regs']} registers)"
        if c[key]:
            print(f'    {label:<28}{c[key]:>6}{extra}')
    print(f"    {'total':<28}{w['n']:>6}   load-use interlocks: {w['interlock']} of {w['loads']} loads")
    print()
    print_cycles(s)
    p = s['post_max']
    if p:
        print(f"    For context (not in the figures above): the heaviest single hudPost() call was {p['n']} instructions, "
              f"{p['warm']} warm cycles ({p['scenario']} frame {p['frame']}); IRQ-side posts run in the same interrupt.")
    print()
    print(f"Quiet path, IDLE frame 5, as executed ({s['idle']['n']} instructions; objdump text):")
    table = objdump_map(args.objdump, args.elf)
    for pc in s['idle_trace']:
        ent = table.get(pc)
        txt = f'{ent[1]:<6} {ent[2]}' if ent else '(BL second half)'
        print(f'    {pc:08x}  {txt}')


ASSUMPTIONS = (
    'ESTIMATE, not a measurement: exact dynamic instruction counts from the interpreter, priced with an assumed\n'
    'ARM946E-S model: data processing 1 cycle; MULS 3; LDR/LDRH/LDRB 1, +1 when the next instruction reads the\n'
    'loaded register (counted exactly from the trace); STR 1; LDM/POP n (+2 if it loads PC); STM/PUSH n; taken\n'
    'branch, BL second half and BX/BLX 3; untaken branch 1; BL first half 1. Warm = all of that with every line\n'
    'already cached. Cold = warm + every distinct 32-byte line (instructions, and data incl. literal pools and the\n'
    'stack; each function, object and the stack at its worst alignment) x a fill of '
    f'{FILL_NTR} cycles at {MHZ_NTR} MHz (DS)\n'
    f'or {FILL_TWL} at {MHZ_TWL} MHz (DSi), main RAM sitting behind a 33 MHz bus. Not included: interrupt entry/exit,\n'
    'drawing, and the hudPost() calls the interrupt makes before the tick.')


def _verdict(warm_us, cold_us, budget):
    return (('within' if warm_us <= budget else 'OVER') + ' warm, ' +
            ('within' if cold_us <= budget else 'OVER') + ' cold')


def print_cycles(s):
    print(ASSUMPTIONS)
    rows = [('IDLE (quiet path)', s['idle'], BUDGET_IDLE_US), ('SINGLE entry max', s['single_max'], BUDGET_ANIM_US),
            ('WORST (most instructions)', s['worst'], BUDGET_ANIM_US)]
    seen = {(s['worst']['scenario'], s['worst']['frame'])}
    for key, label in (('worst_warm', 'WORST (most warm cycles)'), ('worst_cold', 'WORST (most cold time)')):
        at = (s[key]['scenario'], s[key]['frame'])
        if at not in seen:
            seen.add(at)
            rows.append((f"{label}", s[key], BUDGET_ANIM_US))
    print()
    print(f"    {'':<27}{'instr':>6}{'warm cyc':>9}{'lines':>6}"
          f"{'warm us DS':>11}{'warm us DSi':>12}{'cold us DS':>11}{'cold us DSi':>12}{'budget':>7}  verdict")
    for label, st, budget in rows:
        wn, wt = us(st['warm'], MHZ_NTR), us(st['warm'], MHZ_TWL)
        cn, ct = us(cold(st, FILL_NTR), MHZ_NTR), us(cold(st, FILL_TWL), MHZ_TWL)
        print(f"    {label:<27}{st['n']:>6}{st['warm']:>9}{st['lines_worst']:>6}{wn:>11.2f}{wt:>12.2f}{cn:>11.2f}{ct:>12.2f}"
              f"{budget:>6.0f}us  {_verdict(max(wn, wt), max(cn, ct), budget)}")
    print('    ' + '; '.join(f"{label}: {st['scenario']} frame {st['frame']}" for label, st, _b in rows[2:]))
    for label, st in (('WORST', s['worst']), ('IDLE', s['idle'])):
        sw = _stack_worst(st)
        print(f"    {label} lines: {st['ilines']} instruction + {st['dlines']} data as linked ({st['dlines_lit']} literal-pool, "
              f"{st['dlines_stack']} stack; {st['dlines_read']} of the data lines are read); {st['lines_worst']} at the worst "
              f"alignment: {_units(st)}")
        print(f"      without the stack lines (the stack is in DTCM when the menu ticks from its VBlank interrupt): cold "
              f"{us(st['warm'] + FILL_NTR * (st['lines_worst'] - sw), MHZ_NTR):.2f} us DS, "
              f"{us(st['warm'] + FILL_TWL * (st['lines_worst'] - sw), MHZ_TWL):.2f} us DSi")
    if s.get('tcm'):
        print_tcm(s)
    st = s['worst']
    print(f"    Model sensitivity, WORST: no interlocks {st['warm_no_interlock']} cycles; every load stalling "
          f"{st['warm_all_loads_stall']}; with the ARM9E-S byte/halfword-load, register-shift and LDM refinements "
          f"{st['refined']} (vs {st['warm']})")


def _stack_worst(st):
    return st['worst_units'].get('stack', 0)


def _tcm_rows(s):
    rows = [('IDLE (quiet path)', s['idle'], BUDGET_IDLE_US), ('SINGLE entry max', s['single_max'], BUDGET_ANIM_US),
            ('WORST (most instructions)', s['worst'], BUDGET_ANIM_US), ('WORST (most warm cycles)', s['worst_warm'], BUDGET_ANIM_US)]
    return rows


def print_tcm(s):
    print(f"    As the menu places it (HUD step 2: the tick in ITCM with its literal pools and hudCore.h's tables, the "
          f"VBlank stack in DTCM; DTCM data: {', '.join(s['tcm'])}): only lines left in main RAM are filled.")
    print(f"    {'':<27}{'instr':>6}{'warm cyc':>9}{'main':>6}{'warm us DS':>11}{'warm us DSi':>12}{'cold us DS':>11}"
          f"{'cold us DSi':>12}{'budget':>7}  verdict")
    for label, st, budget in _tcm_rows(s):
        wn, wt = us(st['warm'], MHZ_NTR), us(st['warm'], MHZ_TWL)
        cn, ct = us(cold(st, FILL_NTR, 'lines_main'), MHZ_NTR), us(cold(st, FILL_TWL, 'lines_main'), MHZ_TWL)
        print(f"    {label:<27}{st['n']:>6}{st['warm']:>9}{st['lines_main']:>6}{wn:>11.2f}{wt:>12.2f}{cn:>11.2f}{ct:>12.2f}"
              f"{budget:>6.0f}us  {_verdict(max(wn, wt), max(cn, ct), budget)}")


def cmd_report(args):
    builds = []
    for path in args.json:
        with open(path) as fh:
            builds.append(json.load(fh))
    print()
    print('=== hudTick() cost summary: ESTIMATE from exact instruction counts and an assumed cycle model ===')
    print(f"hudCore.h sha256 {builds[0]['header_sha']}")
    print('    instructions per hudTick() call (IDLE: the quiet path; SINGLE: the entry maximum; WORST: the maximum);')
    print('    microseconds for the worst frame by warm cycles and by cold time (these can be different frames)')
    print(f"    {'build':<7}{'IDLE':>6}{'SINGLE':>8}{'WORST':>7}   {'WORST warm us DS / DSi':>23}"
          f"{'WORST cold us DS / DSi':>25}{'IDLE warm us DS / DSi':>24}{'IDLE cold us DS / DSi':>24}")
    rc = 0
    for b in builds:
        wk, ik, wc, ww = b['worst'], b['idle'], b['worst_cold'], b['worst_warm']
        print(f"    {b['label']:<7}{ik['n']:>6}{b['single_max']['n']:>8}{wk['n']:>7}   "
              f"{us(ww['warm'], MHZ_NTR):>13.2f} /{us(ww['warm'], MHZ_TWL):>6.2f}"
              f"{us(cold(wc, FILL_NTR), MHZ_NTR):>16.2f} /{us(cold(wc, FILL_TWL), MHZ_TWL):>6.2f}"
              f"{us(ik['warm'], MHZ_NTR):>15.2f} /{us(ik['warm'], MHZ_TWL):>6.2f}"
              f"{us(cold(ik, FILL_NTR), MHZ_NTR):>15.2f} /{us(cold(ik, FILL_TWL), MHZ_TWL):>6.2f}")
        if b['fails']:
            rc = 1
    print()
    for b in builds:
        wk, ik, wc, ww = b['worst'], b['idle'], b['worst_cold'], b['worst_warm']
        anim_warm = us(ww['warm'], MHZ_NTR)
        anim_cold = max(us(cold(wc, FILL_NTR), MHZ_NTR), us(cold(wc, FILL_TWL), MHZ_TWL))
        idle_warm = us(ik['warm'], MHZ_NTR)
        idle_cold = max(us(cold(ik, FILL_NTR), MHZ_NTR), us(cold(ik, FILL_TWL), MHZ_TWL))
        print(f"  {b['label']}: animating, worst frame: {anim_warm:.1f} us warm (DS clock; {us(ww['warm'], MHZ_TWL):.1f} on DSi), "
              f"{anim_cold:.1f} us cold vs {BUDGET_ANIM_US:.0f} us -> {_verdict(anim_warm, anim_cold, BUDGET_ANIM_US)}")
        print(f"  {' ' * len(b['label'])}  idle: {idle_warm:.2f} us warm (DS clock), {idle_cold:.2f} us cold vs "
              f"{BUDGET_IDLE_US:.0f} us -> {_verdict(idle_warm, idle_cold, BUDGET_IDLE_US)}")
        if b.get('tcm'):
            worst_tcm = max((b['worst'], b['worst_warm'], b['worst_cold']),
                            key=lambda st: max(us(cold(st, FILL_NTR, 'lines_main'), MHZ_NTR), us(cold(st, FILL_TWL, 'lines_main'), MHZ_TWL)))
            anim_tcm = max(us(cold(worst_tcm, FILL_NTR, 'lines_main'), MHZ_NTR), us(cold(worst_tcm, FILL_TWL, 'lines_main'), MHZ_TWL))
            idle_tcm = max(us(cold(ik, FILL_NTR, 'lines_main'), MHZ_NTR), us(cold(ik, FILL_TWL, 'lines_main'), MHZ_TWL))
            print(f"  {' ' * len(b['label'])}  as the menu places it (ITCM tick, DTCM stack, the core in main RAM): animating "
                  f"{anim_warm:.1f} us warm, {anim_tcm:.1f} us cold vs {BUDGET_ANIM_US:.0f} us -> "
                  f"{_verdict(anim_warm, anim_tcm, BUDGET_ANIM_US)}; idle {idle_warm:.2f} us warm, {idle_tcm:.2f} us cold vs "
                  f"{BUDGET_IDLE_US:.0f} us -> {_verdict(idle_warm, idle_tcm, BUDGET_IDLE_US)}")
        print(f"  {' ' * len(b['label'])}  validation: {b['digest_ok']}/{b['digest_frames']} frame digests equal the host "
              f"build's ({b['digests']}); objdump agreed on {b['objdump_checked'] - b['objdump_bad']}/{b['objdump_checked']} "
              f"executed addresses; instruction kinds not unit-tested: {', '.join(b['uncovered']) or 'none'}")
    print('  Warm is shown at the DS clock (the slower); cold is the slower of the two clocks with their fill costs,')
    print('  every line a miss at its worst alignment, the stack included.')
    return rc


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    a = sub.add_parser('selftest')
    a.add_argument('--elf', required=True)
    a.add_argument('--host', required=True)
    a.add_argument('--label', required=True)
    a.add_argument('--objdump')
    a.add_argument('--coverage-out')
    b = sub.add_parser('measure')
    b.add_argument('--elf', required=True)
    b.add_argument('--host', required=True)
    b.add_argument('--label', required=True)
    b.add_argument('--flags', default='')
    b.add_argument('--objdump', required=True)
    b.add_argument('--coverage', action='append')
    b.add_argument('--json', required=True)
    b.add_argument('--csv', required=True)
    b.add_argument('--header-sha', default='?')
    b.add_argument('--tcm', action='store_true',
                   help="also price the menu's placement: the code, its constant tables and the stack in ITCM/DTCM")
    b.add_argument('--tcm-data', action='append',
                   help="also price the menu's placement: this object (the core) in DTCM, the code, its constant "
                        "tables and the stack in ITCM/DTCM")
    c = sub.add_parser('report')
    c.add_argument('--json', action='append', required=True)
    args = ap.parse_args(argv)
    try:
        return {'selftest': cmd_selftest, 'measure': cmd_measure, 'report': cmd_report}[args.cmd](args)
    except ThumbError as e:
        print(f'thumb_count: STOPPED: {e}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
