"""helper_fits.py <menu tree> <load.bin>: does this boot helper have room for every word that the menu writes into its head? The menu's launch code (nds_loader_arm9.c) puts them there by
number; a helper made for an older menu would get them over its first instructions, without a word. Ends with an error when they are not a pair."""
import re, struct, sys; from pathlib import Path
def needs(menu):
    code = (Path(menu) / 'universal/source/nds_loader/nds_loader_arm9.c').read_text()
    offsets = dict(re.findall(r'^#define (\w+_OFFSET)\s+(\d+)', code, re.M))
    # The last word is optional only while the menu checks the actual helper header before its sole write.
    uses = [line.strip() for line in code.splitlines() if 'LOADER_NEXT_OFFSET' in line and not line.startswith('#define ')]
    guarded = 'if (scene && jump >> 24 == 0xEA && 8 + (jump & 0xFFFFFF) * 4 > LOADER_NEXT_OFFSET) writeAddr ((data_t*) LCDC_BANK_C, LOADER_NEXT_OFFSET, memoryLeft ? 2 : 1);'
    last = max(map(int, offsets.values())) + 4
    if uses == [guarded] and offsets.get('LOADER_NEXT_OFFSET') == '68':
        del offsets['LOADER_NEXT_OFFSET']
    return {max(map(int, offsets.values())) + 4, last}
def head(d):
    w, = struct.unpack_from('<I', d)
    if w >> 24 != 0xEA: sys.exit('helper: does not begin with a jump over its head')
    return 8 + 4 * (w & 0xFFFFFF)
if __name__ == '__main__':
    n, h = needs(sys.argv[1]), head(Path(sys.argv[2]).read_bytes())
    if h not in n: sys.exit(f'helper: menu accepts {sorted(n)} bytes, this helper has {h}: not a pair')
    print(f'helper: a pair, {h} bytes')
