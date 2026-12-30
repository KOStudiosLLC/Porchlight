#!/usr/bin/env python3
"""Reopening Home keeps the loan and the real report and drops the old opening."""
import desk_gate
from pathlib import Path
import subprocess, tempfile
root = Path(__file__).resolve().parents[2]
base = root/'universal/home_guest'
src = r"""
#include "homeGuestReopen.h"
#include "homeGuestInput.h"
#include <assert.h>
#include <stdio.h>
int main() {
    HomeGuestBoot in, out, saved;
    memset(&in,0x5a,sizeof in);
    in.bytes=sizeof in; in.abiMinor=9;
    const unsigned stale = HGA_BOOT_PHOTO|HGA_BOOT_KEPT|HGA_BOOT_PAGE|HGA_BOOT_PREPARE|HGA_BOOT_STANDS|HGA_BOOT_WHITE;
    in.flags=HGA_BOOT_HARDWARE|HGA_BOOT_STAYS|HGA_BOOT_GROWS|HGA_BOOT_SCROLL|HGA_BOOT_LID_SLEEP|HGA_BOOT_MUSIC;
    const unsigned keep=in.flags;
    for (unsigned i=0;i<64;i++) {
        in.flags=keep;
        unsigned take=i;
        for(unsigned bit=1;bit;bit<<=1) if(stale&bit){if(take&1)in.flags|=bit;take>>=1;}
        saved=in;
        assert(hgReopenCopy(&out,&in));
        assert(!memcmp(&in,&saved,sizeof saved));
        assert(out.flags==keep && !out.photoShrink && !out.pageSum && !out.gameFrame);
        assert(!out.warmBytes && !out.warmAddress && !out.firstFrameShown);
        for (unsigned k=0;k<32;k++)assert(!out.pageKeys[k]);
        assert(out.pageKeep==in.pageKeep && out.lend==in.lend && out.sdMailbox==in.sdMailbox);
        assert(out.lentCount==in.lentCount && !memcmp(out.lent,in.lent,sizeof in.lent));
        assert(!memcmp(out.write,in.write,sizeof in.write) && !memcmp(out.gameScroll,in.gameScroll,sizeof in.gameScroll));
        assert(out.session==in.session && out.gameInfo==in.gameInfo && out.reserved[4]==in.reserved[4]);
    }
    in.flags |= HGA_BOOT_OPENED; assert(!hgReopenCopy(&out,&in));
    in.flags=keep; in.bytes--; assert(!hgReopenCopy(&out,&in));
    in.bytes++; in.abiMinor=8; assert(!hgReopenCopy(&out,&in));
    in.abiMinor=9; in.flags=0; assert(!hgReopenCopy(&out,&in));
    assert(hgReopenPeak(20,1)==20 && hgReopenPeak(8,33)==33);
    HomeGuestKeys keys={0}; HomeGuestInput old={0};
    keys.powerTaps=old.powerTaps=77; assert(!hgaHomeResume(&old,&keys));
    keys.powerTaps++; assert(hgaHomeResume(&old,&keys)); assert(!hgaHomeResume(&old,&keys));
    puts("PASS 64 opening flag combinations, four refusals, high water and a POWER tap across the restart");
}
"""
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder)
    (path/'test.c').write_text(src)
    subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I'+str(base/'include'),str(path/'test.c'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True)
runtime=(base/'runtime/hgStartup.c').read_text()
assert 's_hg.boot == &s_reopen.boot' in runtime
assert runtime.count('hgReopenPeak(s_previousTop, hgHeapWrittenTop())')==3
assert runtime.count('(uintptr_t)hgLoaderBoot() + 0xa00')==2
assert 's_seq = sd->rep.seq;' in (base/'runtime/hgSd.c').read_text()
asm=(base/'runtime/hgEntry.s').read_text().split('FUNC_START32 __hg_reopen',1)[1].split('FUNC_END',1)[0]
assert all(token in asm for token in ('__hg_sp_usr','__hg_sp_svc','__hg_sp_irq','__hg_start'))
assert all(token not in asm for token in ('__hg_keep','__hg_entry','push','str '))
