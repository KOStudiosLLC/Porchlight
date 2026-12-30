#!/usr/bin/env python3
"""The guest's real directory reader, links and streaming LZW decoder."""
import desk_gate
import os
import re
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = root/'romsel_dsimenutheme/arm9/source/homeGuest'
compiler = os.environ.get('CXX', 'c++')
test = r'''
#include "homeManualBook.h"
using namespace HomeManual;
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    for (int i=2; i<argc; ++i) {
        Book b;
        if (!b.open(argv[1], argv[i])) return 3;
        Picture img, window;
        Decoder scroll;
        if (window.window(256) || window.window(513) || !window.window(512)) return 8;
        Info meta;
        Decoder d;
        if (!d.read(b,b.bar,img,true)) return 4;
        if (strcmp(b.pages[0].name,"index")) return 5;
        for (unsigned j=0; j<b.count; ++j) {
            if (!b.info(j,meta) || !d.read(b,b.pages[j].image,img)) {
                fprintf(stderr,"Bad page %s/%s\n",argv[i],b.pages[j].name);
                return 6;
            }
            for (unsigned k=0; k<meta.count; ++k) {
                auto &l=meta.links[k];
                if (l.page<0 || meta.target(l.x,l.y)<0) return 7;
            }
            if (!scroll.read(b,b.pages[j].image,window) || window.height!=img.height ||
                scroll.show(window,window.height,1) || scroll.show(window,0,513)) return 9;
            const unsigned end=img.height-366;
            auto compare=[&](unsigned pos) {
                if (!scroll.show(window,pos,366)) return false;
                for (unsigned y=pos; y<pos+366; ++y)
                    if (memcmp(img.row(y),window.row(y),256)) return false;
                return true;
            };
            for (unsigned y=0;y<end;y+=37) if (!compare(y)) return 10;
            if (!compare(end) || !compare(0) || !compare(end)) return 11;
            for (int y=int(end);y>=0;y-=39) if (!compare(y)) return 12;
            for (unsigned i=8;i<Picture::MaxRows/Picture::Rows;++i) if (window.part[i]) return 13;
            unsigned a=1, z=0;
            for (unsigned y=0; y<img.height; ++y) for (unsigned x=0; x<256; ++x) {
                a=(a+img.row(y)[x])%65521u;
                z=(z+a)%65521u;
            }
            printf("%s/%s.gif %u %u %u\n",argv[i],b.pages[j].name,img.height,(z<<16)|a,meta.count);
        }
    }
}
'''

def fixture():
    from PIL import Image
    import io
    def image(h):
        f = io.BytesIO()
        im = Image.frombytes('P', (256,h), bytes((x*13+x//257) % 255 for x in range(256*h)))
        im.putpalette(bytes(range(256))*3)
        im.save(f, format='GIF', optimize=False, interlace=False)
        return f.getvalue()
    buf = bytearray(1024)
    strings = [
        (0, b'\x88graphics\x01\xf0\x85pages\x02\xf0\0'),
        (0, b'\x0atopbar.gif\0'),
        (1, b'\x82en\x03\xf0\0'),
        (1, b'\x07abc.gif\x07abc.ini\x09index.gif\x09index.ini\0')]
    assets = [image(16), image(366), b'[INFO]\nTITLE = Page',
              image(4096),b'[INFO]\nTITLE = Home\n[LINK0]\nDEST = abc\nX=2\nY=4\nW=5\nH=5\n']
    start = 512 + len(strings)*8
    for i,(first,s) in enumerate(strings):
        struct.pack_into('<IHH',buf,512+i*8,start-512,first,4 if not i else 0xf000)
        buf[start:start+len(s)] = s
        start += len(s)
    struct.pack_into('<IIII',buf,0x40,512,start-512,768,len(assets)*8)
    for i,v in enumerate(assets):
        struct.pack_into('<II',buf,768+i*8,len(buf),len(buf)+len(v))
        buf.extend(v)
    return buf

def oracle(raw):
    from PIL import Image
    import io
    fnt,_,fat,_=struct.unpack_from('<4I',raw,0x40)
    def walk(i=0,prefix=''):
        off,idx,_=struct.unpack_from('<IHH',raw,fnt+8*(i&4095))
        a=fnt+off
        while raw[a]:
            k=raw[a]
            a+=1
            name=prefix+raw[a:a+(k&127)].decode()
            a+=k&127
            if k&128:
                yield from walk(struct.unpack_from('<H',raw,a)[0],name+'/')
                a+=2
            else:
                x,y=struct.unpack_from('<II',raw,fat+8*idx)
                idx+=1
                yield name,raw[x:y]
    files=dict(walk())
    expected={}
    for name,data in files.items():
        if name.startswith('pages/') and name.endswith('.gif'):
            im=Image.open(io.BytesIO(data))
            links=re.findall(rb'^DEST[ \t]*=(.*)$',files[name[:-3]+'ini'],re.M)
            expected[name[6:]]=(im.height,zlib.adler32(im.tobytes()),sum(bool(dest.strip()) for dest in links))
    return expected

with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    cpp=tmp/'book.cpp'
    cpp.write_text(test)
    exe=tmp/'book'
    subprocess.run([compiler,'-std=c++17','-O2','-Wall','-Wextra','-Werror','-I',str(source),str(cpp),'-o',str(exe)],check=True)
    def check(path):
        expected=oracle(path.read_bytes())
        languages=sorted({k.split('/')[0] for k in expected})
        out=subprocess.check_output([str(exe),str(path),*languages],text=True,timeout=60)
        seen={a:tuple(map(int,v)) for a,*v in (line.split() for line in out.splitlines())}
        assert expected and expected==seen, (list((expected.items()-seen.items()))[:6],list((seen.items()-expected.items()))[:6])
        print(len(expected),'pages in',len(languages),'languages match the independent decode and link counts')
    blob=fixture()
    path=tmp/'manual.srldr'
    path.write_bytes(blob)
    check(path)
    broken=[blob[:64],blob[:-80]]
    for off,word in [(0x40,0xffffffff),(0x44,1),(768+8,0xffffffff),(768+4,0xffffffff)]:
        copy=bytearray(blob)
        struct.pack_into('<I',copy,off,word)
        broken.append(copy)
    for copy in broken:
        path.write_bytes(copy)
        assert subprocess.run([str(exe),str(path),'en'],timeout=3).returncode in (3,4,5,6,7)
    print('Truncated and out-of-range cases rejected:',len(broken))
    if os.environ.get('HOME_MANUAL_NDS'):
        check(Path(os.environ['HOME_MANUAL_NDS']))
