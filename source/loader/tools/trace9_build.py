"""Build a private exact rig with diagnostic ARM9 interrupt, timer and display IO logs.
Usage from build/claude: python3 -B src/tools/trace9_build.py FRESH_NAME
Set TRACE9_FROM to the first frame of interest (off by default). No change to library binaries.
"""
from pathlib import Path
import sys

base = Path(__file__).resolve().parents[2]
if len(sys.argv) != 2 or not sys.argv[1].isalnum():
    raise SystemExit('fresh alphanumeric name required')
sys.argv.append('exact')
build = base / 'emu_build.py'
setup, compile_step = build.read_text().split("subprocess.run(['cmake', '-S',", 1)
__file__ = str(build)
exec(setup)
q = out / 'frontend/platform_headless.cpp'
s = sub(q.read_text(), 'strncmp(buf,"SD W ",5) &&', 'strncmp(buf,"SD W ",5) && strncmp(buf,"T9 ",3) &&')
q.write_text(s)
q = out / 'src/src/NDS.cpp'
s = q.read_text()
for bits in (8, 16, 32):
    start = 'void NDS::ARM9IOWrite%d(u32 addr, u%d val)\n{\n' % (bits,bits)
    s = sub(s, start, start+'''    if (addr < 0x04000070 || (addr >= 0x04001000 && addr < 0x04001070) || addr == 0x04000188)
        trace9event(*this, 'W', addr, val);
''')
s = sub(s, '    u32 ret = Timers[timer].Counter;', '''    u32 ret = Timers[timer].Counter;
    if (timer < 4) trace9event(*this, 'T', timer, ret >> 10);''')
start = 'u16 NDS::TimerGetCounter(u32 timer)'
s = sub(s, start, '''void trace9event(NDS& nds, char kind, u32 addr, u32 val)
{
    static const u32 from = getenv("TRACE9_FROM") ? atoi(getenv("TRACE9_FROM")) : 0xffffffff;
    if (nds.NumFrames >= from && nds.ARM9.R[15] < 0x02AD0000)
        Platform::Log((Platform::LogLevel)1, "T9 %c %llu %u %08X %08X %08X\\n", kind,
            (unsigned long long)(nds.ARM9Timestamp >> nds.ARM9ClockShift), nds.GPU.VCount,
            addr, val, nds.ARM9.R[15]);
}

'''+start)
q.write_text(s)
q = out / 'src/src/ARM.cpp'
start = '    if (emurig_irq_hook) emurig_irq_hook(Num, this);'
s = sub(q.read_text(), start, start+'''
    extern void trace9event(melonDS::NDS&, char, u32, u32);
    if (!Num) trace9event(NDS, 'I', NDS.IF[0] & NDS.IE[0], 0);''')
q.write_text(s)
exec("subprocess.run(['cmake', '-S'," + compile_step)
