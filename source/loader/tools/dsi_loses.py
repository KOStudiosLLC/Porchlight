"""What a both-systems game has in DSi mode that it does not have in DS mode: read from a run's last snapshot.
From build/claude:  python3 -B src/tools/dsi_loses.py runs/<run>/<case>/control [more ...]   (or .../trial)
Reads states/last/state.mst with its own layout file (schema.tsv.gz): nothing is run, nothing is written.
Prints one line per snapshot:
  clock9   the ARM9 clock register: bit 0 = processor at 134 MHz (DS mode: 67), bit 2 = camera interface clock on,
           bit 8 = camera's own clock on, bit 1 = sound/picture co-processor clock on
  ext9     bits 14-15 = main memory size (0/1 = 4 MB, 2/3 = 16 MB), bit 17 camera reachable, bit 18 co-processor
  cam      camera module registers (module control, control) and each camera's standby register
  mem      bytes not zero above the first 4 MB of main memory, in MB (the game's DSi part and its larger heap live there)
  refs     how many times the snapshot's main memory holds the address of: the camera registers (0x04004200..),
           the co-processor (0x04004300..), the SD/NAND controller (0x04004800..), the clock register (0x04004004)
  header   the game code in the header copy at 0x02FFFE00 (DSi mode) or 0x027FFE00 (DS mode)
"""
import gzip
import struct
import sys
from pathlib import Path


def layout(d):
    rows = []
    with gzip.open(d / 'schema.tsv.gz', 'rt') as f:
        next(f)
        for l in f:
            o, n, name, line = l.rstrip('\n').split('\t')
            rows.append((int(o), int(n), name, int(line)))
    return rows


def read(d):
    d = Path(d)
    if (d / 'states' / 'last').is_dir():
        d = d / 'states' / 'last'
    rows = layout(d)
    blob = (d / 'state.mst').read_bytes()
    out = {}
    ram = next(r for r in rows if r[1] in (4 << 20, 16 << 20) and r[2] == 'NDS.cpp')
    mem = blob[ram[0]:ram[0] + ram[1]]
    out['ram_mb'] = ram[1] >> 20
    # DSi.cpp: three 256 KiB shared-memory blocks, then BIOS(2) Clock9(2) Clock7(2) EXT(8) MC(4) RST(2)
    dsi = [r for r in rows if r[2] == 'DSi.cpp']
    i = max(k for k, r in enumerate(dsi) if r[1] == 262144)
    f = dsi[i + 1:i + 7]
    if [r[1] for r in f] != [2, 2, 2, 8, 4, 2]:
        raise ValueError('DSi.cpp layout %s' % [r[1] for r in f])
    out['bios'], out['clock9'], out['clock7'] = (struct.unpack_from('<H', blob, r[0])[0] for r in f[:3])
    out['ext9'], out['ext7'] = struct.unpack_from('<II', blob, f[3][0])
    cam = [r for r in rows if r[2] == 'DSi_Camera.cpp']
    # module: ModuleCnt(2) Cnt(2) then 4,4,4,512 ; each camera: 4,4,2 then PLLDiv PLLPDiv PLLCnt ClocksCnt StandbyCnt MiscCnt
    sizes = [r[1] for r in cam]
    for k in range(len(cam) - 5):
        if sizes[k:k + 6] == [2, 2, 4, 4, 4, 512]:
            out['cam_module'], out['cam_cnt'] = (struct.unpack_from('<H', blob, cam[k + j][0])[0] for j in (0, 1))
    stand = []
    for k in range(len(cam) - 10):
        if sizes[k:k + 11] == [4, 4, 2, 2, 2, 2, 2, 2, 2, 2, 32768]:
            stand.append(struct.unpack_from('<H', blob, cam[k + 7][0])[0])
    out['cam_standby'] = stand
    if len(mem) == 16 << 20:
        hi = mem[4 << 20:]
        out['high_nonzero_mb'] = round((len(hi) - hi.count(0)) / (1 << 20), 2)
        out['header_dsi'] = mem[0xFFFE0C:0xFFFE10].decode('latin1')
    out['header_ds'] = mem[0x7FFE0C:0x7FFE10].decode('latin1')

    def refs(lo, hi):
        n = 0
        for a in range(lo, hi, 2):
            n += mem.count(struct.pack('<I', a))
        return n
    out['ref_camera'] = refs(0x04004200, 0x04004220)
    out['ref_coproc'] = refs(0x04004300, 0x04004320)
    out['ref_sd'] = refs(0x04004800, 0x04004820)
    out['ref_clock'] = mem.count(struct.pack('<I', 0x04004004))
    return out


def line(d):
    o = read(d)
    c = o['clock9']
    size = (o['ext9'] >> 14) & 3
    return ('%s | clock9 %04x (%s MHz%s%s%s) | ext9 %08x (memory %s MB, camera %s) | cam module %04x cnt %04x standby %s | '
            'mem above 4 MB %s MB | refs camera %d coproc %d sd %d clock %d | header ds %r dsi %r') % (
        d, c, 134 if c & 1 else 67, ', camera interface clock' if c & 4 else '', ', camera clock' if c & 0x100 else '',
        ', co-processor clock' if c & 2 else '', o['ext9'], 16 if size >= 2 else 4, 'reachable' if o['ext9'] & (1 << 17) else 'closed',
        o.get('cam_module', -1), o.get('cam_cnt', -1), ['%04x' % s for s in o['cam_standby']],
        o.get('high_nonzero_mb'), o['ref_camera'], o['ref_coproc'], o['ref_sd'], o['ref_clock'],
        o['header_ds'], o.get('header_dsi'))


if __name__ == '__main__':
    for a in sys.argv[1:]:
        try:
            print(line(a), flush=True)
        except Exception as e:
            print(a, '| not read:', repr(e), flush=True)
