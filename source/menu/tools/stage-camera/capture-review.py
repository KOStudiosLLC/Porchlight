#!/usr/bin/env python3
"""Side-by-side reels made only from real emulator frames and captured sound."""
import argparse,csv,json,subprocess,wave
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFont
PLAN={
 'case':[['mixed',1040,1600]],'folder':[['mixed',3240,3800]],
 'app':[['mixed',4280,4840]],'back':[['mixed',5400,5960]],
 'manual':[['details-measured',2200,2800]],'card':[['details-measured',5580,6180]],
 'mixed':[['mixed',1000,1140],['mixed',3200,3420],['mixed',4160,4440],['mixed',5200,5560]]}
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--runs',type=Path,required=True);ap.add_argument('--out',type=Path,required=True);ap.add_argument('--plan',type=Path);ap.add_argument('--options',nargs='+',choices=('today','a','b','chosen'),default=['today','a','b']);ap.add_argument('--kinds',nargs='+',choices=tuple(PLAN));a=ap.parse_args();a.out.mkdir(parents=True,exist_ok=True)
 assert a.options[0]=='today' and len(a.options)>=2 and len(set(a.options))==len(a.options)
 plan=json.loads(a.plan.read_text()) if a.plan else PLAN
 if a.kinds:plan={k:plan[k] for k in a.kinds}
 labels_by_option={'today':'Today','a':'A - subtle','b':'B - stronger','chosen':'Chosen'}
 font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',13)
 for kind,segments in plan.items():
  both=kind=='mixed';height=428 if both else 216;size=(256*len(a.options),height);frames=[];audio=[]
  for segment,(run,first,end) in enumerate(segments):
   c=a.runs/'today'/run/'capture';rows=list(csv.DictReader((c/'frames.tsv').open(),delimiter='\t'))
   with wave.open(str(c/'audio.wav')) as w:
    assert w.getframerate()==48000 and w.getnchannels()==2
    pcm=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,2)
   lo=int(rows[first]['audio_start']);hi=int(rows[end]['audio_start']);sound=pcm[lo:hi];need=(end-first)*800
   audio.append(sound[np.minimum(np.arange(need)*len(sound)//need,len(sound)-1)])
   frames.extend((run,i,segment) for i in range(first,end))
  wav=a.out/f'{kind}.wav'
  with wave.open(str(wav),'wb') as w:w.setnchannels(2);w.setsampwidth(2);w.setframerate(48000);w.writeframes(np.concatenate(audio).astype('<i2').tobytes())
  base=a.out/f'{kind}-1x.mp4'
  cmd=['ffmpeg','-y','-loglevel','error','-f','rawvideo','-pixel_format','rgb24','-video_size',f'{size[0]}x{size[1]}','-framerate','60','-i','-','-i',str(wav),'-c:v','libx264','-crf','14','-pix_fmt','yuv420p','-c:a','aac','-b:a','160k','-movflags','+faststart',str(base)]
  proc=subprocess.Popen(cmd,stdin=subprocess.PIPE)
  for run,f,segment in frames:
   im=Image.new('RGB',size,(24,24,28));draw=ImageDraw.Draw(im)
   for x,(option,label) in enumerate((o,labels_by_option[o]) for o in a.options):
    xx=x*256;draw.text((xx+8,4),label,font=font,fill='white');c=a.runs/option/run/'capture/frames'
    im.paste(Image.open(c/'top'/f'{f:06d}.png'),(xx,24))
    if both:
     im.paste(Image.open(c/'bottom'/f'{f:06d}.png'),(xx,236))
     labels=['Folder > case','Case > folder','Folder > case > app','App > case > folder > Back']
     draw.text((xx+8,218),f'{segment+1}. {labels[segment]}',font=font,fill='white')
   proc.stdin.write(im.tobytes())
  proc.stdin.close();assert proc.wait()==0
  for suffix,filters in [('3x',['-vf',f'scale={size[0]*3}:{size[1]*3}:flags=neighbor']),('slow3x',['-vf','setpts=3*PTS','-r','20','-fps_mode','cfr','-af','atempo=0.5,atempo=0.6666667'])]:
   subprocess.run(['ffmpeg','-y','-loglevel','error','-i',str(base),*filters,'-c:v','libx264','-crf','14','-pix_fmt','yuv420p','-c:a','aac','-b:a','160k','-movflags','+faststart',str(a.out/f'{kind}-{suffix}.mp4')],check=True)
  print(f'PASS {kind}: {len(frames)} real frames, native / 3x pixels / 3x slower',flush=True)
 (a.out/'options.json').write_text(json.dumps(a.options)+'\n')
 (a.out/'segments.json').write_text(json.dumps(plan,indent=2)+'\n')
if __name__=='__main__':main()
