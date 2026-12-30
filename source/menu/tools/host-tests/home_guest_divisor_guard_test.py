#!/usr/bin/env python3
"""Focused guard proof on the renderer's retained, actually linked ARM ELF.

No compiler or emulator. The Thumb calls of Divisor::operator()(int64_t) are
found by name in whatever build is given. The two instructions before one of
them are then changed in a copy, so that the call gets 0x02000000 (a paused
game's memory):
  in r2, half of the number to be divided: let through by the reviewed rule
  in r0, the object itself, a real pointer: refused
and a changed callee loses the rule.
Usage: home_guest_divisor_guard_test.py guest.elf output-directory
(a hardware build keeps its own as guesthw.elf)
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import json
import os
from pathlib import Path
import struct
import sys

root = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('guard', root / 'tools/home-guest/guest_image_check.py')
g = importlib.util.module_from_spec(spec)
spec.loader.exec_module(g)
if len(sys.argv) != 3: sys.exit(__doc__)
path = Path(sys.argv[1]); out = Path(sys.argv[2]); out.mkdir(exist_ok=True, parents=True)
os.environ.setdefault('DEVKITARM', '/opt/devkitpro/devkitARM')
SINK = '_ZNK14GameCaseRaster7DivisorclEx'

def inspect(path, calls):
    elf = g.Elf(path); widths = {}; disasm = g.objdump_text(str(path), widths)
    hits = []
    def report(kind, address, function, value, linked):
        if address in calls and g.window(value, linked):
            hits.append(dict(address='0x%08X' % address, kind=kind+' through a register', value=value))
    def literal(address):
        for sec in elf.sections:
            if sec['type'] == g.SHT_PROGBITS and sec['addr'] <= address and address+4 <= sec['addr']+sec['size']:
                return struct.unpack_from('<I', elf.data, sec['offset']+address-sec['addr'])[0]
    g.track(disasm, literal, lambda _: False, report)
    classifier = g.CompilerArguments(elf, path, disasm, widths)
    notes = []; kept = g.certified_call_hits(hits, classifier, notes)
    return elf, classifier, hits, kept, notes

elf = g.Elf(path); widths = {}; disasm = g.objdump_text(str(path), widths)
classifier = g.CompilerArguments(elf, path, disasm, widths)
target = next(s[1] for s in elf.symbols if s[0] == SINK and s[3] == 2)
calls = sorted(a for a, insn in classifier.calls.items() if insn[0] == 'blx' and insn[1].startswith('%x <' % target))
assert calls, 'no Thumb call of the divisor in this build'
certificates = [classifier.certify(call) for call in calls]
assert all(c and c['mask'] == [0, 1] and c['scalar_registers'] == [2, 3] for c in certificates), classifier.unknown

def offset(address):
    sec = next(s for s in elf.sections if s['type'] == g.SHT_PROGBITS and s['addr'] <= address < s['addr']+s['size'])
    return sec['offset']+address-sec['addr']

# A call with two 16-bit instructions right before it: room for `movs rX,#2; lsls rX,rX,#24`.
call = next(c for c in calls if widths.get(c-2) == widths.get(c-4) == 2)
def planted(name, register):
    mutant = bytearray(elf.data)
    struct.pack_into('<HH', mutant, offset(call-4), 0x2002 | register << 8, 0x0600 | register << 3 | register)
    f = out / name; f.write_bytes(mutant)
    _, _, hits, kept, notes = inspect(f, [call])
    mine = lambda L: [h for h in L if h['value'] == 0x02000000 and h['kind'] == 'call argument r%d through a register' % register]
    assert mine(hits), 'the planted value was not seen: '+name
    return mine(hits), mine(kept), notes
hits, kept, notes = planted('paused-number.elf', 2)
assert not kept and notes
nhits, nkept, nnotes = planted('paused-this-pointer.elf', 0)
assert nkept

# A changed callee must lose the reviewed-body certificate, even under the
# same symbol: mutate its first ldrb base from this/r0 to numerator/r2.
target = certificates[0]['target']; altered = bytearray(elf.data)
at = offset(target+8)
assert struct.unpack_from('<I', altered, at)[0] == 0xE5D0E018
struct.pack_into('<I', altered, at, 0xE5D2E018)
original = classifier.elf.data
classifier.elf.data = altered
try:
    classifier._audited_integer_sink(calls[0])
    raise AssertionError('changed callee wrongly certified')
except g.MetadataUnknown:
    pass
finally:
    classifier.elf.data = original

result = dict(pass_=True, source_elf=str(path), certificates=certificates,
              original_hits=hits, remaining_hits=kept, notes=notes,
              paused_pointer_negative='paused-this-pointer.elf', negative_hits=nkept,
              changed_callee_rejected=True)
(out / 'RESULT.json').write_text(json.dumps(result, indent=2)+'\n')
print('PASS: %d real scalar BLX calls classified; a number of 0x02000000 let through; a paused-RAM r0 pointer refused; changed callee refused' % len(calls))
