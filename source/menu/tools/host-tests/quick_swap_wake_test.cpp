#include <algorithm>
#include <array>
#include <random>
#include <set>
#include <cassert>
#include <cstdio>
#include <new>
#define QS_ARM
#define QUICK_SWAP_MENU 0
#include "quickSwapWake.h"
using namespace QuickSwap;
using u32=uint32_t;using u16=uint16_t;
constexpr int Go=3,D2CrossSteps=8;
struct State{int sel=1,t=6,mode=Go,shut=0;};
struct Whole {int id=1;bool ready=true,none=false;u16 *dots=nullptr;};
unsigned opening=0;
struct Game {u32 turn=0; bool none=false,lower=false;};
struct All {struct {State s;} rules;Whole top,low;Game games[2];alignas(Wake) u16 shown[256*192];} process,*all=&process;
u32 quickSwapHop[8],outParts,inParts,total;
bool full,pullBusy,ended,topJob;
int bareT;
Wake *waking;
void d2CrossStep(u16*,int){}
int crossT=D2CrossSteps,zoomT=4,said,recall,laidWant,laidDone;
std::array<u16,256*192> orig,src;
std::array<u32,128*192> screen;
int putsDone=0,rows=0;
void ready(){}
void hgSdHopLive(u32* live){live[0]=outParts;live[1]=inParts;live[2]=total;}
u32* row(int x,int y){return screen.data()+((y>>6)*4+(x>>6))*2048+(y&63)*32;}
u32* topRow(int x,int y){assert(x>=0&&x<=252&&x%4==0&&y>=0&&y<=191);++rows;return row(x,y);}
void topPut(const u16* a,int y,int h){assert(y==0&&h==192&&a==src.data());++putsDone;for(int j=0;j<192;j++)for(int x=0;x<256;x+=2,a+=2)row(x,j)[(x&63)>>1]=a[0]|u32(a[1])<<16;}
// INSERT_CONTROLLER
void tick(unsigned time=1){rows=0;enters(time);assert(rows<=252*4&&src==orig);}
int main(){
 // Identical picture and input schedule. Every replay should use a
 // different geography. A burst followed by a stall must still animate.
 std::set<std::array<u32,128*192>> samples;
 src.fill(0xa51f);orig=src;all->top.dots=src.data();
 for(int trial=0;trial<64;++trial){
  waking=nullptr; full=true;ended=false; topPut(src.data(),0,192);said=0;total=outParts=297;inParts=124;
  tick();tick();auto pristine=screen;
  for(int j=0;j<16;++j)tick();
  assert(screen==pristine);
  for(int j=0;j<84;++j)tick();
  assert(screen!=pristine&&rows==0);
  assert(samples.insert(screen).second);
  auto held=screen;
  for(int j=0;j<32;++j)tick();
  assert(screen==held&&rows==0);
  inParts=295;
  for(int j=0;j<60;++j)tick();
  assert(screen==pristine&&!ended);
  inParts=297;tick();assert(ended&&screen==pristine);
 }
 printf("PASS 64 distinct replays, mid-read stall, zero idle writes, unmodified handoff\n");
 std::mt19937 rand(5297);
 for(int pass=0;pass<128;pass++){
  for(auto &c:orig)c=pass==0?0x8000:pass==1?0xffff:pass==2?0xc210:rand()|0x8000;
  src=orig;all->top.dots=src.data();all->rules.s.shut=pass&1;
  for(int test=0;test<13;++test){
   waking=nullptr; full=true;ended=false; topPut(src.data(),0,192);recall=0;said=-1;total=297;inParts=0;outParts=pass%3==0?0:297;crossT=D2CrossSteps;
   all->games[1].none=test==1;all->games[1].lower=test==2;all->top.none=test==3;
   pullBusy=test==4;topJob=test==5;putsDone=1;
   tick();tick();assert(putsDone==1&&!ended);auto pristine=screen;
   for(int j=0;j<15;++j)tick();
   assert(screen==pristine&&putsDone==1);
   said=test==6?1:0;
   const int duration=test==0?7:test==11?23:130;
   for(int j=0;j<duration;++j){
    if(test==0||test==11)inParts=j*297/duration;
    if(test==11)outParts=297;
    if(test==12){outParts=std::min(297u,outParts+3);inParts=j/2;}
    tick(j+1);
    if(j==8&&test>6&&test!=11){auto ids=waking->list;std::array<bool,3072> seen{};for(int n=0;n<3072;n++){assert(ids[n]<3072&&!seen[ids[n]]);seen[ids[n]]=true;}}
    assert(!ended);
   }
   if(test<=6||test==11)assert(screen==pristine&&putsDone==1);
   if(test>=7&&test!=11){assert(screen!=pristine);if(test!=12)assert(rows==0);}
   if(test==7)recall=1;
   if(test==8)said=1;
   if(test==9){all->low.none=true;bareT=1;crossT=3;}
   if(test==10){auto hold=screen;total=0;tick();assert(!ended&&screen==hold);total=297;}
   inParts=total;tick(600);
   assert(screen==pristine&&putsDone<=2&&ended==(!said&&!recall&&crossT==D2CrossSteps));
   int copies=putsDone;all->low.none=false;crossT=D2CrossSteps;tick(601);assert(putsDone==copies&&ended==(!said&&!recall));
  }
 }
 printf("PASS 1,664 transfers through enters(), including bypass, delays, stalls, refusal, recall, completion, exact sprite layout and 4,032 pixel bound. Scratch %zu bytes.\n",sizeof(Wake));
}
