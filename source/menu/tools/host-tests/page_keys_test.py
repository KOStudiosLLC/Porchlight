#!/usr/bin/env python3
"""What is pressed while the picture of Home's page stands (hgService.c, interface 2.9 section 6f), on the host.

Nothing is seen by the menu before its page is there; then every press comes, in its order and long enough for every reader; what leads
back to the game does so at once; keys that were held for the game stay nobody's; the lid is no key. ASan and UBSan.
Negative controls: copies of the file with one rule wrong each must fail the same test.
Needs a host C compiler only."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
FILE = ROOT / 'universal/home_guest/runtime/hgService.c'
STUBS = {'stubs.h': '''#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64; typedef uint64_t u64;
typedef volatile u8 vu8; typedef volatile u16 vu16; typedef volatile u32 vu32;
typedef struct { u16 px, py, rawx, rawy; } TouchData;
typedef struct { u8 personalData[0x70]; } HgFixedCopy;
extern HgFixedCopy __hg_fixed;
#ifdef __cplusplus
extern "C"
#endif
bool touchRead(TouchData *out);
#define KEY_MASK 0x3FF
#define KEY_X 0x400
#define KEY_Y 0x800
#define KEY_HINGE 0x1000
extern unsigned REG_IME;
extern void *hostKeys;
static inline void armDCacheInvalidate(const void *p, size_t n) { (void)p; (void)n; }
'''}
for name in ('calico/types.h', 'calico/arm/cache.h', 'calico/nds/keypad.h', 'calico/nds/touch.h', 'calico/system/irq.h'): STUBS[name] = '#include "stubs.h"\n'
MUTANTS = [
    ('the menu sees the pad while the picture stands', '(s_list == LIST_LET_OUT ? s_listed[s_listAt] & ~s_waitUp & KEYS_OF_THE_GAME : 0)', '(s_list == LIST_LET_OUT ? s_listed[s_listAt] & ~s_waitUp & KEYS_OF_THE_GAME : copy.held)'),
    ('a blank each', '#define LIST_BLANKS 3u', '#define LIST_BLANKS 1u'),
    ('a key of the game comes out of the list', 's_listed[s_listAt] & ~s_waitUp & KEYS_OF_THE_GAME', 's_listed[s_listAt] & KEYS_OF_THE_GAME'),
    ('it stays nobody\'s for ever', 's_waitUp &= s_listed[++s_listAt];', '++s_listAt;'),
    ('the list is not written on', 'hgaPageKeys(s_listed, now.held);', ''),
    ('the first word comes out too', 's_listAt = 1;', 's_listAt = 0;'),
    ('POWER once more is not heard', 'if (power && (down & HGA_KEY_POWER))', 'if (0)'),
    ('the keys that open Home close it while they are held', 'else if (s_listCombo && up &&', 'else if (s_listCombo &&'),
    ('A wherever the row is', 'const u32 first = pressed || s_tap ? 0 : down & KEYS_OF_THE_GAME;', 'const u32 first = down & HGA_KEY_A;'),
    ('START waits for the page', 'if (first == HGA_KEY_A || first == HGA_KEY_START)', 'if (first == HGA_KEY_A)'),
    ('B out of anything', '(down & HGA_KEY_B) && !s_tap && !(pressed & ~(row | HGA_KEY_B))', '(down & HGA_KEY_B) && !s_tap'),
    ('B from any page', ' && (hgBoot()->pageSum & HGA_PAGE_BACK)', ''),
    ('B behind down', 'const u32 row = HGA_KEY_RIGHT | HGA_KEY_LEFT;', 'const u32 row = HGA_KEY_RIGHT | HGA_KEY_LEFT | HGA_KEY_UP | HGA_KEY_DOWN;'),
    ('B of the game', 'wait &= raw;', 'wait = 0;'),
    ('the way back after the page is there', 'if (s_list != LIST_KEPT || !s_listed[0])', 'if (!s_listed[0])'),
    ('an impossible list is taken', 'if (s_listed[0] > HGA_PAGE_KEYS)', 'if (0)'),
    ('a view gets what was pressed before it', 'if (s_list) {\n\t\ts_list = LIST_NOT;', 'if (0) {\n\t\ts_list = LIST_NOT;'),
    ('a key that is down answers it', '\t\ts_list = LIST_NOT;\n\t\ts_waitUp = KEYS_OF_THE_GAME;', '\t\ts_list = LIST_NOT;\n\t\ts_waitUp = 0;'),
    ('every view takes the keys away', 'if (s_list) {\n\t\ts_list = LIST_NOT;', '{\n\t\ts_list = LIST_NOT;'),
    ('the game\'s pen is Home\'s', 's_penGame = true;\n\ts_pen = s_keys->pen;', 's_penGame = false;\n\ts_pen = s_keys->pen;'),
    ('a pen that nobody writes any more stays down', '__hg_vblank_count - s_penAt < 8', '1'),
    ('a pen of the list is the page\'s', '= s_pen;\n\t\ts_penGame = true;', '= s_pen;'),
    ('an early tap is lost', '!listHasKey())) s_tap = s_pen;', '!listHasKey())) s_tap = 0;'),
    ('a tap behind a key counts', '|| !listHasKey()))', '|| 1))'),
    ('A behind a tap goes to the game', 'pressed || s_tap ?', 'pressed ?'),
    ('an early tap answers a question', '\tpenForget();\n', ''),
    ('a dot off the screen', 'return dot < 0 ? 0 : dot > last ? last : dot;', 'return dot;'),
    ('an older loader\'s flag', 'boot->abiMinor >= 9u && (boot->flags & HGA_BOOT_PAGE)', '(boot->flags & HGA_BOOT_PAGE)'),
]
FLAGS = ['-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-variable', '-Wno-unused-but-set-variable', '-Wno-int-to-pointer-cast', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
         '-DHG_SAYS_ABI_MINOR=9', '-DHG_MENU_TWL_HEADER_MBK=0', '-DHOST_KEYS']
def includes(d): return ['-I', d, '-I', ROOT / 'universal/home_guest/include', '-I', ROOT / 'universal/home_guest/runtime']
def stand_ins(d):
    for name, text in STUBS.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True); (d / name).write_text(text)
def service():
    source, address = FILE.read_text(), '(const volatile HomeGuestKeys *)(uintptr_t)boot->keysAddress'
    assert source.count(address) == 1
    return source.replace(address, 'hostKeys')        # (a pointer has more than 32 bits here)
def run(d, text):
    (d / 'hgService.c').write_text(text)
    subprocess.run(['cc', '-std=gnu11', *FLAGS, *includes(d), '-o', d / 't', HERE / 'page_keys_test.c', d / 'hgService.c'], check=True)
    r = subprocess.run([d / 't'], capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr[:400]).strip()
def main():
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        stand_ins(t)
        source = service()
        code, said = run(t, source)
        if code: sys.exit('FAIL page_keys_test: ' + said)
        for name, old, new in MUTANTS:
            if source.count(old) != 1: sys.exit(f'FAIL page_keys_test: the control "{name}" finds its line {source.count(old)} times')
            code, said = run(t, source.replace(old, new))
            if not code: sys.exit(f'FAIL page_keys_test: nobody sees "{name}"')
    print(f'page keys: ok, {len(MUTANTS)} controls seen')
if __name__ == '__main__': main()
