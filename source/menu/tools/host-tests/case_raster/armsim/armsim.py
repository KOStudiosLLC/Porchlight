#!/usr/bin/env python3
"""A small ARMv5TE (ARM state) instruction-set simulator with an ARM946E-S
cycle model, for costing the case rasteriser's real compiled code.

It loads a linked ELF (driver.cpp + the raster headers, built by
case_raster_cost.py with the ROM's own compiler flags), runs one function
call to completion and counts every instruction, attributing instructions
and cycles to the function that executed them and to the phase the driver
announces by writing the `rasterPhase` variable.

Cycle model (ARM946E-S, from the ARM9E-S technical reference manual), the
same shape as the model the v58d packet calibrated against the console:
  1 cycle per instruction, including one whose condition fails;
  data processing with a register-specified shift: +1;
  MUL/MLA 2 cycles, UMULL/SMULL/UMLAL/SMLAL 3, SMULxy/SMLAxy/SMULWy/SMLAWy 1,
    and the result is ready one cycle after the instruction completes;
  LDR: the result is ready 2 cycles after issue (a use in the very next
    instruction stalls 1); LDRB/LDRH/LDRSB/LDRSH: 3 cycles (stall 2 / 1);
  LDM/STM: one cycle per register (at least 2);
  anything that writes the PC (taken B/BL/BX, LDR/LDM/data processing to
    PC): +2 for the pipeline refill.
Memory is TCM / cache-hit speed throughout: the texture, frame and depth
traffic is the same for both rasterisers compared, and the model's data
cache term is reported separately by whoever uses it.
"""
import struct, bisect, sys

MASK = 0xFFFFFFFF


class Fault(Exception):
    pass


class ELF:
    def __init__(self, path):
        d = open(path, 'rb').read()
        if d[:4] != b'\x7fELF' or d[4] != 1 or d[5] != 1:
            raise Fault('not a 32-bit little-endian ELF')
        (self.entry, phoff, shoff) = struct.unpack_from('<III', d, 24)
        shentsize, shnum, shstrndx = struct.unpack_from('<HHH', d, 46)
        secs = []
        for i in range(shnum):
            secs.append(struct.unpack_from('<IIIIIIIIII', d, shoff + i * shentsize))
        shstr = secs[shstrndx]
        def name(off, tab):
            end = d.index(b'\0', tab[4] + off)
            return d[tab[4] + off:end].decode()
        self.sections = []
        self.symbols = []
        for s in secs:
            sname, stype, flags, addr, off, size = s[0], s[1], s[2], s[3], s[4], s[5]
            nm = name(sname, shstr)
            if flags & 2 and size:   # SHF_ALLOC
                data = d[off:off + size] if stype != 8 else bytes(size)
                self.sections.append((nm, addr, data))
            if stype == 2:           # SYMTAB
                strtab = secs[s[6]]
                for k in range(size // 16):
                    st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from('<IIIBBH', d, off + k * 16)
                    if st_name:
                        self.symbols.append((st_value & ~1, st_size, st_info & 15, name(st_name, strtab)))

    def symbol(self, nm):
        for v, sz, t, n in self.symbols:
            if n == nm:
                return v
        raise Fault('no symbol ' + nm)


class Sim:
    def __init__(self, elf, base=0x02000000, size=0x00800000):
        self.base, self.size = base, size
        self.mem = bytearray(size)
        for nm, addr, data in elf.sections:
            self.write(addr, data)
        self.r = [0] * 16
        self.N = self.Z = self.C = self.V = 0
        self.cycles = 0
        self.instructions = 0
        self.ready = [0] * 16
        self.cache = {}
        funcs = sorted((v, sz, n) for v, sz, t, n in elf.symbols if t == 2 and sz)
        self.func_start = [f[0] for f in funcs]
        self.func_end = [f[0] + f[1] for f in funcs]
        self.func_name = [f[2] for f in funcs]
        self.by_func = {}
        self.phase_addr = None
        self.phase = 0
        self.by_phase = {}

    # ---------------------------------------------------------------- memory
    def _off(self, a, n):
        o = a - self.base
        if o < 0 or o + n > self.size:
            raise Fault('access at %08x outside memory (pc %08x)' % (a, self.r[15]))
        return o

    def write(self, a, data):
        o = self._off(a, len(data)); self.mem[o:o + len(data)] = data

    def read(self, a, n):
        o = self._off(a, n); return bytes(self.mem[o:o + n])

    def rd32(self, a):
        return struct.unpack_from('<I', self.mem, self._off(a & ~3, 4))[0]

    def wr32(self, a, v):
        struct.pack_into('<I', self.mem, self._off(a & ~3, 4), v & MASK)
        if (a & ~3) == self.phase_addr:
            self.phase = v & MASK

    def rd16(self, a):
        return struct.unpack_from('<H', self.mem, self._off(a & ~1, 2))[0]

    def wr16(self, a, v):
        struct.pack_into('<H', self.mem, self._off(a & ~1, 2), v & 0xFFFF)

    def rd8(self, a):
        return self.mem[self._off(a, 1)]

    def wr8(self, a, v):
        self.mem[self._off(a, 1)] = v & 0xFF

    # ------------------------------------------------------------------ run
    def call(self, fn, args, sp):
        self.r = [0] * 16
        for i, a in enumerate(args):
            self.r[i] = a & MASK
        self.r[13] = sp
        self.r[14] = 0xFFFFFFF0          # return lands here
        self.r[15] = fn
        self.ready = [0] * 16
        while self.r[15] != 0xFFFFFFF0:
            self.step()

    def cond(self, c):
        if c == 14: return True
        N, Z, C, V = self.N, self.Z, self.C, self.V
        if c == 0: return Z
        if c == 1: return not Z
        if c == 2: return C
        if c == 3: return not C
        if c == 4: return N
        if c == 5: return not N
        if c == 6: return V
        if c == 7: return not V
        if c == 8: return C and not Z
        if c == 9: return (not C) or Z
        if c == 10: return N == V
        if c == 11: return N != V
        if c == 12: return (not Z) and N == V
        if c == 13: return Z or N != V
        raise Fault('condition 15 at %08x' % self.r[15])

    def reg(self, n):
        return (self.r[15] + 8) & MASK if n == 15 else self.r[n]

    def step(self):
        pc = self.r[15]
        ins = self.cache.get(pc)
        if ins is None:
            fn_, srcs_, c_ = self.decode(self.rd32(pc), pc)
            i = bisect.bisect_right(self.func_start, pc) - 1
            name = self.func_name[i] if i >= 0 and pc < self.func_end[i] else '?'
            ins = self.cache[pc] = (fn_, srcs_, c_, name)
        fn, srcs, c, fname = ins
        start = self.cycles
        stall = 0
        if srcs:
            for s in srcs:
                w = self.ready[s] - self.cycles
                if w > stall: stall = w
        self.cycles += stall
        if c == 14 or self.cond(c):
            cost = fn(self)
        else:
            self.r[15] = pc + 4
            cost = 1
        self.cycles += cost
        self.instructions += 1
        spent = self.cycles - start
        e = self.by_func.get(fname)
        if e is None: e = self.by_func[fname] = [0, 0]
        e[0] += 1; e[1] += spent
        p = self.by_phase.get(self.phase)
        if p is None: p = self.by_phase[self.phase] = [0, 0]
        p[0] += 1; p[1] += spent

    # --------------------------------------------------------------- decode
    def decode(self, w, pc):
        c = w >> 28
        if c == 15:
            raise Fault('unconditional-space instruction %08x at %08x' % (w, pc))
        op = (w >> 25) & 7
        if op == 0 or op == 1:
            if op == 0 and (w & 0x0FFFFFF0) == 0x012FFF10:
                return self.d_bx(w, pc, c, link=False)
            if op == 0 and (w & 0x0FFFFFF0) == 0x012FFF30:
                return self.d_bx(w, pc, c, link=True)
            if op == 0 and (w & 0x0FFF0FF0) == 0x016F0F10:
                return self.d_clz(w, pc, c)
            if op == 0 and (w & 0x0F900090) == 0x01000080:
                return self.d_dsp(w, pc, c)
            if op == 0 and (w & 0x0F0000F0) == 0x00000090:
                return self.d_mul(w, pc, c)
            if op == 0 and (w & 0x0E000090) == 0x00000090 and (w & 0x60):
                return self.d_extra(w, pc, c)
            if op == 0 and (w & 0x0F900000) == 0x01000000 and not (w & 0x10 and w & 0x80):
                raise Fault('status/misc instruction %08x at %08x' % (w, pc))
            return self.d_data(w, pc, c)
        if op == 2 or op == 3:
            return self.d_mem(w, pc, c)
        if op == 4:
            return self.d_block(w, pc, c)
        if op == 5:
            return self.d_branch(w, pc, c)
        raise Fault('unsupported instruction %08x at %08x' % (w, pc))

    # shifter operand -> (function giving (value, carry), source regs, extra cycles)
    def shifter(self, w):
        if w & (1 << 25):
            imm = w & 0xFF; rot = ((w >> 8) & 15) * 2
            val = ((imm >> rot) | (imm << (32 - rot))) & MASK if rot else imm
            if rot:
                return (lambda s, v=val: (v, v >> 31)), [], 0
            return (lambda s, v=val: (v, s.C)), [], 0
        rm = w & 15; typ = (w >> 5) & 3
        if w & 16:   # register-specified shift
            rs = (w >> 8) & 15
            def f(s, rm=rm, rs=rs, typ=typ):
                v = s.reg(rm); n = s.r[rs] & 0xFF
                if n == 0: return v, s.C
                if typ == 0:
                    if n < 32: return (v << n) & MASK, (v >> (32 - n)) & 1
                    if n == 32: return 0, v & 1
                    return 0, 0
                if typ == 1:
                    if n < 32: return v >> n, (v >> (n - 1)) & 1
                    if n == 32: return 0, v >> 31
                    return 0, 0
                if typ == 2:
                    if n >= 32: return (MASK if v >> 31 else 0), v >> 31
                    sv = v - (1 << 32) if v >> 31 else v
                    return (sv >> n) & MASK, (sv >> (n - 1)) & 1
                n &= 31
                if n == 0: return v, v >> 31
                return ((v >> n) | (v << (32 - n))) & MASK, (v >> (n - 1)) & 1
            return f, [rm, rs], 1
        n = (w >> 7) & 31
        if typ == 0:
            if n == 0: return (lambda s, rm=rm: (s.reg(rm), s.C)), [rm], 0
            return (lambda s, rm=rm, n=n: ((s.reg(rm) << n) & MASK, (s.reg(rm) >> (32 - n)) & 1)), [rm], 0
        if typ == 1:
            if n == 0: return (lambda s, rm=rm: (0, s.reg(rm) >> 31)), [rm], 0
            return (lambda s, rm=rm, n=n: (s.reg(rm) >> n, (s.reg(rm) >> (n - 1)) & 1)), [rm], 0
        if typ == 2:
            if n == 0: n = 32
            def f(s, rm=rm, n=n):
                v = s.reg(rm); sv = v - (1 << 32) if v >> 31 else v
                if n == 32: return (MASK if v >> 31 else 0), v >> 31
                return (sv >> n) & MASK, (sv >> (n - 1)) & 1
            return f, [rm], 0
        if n == 0:   # RRX
            return (lambda s, rm=rm: (((s.C << 31) | (s.reg(rm) >> 1)) & MASK, s.reg(rm) & 1)), [rm], 0
        return (lambda s, rm=rm, n=n: (((s.reg(rm) >> n) | (s.reg(rm) << (32 - n))) & MASK, (s.reg(rm) >> (n - 1)) & 1)), [rm], 0

    def d_data(self, w, pc, c):
        opc = (w >> 21) & 15; S = (w >> 20) & 1; rn = (w >> 16) & 15; rd = (w >> 12) & 15
        sh, srcs, extra = self.shifter(w)
        uses_rn = opc not in (13, 15)
        if uses_rn: srcs = srcs + [rn]
        writes = opc not in (8, 9, 10, 11)
        def run(s, opc=opc, S=S, rn=rn, rd=rd, sh=sh, extra=extra, writes=writes, pc=pc):
            b, carry = sh(s)
            a = s.reg(rn)
            v = None
            if opc == 0: r = a & b
            elif opc == 1: r = a ^ b
            elif opc == 2: r = a - b; v = ((a ^ b) & (a ^ r)) >> 31 & 1; carry = 1 if a >= b else 0
            elif opc == 3: r = b - a; v = ((b ^ a) & (b ^ r)) >> 31 & 1; carry = 1 if b >= a else 0
            elif opc == 4: r = a + b; v = (~(a ^ b) & (a ^ r)) >> 31 & 1; carry = 1 if r > MASK else 0
            elif opc == 5: r = a + b + s.C; v = (~(a ^ b) & (a ^ r)) >> 31 & 1; carry = 1 if r > MASK else 0
            elif opc == 6: r = a - b - (1 - s.C); v = ((a ^ b) & (a ^ r)) >> 31 & 1; carry = 1 if a >= b + (1 - s.C) else 0
            elif opc == 7: r = b - a - (1 - s.C); v = ((b ^ a) & (b ^ r)) >> 31 & 1; carry = 1 if b >= a + (1 - s.C) else 0
            elif opc == 8: r = a & b
            elif opc == 9: r = a ^ b
            elif opc == 10: r = a - b; v = ((a ^ b) & (a ^ r)) >> 31 & 1; carry = 1 if a >= b else 0
            elif opc == 11: r = a + b; v = (~(a ^ b) & (a ^ r)) >> 31 & 1; carry = 1 if r > MASK else 0
            elif opc == 12: r = a | b
            elif opc == 13: r = b
            elif opc == 14: r = a & ~b
            else: r = ~b
            r &= MASK
            if S:
                s.N = r >> 31; s.Z = 1 if r == 0 else 0; s.C = carry
                if v is not None: s.V = v
            cost = 1 + extra
            if writes:
                if rd == 15:
                    s.r[15] = r & ~3; return cost + 2
                s.r[rd] = r
                s.ready[rd] = s.cycles + cost
            s.r[15] = pc + 4
            return cost
        return run, srcs, c

    def d_mul(self, w, pc, c):
        kind = (w >> 21) & 15; S = (w >> 20) & 1
        rd = (w >> 16) & 15; rn = (w >> 12) & 15; rs = (w >> 8) & 15; rm = w & 15
        if kind in (0, 1):   # MUL, MLA
            def run(s, acc=kind == 1, S=S, rd=rd, rn=rn, rs=rs, rm=rm, pc=pc):
                r = (s.r[rm] * s.r[rs] + (s.r[rn] if acc else 0)) & MASK
                s.r[rd] = r
                if S: s.N = r >> 31; s.Z = 1 if r == 0 else 0
                s.ready[rd] = s.cycles + 3
                s.r[15] = pc + 4
                return 2
            return run, [rm, rs] + ([rn] if kind == 1 else []), c
        if kind in (4, 5, 6, 7):   # UMULL UMLAL SMULL SMLAL: rd = hi, rn = lo
            def run(s, kind=kind, S=S, hi=rd, lo=rn, rs=rs, rm=rm, pc=pc):
                a, b = s.r[rm], s.r[rs]
                if kind >= 6:
                    a = a - (1 << 32) if a >> 31 else a
                    b = b - (1 << 32) if b >> 31 else b
                p = a * b
                if kind in (5, 7):
                    p += (s.r[hi] << 32) | s.r[lo]
                p &= (1 << 64) - 1
                s.r[lo] = p & MASK; s.r[hi] = p >> 32
                if S: s.N = p >> 63; s.Z = 1 if p == 0 else 0
                s.ready[lo] = s.cycles + 4; s.ready[hi] = s.cycles + 4
                s.r[15] = pc + 4
                return 3
            return run, [rm, rs] + ([rd, rn] if kind in (5, 7) else []), c
        raise Fault('multiply form %08x at %08x' % (w, pc))

    def d_dsp(self, w, pc, c):
        op = (w >> 21) & 3; rd = (w >> 16) & 15; rn = (w >> 12) & 15; rs = (w >> 8) & 15; rm = w & 15
        x = (w >> 5) & 1; y = (w >> 6) & 1
        def half(v, top):
            h = (v >> 16) if top else (v & 0xFFFF)
            return h - 65536 if h & 0x8000 else h
        def sgn(v): return v - (1 << 32) if v >> 31 else v
        if op == 3:   # SMULxy
            def run(s, rd=rd, rs=rs, rm=rm, x=x, y=y, pc=pc):
                s.r[rd] = (half(s.r[rm], x) * half(s.r[rs], y)) & MASK
                s.ready[rd] = s.cycles + 2; s.r[15] = pc + 4; return 1
            return run, [rm, rs], c
        if op == 0:   # SMLAxy
            def run(s, rd=rd, rn=rn, rs=rs, rm=rm, x=x, y=y, pc=pc):
                s.r[rd] = (half(s.r[rm], x) * half(s.r[rs], y) + sgn(s.r[rn])) & MASK
                s.ready[rd] = s.cycles + 2; s.r[15] = pc + 4; return 1
            return run, [rm, rs, rn], c
        if op == 1:   # SMLAWy / SMULWy
            def run(s, rd=rd, rn=rn, rs=rs, rm=rm, x=x, y=y, pc=pc):
                p = (sgn(s.r[rm]) * half(s.r[rs], y)) >> 16
                if not x: p += sgn(s.r[rn])
                s.r[rd] = p & MASK; s.ready[rd] = s.cycles + 2; s.r[15] = pc + 4; return 1
            return run, [rm, rs] + ([] if x else [rn]), c
        def run(s, hi=rd, lo=rn, rs=rs, rm=rm, x=x, y=y, pc=pc):   # SMLALxy
            p = half(s.r[rm], x) * half(s.r[rs], y) + ((s.r[hi] << 32) | s.r[lo])
            p &= (1 << 64) - 1
            s.r[lo] = p & MASK; s.r[hi] = p >> 32; s.ready[lo] = s.ready[hi] = s.cycles + 3
            s.r[15] = pc + 4; return 2
        return run, [rm, rs, rd, rn], c

    def d_clz(self, w, pc, c):
        rd = (w >> 12) & 15; rm = w & 15
        def run(s, rd=rd, rm=rm, pc=pc):
            v = s.r[rm]; s.r[rd] = 32 - v.bit_length(); s.ready[rd] = s.cycles + 1; s.r[15] = pc + 4; return 1
        return run, [rm], c

    def d_bx(self, w, pc, c, link):
        rm = w & 15
        def run(s, rm=rm, pc=pc, link=link):
            t = s.reg(rm)
            if t & 1: raise Fault('switch to Thumb at %08x' % pc)
            if link: s.r[14] = pc + 4
            s.r[15] = t & ~3
            return 3
        return run, [rm], c

    def d_branch(self, w, pc, c):
        off = w & 0xFFFFFF
        if off & 0x800000: off -= 1 << 24
        target = (pc + 8 + (off << 2)) & MASK
        link = (w >> 24) & 1
        def run(s, target=target, link=link, pc=pc):
            if link: s.r[14] = pc + 4
            s.r[15] = target
            return 3
        return run, [], c

    def d_mem(self, w, pc, c):
        I = (w >> 25) & 1; P = (w >> 24) & 1; U = (w >> 23) & 1; B = (w >> 22) & 1
        W = (w >> 21) & 1; L = (w >> 20) & 1; rn = (w >> 16) & 15; rd = (w >> 12) & 15
        if I:
            sh, srcs, extra = self.shifter(w & ~(1 << 25))
            if w & 16: raise Fault('register-shifted address %08x at %08x' % (w, pc))
            off = lambda s, sh=sh: sh(s)[0]
        else:
            imm = w & 0xFFF; off = lambda s, imm=imm: imm; srcs = []
        srcs = srcs + [rn] + ([] if L else [rd])
        def run(s, P=P, U=U, B=B, W=W, L=L, rn=rn, rd=rd, off=off, pc=pc):
            base = s.reg(rn); o = off(s)
            addr = (base + o if U else base - o) & MASK
            ea = addr if P else base
            if L:
                v = s.rd8(ea) if B else s.rd32(ea)
                if not B and ea & 3:
                    r = (ea & 3) * 8; v = ((v >> r) | (v << (32 - r))) & MASK
            else:
                v = s.reg(rd)
                if rd == 15: v = (pc + 12) & MASK
                if B: s.wr8(ea, v)
                else: s.wr32(ea, v)
            if (not P) or W:
                s.r[rn] = addr; s.ready[rn] = s.cycles + 1
            if L:
                if rd == 15:
                    s.r[15] = v & ~3; return 3
                s.r[rd] = v; s.ready[rd] = s.cycles + (3 if B else 2)
            s.r[15] = pc + 4
            return 1
        return run, srcs, c

    def d_extra(self, w, pc, c):
        P = (w >> 24) & 1; U = (w >> 23) & 1; I = (w >> 22) & 1; W = (w >> 21) & 1; L = (w >> 20) & 1
        rn = (w >> 16) & 15; rd = (w >> 12) & 15; sh = (w >> 5) & 3
        if I:
            imm = ((w >> 4) & 0xF0) | (w & 15); off = lambda s, imm=imm: imm; srcs = [rn]
        else:
            rm = w & 15; off = lambda s, rm=rm: s.reg(rm); srcs = [rn, rm]
        if not L and sh != 1:
            # LDRD (sh 2) / STRD (sh 3)
            dbl_load = sh == 2
            if not dbl_load: srcs = srcs + [rd, rd + 1]
            def run(s, P=P, U=U, W=W, rn=rn, rd=rd, off=off, pc=pc, dbl_load=dbl_load):
                base = s.reg(rn); o = off(s)
                addr = (base + o if U else base - o) & MASK
                ea = addr if P else base
                if dbl_load:
                    s.r[rd] = s.rd32(ea); s.r[rd + 1] = s.rd32(ea + 4)
                    s.ready[rd] = s.cycles + 2; s.ready[rd + 1] = s.cycles + 3
                else:
                    s.wr32(ea, s.r[rd]); s.wr32(ea + 4, s.r[rd + 1])
                if (not P) or W: s.r[rn] = addr
                s.r[15] = pc + 4
                return 2
            return run, srcs, c
        if not L: srcs = srcs + [rd]
        def run(s, P=P, U=U, W=W, L=L, rn=rn, rd=rd, off=off, sh=sh, pc=pc):
            base = s.reg(rn); o = off(s)
            addr = (base + o if U else base - o) & MASK
            ea = addr if P else base
            if L:
                if sh == 1: v = s.rd16(ea)
                elif sh == 2:
                    v = s.rd8(ea); v = (v - 256) & MASK if v & 0x80 else v
                else:
                    v = s.rd16(ea); v = (v - 65536) & MASK if v & 0x8000 else v
            else:
                s.wr16(ea, s.reg(rd))
            if (not P) or W:
                s.r[rn] = addr; s.ready[rn] = s.cycles + 1
            if L:
                s.r[rd] = v; s.ready[rd] = s.cycles + 3
            s.r[15] = pc + 4
            return 1
        return run, srcs, c

    def d_block(self, w, pc, c):
        P = (w >> 24) & 1; U = (w >> 23) & 1; S = (w >> 22) & 1; W = (w >> 21) & 1; L = (w >> 20) & 1
        rn = (w >> 16) & 15; regs = [i for i in range(16) if w >> i & 1]
        if S: raise Fault('LDM/STM with S bit %08x at %08x' % (w, pc))
        n = len(regs)
        srcs = [rn] + ([] if L else regs)
        def run(s, P=P, U=U, W=W, L=L, rn=rn, regs=regs, n=n, pc=pc):
            base = s.r[rn]
            if U: start = base + 4 if P else base
            else: start = base - 4 * n if P else base - 4 * n + 4
            a = start & MASK
            branch = False
            for i, r in enumerate(regs):
                if L:
                    v = s.rd32(a)
                    if r == 15: s.r[15] = v & ~3; branch = True
                    else: s.r[r] = v; s.ready[r] = s.cycles + max(n, 2) + (1 if i == n - 1 else 0)
                else:
                    s.wr32(a, (pc + 12) & MASK if r == 15 else s.r[r])
                a = (a + 4) & MASK
            if W and not (L and rn in regs):
                s.r[rn] = (base + 4 * n if U else base - 4 * n) & MASK
            if branch: return max(n, 2) + 2
            s.r[15] = pc + 4
            return max(n, 2)
        return run, srcs, c


if __name__ == '__main__':
    print(__doc__)
