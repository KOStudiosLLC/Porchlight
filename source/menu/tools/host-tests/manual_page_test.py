#!/usr/bin/env python3
"""Exercise the real manual raster/cache; reject nearest sampling and crop fit."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import tempfile
import shutil
import importlib.util
from PIL import Image

ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'romsel_dsimenutheme/arm9/source'

def main():
    with tempfile.TemporaryDirectory(prefix='manual-page-') as tmp:
        tmp=Path(tmp)
        for name in ('native','nearest','zoomed-fit','inward-turn-crop','half-pixel-origin','bright-background','unfiltered-block','unfiltered-tile'):
            d=tmp/name;d.mkdir()
            for f in ('manualPageRaster.h','manualTiles.h','manualPacked.h','manualPack.h','manualLeaf.h','gameCoverView.h'):
                shutil.copy(SRC/f,d/f)
            if name=='nearest':
                p=d/'manualPageRaster.h';s=p.read_text();s=s.replace('out.weight[i] = cumulative - previous;', 'out.weight[i] = i == 0 ? 256 : 0;');p.write_text(s)
            if name=='zoomed-fit':
                p=d/'gameCoverView.h';s=p.read_text().replace('scale = fitScale(); x = width * 128;', 'scale = fitScale() + 8; x = width * 128;');p.write_text(s)
            if name=='inward-turn-crop':
                p=d/'manualPageRaster.h';s=p.read_text().replace('std::clamp(floor16(-left * v.scale), 0, 256)', 'std::clamp(floor16(-left * v.scale) + 1, 0, 256)');p.write_text(s)
            if name=='half-pixel-origin':
                p=d/'gameCoverView.h';s=p.read_text().replace('if (scale % 256) return p;', 'return p;');p.write_text(s)
            if name=='bright-background':
                p=d/'manualPageRaster.h';s=p.read_text();a='light < 32 ?';assert s.count(a)==1;p.write_text(s.replace(a,'light > 32 ?'))
            for which,a in (('unfiltered-block','seen(reinterpret_cast<uint16_t*>(full+offsets[readLevel]-32+levelReceived),count/2,filter);'),('unfiltered-tile','seen(slots[slot].pixels,TilePixels,filter);')):
                if name==which:
                    p=d/'manualTiles.h';s=p.read_text();assert s.count(a)==1;p.write_text(s.replace(a,''))
            exe=d/'check'
            subprocess.run(['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(d),str(ROOT/'tools/host-tests/manual_page_test.cpp'),'-o',str(exe)],check=True)
            r=subprocess.run([str(exe)],capture_output=True,text=True)
            if name=='native':
                assert r.returncode==0,r.stdout+r.stderr
                print(r.stdout,end='',flush=True)
            else:
                assert r.returncode!=0 and 'Assertion' in r.stderr,r.stdout+r.stderr
                print(f'PASS negative control {name}: rejected',flush=True)
    spec=importlib.util.spec_from_file_location('booklet',ROOT/'tools/manual-assets/build_case_interior.py')
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    # Four broad edge bands survive contain; a percentage crop loses them.
    for w,h in ((919,1024),(1024,683),(37,99)):
        im=Image.new('RGB',(w,h),'white')
        from PIL import ImageDraw
        draw=ImageDraw.Draw(im);edge=max(4,min(w,h)//20)
        draw.rectangle((0,0,w-1,edge-1),fill='red');draw.rectangle((0,h-edge,w-1,h-1),fill='blue')
        draw.rectangle((0,edge,edge-1,h-edge-1),fill='green');draw.rectangle((w-edge,edge,w-1,h-edge-1),fill='black')
        face=module.booklet_face(im)
        assert face.size==(128,128)
        colors={color for count,color in face.getcolors(128*128)}
        assert all(c in colors for c in ((255,0,0),(0,0,255),(0,128,0),(0,0,0)))
    assert 'front=front.crop' not in (ROOT/'tools/manual-assets/build_case_interior.py').read_text()
    print('PASS booklet cover: complete four edges retained, proportional contain, no title-specific crop')

if __name__=='__main__':main()
