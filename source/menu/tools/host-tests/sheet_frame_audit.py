#!/usr/bin/env python3
"""Every-frame sheet attachment audit on lossless melonDS PNGs.

Find the panel from its colored frame independently of its text. Compare all
reference ink pixels, translated by the observed panel displacement, with each
captured frame. Missing/late text, a wrong scroll, duplicated ink, and a half-frame redraw fail.
The real-font host guard separately checks distinct run masks for overlaps.
This fixture is Cinnamoroll; unsupported/no-visible-rim captures fail loudly.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw

def rgb(path):return np.array(Image.open(path).convert('RGB')).astype(np.int16)
def pink(a):return (a[:,:,0]>180)&(a[:,:,0]-a[:,:,1]>70)&(a[:,:,2]-a[:,:,1]>50)
def shift(a,y):
    out=np.zeros_like(a)
    if -192<y<192:
        lo=max(0,y);hi=min(192,192+y);out[lo:hi]=a[lo-y:hi-y]
    return out

def audit(folder,start,end,reference,negative=False,exclude=()):
    root=folder/'capture/frames/bottom';ref=rgb(root/f'{reference:06d}.png')
    border=pink(ref);border[:, :16]=False;border[:,240:]=False
    if border.sum()<1500:raise RuntimeError('reference is not a settled Cinnamoroll sheet')
    gray=(np.max(ref,axis=2)-np.min(ref,axis=2)<4)&(ref[:,:,0]<225)
    ink=np.zeros((192,256),dtype=bool);ink[16:178,16:240]=gray[16:178,16:240]
    content=np.zeros((192,256),dtype=bool);content[16:178,16:240]=True
    for left,top,right,bottom in exclude:
        ink[top:bottom,left:right]=False;content[top:bottom,left:right]=False
    if ink.sum()<25:raise RuntimeError('reference contains no measurable text')
    border_y,border_x=np.where(border)
    border_samples={}
    for offset in range(-191,192):
        valid=(border_y+offset>=0)&(border_y+offset<192)
        y=border_y[valid];x=border_x[valid]
        border_samples[offset]=(y+offset,x,ref[y,x])
    rows=[]
    for n in range(start,end):
        a=rgb(root/f'{n:06d}.png');p=pink(a);bands=np.where(p[:,16:240].sum(1)>=210)[0]
        candidates={0}
        for row in bands:
            for known in (8,9,10,11,12,13,178,179,180,181,182,183):candidates.add(int(row-known))
        best=None
        for offset in candidates:
            sample=border_samples.get(offset)
            if sample is None:continue
            yy,xx,expected_border=sample;count=len(yy)
            if count<180:continue
            hit=(np.max(np.abs(a[yy,xx]-expected_border),axis=1)<8).sum()/count
            # Full-width false positives must match the six-row panel rim.
            score=hit+min(count,2688)/2688*.03
            if hit>.985 and (best is None or score>best[0]):best=(score,offset)
        if best is None:
            rows.append({'frame':n,'panel':False});continue
        offset=best[1]
        want=shift(ink,offset);expected=shift(ref,offset)
        if negative and offset:
            # Deliberately late drawing: remove the moving ink while retaining
            # the correctly moving panel, then leave its text at the final y.
            a=a.copy();a[want]=255;a[ink]=ref[ink]
        bad=want & (np.max(np.abs(a-expected),axis=2)>8)
        actual_ink=(np.max(a,axis=2)-np.min(a,axis=2)<4)&(a[:,:,0]<225)
        extra=actual_ink & shift(content,offset) & (np.max(np.abs(a-expected),axis=2)>8)
        rows.append({'frame':n,'panel':True,'offset':offset,'ink_pixels':int(want.sum()),'bad_ink_pixels':int(bad.sum()),'unexpected_ink_pixels':int(extra.sum())})
    visible=[r for r in rows if r.get('ink_pixels',0)>0]
    if not visible:raise RuntimeError('no sheet with visible ink in requested frame window')
    failures=[r['frame'] for r in visible if r['bad_ink_pixels'] or r['unexpected_ink_pixels']]
    return {'frames':rows,'failures':failures,'negative':negative,'reference':reference,'start':start,'end':end,'excluded_art':list(exclude)}

def main():
    p=argparse.ArgumentParser();p.add_argument('run',type=Path);p.add_argument('--start',type=int,required=True);p.add_argument('--end',type=int,required=True);p.add_argument('--reference',type=int,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--negative',action='store_true');p.add_argument('--exclude',action='append',default=[],help='source-owned art rectangle left,top,right,bottom');a=p.parse_args()
    result=audit(a.run,a.start,a.end,a.reference,a.negative,[tuple(map(int,r.split(','))) for r in a.exclude]);a.out.write_text(json.dumps(result,indent=2)+'\n')
    print(('FAIL' if result['failures'] else 'PASS')+f": {a.end-a.start} frames; offending frames {result['failures']}")
    return 1 if result['failures'] else 0
if __name__=='__main__':raise SystemExit(main())
