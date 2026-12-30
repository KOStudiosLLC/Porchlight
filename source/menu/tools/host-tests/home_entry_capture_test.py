#!/usr/bin/env python3
"""Exercise the actual early capture with host RAM replacing MMIO/VRAM."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'universal/home_guest/runtime/hgStartup.c').read_text()
start = source.index('__attribute__((noinline)) static u16 *hgEntryCapture(')
end = source.index('\n#endif', start)
# Addresses are native-sized on the host. The capture register is the only
# fixed hardware address in this function; no capture or copy logic changes.
function = source[start:end].replace('(const vu32 *)0x04000064', '&captureControl')
tmp = tempfile.TemporaryDirectory()   # HOME_CAPTURE_TEST_OUT keeps the files
out = Path(os.environ.get('HOME_CAPTURE_TEST_OUT') or tmp.name)
out.mkdir(parents=True, exist_ok=True)
harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint16_t u16; typedef uintptr_t u32; typedef volatile uintptr_t vu32;
enum { HGA_FRAME_BYTES=256*192*2, HG_HEAP_BUDGET_BYTES=0x180000 };
static _Alignas(32) unsigned char __hg_lent_end[HGA_FRAME_BYTES+32];
static _Alignas(32) u16 capture[256*192], expected[256*192], published[256*192];
static vu32 captureControl=0;
#define REG_VCOUNT 192u
#define HGA_VRAM_LCDC(bank) ((uintptr_t)capture)
typedef unsigned (*HomeGuestPresent)(const u16*);
typedef struct { u32 start,end; } Range;
typedef struct {
    u32 abiMinor,firstFrameShown,gameFrame,gameFrameBank,present;
    Range lent[1];
} HomeGuestBoot;
static unsigned calls;
static unsigned show(const u16 *p){++calls;memcpy(published,p,HGA_FRAME_BYTES);return calls;}
'''
tests = r'''
int main(void){
    HomeGuestBoot b={2,0,(uintptr_t)capture,3,(uintptr_t)show,
        {{(uintptr_t)__hg_lent_end,(uintptr_t)__hg_lent_end+HGA_FRAME_BYTES}}};
    for(unsigned repeat=0;repeat<2;++repeat){
        for(unsigned i=0;i<256*192;++i)expected[i]=(u16)(i*17+repeat*29);
        memcpy(capture,expected,HGA_FRAME_BYTES);
        u16 *kept=hgEntryCapture(&b);
        assert(kept==(void*)__hg_lent_end && !memcmp(kept,expected,HGA_FRAME_BYTES));
        assert(!memcmp(published,expected,HGA_FRAME_BYTES));
        memset(capture,0,HGA_FRAME_BYTES); // present2 may reuse capture bank D
        assert(!memcmp(kept,expected,HGA_FRAME_BYTES));
    }
    const unsigned before=calls;
    --b.lent[0].end;assert(!hgEntryCapture(&b));++b.lent[0].end;
    ++b.gameFrame;assert(!hgEntryCapture(&b));--b.gameFrame;
    b.gameFrameBank=4;assert(!hgEntryCapture(&b));b.gameFrameBank=3;
    b.firstFrameShown=1;assert(!hgEntryCapture(&b));b.firstFrameShown=0;
    b.gameFrame=0;assert(!hgEntryCapture(&b));
    assert(calls==before);
    puts("PASS: actual early capture retains and presents every exact pixel across bank reuse; absent/invalid/bounded-out capture publishes nothing");
}
'''
def run(tag,body,caught=False):
    cpp=out/(tag+'.c');exe=out/tag
    cpp.write_text(harness+'\n'+body+'\n'+tests)
    subprocess.run(['clang','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all',str(cpp),'-o',str(exe)],check=True)
    done=subprocess.run([str(exe)],capture_output=caught,text=True)
    if caught:
        assert done.returncode and 'Assertion failed' in done.stderr,tag+' was not caught';print('PASS: caught:',tag)
    else:assert done.returncode==0,tag
run('capture',function)
for tag,old,new in [('last-row-lost','y < 192; y++','y < 191; y++'),('any-bank','b->gameFrameBank > 3 ||','b->gameFrameBank > 4 ||'),
                    ('over-the-lent-end','HGA_FRAME_BYTES > b->lent[0].end - base','HGA_FRAME_BYTES > b->lent[0].end - base + 1')]:
    assert function.count(old)==1,(tag,function.count(old))
    run(tag,function.replace(old,new),True)
