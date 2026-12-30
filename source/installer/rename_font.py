#!/usr/bin/env python3
"""Package the existing Default NFTR plus missing Kazakh letters for rename.

No system font or network dependency. Existing glyph tiles/metrics are kept
byte-for-byte; the small added alphabet follows the stock 16-pixel baseline.
build(the bytes of small.nftr) -> the bytes of rename.nftr. The same letters as tools/build-rename-font.py of the menu
"""
import struct

def build(data):
    u16=lambda p:struct.unpack_from('<H',data,p)[0]
    u32=lambda p:struct.unpack_from('<I',data,p)[0]
    cglp=0x10+data[0x14]
    width,height,size=data[cglp+8],data[cglp+9],u16(cglp+10)
    count=(u32(cglp+4)-16)//size
    tiles=[data[cglp+16+i*size:cglp+16+(i+1)*size] for i in range(count)]
    cwdh=u32(0x24)-8
    metrics=[data[cwdh+16+i*3:cwdh+19+i*3] for i in range(count)]
    glyphs={};loc=u32(0x28)
    while loc:
        first,last,kind,nxt=struct.unpack_from('<HHII',data,loc);p=loc+12
        if kind==0:pairs=[(c,u16(p)+c-first) for c in range(first,last+1)]
        elif kind==1:pairs=[(c,u16(p+2*(c-first))) for c in range(first,last+1)]
        else:pairs=[struct.unpack_from('<HH',data,p+2+4*i) for i in range(u16(p))]
        for c,i in pairs:
            if i<count:glyphs[c]=(tiles[i],metrics[i])
        loc=nxt
    # These are authored glyphs, not substitutions for other Cyrillic letters.
    drawings={
      'Қ':(3,['#...#.','#..#..','#.#...','##....','#.#...','#..#..','#...#.','.....#','.....#']),
      'қ':(6,['#..#.','#.#..','##...','#.#..','#..#.','....#','....#']),
      'Ғ':(3,['#####','#....','#....','####.','#....','#....','#....']),
      'ғ':(6,['####','#...','###.','#...','#...']),
      'Ң':(3,['#...#.','#...#.','#...#.','#####.','#...#.','#...#.','#...#.','.....#','.....#']),
      'ң':(6,['#..#.','#..#.','####.','#..#.','#..#.','....#','....#']),
      'Ә':(3,['.####.','.....#','.....#','######','#....#','#....#','.####.']),
      'ә':(6,['####.','....#','#####','#...#','.###.']),
      'Ө':(3,['.###.','#...#','#...#','#####','#...#','#...#','.###.']),
      'ө':(6,['.###.','#...#','#####','#...#','.###.']),
      'Ұ':(3,['#...#','#...#','.#.#.','..#..','#####','..#..','..#..']),
      'ұ':(6,['#...#','.#.#.','..#..','#####','..#..','..#..','..#..']),
      'Ү':(3,['#...#','#...#','.#.#.','..#..','..#..','..#..','..#..']),
      'ү':(6,['#...#','.#.#.','..#..','..#..','..#..','..#..','..#..']),
      'І':(3,['###','.#.','.#.','.#.','.#.','.#.','###']),
      'і':(4,['.#.','...','##.','.#.','.#.','.#.','###']),
      'Һ':(3,['#...','#...','#...','###.','#..#','#..#','#..#']),
      'һ':(4,['#...','#...','###.','#..#','#..#','#..#','#..#']),
    }
    for char,(top,rows) in drawings.items():
        if ord(char) in glyphs:continue
        tile=bytearray(size)
        for y,row in enumerate(rows,top):
            for x,v in enumerate(row):
                if v=='#':
                    n=y*width+x;tile[n//4]|=3<<((3-n%4)*2)
        glyphs[ord(char)]=(bytes(tile),bytes([0,len(rows[0]),len(rows[0])+1]))
    ordered=sorted(glyphs);count=len(ordered)
    def chunk(tag,payload):
        payload+=bytes((-len(payload))%4)
        return tag+struct.pack('<I',len(payload)+8)+payload
    cg=chunk(b'PLGC',data[cglp+8:cglp+16]+b''.join(glyphs[c][0] for c in ordered))
    cw=chunk(b'HDWC',struct.pack('<HHI',0,count-1,0)+b''.join(glyphs[c][1] for c in ordered))
    cm=chunk(b'PAMC',struct.pack('<HHIIH',ordered[0],ordered[-1],2,0,count)+b''.join(struct.pack('<HH',c,i) for i,c in enumerate(ordered)))
    header=bytearray(data[:cglp])
    struct.pack_into('<I',header,8,len(header)+len(cg)+len(cw)+len(cm))
    struct.pack_into('<H',header,14,4)
    struct.pack_into('<II',header,0x24,len(header)+len(cg)+8,len(header)+len(cg)+len(cw)+8)
    return bytes(header+cg+cw+cm)
