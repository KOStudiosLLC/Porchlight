#!/usr/bin/env python3
"""Run the actual page-to-menu functions in isolation. Stub only hardware and storage."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import sys,tempfile,subprocess as sp
src=Path(__file__).resolve().parents[2]/'romsel_dsimenutheme/arm9/source'
page=(src/'quickSwapPage.cpp').read_text()
def function(marker):
 a=page.index(marker);b=page.index('{',a);level=0
 for k in range(b,len(page)):
  if page[k]=='{':level+=1
  if page[k]=='}':
   level-=1
   if level==0: return page[a:k+1]+'\n'
 raise ValueError(marker)
body=r'''
#include <string>
#include <iostream>
#include <cassert>
#include "quickSwapRules.h"
using namespace QuickSwap;
using u32=unsigned;
#define QS_STAYS
struct Slot{std::string path;int place;};
struct Games{Slot games[7];} storage,*all=&storage;
int count=7,starts=0,frees=-1,freesPlace=0,chooses=-1,wantVb=0,__hg_vblank_count=1;
bool noPage=false,fromRow=false,wants=false,atLimit=true,replacementBack=false;
std::string newPath,newName,NoWord;
enum{HGA_SD_HOP_ASK,HOP_NO_ROOM};
bool homeWaitsFull(){return atLimit;}
void readList(){} bool can(){return true;} bool nobody(){return true;}
bool hgSdHop(unsigned,int,void*,unsigned,u32*){return false;}
bool up=false,opens=false;
'''+function('void quickSwapMenuOver()')+function('int quickSwapMenuFrees(')+function('QS_STAYS std::string quickSwapStarts()')+function('QS_STAYS bool quickSwapFull(')+r'''
int main(){
 int fails=0;
 for(int i=1;i<=6;i++)all->games[i]={"game"+std::to_string(i),7-i};
 for(int i=1;i<=6;i++){
  for(int k:{B,Tap,A,Pen,X}){
   starts=0;frees=-1;newPath.clear();freesPlace=0;
   assert(quickSwapFull("seventh","Seven"));
   Rules r;r.open(7,i,true,true,true);for(int t=0;t<30;t++)r.tick(0);r.pen=i;
   auto s=r.tick(k);
   if(s.said==Goes)starts=s.sel;
   if(s.said==Frees)frees=s.sel;
   auto route=quickSwapStarts();
   if(k==B||k==Tap||k==Pen)assert(route.empty()&&!starts&&!freesPlace&&newPath.empty());
   if(k==A&&(route!=all->games[i].path||starts||freesPlace||!newPath.empty())){std::cerr<<"FAIL A on "<<i<<": got '"<<route<<"' pending "<<starts<<"\n";++fails;}
   if(k==X){
    assert(route=="seventh"&&!quickSwapFull("seventh","Seven"));
    assert(quickSwapMenuFrees("seventh")==7-i);
    assert(quickSwapMenuFrees("seventh")==0);
    assert(quickSwapFull("seventh","Seven"));
    frees=i;
    assert(quickSwapStarts()=="seventh");
    replacementBack=true;
    assert(quickSwapMenuFrees("seventh")==-1);
    assert(quickSwapMenuFrees("seventh")==0 && frees==-1 && !freesPlace && newPath.empty());
    replacementBack=false;
    // B before the start has asked: the next A finds nothing left of it.
    assert(quickSwapFull("seventh","Seven"));frees=i;assert(quickSwapStarts()=="seventh");
    wants=true;quickSwapMenuOver();assert(newPath=="seventh"&&freesPlace);
    wants=false;quickSwapMenuOver();assert(newPath.empty()&&!freesPlace&&frees==-1);
    assert(quickSwapFull("seventh","Seven"));
   }
  }
 }
 atLimit=false;assert(!quickSwapFull("other","Other"));
 if(fails)return 1;
 std::cout<<"PASS six choices x B, POWER, A, touch and X, correct one-use place, under capacity\n";
}
'''
with tempfile.TemporaryDirectory() as tmp:
 for menu in (0,1):
  binary=Path(tmp)/('rules'+str(menu))
  sp.run(['c++','-std=c++17','-DQUICK_SWAP_MENU='+str(menu),'-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(src),str(Path(__file__).with_suffix('.cpp')),'-o',str(binary)],check=True)
  sp.run([str(binary)],check=True)
 f=Path(tmp)/'test.cpp';f.write_text(body)
 sp.run(['c++','-std=c++17','-DQUICK_SWAP_MENU=1','-O1','-fsanitize=address,undefined','-I',str(src),str(f),'-o',str(f.with_suffix(''))],check=True)
 sys.exit(sp.run([str(f.with_suffix(''))]).returncode)
