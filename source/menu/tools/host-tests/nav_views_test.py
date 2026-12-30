#!/usr/bin/env python3
"""Grouped rows and cache round trips with duplicate names and nested folders."""
import desk_gate
import subprocess,tempfile
from pathlib import Path
inc=Path(__file__).resolve().parents[2]/'romsel_dsimenutheme/arm9/include'
code=r"""
#include "navViewIndex.h"
#include <cassert>
#include <cstdio>
#include <set>
using namespace NavGames;
int main(){
 assert(viewLetter("0001 - The Apple.nds")=='A' && viewLetter("42.nds")=='0');
 assert(viewLetter("Zelda.nds")=='Z');
 assert(viewLetter("1330 Rune Factory.nds")=='R' && viewLetter("5486_-_The_Bat.nds")=='B');
 assert(plainName("5486_-_The_Bat.nds",true)=="Bat" && plainName("1330 Rune Factory.nds")=="1330 Rune Factory");
 for(const char *s:{"1001 Touch Games.nds","1984 Game.nds","2008 Olympics.nds","1234.nds","1234 56.nds"}) assert(viewLetter(s)=='0');
 std::vector<Loose> games{{"/one",1,0},{"/two",2,0},{"/three",3,0}};
 dropGone(games,[](const std::string &p){return p!="/two";});
 assert(games.size()==1 && games.front().path=="/two");
 dropGone(games,[](const std::string &){return true;}); assert(games.empty());
 {
  ViewIndex names; Row ordered;
  for(const char *n:{"1330 Rune.nds","5486_-_The_Bat.nds","Apple.nds"}) names.add("/",{n},true,8000000);
  while(names.step(3,ordered,[](const Loose &,bool){return 0;})) {}
  assert(ordered.loose[0].path=="/Apple.nds" && ordered.loose[1].path=="/5486_-_The_Bat.nds" && ordered.loose[2].path=="/1330 Rune.nds");
 }
 for(int mode:{1,2,3}) for(int n:{0,1,500,2000}) {
  Row row; ViewIndex v; std::set<std::string> original; int opened=0;
  for(int i=0;i<n;++i) {
   const std::string folder="/p/"+std::to_string(i%20)+"/n";
   Item it{"Example "+std::to_string(i/20)+".nds",false,false,unsigned(i+1),12};
   v.add(folder,it,i%2,8000000); original.insert(folder+"/"+it.name);
  }
  assert(!v.refused);
  while(v.step(mode,row,[&](const Loose &,bool ds){if(!ds) return 15; ++opened;return 0;})) {}
  assert(opened==(mode==1?n/2:0));
  assert(row.letters.size()==unsigned(!n?0:mode==1 && n>1?2:1));
  Writer w; w.begin(row, mode==1 ? 8117 : 0); while(w.step(row)) {}
  auto b=w.file(); Kept k; assert(read(b,b.size(),k));
  assert(k.matches(8117)==(mode==1) && !k.matches(0) && !k.matches(8118));
  if(mode==1) {
   auto wrong=b; wrong[wants(b,b.size())-1]^=1; Kept other; assert(!read(wrong,wrong.size(),other));
   Writer newer; newer.begin(row,8118); while(newer.step(row)) {}
   assert(read(newer.file(),newer.file().size(),other) && other.is!=k.is && other.matches(8118));
  }
  for(int i=0;i<(int)k.row.letters.size();++i){
   std::vector<Loose> games; auto p=k.pieces[i];
   assert(readLetter(k,i,b.substr(p.place,p.bytes),games));
   for(auto &g:games) assert(original.erase(g.path)==1);
   assert(!readLetter(k,i,b.substr(p.place,p.bytes-1),games));
  }
  assert(original.empty());
  for(size_t i=0;i<b.size();++i) assert(!wants(b,i));
  b[24]^=1; assert(!read(b,b.size(),k));
  printf("mode %d: %d entries, %zu bytes, %d lookups, all paths and cuts checked\n",mode,n,b.size(),opened);
 }
 ViewIndex v; v.add("/",{"X.nds"},true,0); assert(v.refused);
 puts("PASS");
}
"""
with tempfile.TemporaryDirectory() as t:
 p=Path(t)/'check.cpp';p.write_text(code)
 subprocess.run(['g++','-std=c++17','-O2','-I',inc,p,'-o',p.with_suffix('')],check=True)
 subprocess.run([p.with_suffix('')],check=True)
