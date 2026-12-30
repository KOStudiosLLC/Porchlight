#!/usr/bin/env python3
"""Read-only check of the resident arena after Home display transactions.

Accepts melonDS MELN 13.1 saved states (main RAM in NDSG, VRAM/OAM in GPUG)
or a raw 3 MiB arena dump (--raw-arena, as written by the host oracle).
Verifies the HRP1 descriptor, untouched canary guards outside the owned
regions, the HDP1 evidence record, that the evidence hashes match the arena
bytes, and, for a state captured while the display is held, that VRAM/OAM in
the saved state actually show the frames and OAM plan."""
import argparse, hashlib, json, struct
from pathlib import Path

BASE = 0x02800000
SIZE = 0x300000
CANARY = 0xA55AA55A
FRAMES = 0x280000            # arena offset of the top frame
FRAME = 98304
SCRATCH = FRAMES + 2 * FRAME # 0x2B0000
SCRATCH_BYTES = 263168
EVIDENCE = SCRATCH + SCRATCH_BYTES  # 0x2F0400
EVIDENCE_BYTES = 3072
OWNED_END = EVIDENCE + EVIDENCE_BYTES  # 0x2F1000
STACK_LO, STACK_HI = 0x2FC000, 0x2FF000
HDP1 = 0x31504448
FNV_SEED = 2166136261
DENY = {0: 'dma', 1: 'capture', 2: 'power', 3: 'bankD', 4: 'mainBank', 5: 'guard', 6: 'owner', 7: 'leave',
        8: 'staleActive', 9: 'redyTimeout', 10: 'mailboxLeft', 11: 'vblankTimeout', 12: 'staleReplayed',
        13: 'staleInvalid', 14: 'exitReposted'}
EVIDENCE_FIELDS = ('magic version bytes framesBase framesBytes scratchBase scratchBytes entries admitted denied '
                   'resumed legacy failures lastDenyBits lastFlags planBank initialCanariesIntact frameHash '
                   'frameHashChecks frameHashMismatches savedHash restoredHash restoreMismatches enterWriteHash '
                   'enterMismatches scratchHashAfterLeave registerMismatches guardChecks holdFrames staleActive '
                   'snapDma0 snapDma1 snapDma2 snapDma3 snapCapture snapBanksLow snapBanksHigh inputSamples').split()
REG_FIELDS = 'dispcntMain dispcntSub brightMain brightSub bldcntSub bldalphaSub power bankMain bankD bankI'.split()

def fnv16(data, h=FNV_SEED):
    for (w,) in struct.iter_unpack('<H', data):
        h = ((h ^ w) * 16777619) & 0xFFFFFFFF
    return h

def bits(value):
    return [DENY.get(i, f'bit{i}') for i in range(32) if value >> i & 1]

def read_state(path):
    data = path.read_bytes()
    if data[:4] != b'MELN':
        raise SystemExit(f'{path}: not a MELN state (use --raw-arena for dumps)')
    assert struct.unpack_from('<HHI', data, 4) == (13, 1, len(data))
    sections, pos = {}, 16
    while pos < len(data):
        tag = data[pos:pos+4].decode('ascii'); size = struct.unpack_from('<I', data, pos+4)[0]
        assert size >= 16 and pos + size <= len(data) and tag not in sections
        sections[tag] = data[pos+16:pos+size]; pos += size
    ram = sections['NDSG'][4:4+0x1000000]
    return data, ram[0x800000:0xB00000], sections.get('GPUG', b''), ram

def parse_regs(blob):
    v = struct.unpack_from('<IIHHHHHBBBBH', blob)
    return dict(zip(REG_FIELDS, v[:10]))

def check_arena(arena, gpug=b'', name='arena'):
    result = {'state': name}; errors = []; warnings = []
    d = dict(zip('magic version bytes arenaBytes entry payloadBytes payloadHash stackBottom stackTop status entries failures lastSp stackLow guardChecks'.split(),
                 struct.unpack_from('<15I', arena)))
    result['descriptor'] = d
    expected = {'magic': 0x31505248, 'version': 1, 'bytes': 60, 'arenaBytes': SIZE, 'entry': BASE + 0x100,
                'stackBottom': BASE + STACK_LO, 'stackTop': BASE + STACK_HI}
    for k, v in expected.items():
        if d[k] != v: errors.append(f'descriptor {k}: {d[k]:#x}, expected {v:#x}')
    if errors: return dict(result, passed=False, errors=errors, warnings=warnings)
    n = d['payloadBytes']
    if not (4 <= n <= 0xF00 and n % 4 == 0): errors.append('payload size')
    elif fnv_bytes(arena[0x100:0x100+n]) != d['payloadHash']: errors.append('payload hash changed')
    if d['failures'] or d['status'] not in (1, 2): errors.append('resident probe failure state')
    # Canary guards: everything except descriptor, payload, owned display regions and the stack.
    bad = []; checked = 0
    for off in range(0x1000, SIZE, 4):
        if FRAMES <= off < OWNED_END or STACK_LO <= off < STACK_HI: continue
        checked += 1
        if struct.unpack_from('<I', arena, off)[0] != CANARY and len(bad) < 16: bad.append(hex(BASE + off))
    if bad: errors.append('guard canaries changed at ' + ','.join(bad))
    result['canaryWordsChecked'] = checked
    ev = arena[EVIDENCE:EVIDENCE+EVIDENCE_BYTES]
    if struct.unpack_from('<I', ev)[0] != HDP1:
        allCanary = all(w == CANARY for (w,) in struct.iter_unpack('<I', arena[FRAMES:OWNED_END]))
        result['display'] = 'no display entry yet' if allCanary else 'evidence missing but owned regions changed'
        if not allCanary: errors.append('owned display regions changed without an evidence record')
        return dict(result, passed=not errors, errors=errors, warnings=warnings)
    e = dict(zip(EVIDENCE_FIELDS, struct.unpack_from('<38I', ev)))
    e['input'] = [dict(frame=f, held=h) for f, h in struct.iter_unpack('<II', ev[152:280]) if f or h]
    e['saved'] = parse_regs(ev[280:304]); e['post'] = parse_regs(ev[304:328])
    e['snapBankI'], e['staleReplays'], e['vblankTimeouts'], e['exitReposts'] = struct.unpack_from('<IIII', ev, 328)
    e['ownerActive'] = ev[352]; e['ownerMainBank'] = struct.unpack_from('<i', ev, 356)[0]
    e['lastDeny'] = bits(e['lastDenyBits']); e['lastFlagsNamed'] = bits(e['lastFlags'])
    result['evidence'] = e
    # 1412/1416 are the record before the entry-stage fields were appended; 1452/1456 after.
    if e['version'] not in (1, 2) or e['bytes'] not in (1412, 1416, 1452, 1456):
        errors.append(f"evidence header (bytes {e['bytes']}; target 1412 or 1452, host oracle 1416 or 1456)")
    e['recordAbi'] = 'target' if e['bytes'] in (1412, 1452) else 'host'
    e['hasEntryStages'] = e['bytes'] in (1452, 1456)
    if (e['framesBase'], e['framesBytes'], e['scratchBase'], e['scratchBytes']) != (BASE+FRAMES, 2*FRAME, BASE+SCRATCH, SCRATCH_BYTES):
        errors.append('evidence layout differs from validator layout')
    # A state captured during the hold has counted its entry but not yet its outcome.
    if e['entries'] != e['resumed'] + e['legacy'] + (1 if e['ownerActive'] else 0): errors.append('entries != resumed + legacy (+1 while held)')
    if e['admitted'] + e['denied'] > e['entries']: errors.append('admitted + denied > entries')
    if e['failures']: errors.append(f"{e['failures']} recorded failure(s)")
    if e['staleActive']: errors.append(f"a previous transaction never left ({e['staleReplays']} replayed)")
    if e['vblankTimeouts']: errors.append('a restore ran without a confirmed VBlank')
    if e['frameHashMismatches']: errors.append('frames were modified between entries')
    if e['lastDenyBits']: warnings.append('last entry denied: ' + ','.join(e['lastDeny']))
    if e['lastFlags']: warnings.append('last entry flags: ' + ','.join(e['lastFlagsNamed']))
    if e['exitReposts']: warnings.append(f"EXIT had to be posted again {e['exitReposts']} time(s): ARM7 idle MENU write raced it")
    if e['admitted']:
        if e['restoreMismatches'] or e['enterMismatches']: errors.append('VRAM/OAM read-back mismatches')
        if e['registerMismatches']: errors.append('registers differ after restore')
        if e['ownerActive'] == 0:
            if not (e['savedHash'] == e['restoredHash'] == e['scratchHashAfterLeave']):
                errors.append('saved/restored/scratch hashes disagree')
            saved = arena[SCRATCH:SCRATCH+SCRATCH_BYTES] if e['version'] == 1 else (arena[SCRATCH:SCRATCH+FRAME] + arena[SCRATCH+131072:SCRATCH+131072+FRAME] + arena[SCRATCH+262144:SCRATCH+263168])
            if fnv16(saved) != e['savedHash']:
                errors.append('scratch bytes do not hash to savedHash')
            for k in REG_FIELDS:
                if e['saved'][k] != e['post'][k]: errors.append(f'register {k} not restored')
        if fnv16(arena[FRAMES:FRAMES+2*FRAME]) != e['frameHash']: errors.append('frames do not hash to frameHash')
        if e['holdFrames'] == 0: errors.append('no hold frames recorded')
        if not (0 <= e['planBank'] <= 2): errors.append('plan bank out of range')
    if e['ownerActive']:
        result['display'] = 'held (captured during Home)'
        if gpug:
            top = arena[FRAMES:FRAMES+FRAME]; bottom = arena[FRAMES+FRAME:FRAMES+2*FRAME]
            at = gpug.find(top)  # whole 98,304-byte frame: no coincidental match
            if at < 0: errors.append('top frame not present in saved VRAM')
            else:
                vbase = at - e['planBank'] * 131072
                if vbase < 0 or gpug[vbase+3*131072:vbase+3*131072+FRAME] != bottom: errors.append('bottom frame not present in bank D (melonDS VRAM layout assumption: A..D contiguous)')
                plan = ev[360:360+1024]
                if gpug.find(plan) < 0: errors.append('sub OAM plan not present in saved OAM')
                result['vramOffsetInGpug'] = vbase
        else:
            warnings.append('no GPUG section: display contents not checked')
    else:
        result['display'] = 'restored'
    return dict(result, passed=not errors, errors=errors, warnings=warnings)

def fnv_bytes(data):
    h = FNV_SEED
    for b in data: h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h

def check_cache(ram, result, errors):
    ce = 0x7FC000
    if struct.unpack_from('<I', ram, ce)[0] != 0x027FC000:
        errors.append('unsupported cardengine layout'); return
    slots, block = struct.unpack_from('<HH', ram, ce+0x6C)
    if not 0 < slots <= 768 or block not in (0x4000, 0x8000): errors.append('cache descriptor bounds'); return
    addresses = struct.unpack_from('<'+str(slots)+'I', ram, 0x7D8000)
    if any(not 0x0C000000 <= a < 0x0D000000-block for a in addresses): errors.append('cache address outside retail range')
    for alias in (0x02800000, 0x0C800000):  # both main RAM aliases, as homeResidentIntersects does
        if any(a < alias + SIZE and a + block > alias for a in addresses): errors.append(f'cache overlaps resident arena at alias {alias:#x}')
    result['cache'] = {'slots': slots, 'blockBytes': block, 'totalBytes': slots*block,
                       'addressesSha256': hashlib.sha256(struct.pack('<'+str(slots)+'I', *addresses)).hexdigest()}

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('states', nargs='+', type=Path)
    ap.add_argument('--raw-arena', action='store_true', help='inputs are 3 MiB arena dumps, not MELN states')
    args = ap.parse_args()
    results = []
    for path in args.states:
        if args.raw_arena:
            arena = path.read_bytes(); assert len(arena) == SIZE, f'{path}: expected {SIZE} bytes'
            r = check_arena(arena, name=str(path)); r['sha256'] = hashlib.sha256(arena).hexdigest()
        else:
            data, arena, gpug, ram = read_state(path)
            r = check_arena(arena, gpug, str(path)); r['sha256'] = hashlib.sha256(data).hexdigest()
            check_cache(ram, r, r['errors']); r['passed'] = not r['errors']
        results.append(r)
    print(json.dumps(results, indent=2))
    raise SystemExit(0 if all(r['passed'] for r in results) else 1)
