#!/usr/bin/env python3
"""Pack cached, authentic booklet pages and cartridge images. No network or OCR.

The first Nintendo spread is outside back/front; all remaining spreads are
already sequential left/right reading pairs. Retain every page and language.
"""
from pathlib import Path
import subprocess, json, struct, hashlib, argparse
from PIL import Image, ImageOps
import numpy as np

def rgb(image):
 a=np.asarray(image.convert('RGB'),dtype=np.uint16)
 return (0x8000|(a[:,:,0]>>3)|((a[:,:,1]>>3)<<5)|((a[:,:,2]>>3)<<10)).astype('<u2').tobytes()
def write(path,data):
 path.parent.mkdir(parents=True,exist_ok=True)
 tmp=path.with_suffix('.tmp');tmp.write_bytes(data);tmp.replace(path)
def booklet_face(image):
 # The reader and the held booklet must show the same complete page. Never
 # trim by title-specific percentages or stretch a rectangular scan square.
 face=ImageOps.contain(image.convert('RGB'),(128,128),Image.Resampling.LANCZOS)
 canvas=Image.new('RGB',(128,128),'white')
 canvas.paste(face,((128-face.width)//2,(128-face.height)//2))
 return canvas
def cut_sheets(source):
 """Every sheet of a booklet cut to its two pages along the printer's marks, out of the PDF at twice the size it is kept in. None: not every sheet has them."""
 import tempfile
 from printer_marks import sheets,DPI
 with tempfile.TemporaryDirectory() as t:
  subprocess.run(['pdftoppm','-r',str(DPI),'-gray',str(source),t+'/g'],check=True,stderr=subprocess.PIPE)
  pics=[]
  for p in sorted(Path(t).glob('g-*')):
   with Image.open(p) as im:pics.append(im.copy())
  pages,size=sheets(pics)
  if not size or any(m is None for m in pages):return None
  fine=round(2048*DPI/size[1]);k=fine/DPI;out=[]
  for n,(l,top,r,b) in enumerate(pages,1):
   x,y,w,h=round(l*k),round(top*k),round((r-l)*k),round((b-top)*k)
   subprocess.run(['pdftoppm','-r',str(fine),'-f',str(n),'-l',str(n),'-x',str(x),'-y',str(y),'-W',str(w),'-H',str(h),'-png','-singlefile',str(source),t+'/c'],check=True,stderr=subprocess.PIPE)
   with Image.open(t+'/c.png') as im:out.append(im.convert('RGB'))
  return out
def build(base,tid):
 source=base/'manual-source'/f'{tid}.pdf'
 source_info=json.loads((base/'manual-source'/f'{tid}.json').read_text())
 single_covers=source_info.get('page_layout')=='single-covers-inner-spreads'
 cut=None if single_covers else cut_sheets(source)
 render=base/'manual-render'/tid;render.mkdir(parents=True,exist_ok=True)
 if cut:
  for n,im in enumerate(cut,1):im.save(render/f'spread-{n:02d}.png')
 elif not (render/'complete.json').exists():
  subprocess.run(['pdftoppm','-cropbox','-scale-to','2048','-png',str(source),str(render/'spread')],check=True,stderr=subprocess.PIPE)
  write(render/'complete.json',json.dumps({'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest()}).encode())
 spreads=sorted(render.glob('spread-*.png'))
 if not spreads:raise RuntimeError('No manual pages rendered')
 faces=[]
 for number,path in enumerate(spreads):
  im=Image.open(path).convert('RGB');w,h=im.size
  if single_covers and number in (0,len(spreads)-1):
   faces.append((im,number+1,'whole'))
   continue
  # Cut along its marks a sheet's fold is its middle. Without marks the PDF's own rectangle is all there is.
  left,right=im.crop((0,0,w//2,h)),im.crop((w//2,0,w,h))
  if number==0 and not single_covers:back=left;faces.append((right,number+1,'right'))
  else:faces.extend([(left,number+1,'left'),(right,number+1,'right')])
 if not single_covers:faces.append((back,1,'left'))
 out=base/'stage-manuals'/tid; records=[]
 for n,(face,spread,side) in enumerate(faces):
  face.thumbnail((1024,1024),Image.Resampling.LANCZOS)
  w,h=face.size
  levels=[];offsets=[];cursor=32
  for level in range(4):
   lw=(w+(1<<level)-1)>>level;lh=(h+(1<<level)-1)>>level
   mip=face.resize((lw,lh),Image.Resampling.LANCZOS)
   leveldata=[]
   for ty in range((lh+63)//64):
    for tx in range((lw+63)//64):
     tile=Image.new('RGB',(64,64),'white')
     tile.paste(mip.crop((tx*64,ty*64,min(lw,(tx+1)*64),min(lh,(ty+1)*64))),(0,0))
     leveldata.append(rgb(tile))
   data=b''.join(leveldata);offsets.append(cursor);cursor+=len(data);levels.append(data)
  packed=struct.pack('<4sBB2x4sHH4I',b'TWMT',1,n,tid.encode(),w,h,*offsets)+b''.join(levels)
  write(out/f'{n:03d}.bin',packed)
  if n in [0,1,2,4,5,len(faces)-1]:face.save(out/f'{n:03d}.png')
  records.append({'page':n+1,'pdf_spread':spread,'side':side,'width':w,'height':h,'sha256':hashlib.sha256(packed).hexdigest()})
 front=faces[0][0];back=faces[-1][0]
 cart=base/'caseart-source'/f'{tid}-cart.png';flags=1|(2 if cart.exists() else 0)
 images=[booklet_face(front),booklet_face(back),Image.open(cart) if cart.exists() else Image.new('RGB',(128,128),(32,32,32))]
 packed=struct.pack('<4sBB2x4sBBH16x',b'TWBI',1,flags,tid.encode(),128,128,len(faces))
 packed+=b''.join(rgb(im.resize((128,128),Image.Resampling.LANCZOS)) for im in images)
 assert len(packed)==32+3*128*128*2
 write(base/'stage-caseinside'/f'{tid}.bin',packed)
 manifest={'id':tid,'source':json.loads((base/'manual-source'/f'{tid}.json').read_text()),'pages':records,'cart_source':str(cart) if cart.exists() else None,'cart_sha256':hashlib.sha256(cart.read_bytes()).hexdigest() if cart.exists() else None,'processing':'Four bounded 64px tile mip levels, full original detail retained at level0. PDF CropBox rendered; sequential individual pages; RGB555. No generated text. AMCE printer furniture retained in reader to protect content.'}
 manifest['booklet_faces']=[{'side':side,'source_size':list(im.size),'source_crop':[0,0,im.width,im.height],
  'texture_size':[128,128],'fit_size':list(ImageOps.contain(im,(128,128)).size),'filter':'Lanczos, proportional contain; white margins'}
  for side,im in [('front',front),('back',back)]]
 write(out/'manifest.json',(json.dumps(manifest,indent=2)+'\n').encode())
 print(tid,len(faces),'pages;',flags,'asset flags',flush=True)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('base',type=Path);p.add_argument('ids',nargs='+');a=p.parse_args()
 for tid in a.ids:build(a.base,tid)
