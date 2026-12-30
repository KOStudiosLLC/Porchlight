"""armsim with the ARM946E-S memory system of the DSi's ARM9: a 4 KB 4-way
data cache (32-byte lines, read-allocate, write-back), an 8 KB 4-way
instruction cache, a write buffer that drains one store at a time to main RAM,
and the tightly-coupled memories (ITCM for .itcm code, DTCM for the stack).

Costs are in ARM9 cycles and come from the DS's 33 MHz main-RAM bus (4 ARM9
cycles per bus cycle at 133 MHz, 2 at 67 MHz: enable_memory(clock)): a non-sequential access 9 bus cycles, a
sequential one 1, a 16-bit bus. So a cache line fill (16 halfwords) is
9 + 15 = 24 bus cycles = 96 ARM9 cycles; a store that misses the cache is a
single non-sequential write, 36 cycles for a byte or halfword and 40 for a
word (two halfwords); a dirty line's write-back is a burst, 96. Calibrated
against the console: ThemeTextures::drawGameCase's backdrop tonccpy (77,824
bytes, word by word) measures 8.1 ms on Pink (DSi, 133 MHz, IRQ time included:
its log of 18 Sep 2026); this model
gives 7.8 ms for the same loop.

The write buffer holds WB entries; a store that finds it full waits for the
oldest; a line fill waits until it is empty (the ARM946E-S drains it before a
fill). Stores to the D-cache that hit cost nothing extra.
"""
import armsim

# Main-RAM bus cycles (33 MHz): non-sequential 9, sequential 1, 16-bit bus.
N_BUS, S_BUS, WB = 9, 1, 8
def costs(clock):
    k = 4 if clock == 133 else 2      # ARM9 cycles per bus cycle
    fill = (N_BUS + 15 * S_BUS) * k   # a 32-byte line: 16 halfwords
    return dict(F=fill, W8=N_BUS * k, W16=N_BUS * k, W32=(N_BUS + S_BUS) * k, WB_LINE=fill)
ITCM_LO, ITCM_HI = 0x02700000, 0x02708000      # the sim's link script puts .itcm here
DTCM_LO, DTCM_HI = 0x025F0000, 0x02600000      # render_cost.py's stack stands in for DTCM


class Cache:
    def __init__(self, size, ways=4, line=32):
        self.sets = size // (ways * line); self.ways = ways
        self.tags = [[None] * ways for _ in range(self.sets)]
        self.dirty = [[False] * ways for _ in range(self.sets)]
        self.victim = [0] * self.sets

    def lookup(self, addr):
        line = addr >> 5; s = line % self.sets; t = self.tags[s]
        for w in range(self.ways):
            if t[w] == line: return s, w
        return s, -1

    def fill(self, addr):
        """Allocate addr's line; returns whether a dirty line was evicted."""
        line = addr >> 5; s = line % self.sets
        w = self.victim[s]; self.victim[s] = (w + 1) % self.ways
        wasDirty = self.tags[s][w] is not None and self.dirty[s][w]
        self.tags[s][w] = line; self.dirty[s][w] = False
        return s, w, wasDirty


class Sim(armsim.Sim):
    def __init__(self, elf, *a, **k):
        super().__init__(elf, *a, **k)
        self.mem_on = False

    def enable_memory(self, clock=133):
        self.mem_on = True
        c = costs(clock); self.F, self.W8, self.W16, self.W32, self.WB_LINE = c['F'], c['W8'], c['W16'], c['W32'], c['WB_LINE']
        self.dc = Cache(4096); self.ic = Cache(8192)
        self.wb = []                      # completion times of the pending writes
        self.reset_memory_stats()

    def reset_memory_stats(self):
        self.st = dict(dfill=0, dhit=0, whit=0, wmiss=0, wback=0, ifill=0, wbstall=0, fillwait=0, fillcyc=0)

    def memory_report(self):
        s = self.st
        return (f"D-fills {s['dfill']} (+{s['fillcyc']} cyc, of which waiting for the write buffer {s['fillwait']}), "
                f"store misses {s['wmiss']} (stalled {s['wbstall']} cyc), store hits {s['whit']}, write-backs {s['wback']}, I-fills {s['ifill']}")

    # ------------------------------------------------------------ the bus
    def _drain_to(self, t):
        wb = self.wb
        while wb and wb[0] <= t: wb.pop(0)

    def _write(self, cost):
        t = self.cycles
        self._drain_to(t)
        if len(self.wb) >= WB:
            stall = self.wb[0] - t
            self.cycles += stall; self.st['wbstall'] += stall
            t = self.cycles; self._drain_to(t)
        start = max(t, self.wb[-1] if self.wb else t)
        self.wb.append(start + cost)

    def _fill(self, icache=False):
        t = self.cycles
        wait = (self.wb[-1] - t) if self.wb and self.wb[-1] > t else 0
        self.wb = []
        self.cycles += wait + self.F
        self.st['fillwait'] += wait; self.st['fillcyc'] += wait + self.F
        self.st['ifill' if icache else 'dfill'] += 1

    @staticmethod
    def _uncached(a):
        return ITCM_LO <= a < ITCM_HI or DTCM_LO <= a < DTCM_HI

    def _load(self, a):
        if not self.mem_on or self._uncached(a): return
        s, w = self.dc.lookup(a)
        if w >= 0: self.st['dhit'] += 1; return
        _, _, dirty = self.dc.fill(a)
        if dirty: self.st['wback'] += 1; self._write(self.WB_LINE)
        self._fill()

    def _store(self, a, cost):
        if not self.mem_on or self._uncached(a): return
        s, w = self.dc.lookup(a)
        if w >= 0: self.dc.dirty[s][w] = True; self.st['whit'] += 1; return
        self.st['wmiss'] += 1; self._write(cost)

    def rd32(self, a): self._load(a & ~3); return super().rd32(a)
    def rd16(self, a): self._load(a & ~1); return super().rd16(a)
    def rd8(self, a): self._load(a); return super().rd8(a)
    def wr32(self, a, v): self._store(a & ~3, self.W32); return super().wr32(a, v)
    def wr16(self, a, v): self._store(a & ~1, self.W16); return super().wr16(a, v)
    def wr8(self, a, v): self._store(a, self.W8); return super().wr8(a, v)

    def step(self):
        if self.mem_on:
            pc = self.r[15]
            if not (ITCM_LO <= pc < ITCM_HI):
                s, w = self.ic.lookup(pc)
                if w < 0:
                    self.ic.fill(pc)
                    start = self.cycles
                    self._fill(icache=True)
                    # charge the fill to the instruction about to run
                    spent = self.cycles - start
                    self.cycles = start
                    super().step()
                    self.cycles += spent
                    # attribute the fill to the same function and phase
                    ins = self.cache.get(pc)
                    if ins is not None:
                        e = self.by_func.get(ins[3]); e[1] += spent
                        p = self.by_phase.get(self.phase); p[1] += spent
                    return
        super().step()
