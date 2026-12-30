#!/usr/bin/env python3
"""Read-only decoder for _nds/nds-bootstrap/home/visits.bin on a returned card."""
import argparse
import json
from pathlib import Path
import struct

FIELDS = """
magic slot sequence game session exit flags display
capture save_age before during after frozen sd_errors sd_sectors
vblanks horizontal vertical moves move_until motion_ticks motion_shown gap1
gap2 gap3 gap4plus max_gap top bottom failed late
rounds expensive peak_lines total_lines sd_requests sd_lines sd_peak sd_bounced
sd_moving entry entry_pairs return_pairs pose late_pairs audio_open music_open
cues bursts underruns starved cursor_stalls write_errors samples icon_requests
placeholders replaced icon_peak_wait uncached cached invalid last_placeholder reads
bytes short_reads read_ticks peak_ticks decoded flips skipped retarget
held clip_shown clip_gap clip_id clip_interval dsp_state route_state restore_retries
moving_lines moving_rounds moving_late moving_sd_lines entry_solo return_solo
clock_game clock_home clock_during clock_after ext9 reset lock mbk2 mbk3 mbk4 mbk5 mbk7 mbk8
dtcm gate_mask clock_restore_attempts cursor_initial cursor_observed ext9_after ext7
capture_bank display_bank heap_peak allocation_failures trace_revision cursor_final power_game power_held
evac_moved evac_lines copy_lines_first copy_lines_max cache_block reset_log record_ack_timeouts
if9_entry if9_exit if7_exit
""".split()

LINE_SECONDS = 1 / (59.8261 * 263)  # one screen line, about 63.6 microseconds
PICTURE_BYTES = 192 * 512           # one whole picture copied by present()
DSP_STATES = {
    0: 'Home has no music', 1: 'second processor refused', 2: 'a start value differs',
    3: 'memory or access did not switch', 4: 'chip did not start', 5: 'second processor never answered',
    6: 'route write did not take', 7: 'playing', 8: 'clock off, not borrowed', 9: 'clock write did not take',
}
EXITS = {0: 'Resume', 1: 'Close', 2: 'Switch', 0x80000000: 'fault'}


def checksum(words):
    value = 2166136261
    for word in words[:127]:
        value = ((value ^ word) * 16777619) & 0xffffffff
    return value


def decode(data):
    if len(data) != 512 * 512:
        raise ValueError("Expected a 262144-byte visit log")
    bad, visits = [], []
    for index, words in enumerate(struct.iter_unpack('<128I', data)):
        magic, slot, seq = words[:3]
        if (magic != 0x31545648 or slot != index or
                (seq and (seq - 1) % 512 != index) or checksum(words) != words[127]):
            bad.append(index)
            continue
        if not seq:
            continue
        record = dict(zip(FIELDS, words))
        record['game'] = struct.pack('<I', words[3]).decode('ascii', 'replace')
        for key in ('before', 'during', 'after', 'flags', 'display'):
            record[key] = f'0x{record[key]:04X}'
        if record['trace_revision']:
            names = ['access', 'reset', 'clock_off', 'locked_bank', 'dtcm',
                     'mbk2', 'mbk3', 'mbk4', 'mbk5', 'mbk7', 'mbk8']
            record['initial_mismatches'] = [name for bit, name in enumerate(names)
                                            if record['gate_mask'] & (1 << bit)]
            for key in ('clock_game','clock_home','clock_during','clock_after'):
                record[key] = f'0x{record[key]:04X}'
            for key in ('ext9','ext7','ext9_after','lock','dtcm',*names[5:]):
                record[key] = f'0x{record[key]:08X}'
        if record['trace_revision'] >= 0x270002:
            for key in ('power_game','power_held'):
                record[key] = f'0x{record[key]:04X}'
        if record['trace_revision'] >= 0x270003:
            log = record['reset_log']
            record['reset_wait_lines'] = log & 0xfff
            record['reset_hold_incomplete'] = bool(log & 0x1000)
            record['reset_flag_still_set'] = bool(log & 0x2000)
            record['reset_status'] = f'0x{log >> 16:04X}'
            for key in ('if9_entry', 'if9_exit', 'if7_exit'):
                record[key] = f'0x{record[key]:08X}'
            # Bulk copy rates in bytes per second, from counts of screen lines.
            # A count of n lines stands for n to n+1 lines, so short copies are coarse.
            record['evac_bytes'] = record['evac_moved'] * record['cache_block']
            record['evac_rate'] = rate(record['evac_bytes'], record['evac_lines'])
            record['copy_rate_slowest'] = rate(PICTURE_BYTES, record['copy_lines_max'])
        else:
            for key in FIELDS[114:]:
                del record[key]
        visits.append(record)
    visits.sort(key=lambda v: v['sequence'])
    gaps = [[a['sequence'] + 1, b['sequence'] - 1] for a, b in zip(visits, visits[1:])
            if b['sequence'] > a['sequence'] + 1]
    # A visit that ended while a save was in flight, or a console switched off
    # inside Home, leaves no record and no gap in the sequence: the game's own
    # visit count jumps instead. A new game start begins again at 1.
    jumps = [dict(after_sequence=a['sequence'], game=b['game'], sessions=[a['session'], b['session']])
             for a, b in zip(visits, visits[1:])
             if b['sequence'] == a['sequence'] + 1 and b['game'] == a['game'] and b['session'] > a['session'] + 1]
    return dict(invalid_slots=bad, missing_sequences=gaps, unrecorded_visits=jumps, visits=visits)


def rate(count, lines):
    return round(count / (lines * LINE_SECONDS)) if lines else 0


COLUMNS = [
    ('seq', lambda v: v['sequence']),
    ('game', lambda v: v['game']),
    ('visit', lambda v: v['session']),
    ('exit', lambda v: EXITS.get(v['exit'], hex(v['exit']))),
    ('seconds', lambda v: f"{v['vblanks'] / 59.8261:.1f}"),
    ('sound', lambda v: DSP_STATES.get(v['dsp_state'], v['dsp_state'])),
    ('route', lambda v: f"{v['before'][2:]}>{v['during'][2:]}>{v['after'][2:]}"),
    ('clock', lambda v: f"{v['clock_home'][2:]}>{v['clock_during'][2:]}>{v['clock_after'][2:]}" if v['trace_revision'] else '-'),
    ('differs', lambda v: ','.join(v.get('initial_mismatches', [])) or '-'),
    ('chip pos', lambda v: f"{v['cursor_initial']}>{v['cursor_observed']}>{v.get('cursor_final', '?')}" if v['trace_revision'] else '-'),
    ('reset', lambda v: ('-' if 'reset_log' not in v else
                         f"{v['reset_wait_lines']} lines" + (', flag stuck' if v['reset_flag_still_set'] else '') +
                         (', no hold' if v['reset_hold_incomplete'] else ''))),
    ('power', lambda v: f"{v['power_game'][2:]}>{v['power_held'][2:]}" if v['trace_revision'] >= 0x270002 else '-'),
    ('samples', lambda v: v['samples']),
    ('cues', lambda v: v['cues']),
    ('gaps', lambda v: v['underruns']),
    ('sound errs', lambda v: v['write_errors'] + v['cursor_stalls']),
    ('moved', lambda v: v['horizontal'] + v['vertical']),
    ('lines/round moving', lambda v: round(v['moving_lines'] / v['moving_rounds']) if v['moving_rounds'] else '-'),
    ('picture gaps 1/2/3/4+', lambda v: f"{v['gap1']}/{v['gap2']}/{v['gap3']}/{v['gap4plus']}"),
    ('icons late', lambda v: v['placeholders']),
    ('icon wait', lambda v: v['icon_peak_wait']),
    ('icons bad', lambda v: v['invalid']),
    ('card errs', lambda v: v['sd_errors'] + v['short_reads']),
    ('preview shown/skipped', lambda v: f"{v['clip_shown']}/{v['skipped']}"),
    ('entry', lambda v: f"{v['entry']}:{v['entry_pairs']}"),
    ('heap', lambda v: v['heap_peak']),
    ('moved at entry', lambda v: f"{v['evac_bytes'] // 1024} KB in {v['evac_lines']} lines" if 'evac_bytes' in v else '-'),
    ('entry MB/s', lambda v: f"{v['evac_rate'] / 1e6:.1f}" if v.get('evac_rate') else '-'),
    ('picture copy lines first/max', lambda v: f"{v['copy_lines_first']}/{v['copy_lines_max']}" if 'copy_lines_max' in v else '-'),
    ('picture MB/s', lambda v: f"{v['copy_rate_slowest'] / 1e6:.1f}" if v.get('copy_rate_slowest') else '-'),
    ('flags 9 in>out', lambda v: f"{v['if9_entry'][2:]}>{v['if9_exit'][2:]}" if 'if9_exit' in v else '-'),
    ('flags 7', lambda v: v['if7_exit'][2:] if 'if7_exit' in v else '-'),
    ('sync pending', lambda v: ('yes' if int(v['if9_exit'], 16) & 0x10000 else 'no') if 'if9_exit' in v else '-'),
    ('unconfirmed records', lambda v: v.get('record_ack_timeouts', '-')),
]


def table(report):
    rows = [[name for name, _ in COLUMNS]] + [[str(get(v)) for _, get in COLUMNS] for v in report['visits']]
    widths = [max(len(row[i]) for row in rows) for i in range(len(COLUMNS))]
    lines = ['  '.join(cell.ljust(width) for cell, width in zip(row, widths)).rstrip() for row in rows]
    lines.append('')
    lines.append(f"{len(report['visits'])} visits. Damaged slots: {report['invalid_slots'] or 'none'}. "
                 f"Missing sequence numbers: {report['missing_sequences'] or 'none'}.")
    for jump in report['unrecorded_visits']:
        lines.append(f"Unrecorded: {jump['game']} visit {jump['sessions'][0]} is followed by visit {jump['sessions'][1]} "
                     f"(a save was in flight, or the console was switched off inside Home).")
    return '\n'.join(lines)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file', type=Path)
    parser.add_argument('--table', action='store_true', help='one plain line per visit instead of every field')
    args = parser.parse_args()
    report = decode(args.file.read_bytes())
    print(table(report) if args.table else json.dumps(report, indent=2))
    if report['invalid_slots'] or report['missing_sequences']:
        raise SystemExit(1)
