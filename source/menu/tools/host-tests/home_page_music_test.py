#!/usr/bin/env python3
"""Check the pause page's existing music choices and the foreground/IRQ boundary."""
import desk_gate
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

m = Path(__file__).resolve().parents[2]
src = m / 'romsel_dsimenutheme/arm9/source/homeGuest'
check = r'''
#include "homePageMusic.h"
#include <cassert>
#include <cstring>
#include <unistd.h>
using namespace HomePage;

int main() {
    int expected[] = {1,2,1,1,0,2};
    for (int i=0; i<6; ++i) {
        assert(Music::choice(-1,i)==expected[i]);
        for (int j=0; j<3; ++j) assert(Music::choice(j,i)==j);
    }
    Music none;
    assert(none.open(0));
    none.fill();
    for (int i=0; i<20000; ++i) assert(!none.next());
    Music missing;
    assert(!missing.open(2));
    assert(!missing.next());
    Music broken;
    assert(!broken.open(1));
    broken.fill();
    assert(!broken.next());
    FILE *f = fopen("nitro:/guest/settings/settings.pcm","wb");
    assert(f);
    for (int i=0; i<8345; ++i) {
        const int16_t v=(i%2 ? -2 : 2)*(i+1);
        assert(fwrite(&v,2,1,f)==1);
    }
    assert(!fclose(f));
    Music music;
    assert(music.open(1));
    pageMusic = &music;
    for (int i=0; i<179000; ++i) {
        const int n=uint64_t(i)*16000/32728%8345;
        assert(pageMusic->next()==(n%2 ? -1 : 1)*(n+1));
        if (i%543==0) music.fill();
    }
    pageMusic = nullptr;
    // No foreground service. Once empty, IRQ output is silent and stays so.
    for (int i=0; i<10000; ++i) music.next();
    for (int i=0; i<500; ++i) assert(music.next()==0);
    music.fill();
    assert(music.next()!=0);
}
'''
with tempfile.TemporaryDirectory() as d:
    temp = Path(d)
    files = temp / 'nitro:/guest/settings'
    files.mkdir(parents=True)
    (files / 'settings.pcm').write_bytes(bytes(2))
    (temp / 'test.cpp').write_text(check)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O2','-DHOME_GUEST_HW',
                    '-I'+str(src),'-fsanitize=address,undefined',str(temp / 'test.cpp'),
                    '-o',str(temp / 'music')],check=True,timeout=90)
    subprocess.run([str(temp / 'music')],cwd=temp,check=True,timeout=30)
    print('24 choices, silence, 179000 reads with ring and file wrap, starvation and restart')
    subprocess.run([sys.executable,'-B',str(m / 'tools/home-guest/page_audio.py'),
                    str(m),str(temp)],check=True,timeout=180)
    for name in ('settings','settings3D'):
        data=(temp / (name+'.pcm')).read_bytes()
        assert 32000 <= len(data) <= 32000*240 and not len(data)%2
        peak = clipped = 0
        for v, in struct.iter_unpack('<h',data):
            peak=max(peak,abs(v))
            clipped+=int(v in (32767,-32768))
        assert peak>1000 and clipped*10000<len(data)//2, (name,peak,clipped)
        print(name,len(data)//2,'mono samples, peak',peak,'clipped',clipped)
