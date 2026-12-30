#!/usr/bin/env python3
"""Host-check actual supervisor brightness snapshot and return assignments."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'retail/homesupervisor/source/sv_main.c').read_text()
def function(text,signature):
 start=text.index(signature);b=text.index('{',start);depth=1;e=b+1
 while depth:
  depth+=(text[e]=='{')-(text[e]=='}');e+=1
 return text[start:e]
refresh=function(source,'static void feedbackRefresh(')
restore='\n'.join(source[source.index('    REG16(R_MBRIGHT_A) = (uint16_t)S->mbA;\n    REG16(R_MBRIGHT_B) = (uint16_t)S->mbB;\n    S->feedbackActive = 0;'):].splitlines()[:3])
# The fault this once had: a game's own 0x8006 taken for the menu's dim, and the word before it kept.
sentinel=refresh.replace('S->mbA = REG16(R_MBRIGHT_A);','if(REG16(R_MBRIGHT_A)!=FEEDBACK_DIM) S->mbA = REG16(R_MBRIGHT_A);')
assert sentinel!=refresh
out=Path(os.environ.get('HOME_BRIGHTNESS_TEST_OUT') or tempfile.mkdtemp());out.mkdir(parents=True,exist_ok=True)
pre='''#include <stdint.h>
#include <assert.h>
#define R_MBRIGHT_A 0
#define R_MBRIGHT_B 1
#define REG16(n) regs[n]
#define FEEDBACK_DIM 0x8006u
uint16_t regs[2];
typedef struct {uint32_t mbA,mbB,feedbackActive;} HsvState;
'''
test='''
static void restore(HsvState *S){RESTORE}
int main(void){
 uint16_t v[35]={0,0x8006,0xffff};
 for(int i=1;i<=16;++i){v[2+i]=0x4000|i;v[18+i]=0x8000|i;}
 for(int a=0;a<35;++a)for(int b=0;b<35;++b){
  HsvState s={0xdead,0xbeef,0};regs[0]=v[a];regs[1]=v[b];
  feedbackRefresh(&s);
  assert(regs[0]==v[a]&&regs[1]==v[b]);
  assert(s.mbA==v[a]&&s.mbB==v[b]&&!s.feedbackActive);
  regs[0]=0;regs[1]=0;restore(&s);
  assert(regs[0]==v[a]&&regs[1]==v[b]);
 }
}
'''.replace('RESTORE',restore)
for label,body,negative in [('current',refresh,False),('old-sentinel',sentinel,True)]:
 p=out/(label+'.c');p.write_text(pre+body+test);exe=out/label
 subprocess.run(['clang','-std=c11','-fsanitize=address,undefined','-g',str(p),'-o',str(exe)],check=True)
 with (out/(label+'.log')).open('w') as log: result=subprocess.run([str(exe)],stdout=log,stderr=subprocess.STDOUT)
 assert (result.returncode!=0)==negative,(label,result.returncode)
 print(label,'exit',result.returncode)
print('PASS: actual snapshot/return preserve1225 brightness pairs including old0x8006 sentinel; old negative rejected')
