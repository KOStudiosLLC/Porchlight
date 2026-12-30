#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>
#include "navSelectSheetSprites.h"
#include "navSelectSheetInput.h"
#include "navSelectSheetMetrics.h"
#include "navArbiterWiring.h"
using namespace NavSelectSheet;
static unsigned pixel(const unsigned char *p,int w,int x,int y){const int n=((y/8)*(w/8)+x/8)*32+(y&7)*4+(x&7)/2;return(p[n]>>((x&1)*4))&15;}
int main(){
 Metrics timing;timing.begin();timing.frame(16715,0xfffffffeu);timing.frame(16716,1);timing.frame(100,2);
 assert(timing.bgOver==1&&timing.gaps==2&&timing.bgMax==16716);
 timing.begin();timing.frame(50,2000);assert(timing.gaps==2&&timing.opens==2);
 timing.paint(3000,500,2000,500);timing.irq(2000);timing.paint(100,80,10,10);assert(timing.paintMax==3000&&timing.irqMax==2000);
 assert(timing.fitMax==500&&timing.textMax==2000&&timing.artMax==500);
 // Compare every output nibble to the original linear pixel lookup, across
 // tile rows, partial image rows and transparent margins. Bounds use an
 // independent screen-coordinate walk, including the empty icon.
 for(int width:{32,48,64,128})for(int height:{1,31,32,63,64})for(int tile=0;tile<10;++tile){
  std::vector<unsigned char> linear(width*height/2);
  for(unsigned i=0;i<linear.size();++i)linear[i]=(i%7)?0:unsigned((i*71+13)&255);
  unsigned char packed[IconBytes]={};assert(copyLinearIcon(linear.data(),width,height,tile,packed));
#ifdef NEGATE_ICON_COPY
  packed[0]^=1;
#endif
  IconBox expected{32,32,0,0};
  for(int y=0;y<32;++y)for(int x=0;x<32;++x){
   int sx=(tile%(width/32))*32+x,sy=(tile/(width/32))*32+y;
   unsigned want=sy>=height?0:(linear[(sy*width+sx)/2]>>((sx&1)*4))&15;
   assert(pixel(packed,32,x,y)==want);
   if(want){expected.left=std::min(expected.left,x);expected.right=std::max(expected.right,x+1);expected.top=std::min(expected.top,y);expected.bottom=std::max(expected.bottom,y+1);}
  }
  auto actual=iconBounds(packed);assert(actual.left==expected.left&&actual.right==expected.right&&actual.top==expected.top&&actual.bottom==expected.bottom);
 }
 std::puts("PASS 200 exact icon copies and ink bounds against independent pixel oracle");
 unsigned cases=0;
 for(auto style:{Style::Glide,Style::Spring})for(auto page:{Page::Menu,Page::Preferences})for(int count=0;count<=5;++count){
  Sheet s;s.open(style,page,count,0);s.enter();int before=s.panelY();s.tick();assert(s.panelY()!=before);for(int t=0;t<64;++t)s.tick();assert(s.still());
  for(int row=0;row<count;++row){assert(s.L.axis[row]==(style==Style::Glide?54+24*row:47+26*row));}
  NavArbiterWiring w;w.init(0,0);w.own(page==Page::Menu?NavArb::CtxSelectMenu:NavArb::CtxPrefs,0,1);w.conditions(NavArb::FPromptShown|NavArb::FLibrary,1);Input input;
  Sprite a[MaxSprites],b[MaxSprites];sprites(s,0,true,false,nullptr,a,96,2);
  w.step(NavArb::KDown,0,2,[](unsigned){return false;});
  w.arb.visitPending([&](const auto&i){input.observe(s,w.arb.context(),i);});
  const int row=s.row;w.arb.visitPending([&](const auto&i){input.observe(s,w.arb.context(),i);});assert(s.row==row);
#ifndef NEGATE_LATE
  s.tick();
#endif
  sprites(s,0,true,false,nullptr,b,96,2);
  if(count>1)assert(std::memcmp(a,b,sizeof(a))!=0);
  NavArb::Intent action;assert(w.arb.take(action));assert(!w.arb.take(action));
  s.leave();for(int t=0;t<64;++t)s.tick();assert(s.phase==Phase::Hidden);++cases;
 }
 unsigned char tiles[TileBytes]={};
 for(auto style:{Style::Glide,Style::Spring}){
  Sheet s;s.open(style,Page::Menu,5,0);s.enter();for(int t=0;t<64;++t)s.tick();
  highlightTiles(style,s.L.up+s.L.down+1,tiles);Sprite o[MaxSprites];const int n=sprites(s,0,true,false,nullptr,o,96,2);assert(n==8);
  bool screen[192][256]={};
  for(int i=n-1;i>=0;--i){int w=(o[i].a0>>14)==2?16:32;int x=o[i].a1&511,y=o[i].a0&255;const auto*tile=tiles+((o[i].a2&1023)-96)*128;for(int yy=0;yy<32;++yy)for(int xx=0;xx<w;++xx){int sx=(o[i].a1&(1<<12))?w-1-xx:xx;if(pixel(tile,w,sx,yy)&&x+xx<256&&y+yy<192)screen[y+yy][x+xx]=true;}}
#ifdef NEGATE_GRID
  screen[s.L.axis[0]][236]=true;
#endif
  for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(screen[y][x])assert(x>=BandLeft&&x<=BandRight&&y>=s.L.top(0)&&y<=s.L.bottom(0));
  assert(!screen[s.L.top(0)][BandRight]);assert(!screen[s.L.top(0)][BandRight-1]);assert(screen[s.L.top(0)][BandRight-2]);
  if(style==Style::Spring){
   // A travelling long edge stays quiet behind words. Intact icons must
   // win OAM priority over the ring when their screen pixels overlap it.
   assert(pixel(tiles+MiddleByte,32,8,0)==PalQuietEdge);
   assert(pixel(tiles+MiddleByte,32,8,1)==PalQuietInner);
   IconBox icons[5];for(auto &box:icons)box={2,1,26,25};
   assert(sprites(s,0,true,false,icons,o,96,2)==13);
   for(int i=0;i<5;++i)assert((o[i].a2&1023)==96+(IconByte+i*IconBytes)/128);
   assert((o[5].a2&1023)==96+CapByte/128);
  }
 }
 // Drawn up (Sort): A, left and right on the line with a value take the sheet up until that line is the first on the screen; the
 // line keeps its keys there; up or down brings all of it back; B lets it go from where it is; without `lifts` it stays down.
 // A short list is a short sheet: its title is where every title is, its last line at the strip.
 for(int rows=1;rows<=6;++rows)for(int early=0;early<16;++early)for(unsigned key:{NavArb::KA,NavArb::KLeft,NavArb::KRight}){
  const int last=rows-1;Sheet s;s.open(Style::Glide,Page::Menu,0,0);s.valueRow=last;s.lifts=true;s.enter();s.setPage(Page::Menu,rows,last);
  assert(s.L.axis[last]>=150&&s.L.axis[last]+s.L.down<=Keyline-7&&s.L.header+s.L.base==(rows==6?27:29)&&(s.L.base==0||s.L.base<=-40));
  NavArbiterWiring w;w.init(0,0);w.own(NavArb::CtxSelectMenu,0,1);w.conditions(NavArb::FPromptShown|NavArb::FLibrary,1);Input input;unsigned at=2;
  auto press=[&](unsigned k){w.step(k,0,at++,[](unsigned){return false;});w.arb.visitPending([&](const auto&i){input.observe(s,w.arb.context(),i);});NavArb::Intent it;assert(w.arb.take(it));w.step(0,0,at++,[](unsigned){return false;});};
  for(int t=0;t<early;++t)s.tick();
  press(key);assert(s.lifted()&&s.quiet()&&s.row==last);
  int turns=0,was=s.panelY(),way=0;
  for(int t=0;t<64;++t){s.tick();const int y=s.panelY(),d=y-was;if(d&&t<12){const int now=d<0?-1:1;if(way&&now!=way)++turns;way=now;}was=y;assert(y>=-PanelTravel&&y<=4);}
  assert(turns<=2&&s.still()&&s.panelAtRest()&&s.dim==0);                    // it turns round at most once, and the contact beat
  assert(s.panelY()+s.L.axis[last]==LiftAxis&&(!last||s.panelY()+s.L.axis[last-1]+6<0));         // nothing of the line above
  // The pen finds a line where it stands on the screen: here the last at the top, further below each at its place.
  assert(s.standsAt()==s.panelY()&&s.lineAt(LiftAxis-s.standsAt())==last);for(int y=LiftAxis+s.L.down+1;y<192;++y)assert(s.lineAt(y-s.standsAt())<0);
  // Its arrow back is left, the word and the other arrow are A; a finger that stays goes on the same way though the word is another.
  s.L.backAt[last]=188;assert(s.backArrow(last,190)&&!s.backArrow(last,228)&&!s.backArrow(last,60)&&s.backArrow(last,180));
  s.L.backAt[last]=133;assert(s.backArrow(last,188)&&!s.backArrow(last,228));s.L.backAt[last]=188;assert(!s.backArrow(last,222)&&s.backArrow(last,186));s.L.backAt[last]=0;s.penRow=-1;assert(!s.backArrow(last,190));
  const int up=s.panelY();press(NavArb::KA);for(int t=0;t<64;++t)s.tick();assert(s.panelY()==up);
  // Drawn up it is quiet under it; from the step it leaves in, and once it is off the screen, it is not again.
  assert(s.quiet());Sheet gone=s;gone.leave();for(int t=0;t<12;++t){assert(!gone.quiet());const int y=gone.panelY();gone.tick();assert(gone.panelY()<=y+1);}assert(gone.phase==Phase::Hidden&&!gone.quiet());
  press(NavArb::KUp);assert(!s.lifted()&&s.row==(last?last-1:0));for(int t=0;t<64;++t)s.tick();assert(s.still()&&s.panelY()==s.L.base&&s.dim==8);
  for(int i=0;i<rows;++i)for(int d:{-s.L.up,0,s.L.down})assert(s.lineAt(s.panelY()+s.L.axis[i]+d-s.standsAt())==i);
  if(!last)continue;
  press(NavArb::KRight);for(int t=0;t<64;++t)s.tick();assert(s.panelY()==s.L.base&&s.row==last-1);   // the others have no value
  s.lifts=false;press(NavArb::KDown);press(NavArb::KA);for(int t=0;t<64;++t)s.tick();assert(s.row==last&&s.panelY()==s.L.base);
  s.lifts=true;press(NavArb::KA);s.setPage(Page::Preferences,3,0);for(int t=0;t<64;++t)s.tick();assert(s.panelY()==0);++cases;
 }
 // The other line with a value (Theme): left and right nudge its arrow and leave the sheet and the bar where they are, A is a line's A;
 // for the pen its arrow on goes on, the rest of it is A. The line that lifts still does.
 for(int rows=2;rows<=6;++rows)for(unsigned key:{NavArb::KLeft,NavArb::KRight,NavArb::KA}){
  const int last=rows-1;Sheet s;s.open(Style::Glide,Page::Menu,0,0);s.valueRow=last;s.turnRow=last-1;s.lifts=true;s.enter();s.setPage(Page::Menu,rows,last);
  NavArbiterWiring w;w.init(0,0);w.own(NavArb::CtxSelectMenu,0,1);w.conditions(NavArb::FPromptShown|NavArb::FLibrary,1);Input input;unsigned at=2;
  auto press=[&](unsigned k){w.step(k,0,at++,[](unsigned){return false;});w.arb.visitPending([&](const auto&i){input.observe(s,w.arb.context(),i);});NavArb::Intent it;assert(w.arb.take(it));w.step(0,0,at++,[](unsigned){return false;});};
  for(int t=0;t<64;++t)s.tick();
  press(NavArb::KUp);for(int t=0;t<64;++t)s.tick();const int stood=s.panelY();
  press(key);assert(!s.lifted()&&s.row==last-1&&s.chosen==last-1&&(key==NavArb::KA)==(!s.nudgeVel[0]&&!s.nudgeVel[1]));
  for(int t=0;t<64;++t){s.tick();assert(s.panelY()==stood&&s.dim==8);}
  s.L.backAt[last-1]=120;s.L.onEnd[last-1]=233;s.L.onEnd[last]=233;
  assert(s.arrowOn(last-1,230)&&s.arrowOn(last-1,216)&&!s.arrowOn(last-1,200)&&!s.arrowOn(last-1,60)&&!s.arrowOn(last,230));
  assert(key==NavArb::KA||s.turned==last-1);
  press(NavArb::KDown);assert(key==NavArb::KA||s.turned==last-1);press(NavArb::KRight);assert(s.lifted()&&s.row==last&&s.turned==last);
  if(last>1){press(NavArb::KUp);press(NavArb::KUp);press(NavArb::KRight);assert(s.turned==-1&&s.row==last-2);}
  ++cases;
 }
 std::printf("PASS %u model/input cases; actual OBJ raster bounds, caps and accepted first tick\n",cases);
}
