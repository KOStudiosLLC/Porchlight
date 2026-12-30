
# Two different checkpoint layouts have shipped in records of the SAME size, so a
# record cannot be decoded from its bytes alone. Candidate m wrote six checkpoints;
# candidate o wrote five and put the ARM7 REDY frame count in word 6. Guessing
# between them would silently misattribute old captures, so attribution is
# withheld unless the caller names the layout.
ENTRY_LAYOUTS = {
    'm': ['probe entry (after the ARM7 REDY handshake)',
          'after the whole-arena guard scan',
          'after the re-entry frame hash and admission precheck',
          'after themed begin (validation, BSS zero, first paint)',
          'after the post-begin frame hash and the hd_enter copies',
          'after the hd_leave copies'],
    'o': ['probe entry (after the ARM7 REDY handshake)',
          'after the whole-arena guard scan',
          'after the re-entry hash, admission precheck and themed begin',
          'after the post-begin frame hash and the hd_enter copies',
          'after the hd_leave copies'],
}
ENTRY_LAYOUT = None   # set by --entry-layout; no default, so nothing is guessed
LINE_US = 63.556
FRAME_LINES = 263
FRAME_MS = FRAME_LINES * LINE_US / 1000.0

# What the probe's clock does NOT cover, established by reading the call chain:
#   ARM7 loadInGameMenu (cardengine.c:1108) writes 40 KiB of game RAM to the SD
#   page file and reads 40 KiB of menu back, and the ARM9 blocks on IGML
#   (arm9/source/cardengine.c:1552-1559) until it finishes, all BEFORE the menu
#   code runs; then arm9_igm/source/inGameMenu.c:955 calls homeResidentProbe,
#   which scans the whole 3 MiB arena twice, BEFORE homeDisplayProbe starts the
#   clock. Neither is measured here.
UNMEASURED_BEFORE_CLOCK = [
    'ARM7 loadInGameMenu: 40 KiB SD page-file write plus 40 KiB read, with the ARM9 blocked on IGML',
    'homeResidentProbe: two full 3 MiB arena guard scans plus the resident execution proof',
]

# --- emulator-only entry-timing diagnostic ----------------------------------
# Never present in a shipping candidate, so its absence is never an error.
DIAG_MAGIC, DIAG_VERSION = 0x44494147, 7
# Versions 6 and 7 only ADD slots to version 5's stage table, so older captures
# still decode; anything outside this set is refused outright.
#  6: the move/check split (slots 24, 25)
#  7: entry checks after the reveal (slot 26, flag 16); the hold counts THIS hold
DIAG_VERSIONS_SUPPORTED = (5, 6, 7)
DIAG_WORDS = 27   # version 7 is 27 words; slots a version does not have are never read
DIAG_S = {0: 'reset', 1: 'pre-IGML', 2: 'menu entered', 3: 'entry complete (in the hold)',
          4: 'leave complete', 5: 'LEAVE FAILED'}
DIAG_F = [(1, 'themed fallback'), (2, 'denied: guard'), (4, 'denied: admission'), (8, 'denied: hd_enter'),
          (16, 'entry checks measured after the reveal')]
DIAG_FIRST_DURATION = 10
# slot, label, unit, which completeness seals it
DIAG_DURATIONS = [
    (10, 'homeResidentProbe (two 3 MiB guard scans plus the execution proof)', 'lines', 'entry'),
    (11, 'REDY wait for the ARM7 key loop', 'frames', 'entry'),
    (12, 'hdpGuardsIntact', 'lines', 'entry'),
    (13, 're-entry frame hash', 'lines', 'entry'),
    (14, 'admission precheck', 'lines', 'entry'),
    (15, 'themed begin including the first paint', 'lines', 'entry'),
    (16, 'post-begin frame hash', 'lines', 'entry'),
    (17, 'hd_enter: saving the game VRAM and OAM', 'lines', 'entry'),
    (18, 'hd_enter: darken to reveal (the visible blank)', 'lines', 'entry'),
    (19, 'first publication call', 'lines', 'entry'),
    (20, 'the whole hold (USER TIME, not a cost)', 'frames', 'leave'),
    (21, 'hd_leave: whole call', 'lines', 'leave'),
]

ARM7_GATE_ADDR, ARM7_GATE_MAGIC, ARM7_GATE_VERSION = 0x02AF0C80, 0x37414944, 1

def decode_arm7_gate(a7):
    """Decode the ARM7 entry-gate block (home_diag.h, HDIAG7_*).

    Every slot is a count of whole frames, bumped at most once per VBlank IRQ.
    Unlike a sampled scanline clock it cannot lose a wrap, because the event
    counted and the interval measured are the same event. Returns None when no
    valid block is present; never invents a zero for a stage that never ran."""
    if a7[0] != ARM7_GATE_MAGIC:
        return None
    g = {'source': 'EMULATOR-ONLY. ARM7 myIrqHandlerVBlank, counted in whole frames.',
         'version': a7[1], 'gateFramesSinceInit': a7[12], 'entriesSinceBoot': a7[6],
         'wifiIrqEverSeenAtGate': bool(a7[11])}
    if a7[1] != ARM7_GATE_VERSION:
        g['state'] = 'unsupported block version %d; expected %d. Nothing decoded.' % (a7[1], ARM7_GATE_VERSION)
        return g
    g['runningSinceLastEntry'] = {'hotkeyHeldFrames': a7[2], 'refusedNotAccessible': a7[3],
                                  'refusedWifiIrq': a7[4], 'refusedSaveMutex': a7[5]}
    if a7[6] == 0:
        # Never entered, so the LAST_ slots were never written. Zero here means
        # NOT REACHED and must never be read as "no delay".
        g['state'] = 'no entry taken since boot; per-entry attribution unavailable'
        return g
    hot, acc, wifi, mut = a7[7], a7[8], a7[9], a7[10]
    refused = acc + wifi + mut
    g['state'] = 'valid'
    g['latestEntry'] = {'hotkeyHeldFrames': hot, 'refusedNotAccessible': acc,
                        'refusedWifiIrq': wifi, 'refusedSaveMutex': mut,
                        'refusalFrames': refused,
                        'refusalMs': round(refused * 1000.0 / 59.8261, 1),
                        # A mutex refusal can also arrive through the IGML software
                        # path with no hotkey held, so this residual is reported,
                        # never asserted to be zero.
                        'hotkeyFramesNotAccountedFor': hot - refused}
    if hot - refused < 0:
        g['latestEntry']['note'] = ('negative residual: mutex refusals arrived without the hotkey '
                                    'held, i.e. through the IGML software entry path')
    return g

PACK_TRACE_ADDR, PACK_TRACE_MAGIC = 0x02A70000, 0x52544B50

def decode_pack_trace(arena):
    """EMULATOR-ONLY record of what the bootloader pack loader actually did.

    Two native runs rejected a pack the real loader accepts on the host, with no
    pack bytes reaching the arena at all. This says which cluster was used, what
    the region held before the read, what the read returned, what landed, and
    whether an independent retry of sector 0 fared any better."""
    w = struct.unpack_from('<31I', arena, PACK_TRACE_ADDR - BASE)
    if w[0] != PACK_TRACE_MAGIC:
        return None
    first = list(w[12:20])
    retry = list(w[22:30])
    CANARY_W = 0xA55AA55A
    t = {'version': w[1], 'residentReserved': bool(w[2]), 'bootstrapOnFlashcard': w[3],
         'clusterFromArm9': w[4], 'bytesFromArm9': w[5],
         'wordAtPackBaseBeforeRead': hex(w[6]),
         'regionHeldCanaryBeforeRead': w[6] == CANARY_W,
         'fileHandle': {'firstCluster': w[7], 'currentCluster': w[8],
                        'currentOffset': w[9], 'fatTableSettings': w[10]},
         'fileReadReturned': w[11], 'bytesRequested': w[5],
         'readReturnedFullLength': w[11] == w[5],
         'firstWordsAfterRead': [hex(x) for x in first],
         'nonZeroBytesInFirst4K': w[20],
         'retry': {'returned': w[21], 'words': [hex(x) for x in retry],
                   'deliveredData': any(x for x in retry)},
         'statusPublished': w[30]}
    t['reading'] = (
        'If the region held the canary before the read and the first words are zero afterwards, '
        'the read wrote zeros over it rather than leaving it untouched. If the retry delivers data '
        'where the first read did not, the first read was not given what it asked for. If the '
        'cluster handed across differs from the file the image holds, the fault is upstream of the '
        'read. None of these is assumed; the run decides.')
    return t

DIAG_ADDR = 0x02AF0C00

def read_diag_block(arena):
    """Pull the whole timing block out of an arena.

    Split out and tested directly because reading too FEW words is a silent
    failure: the decoder had the version 6 split and the build wrote it, but the
    unpack asked for 24 words, so the field could never appear. A test that
    hands decode_entry_timing a ready-made tuple cannot catch that."""
    return struct.unpack_from('<%dI' % DIAG_WORDS, arena, DIAG_ADDR - BASE)

def decode_entry_timing(dg):
    """Decode the diagnostic block.

    Every stage figure is an INDEPENDENTLY SCOPED duration, bracketed at its own
    site on the device. Nothing here is derived by subtracting one stage's mark
    from another's, so a prelude before the probe or a long user hold cannot
    change any named stage cost. Completeness is split, because the capture
    protocol saves a state during the hold: entry stages seal at 'entry
    complete', the hold and leave figures at 'leave complete'.
    """
    state, flags, measured = dg[3], dg[6], dg[7]
    known = state in DIAG_S
    entry_ok = known and state >= 3
    leave_ok = known and state == 4
    out = {'source': 'EMULATOR-ONLY diagnostic build; never present in a shipping candidate',
           'version': dg[1], 'sequence': dg[2],
           'state': DIAG_S.get(state, f'UNKNOWN ({state})'), 'stateKnown': known,
           'flags': [n for m, n in DIAG_F if flags & m],
           'versionSupported': dg[1] in DIAG_VERSIONS_SUPPORTED,
           'entryStagesComplete': entry_ok, 'leaveStageComplete': leave_ok,
           'derivation': 'each stage is bracketed at its own site; no figure is a difference between stages',
           'framesWaitingForArm7ToAnnounce': dg[8],
           'framesArm7HeldIgml': dg[9], 'arm7PageFileMs': round(dg[9] * FRAME_MS, 1),
           'themedBeginByPayloadClockLines': dg[22],
           'probeToOwnedLines': dg[23], 'probeToOwnedMs': round(dg[23] * LINE_US / 1000.0, 2),
           'probeToOwnedScope': 'homeDisplayProbe entry to display owned ONLY; it excludes the ARM7 page-file load, homeResidentProbe and everything before the probe, so it is not the full entry',
           'stages': []}
    if not known:
        out['entryStagesComplete'] = out['leaveStageComplete'] = False
        out['note'] = f'unknown state word {state}: nothing is decoded'
        return out
    if not out['versionSupported']:
        out['note'] = f"unsupported block version {dg[1]}; supported {DIAG_VERSIONS_SUPPORTED}. Nothing decoded."
        out['entryStagesComplete'] = out['leaveStageComplete'] = False
        return out
    if dg[1] >= 6 and len(dg) >= 26:
        move, check = dg[24], dg[25]
        total = move + check
        out['darkWindowWork'] = {
            'what': 'every VRAM transfer in hd_enter and hd_leave, split by kind, accumulated',
            'moveLines': move, 'moveMs': round(move * LINE_US / 1000.0, 2),
            'checkLines': check, 'checkMs': round(check * LINE_US / 1000.0, 2),
            'checkSharePct': round(100.0 * check / total, 1) if total else None,
            'reading': 'MOVE is the part that makes VRAM undefined and so requires the screen to be '
                       'dark. CHECK is hashing and read-back verification of settled bytes. Its results '
                       'are recorded as evidence; the only runtime use is the leave-time failure count, '
                       'itself evidence. From version 7 the entry checks run after the reveal, so they '
                       'still count here but no longer sit inside the blank.',
            'wrapSafe': 'both are chunked with a clock tick between chunks'}
    out['entryNote'] = None if entry_ok else 'the block never reached "entry complete": entry figures are absent'
    out['leaveNote'] = ('hd_leave FAILED: its time is recorded but the restore did not succeed' if state == 5
                        else None if leave_ok else
                        'hd_leave has not run yet, which is expected for a state captured during the hold')
    for slot, label, unit, seal in DIAG_DURATIONS:
        was_measured = (measured >> (slot - DIAG_FIRST_DURATION)) & 1
        ready = entry_ok if seal == 'entry' else (leave_ok or state == 5)
        if not was_measured or not ready:
            out['stages'].append({'stage': label, 'measured': False,
                                  'why': 'the stage did not run' if not was_measured
                                         else 'the state that seals this stage was not reached'})
            continue
        v = dg[slot]
        item = {'stage': label, 'measured': True, unit: v}
        item['ms'] = round(v * (FRAME_MS if unit == 'frames' else LINE_US / 1000.0), 2)
        if slot == 20: item['userTime'] = True
        out['stages'].append(item)
    tb = dg[15]
    if (measured >> (15 - DIAG_FIRST_DURATION)) & 1 and dg[22]:
        out['themedBeginCrossCheck'] = {'sharedClockLines': tb, 'payloadClockLines': dg[22],
                                        'differenceLines': tb - dg[22],
                                        'note': 'two clocks over the same stage; a large difference means one is missing ticks'}
    if dg[1] >= 7 and len(dg) >= 27:
        if flags & 16 and entry_ok:
            v7 = dg[26]
            out['entryChecksAfterReveal'] = {
                'lines': v7, 'ms': round(v7 * LINE_US / 1000.0, 2), 'measured': True,
                'scope': 'the saved-byte hash and the write read-back for hd_enter, run with the first Home '
                         'frame already on screen and before the hold. Not part of the visible blank, but '
                         'still before the first input is sampled: it is not free, it has moved.'}
        else:
            out['entryChecksAfterReveal'] = {'measured': False,
                'why': 'the entry did not complete' if not entry_ok else 'this entry did not record it'}
    else:
        for st in out['stages']:
            if st['stage'].startswith('the whole hold') and st.get('measured'):
                st['caveat'] = ('before version 7 this is the LIFETIME hold count since boot, not this hold: '
                                'on any re-entry it includes every earlier hold')
            if st['stage'] == 'first publication call' and not st.get('measured') and dg[2] > 1 and entry_ok:
                st['why'] = ('before version 7 this stage was only ever recorded on the first entry since boot, '
                             'because it compared a lifetime frame count with 1')
    out['stillNotCovered'] = 'anything before the ARM9 reached the IGML wait in the game-side card engine'
    return out


def decode_entry_stages(raw, phaseLines=None, layout=None):
    """Decode the entry checkpoint words.

    They are CUMULATIVE checkpoints, and the clock behind them samples VCOUNT only
    at those checkpoints, so any interval longer than one frame loses whole frames
    and a difference is a residue modulo 263 lines, not an elapsed time. No total
    is reported. Attribution requires `layout` ('m' or 'o'); without it only the
    raw words are returned.
    """
    out = {'rawWords': list(raw),
           'unmeasuredBeforeThisClock': UNMEASURED_BEFORE_CLOCK,
           'wholeEntry': None,
           'wholeEntryUnsupported': 'this clock starts inside homeDisplayProbe, after the ARM7 page-file '
                                    'load and the resident guard scans, and cannot count whole-frame wraps; '
                                    'the UI capture is the only measure of the full entry delay'}
    if layout not in ENTRY_LAYOUTS:
        out['attribution'] = 'withheld: pass layout="m" or layout="o"; both write the same sized record ' \
                             'with different checkpoint meanings and guessing would misattribute'
        return out
    names = ENTRY_LAYOUTS[layout]
    n = len(names)
    used = list(raw[:n])
    out['layout'] = layout
    out['checkpoints'] = [{'index': i, 'what': names[i], 'clockLines': v, 'reached': i == 0 or v != 0}
                          for i, v in enumerate(used)]
    out['intervals'] = []
    for i in range(n - 1):
        a, b = used[i], used[i + 1]
        if i != 0 and a == 0: continue
        if b == 0:
            out['intervals'].append({'stage': f'{names[i]} -> {names[i+1]}', 'reached': False, 'residueLines': None})
            continue
        out['intervals'].append({'stage': f'{names[i]} -> {names[i+1]}', 'reached': True,
                                 'residueLines': (b - a) % FRAME_LINES,
                                 'atLeastMs': round(((b - a) % FRAME_LINES) * LINE_US / 1000.0, 2),
                                 'isLowerBound': True})
    if layout == 'o':
        redy = raw[6]
        out['arm7RedyWait'] = {
            'frames': redy, 'ms': round(redy * FRAME_MS, 1), 'sound': True,
            'what': 'the ARM9 menu publishing REDY and waiting for the ARM7 key loop to answer',
            'doesNotCover': 'the ARM7 page-file load, which has already finished by this point, '
                            'nor the resident guard scans, which run before this clock starts',
            'timedOut': redy >= 120}
    return out

"""Read-only check of the themed Home evidence in a melonDS MELN state or a raw
arena dump. Runs the display validator's checks first (unchanged rules, with
the pack and payload-BSS regions excluded from the canary scan), then verifies
the pack descriptor, the HPK1 header and every section CRC recomputed from the
arena bytes, the payload header and hash, the themed context, the evidence
fields, and the resident stack watermark."""
import argparse, hashlib, json, struct, sys, zlib
from pathlib import Path
# Uses the sibling versioned display validator (v1 and prefix-only v2).
import validate_display_state as vds

BASE = 0x02800000
PACK_OFF = 0x10000; PACK_MAX = 0x230000; PAYL_OFF = 0x1000
BSS_OFF = 0x240000; BSS_BYTES = 0x40000; CTX_OFF = BSS_OFF
STACK_LO, STACK_HI = 0x2FC000, 0x2FF000; RESIDENT_SP = 0x2FF000 - 512
CANARY = 0xA55AA55A
THEMED_CODES = {0: 'not attempted', 1: 'themed shown', 2: 'no pack descriptor', 3: 'pack not loaded',
                4: 'payload section', 5: 'payload header', 6: 'payload hash'}

def fnv32(data, skip):
    h = 2166136261
    for i, b in enumerate(data):
        if skip <= i < skip + 4: b = 0
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h

def check_themed(arena, base_result):
    errors = list(base_result['errors']); warnings = list(base_result['warnings']); r = dict(base_result)
    d = dict(zip('magic version status bytes crc32 base'.split(), struct.unpack_from('<6I', arena, 0x40)))
    r['packDescriptor'] = d
    if d['magic'] != 0x444B5048:
        r['themed'] = 'no pack descriptor (bootloader without HOME_THEMED or pack absent)'
        return dict(r, passed=not errors, errors=errors, warnings=warnings)
    # Canary scan excluding the loaded pack bytes and the BSS region. This starts at
    # the guards base, not at the pack, because the caller drops the display
    # validator's whole "guard canaries changed" error class: re-checking only from
    # the pack upward left damage between the guards base and the pack invisible to
    # acceptance. Verified all-canary in a healthy arena before widening.
    GUARDS_OFF = 0x1000
    skip_end = PACK_OFF + ((d['bytes'] + 3) & ~3) if 0 < d['bytes'] <= PACK_MAX else PACK_OFF
    bad = 0
    for off in range(GUARDS_OFF, vds.FRAMES, 4):
        if PACK_OFF <= off < skip_end or BSS_OFF <= off < BSS_OFF + BSS_BYTES: continue
        if struct.unpack_from('<I', arena, off)[0] != CANARY: bad += 1
    if bad: errors.append(f'{bad} canary words changed in the guard/pack/BSS span')
    if d['status'] != 1:
        warnings.append(f"pack status {d['status']} (not loaded); themed surface cannot appear")
    else:
        pack = arena[PACK_OFF:PACK_OFF + d['bytes']]
        magic, ver, hb, total, count, eb, toc, crc = struct.unpack_from('<IHHIHHII', pack, 0)
        theme = pack[24:56].split(b'\0')[0].decode('utf-8', 'replace')
        r['pack'] = dict(theme=theme, bytes=total, crc32=crc, sections=[])
        if magic != 0x314B5048 or ver != 1 or hb != 64 or total != d['bytes'] or eb != 32 or toc != 64: errors.append('pack header')
        else:
            whole = bytearray(pack); struct.pack_into('<I', whole, 20, 0)
            if (zlib.crc32(bytes(whole)) & 0xFFFFFFFF) != crc: errors.append('pack whole-file CRC differs from the arena bytes')
            for i in range(count):
                t, off, n, scrc = struct.unpack_from('<4sIII', pack, 64 + i * 32)
                ok = off + n <= total and (zlib.crc32(pack[off:off+n]) & 0xFFFFFFFF) == scrc
                r['pack']['sections'].append(dict(type=t.decode(), offset=off, bytes=n, crcOk=ok))
                if not ok: errors.append(f'section {t.decode()} CRC differs from the arena bytes')
                if t == b'PAYL':
                    hdr = struct.unpack_from('<9I', pack, off)
                    payload = pack[off:off+n]
                    r['payload'] = dict(magic=hex(hdr[0]), abi=hdr[1], bytes=hdr[2], hash=hex(hdr[3]), bssStart=hex(hdr[4]), bssBytes=hdr[5], stackBytes=hdr[6], begin=hex(hdr[7]), frame=hex(hdr[8]))
                    if hdr[0] != 0x314C5248 or hdr[1] != 1 or hdr[2] != n or off != PAYL_OFF: errors.append('payload header')
                    elif fnv32(payload, 12) != hdr[3]: errors.append('payload hash differs from the arena bytes')
    ctx = arena[CTX_OFF:CTX_OFF + 256]
    c = dict(zip('magic version pack packBytes top bottom launch keys action dTop0 dTop1 dBottom0 dBottom1 status frames renders renderLines maxRenderLines stackLow'.split(),
                 struct.unpack_from('<9I4HIIIIII', ctx)))
    # HomeThemedContext tail (offsets from home_pack.h: stackLow 64, reason[32] 68, lateSamples 100 .. clockLast 164, reserved 168, size 176)
    c.update(zip('lateSamples mailbox latchedPresses prepareCalls prepareLines maxPrepareLines publishCalls publishLines maxPublishLines publishDeferred pendingTop pendingBottom copyCost16 publishOverruns publishBlanked clockLines clockLast'.split(),
                 struct.unpack_from('<17I', ctx, 100)))
    res = struct.unpack_from('<2H', ctx, 168) if c['version'] == 2 else struct.unpack_from('<2I', ctx, 168)
    if c['version'] == 2: c['transitionBrightness'] = list(struct.unpack_from('<2H', ctx, 172))
    def cache(v):
        if not v: return 'not measured'
        where = f"region {v >> 4 & 15}" if v & 4 else 'no region covers this address'
        return (f"{where}, region D-cacheable {'yes' if v & 0x100 else 'NO'}, I-cacheable {'yes' if v & 0x200 else 'NO'}, "
                f"bufferable {'yes' if v & 0x400 else 'no'}; D-cache {'on' if v & 1 else 'OFF'}, I-cache {'on' if v & 2 else 'OFF'}")
    c['frameMemory'] = cache(res[0]); c['codeMemory'] = cache(res[1])
    names = ['idle', 'motion (row only)', 'row+label', 'panel repaint', 'panel repaint, dialog', 'entry paint']
    count = struct.unpack_from('<6I', ctx, 176); lines = struct.unpack_from('<6I', ctx, 200); worst = struct.unpack_from('<6I', ctx, 224)
    c['phases'] = [{'phase': names[i], 'frames': count[i], 'lines': lines[i],
                    'meanLines': round(lines[i] / count[i], 1) if count[i] else 0, 'maxLines': worst[i],
                    'shareOfPrepare': (round(100.0 * lines[i] / sum(lines[:5]), 1) if sum(lines[:5]) else 0)}
                   for i in range(6)]
    ev = r.get('evidence', {})
    if ev.get('hasEntryStages'):
        base = ev['bytes']          # entryStages..entryClockLast are the last 40 bytes of the record
        raw = struct.unpack_from('<8I', arena[vds.EVIDENCE + base - 40:vds.EVIDENCE + base - 8])
        r['entryCheckpoints'] = decode_entry_stages(raw, c.get('phaseLines', [0] * 6), ENTRY_LAYOUT)
    dg = read_diag_block(arena)
    if dg[0] == 0x44494147:   # 'DIAG'
        r['entryTimingDiagnostic'] = decode_entry_timing(dg)
    t = decode_pack_trace(arena)
    if t is not None: r['packLoadTrace'] = t
    a7 = struct.unpack_from('<13I', arena, ARM7_GATE_ADDR - BASE)
    g = decode_arm7_gate(a7)
    if g is not None: r['arm7EntryGate'] = g
    c['sessionRestored'], c['sessionEntries'] = struct.unpack_from('<2I', ctx, 248)
    c['copyLinesPer4KiB'] = round(c['copyCost16'] / 16.0, 2)
    c['copyLinesPerScreen96KiB'] = round(24 * c['copyCost16'] / 16.0, 1)
    c['reason'] = ctx[68:100].split(b'\0')[0].decode('utf-8', 'replace') if c['magic'] == 0x31435448 else ''
    c['pendingTopRows'] = [c['pendingTop'] & 0xFFFF, c['pendingTop'] >> 16] if c['pendingTop'] else []
    c['pendingBottomRows'] = [c['pendingBottom'] & 0xFFFF, c['pendingBottom'] >> 16] if c['pendingBottom'] else []
    if c['magic'] == 0x31435448 and c['status'] and not (0x02FF0000 <= c['mailbox'] < 0x03000000):
        errors.append('context mailbox address outside the shared work area (context layout mismatch?)')
    r['context'] = c
    e = r.get('evidence', {})
    ev = arena[vds.EVIDENCE:vds.EVIDENCE + 352]
    ts, low = struct.unpack_from('<II', ev, 344) if e else (None, None)
    if e: e['themedStatus'], e['residentStackLow'] = ts, low
    # A state saved during a themed hold carries live frame updates after the entry hash.
    if ts == 1 and e.get('ownerActive'):
        errors = [x for x in errors if x != 'frames do not hash to frameHash']
        if 'frames do not hash to frameHash' in base_result['errors']: warnings.append('frames updated live during the themed hold (expected)')
    r['themed'] = THEMED_CODES.get(ts, f'payload begin failed with code {ts - 16}' if ts and ts >= 16 else f'code {ts}')
    if ts == 1:
        if c['magic'] != 0x31435448: errors.append('themed shown but the context is not initialised')
        if c['status'] not in (0, 4, 5, 6): warnings.append(f"payload status {c['status']}: {c['reason']}")
        if c['frames'] == 0 and e.get('ownerActive') == 0: errors.append('themed shown but no frames ran')
        # stack watermark: lowest non-canary word in [STACK_LO, RESIDENT_SP)
        wm = RESIDENT_SP
        for off in range(STACK_LO, RESIDENT_SP, 4):
            if struct.unpack_from('<I', arena, off)[0] != CANARY: wm = off; break
        r['residentStackUsedBytes'] = RESIDENT_SP - wm
        if low and low != BASE + wm: warnings.append(f'evidence residentStackLow {low:#x} vs scan {BASE + wm:#x}')
        if RESIDENT_SP - wm > 8192: errors.append('resident stack use exceeds 8 KiB')
    elif ts and ts != 0:
        warnings.append(f"themed fallback: {r['themed']}")
    return dict(r, passed=not errors, errors=errors, warnings=warnings)

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('states', nargs='+', type=Path); ap.add_argument('--raw-arena', action='store_true')
    ap.add_argument('--entry-layout', choices=('m', 'o'), default=None,
                    help="which entry-checkpoint layout this capture came from; candidates m and o write the same sized record with different meanings, so attribution is withheld unless you say")
    ap.add_argument('--require-themed', action='store_true',
                    help='acceptance mode: the themed library must have been shown (pack loaded, payload validated, themedStatus 1); a fallback is a failure, not a warning')
    a = ap.parse_args(); results = []
    ENTRY_LAYOUT = a.entry_layout
    for path in a.states:
        if a.raw_arena:
            arena = path.read_bytes(); assert len(arena) == vds.SIZE
            base = vds.check_arena(arena, name=str(path))
        else:
            data, arena, gpug, ram = vds.read_state(path)
            base = vds.check_arena(arena, gpug, str(path)); vds.check_cache(ram, base, base['errors'])
        # The display validator's canary scan does not know the pack/BSS regions: drop that error and re-check above.
        base['errors'] = [x for x in base['errors'] if not x.startswith('guard canaries changed')]
        r = check_themed(arena, base); r['sha256'] = hashlib.sha256(path.read_bytes()).hexdigest()
        if a.require_themed:
            # Display-restoration health is necessary but not sufficient: the requested feature must have appeared.
            d = r.get('packDescriptor', {}); ts = r.get('evidence', {}).get('themedStatus')
            if d.get('magic') != 0x444B5048: r['errors'].append('require-themed: no pack descriptor')
            elif d.get('status') != 1: r['errors'].append(f"require-themed: pack status {d.get('status')} (1 = loaded)")
            if ts != 1: r['errors'].append(f"require-themed: themedStatus {ts} ({r.get('themed')})")
            if r.get('context', {}).get('status') not in (0, 4, 5, 6): r['errors'].append(f"require-themed: payload status {r.get('context', {}).get('status')} {r.get('context', {}).get('reason')}")
            r['passed'] = not r['errors']; r['mode'] = 'require-themed'
        results.append(r)
    print(json.dumps(results, indent=1, default=str))
    sys.exit(0 if all(r['passed'] for r in results) else 1)
