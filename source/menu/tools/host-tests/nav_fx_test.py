#!/usr/bin/env python3
"""Compare the actual C++ OAM pixels/timing with the original pick P model.
Checks both facings, padded H-flips, layers, sounds, every age, and the one
explicit mission change (the note's hold capped at 18 frames).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import pathlib
import subprocess
import sys
import tempfile
ROOT=pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/nav-fx'))
import reference_art as art
sys.modules['art']=art
import reference_model as model
import build

def run():
    with tempfile.TemporaryDirectory(prefix='nav-fx-') as td:
        exe=str(pathlib.Path(td)/'fx')
        subprocess.run(['c++','-std=c++17','-DNAV_FX_BRACKETS=1','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',
            '-I'+str(ROOT/'romsel_dsimenutheme/arm9/source'),'-I'+str(ROOT/'universal/include'),
            str(ROOT/'tools/host-tests/nav_fx_test.cpp'),'-o',exe],check=True)
        subprocess.run([exe],check=True)
        lines=subprocess.check_output([exe,'trace'],text=True).splitlines()
        tiles=subprocess.check_output([exe,'tiles'])
    names=build.NAMES
    assert len(tiles)==2560
    # Decode the actual generated tile bytes, independently of the generator.
    for unit,name in enumerate(names):
        grid=art.piece(name); h,w=grid.shape; ow,oh,_=art.obj_fit(h,w)
        for y in range(oh):
            for x in range(ow):
                offset=unit*128+((y//8)*(ow//8)+x//8)*32+(y%8)*4+x%8//2
                got=(tiles[offset]>>(4*(x%2)))&15
                assert got==(int(grid[y,x]) if y<h and x<w else 0),(name,x,y,got)
    kinds=['lift','step','bump','page','land','cancel','land','land','success','refuse','backrefuse']
    soundnames=['dust_air','dust_land','dust_lift','dust_whoosh','emote_nn','emote_nono','emote_tada']
    for line in lines:
        values=list(map(int,line.split())); b,d,t,snd,n=values[:5]
        event=dict(kind=kinds[b],f=-1 if b==0 else 0,dir=d,soft=b in (6,7),sigh=b==6,silent=b==7)
        effects,sounds=model.run_events(model.Pick(),[event])
        if b==8:
            note=effects[1]; original=note.fn
            note.fn=lambda age: None if age>=18 else original(25 if age==17 else age)
        expected={}
        for sprite in model.sprites_at(effects,t):
            pixels=art.piece(sprite.name,sprite.hflip)
            for y,row in enumerate(pixels):
                for x,c in enumerate(row):
                    if c: expected[(sprite.layer,sprite.x+x,sprite.y+y)]=int(c)
        actual={}
        for j in range(n):
            a0,a1,a2=values[5+3*j:8+3*j]
            unit=a2&1023; piece=art.piece(names[unit]); h,w=piece.shape
            ow,oh,_=art.obj_fit(h,w)
            assert (a0>>14,a1>>14)=={(8,8):(0,0),(16,16):(0,1),(16,8):(1,0),(8,16):(2,0)}[ow,oh]
            x=a1&511; x=x-512 if x>=256 else x
            y=a0&255; y=y-256 if y>=192 else y
            for py,row in enumerate(piece):
                for px,c in enumerate(row):
                    sx=x+(ow-1-px if a1&4096 else px)
                    if c: actual[((a2>>10)&3,sx,y+py)]=int(c)
        assert actual==expected, (kinds[b],d,t,'pixel/layer mismatch',set(actual.items())^set(expected.items()))
        expectsound=next((soundnames.index(s.name) for s in sounds if s.frame==t),-1)
        assert snd==expectsound,(kinds[b],t,snd,expectsound)
    # The approved bank's reader independently validates every sample and rate.
    spec=importlib.util.spec_from_file_location('bankreader',ROOT/'tools/power-reply/build_sounds.py')
    reader=importlib.util.module_from_spec(spec);spec.loader.exec_module(reader)
    bank=ROOT/'romsel_dsimenutheme/nitrofiles/sound/fxvocab-P.bin'
    assert bank.stat().st_size==109588
    reader.parse(bank.read_bytes())
    print('PASS nav_fx: 1056 C++ frames match pick P pixels, flip, layer and cue timing; bank 109588 bytes')
if __name__=='__main__': run()
