"""Build a private exact trace rig that can also stall one processor once, for no-tap "stall twins".
Usage from build/claude: python3 -B src/tools/stall_build.py FRESH_NAME
It is trace9_build.py's rig (exact interrupt timing, T9/I7/SW trace lines) plus one switch:

  EMURIG_STALL="cpu,time,cycles[;cpu,time,cycles...]"   up to 64 stalls. cpu 0 = ARM9, 1 = ARM7; time = that
                                   processor's clock in 33.5 MHz cycles (the time column of the T9 and I7 lines).
                                   For the ARM9, "cycles" may end in u: then time and cycles are both in
                                   units of its own clock (half cycles in DS mode, quarter cycles in DSi mode,
                                   time = cycles << shift + fraction). A game can tell 414 cycles from 414.5.
  T9 lines end with two more fields: the ARM9 clock's fraction below one cycle, and its shift (1 or 2).

When that processor's clock first reaches that time it does nothing for that many cycles: no instruction and
no interrupt entry, while timers, video, sound and the other processor run on, one cycle slice at a time as
always (the stall is served in the main loop, so nothing runs ahead). One log line records it
("ST cpu time line cycles"). With the variable unset the binary behaves as the trace rig. A measuring aid
only: it shows what a game does by itself when its processor loses that time once, with no Home code involved.
Never a pass criterion, and no change to the library binaries (a new folder; emux3 and emux9t are not touched).
"""
from pathlib import Path
import sys

here = Path(__file__).resolve()
base = here.parents[2]
if len(sys.argv) != 2 or not sys.argv[1].isalnum():
    raise SystemExit('fresh alphanumeric name required')
t9 = (here.parent / 'trace9_build.py').read_text()
mark = 'exec("subprocess.run([\'cmake\', \'-S\'," + compile_step)'
if t9.count(mark) != 1:
    raise SystemExit('trace9_build.py changed: its compile step was not found')
exec(t9.split(mark, 1)[0])          # sources copied to `out`, sound model and trace patches applied

q = out / 'frontend/platform_headless.cpp'
s = sub(q.read_text(), 'strncmp(buf,"T9 ",3) &&', 'strncmp(buf,"T9 ",3) && strncmp(buf,"ST ",3) &&')
q.write_text(s)
q = out / 'src/src/NDS.cpp'
s = q.read_text()
s = sub(s, 'const s32 kMaxIterationCycles = 1;', '''const s32 kMaxIterationCycles = 1;

// emurig: stalls of a processor (EMURIG_STALL="cpu,time,cycles;..."; build/claude/src/tools/stall_build.py)
struct EmurigStall { int cpu; u64 at, len; bool own, done; };   // own: len is in the ARM9's own clock units
static EmurigStall emurigStalls[64];
static int emurigStallN = -1;                         // -1: the variable was not read yet
static u64 emurigStallNext[2] = {~0ull, ~0ull};       // the earliest time still to come, per processor
static u64 emurigStallLeft[2] = {0, 0};               // what is left to stand still, in that processor's own clock units
static void emurigStallSoonest(int cpu, u32 shift)
{
    emurigStallNext[cpu] = ~0ull;
    for (int i = 0; i < emurigStallN; i++)
    {
        const u64 at = emurigStalls[i].own ? (emurigStalls[i].at >> shift) : emurigStalls[i].at;
        if (!emurigStalls[i].done && emurigStalls[i].cpu == cpu && at < emurigStallNext[cpu]) emurigStallNext[cpu] = at;
    }
}
static inline void emurigStallCheck(NDS& nds, int cpu, u64 now)
{
    if (emurigStallN < 0)
    {
        emurigStallN = 0;
        const char* e = getenv("EMURIG_STALL");
        while (e && *e && emurigStallN < 64)
        {
            unsigned c = 0;
            unsigned long long t = 0, n = 0;
            char unit = 0;
            const int got = sscanf(e, "%u,%llu,%llu%c", &c, &t, &n, &unit);
            if (got < 3 || c > 1) { emurigStallN = 0; e = "bad"; break; }
            emurigStalls[emurigStallN++] = EmurigStall{(int)c, t, n, got == 4 && unit == 'u' && c == 0, false};
            e = strchr(e, ';');
            if (e) e++;
        }
        if (getenv("EMURIG_STALL"))
            Platform::Log((Platform::LogLevel)1, "ST - %d stalls read%s\\n", emurigStallN, (e && *e) ? " (NOT ALL: bad entry or more than 64)" : "");
        emurigStallSoonest(0, nds.ARM9ClockShift);
        emurigStallSoonest(1, 0);
    }
    if (now < emurigStallNext[cpu]) return;
    for (int i = 0; i < emurigStallN; i++)
    {
        EmurigStall& st = emurigStalls[i];
        if (st.done || st.cpu != cpu || (st.own ? nds.ARM9Timestamp < st.at : now < st.at)) continue;
        st.done = true;
        emurigStallLeft[cpu] += (cpu || st.own) ? st.len : (st.len << nds.ARM9ClockShift);
        Platform::Log((Platform::LogLevel)1, "ST %d %llu %u %llu\\n", cpu, (unsigned long long)now, (unsigned)nds.GPU.VCount,
            (unsigned long long)st.len);
    }
    emurigStallSoonest(cpu, cpu ? 0 : nds.ARM9ClockShift);
}''')
# T9 lines carry two more fields at the end: the fraction of the ARM9's clock below one 33.5 MHz cycle and the
# clock's shift (1 = half cycles in DS mode, 2 = quarter cycles in DSi mode). Older readers ignore them.
s = sub(s, '"T9 %c %llu %u %08X %08X %08X\\n"', '"T9 %c %llu %u %08X %08X %08X %u %u\\n"')
s = sub(s, 'addr, val, nds.ARM9.R[15]);', '''addr, val, nds.ARM9.R[15],
            (unsigned)(nds.ARM9Timestamp & ((1u << nds.ARM9ClockShift) - 1)), (unsigned)nds.ARM9ClockShift);''')
s = sub(s, '''                if (CPUStop & CPUStop_GXStall)
                {
                    // GXFIFO stall
''', '''                emurigStallCheck(*this, 0, ARM9Timestamp >> ARM9ClockShift);
                if (emurigStallLeft[0])
                {
                    const u64 d = ARM9Target > ARM9Timestamp ? std::min<u64>(ARM9Target - ARM9Timestamp, emurigStallLeft[0]) : 0;
                    ARM9Timestamp += d;
                    emurigStallLeft[0] -= d;
                }
                else if (CPUStop & CPUStop_GXStall)
                {
                    // GXFIFO stall
''')
s = sub(s, '''                    if (CPUStop & CPUStop_DMA7)
                    {
                        DMAs[4].Run();
''', '''                    emurigStallCheck(*this, 1, ARM7Timestamp);
                    if (emurigStallLeft[1])
                    {
                        const u64 d = std::min<u64>(target - ARM7Timestamp, emurigStallLeft[1]);
                        ARM7Timestamp += d;
                        emurigStallLeft[1] -= d;
                    }
                    else if (CPUStop & CPUStop_DMA7)
                    {
                        DMAs[4].Run();
''')
q.write_text('#include <cstdio>\n#include <cstdlib>\n#include <cstring>\n' + s)
exec("subprocess.run(['cmake', '-S'," + compile_step)
