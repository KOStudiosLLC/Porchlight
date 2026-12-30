#!/usr/bin/env python3
"""Run actual decrypt/staging code and pin the two loader scratch lifetimes."""
from pathlib import Path
import subprocess,sys,re,json
root=Path(__file__).resolve().parents[1];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
main=(root/'retail/bootloaderi/source/arm7/main.arm7.c').read_text();hook=(root/'retail/bootloaderi/source/arm7/hook_arm7.c').read_text();dec=(root/'retail/bootloaderi/source/arm7/decompress.c').read_text()
def clean(s):return re.sub(r'/\*.*?\*/|//[^\n]*','',s,flags=re.S)
a=clean(main);b=clean(hook);c=clean(dec)
assert a.count('decrypt_arm9(')==1
stage='tonccpy(cheatEngineBuffer, (char*)CHEAT_ENGINE_BUFFERED_LOCATION+partsAside, 0x400);'
clear='toncset((char*)CHEAT_ENGINE_BUFFERED_LOCATION+partsAside, 0, 0x400);'
consume='tonccpy((u8*)cheatEngineOffset, cheatEngineBuffer, 0x400);'
assert a.count(stage)==a.count(clear)==b.count(consume)==1
first=a.index('decrypt_arm9(');second=a.index(stage);assert first<second<a.index(clear)
hooks=[m.start() for m in re.finditer(r'\bhookNdsRetailArm7\(',a)];assert len(hooks)==2 and all(x>second for x in hooks)
# Decrypt is synchronous and all hash users are confined to its translation unit.
for f in (root/'retail/bootloaderi/source').rglob('*'):
 if f.suffix not in ['.c','.s'] or f.name=='decompress.c':continue
 t=clean(f.read_text())
 assert not re.search(r'\b(card_hash|init1|init2|decrypt_arm9ntr)\b',t),f
assert c.count('decrypt_arm9ntr(')==2 and c.count('init1(')==2
segment=dec[dec.index('#ifdef LOADERTYPE0\nLoaderCryptoCheatScratch'):]
preamble='''#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "loader_scratch.h"
typedef uint32_t u32; typedef uint8_t u8;
typedef struct { struct { void *arm9destination; char gameCode[4]; } ndshdr; } tDSiHeader;
static unsigned char seed[0x1048]; static unsigned char *encr_data=seed;
#define tonccpy(d,s,n) memcpy(d,s,n)
#define toncset(d,v,n) memset(d,v,n)
'''
# Compile the exact same crypto body with separate storage as the reference.
old=segment.replace('#ifdef LOADERTYPE0\nLoaderCryptoCheatScratch loaderCryptoCheatScratch;\n#else\nu32 card_hash[0x412];\n#endif','u32 card_hash[0x412];')
funcs=['lookup','encrypt','decrypt','update_hashtable','init2','init1','decrypt_arm9ntr','decrypt_arm9']
old=preamble.replace('#include "loader_scratch.h"','')+old
for name in ['card_hash','arg2',*funcs]:old=re.sub(r'\b'+name+r'\b','old_'+name,old)
wrapper='''
void WRAPPER(int blank, unsigned char *result) {
 u32 words[512]; for(unsigned i=0;i<512;i++)words[i]=0x10203040u+i*2654435761u;
 if(blank)words[0]=0;
 for(unsigned i=0;i<sizeof seed;i++)seed[i]=(unsigned char)(i*37+11);
 tDSiHeader h={0};h.ndshdr.arm9destination=words;memcpy(h.ndshdr.gameCode,"AMCE",4);
 DECRYPT(&h);memcpy(result,words,sizeof words);
}
'''
(out/'old.c').write_text(old+wrapper.replace('WRAPPER','old_run').replace('DECRYPT','old_decrypt_arm9'))
new=preamble+segment+wrapper.replace('WRAPPER','new_run').replace('DECRYPT','decrypt_arm9')
new+='''
extern void old_run(int,unsigned char*);
int main(void) {
 unsigned char expected[2048],actual[2048],staging[1024],dest[1024];
 for(int blank=0;blank<2;blank++) {
  old_run(blank,expected);new_run(blank,actual);assert(!memcmp(expected,actual,sizeof actual));
  for(unsigned i=0;i<sizeof staging;i++)staging[i]=(unsigned char)(i*19+blank);
  /* they may lie further up (loadAbove): the place and the way there together */
  const uintptr_t partsAside=blank*0x1000;uintptr_t CHEAT_ENGINE_BUFFERED_LOCATION=(uintptr_t)staging-partsAside;
  uintptr_t cheatEngineOffset=(uintptr_t)dest;
  STAGE
  CLEAR
  for(unsigned i=0;i<sizeof staging;i++)assert(staging[i]==0);
  /* Both branch-specific hooks consume the same saved bytes after source reuse. */
  for(int path=0;path<2;path++) {
   memset(staging,0xA5,sizeof staging);CONSUME
   for(unsigned i=0;i<sizeof dest;i++)assert(dest[i]==(unsigned char)(i*19+blank));
  }
 }
 puts("PASS actual encrypted/already-decrypted flows; original stage+clear and both hook consumes preserve1024bytes in nonoverlapping loader lifetimes");
}
'''.replace('STAGE',stage).replace('CLEAR',clear).replace('CONSUME',consume)
(out/'new.c').write_text(new)
inc=str(root/'retail/bootloaderi/include')
subprocess.run(['clang','-std=c11','-fsanitize=address,undefined','-I',inc,'-DLOADERTYPE0',str(out/'new.c'),str(out/'old.c'),'-o',str(out/'test')],check=True)
r=subprocess.run([str(out/'test')],check=True,text=True,stdout=subprocess.PIPE);(out/'result.txt').write_text(r.stdout);print(r.stdout,end='')
