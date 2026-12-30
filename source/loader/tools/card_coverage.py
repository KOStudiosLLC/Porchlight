from pathlib import Path
import json,sys,numpy as np
from PIL import Image
root=Path(sys.argv[1])
Y,X=np.mgrid[:192,:256];rows=[];worst=None
for line in (root/'poses.txt').read_text().splitlines():
 v=list(map(int,line.split()));rev,frame,scale,dx,dy,angle=v[:6];poses=np.array(v[6:]).reshape(12,6)
 count=np.zeros((192,256),dtype=np.uint8);sxall=np.full((192,256),-1);syall=sxall.copy();conflict=np.zeros((192,256),bool)
 for n,(px,py,pa,pb,pc,pd) in enumerate(poses):
  lx=X-px;ly=Y-py;u=(lx-32)*pa+(ly-32)*pb+32*256;w=(lx-32)*pc+(ly-32)*pd+32*256
  hit=(lx>=0)&(lx<64)&(ly>=0)&(ly<64)&(u>=0)&(u<64*256)&(w>=0)&(w<64*256)
  sx=(u>>8)+(n%4)*64;sy=(w>>8)+(n//4)*64
  conflict|=hit&(count>0)&((sxall!=sx)|(syall!=sy));new=hit&(count==0);sxall[new]=sx[new];syall[new]=sy[new];count+=hit
 pa,pb,pc,pd=poses[0,2:];cx=128+dx/65536;cy=96+dy/65536
 u=(X-cx)*pa+(Y-cy)*pb+128*256;w=(X-cx)*pc+(Y-cy)*pd+96*256
 interior=(u>=4*256)&(u<252*256)&(w>=4*256)&(w<188*256)
 holes=interior&(count==0);over=(count>1)&interior
 row={'reverse_at':rev,'frame':frame,'scale':scale/65536,'angle':angle/65536,'interior_holes':int(holes.sum()),'overlap_pixels':int(over.sum()),'conflicting_overlap_pixels':int((conflict&interior).sum())};rows.append(row)
 if rev==0 and (worst is None or row['interior_holes']>worst[0]['interior_holes']):
  a=np.full((192,256,3),230,np.uint8);hit=count>0;checker=((sxall//2+syall//2)%2)*200+30;a[hit]=checker[hit,None];a[holes]=[255,0,255];a[over]=[255,170,0];worst=(row,a)
(root/'coverage.json').write_text(json.dumps({'source':'AL cmTile/cardAdvance geometry; raster equations GPU2D_Soft.cpp1749-1828; solid opaque source, outside4px excluded','rows':rows},indent=2)+'\n')
Image.fromarray(worst[1]).resize((1024,768),Image.Resampling.NEAREST).save(root/'worst-shrink-coverage.png')
print('poses',len(rows),'hole poses',sum(x['interior_holes']>0 for x in rows),'worst shrink',worst[0]);print('max holes',max(x['interior_holes'] for x in rows),'max overlaps',max(x['overlap_pixels'] for x in rows),'max conflicts',max(x['conflicting_overlap_pixels'] for x in rows))
