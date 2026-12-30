#!/usr/bin/env python3
"""Home answers newlib's question for a time zone with nothing (universal/home_guest/runtime/hgTimeZone.c). That is right only
while no program text sets one and while newlib's "no zone" is what its variables hold from the start: both are looked at here."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, struct, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
SETS = re.compile(r'\b(?:setenv|putenv|_setenv_r|_putenv_r|tzset|_tzset_r|environ)\s*(?:\(|=|\[)|"TZ"')
def plain(text): return re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)
def main():
    A = ROOT / 'romsel_dsimenutheme/arm9'; files = [f for top in (A / 'source', A / 'common', A / 'include', ROOT / 'universal') for f in top.rglob('*') if f.suffix in ('.c', '.cpp', '.h', '.hpp', '.inl')]
    bad = ['%s: %s' % (f.relative_to(ROOT), m[0]) for f in files if f.name != 'hgTimeZone.c' for m in SETS.finditer(plain(f.read_text(errors='replace')))]
    if len(files) < 400: bad.append('too little was read')
    if not SETS.search(plain('setenv("TZ", "CET-1", 1);')) or SETS.search(plain('// setenv(\n int zone;')): bad.append('the reader itself')
    lib = Path('/opt/devkitpro/devkitARM/arm-none-eabi/lib/thumb/libc.a'); tool = '/opt/devkitpro/devkitARM/bin/arm-none-eabi-'; said = 'newlib not here, its part NOT RUN'
    if lib.is_file():
        with tempfile.TemporaryDirectory() as t:
            names = [n for n in subprocess.run([tool + 'ar', 't', str(lib)], capture_output=True, text=True, check=True).stdout.split() if re.search(r'(tzset_r|tzvars|gettzinfo)\.o$', n)]
            subprocess.run([tool + 'ar', 'x', str(lib)] + names, cwd=t, check=True); at = {n.rsplit('-', 1)[-1]: Path(t) / n for n in names}
            def part(o, section):
                out = Path(t) / 'part'; subprocess.run([tool + 'objcopy', '-O', 'binary', '-j', section, str(at[o]), str(out)], check=True); return out.read_bytes()
            rule = b'J' + bytes(39); info = part('gettzinfo.o', '.data.tzinfo')
            if info != struct.pack('<ii', 1, 0) + rule + rule: bad.append("newlib's first zone is not the empty one any more")
            if part('tzvars.o', '.rodata.str1.4')[:4] != b'GMT\0': bad.append("newlib's first zone has another name")
            has = set(re.findall(r' T (\w+)', subprocess.run([tool + 'nm', str(at['tzset_r.o'])], capture_output=True, text=True, check=True).stdout))
            if has != {'_tzset_unlocked_r', '_tzset_r'}: bad.append('newlib keeps other functions beside these two: %s' % has)
            said = "newlib's first zone is the empty one"
    for b in bad: print('FAIL: ' + b)
    print('%s: %d files set no time zone; %s' % ('FAIL' if bad else 'PASS', len(files), said)); return bool(bad)
if __name__ == '__main__': sys.exit(main())
