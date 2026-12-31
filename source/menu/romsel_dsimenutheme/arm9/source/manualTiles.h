#pragma once
#include "gameCoverView.h"
#include "manualPacked.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

// What the manual and the cover scan say when the memory does not suffice. A Home opened over a held game has
// only the memory the game lends it, and these two never fit there: say that in the user's terms. The regular
// Home, and one that has closed its game, keep their own words.
#ifdef HOME_GUEST
#include "homeGuest/menuHome.h"
#define MANUAL_NO_MEMORY_TEXT (homeMenuStayed() ? "Not enough memory." : "Close the paused game first.")
#define SCAN_NO_MEMORY_TEXT MANUAL_NO_MEMORY_TEXT
#else
#define MANUAL_NO_MEMORY_TEXT "Not enough memory."
#define SCAN_NO_MEMORY_TEXT "Not enough memory."
#endif

// Prefer a complete page pyramid in a loan from the inactive browse cache.
// Smaller-memory tiers use a bounded cache with a resident overview instead.
struct ManualTiles {
 static constexpr int Tile=64, TilePixels=4096, Slots=40, MaxNeeds=40;
 static constexpr uint32_t MaxPageBytes=(256+64+16+4)*TilePixels*2;
 struct Key {int level=-1,x=0,y=0;bool operator==(const Key&b)const{return level==b.level&&x==b.x&&y==b.y;}};
 // A tile's 8 KB stand in the covers' room, in one block of all of them, or each where its reader found room for it (Home: gameCover.cpp).
 struct Slot {Key key;uint16_t *pixels=nullptr;};
 // Enough for any view one mip coarser than its best: 4 x 3 tiles and the last mip's 2 x 2.
 static constexpr int LeastSlots=20;
 static constexpr uint32_t CacheBytes=Slots*TilePixels*2;
 Slot slots[Slots];int have=0;std::unique_ptr<uint16_t[]> own; Key needs[MaxNeeds];int needed=0,width=0,height=0,level=0;
 uint8_t *full=nullptr;uint32_t fullBytes=0,received=0;
 int readLevel=3,finest=0;uint32_t levelReceived=0;bool loaded[4]{};
 int16_t lookup[4][256];
 // The colour filter's table (null: none): every dot goes through it once, as it comes from the card.
 const uint16_t *filter=nullptr;
 static void seen(uint16_t *dots,uint32_t count,const uint16_t *filter){if(filter)for(uint32_t i=0;i<count;++i)dots[i]=filter[dots[i]&0x7fff]|(dots[i]&0x8000);}
 // offsets: where each size begins in a file of version 1, and in the page's own room; begins: where it begins in this file (version 3: only sizes 3 and 2, the others are packed).
 uint32_t offsets[4]{},begins[4]{};bool packs=false;int page=0,least=0;ManualPlace in;   // least: the finest size there is memory for
 ManualPacked *packed=nullptr;std::unique_ptr<ManualPacked> ownPacked;    // the reader's, or its own
 FILE *file=nullptr;const char *error=nullptr;bool overviewReady=false;
 ManualTiles(){memset(lookup,0xff,sizeof(lookup));}
 ~ManualTiles(){if(file)fclose(file);}
 static uint32_t u32(const unsigned char*p){return p[0]|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
 bool open(FILE *f,const unsigned char *h,const char *id,int p,uint8_t *workspace=nullptr,uint32_t capacity=0,uint16_t *const *lent=nullptr,int lentCount=0,ManualPacked *unpacker=nullptr,ManualPlace place={}){
  file=f;page=p;in=place;packs=h[4]==3;packed=unpacker;
  if(memcmp(h,"TWMT",4)||(h[4]!=1&&!packs)||h[5]!=uint8_t(p)||memcmp(h+8,id,4)){error="This page is damaged.";return false;}
  width=h[12]|int(h[13])<<8;height=h[14]|int(h[15])<<8;
  if(width<1||height<1||width>1024||height>1024){error="This page is damaged.";return false;}
  uint32_t expected=32;
  for(int l=0;l<4;++l){begins[l]=offsets[l]=packs?expected:u32(h+16+l*4);if(offsets[l]!=expected){error="This page is damaged.";return false;}
   expected+=((dimension(width,l)+63)/64)*((dimension(height,l)+63)/64)*TilePixels*2;}
  if(packs){
   begins[3]=ManualPack::raw(width,height,3,0,0);begins[2]=ManualPack::raw(width,height,2,0,0);begins[1]=begins[0]=0;
   if(u32(h+20)!=ManualPack::part(width,height)||u32(h+24)!=uint32_t(ManualPack::tiles(width,height))){error="This page is damaged.";return false;}
   if(!packed&&finest<2){ownPacked.reset(new(std::nothrow) ManualPacked);packed=ownPacked.get();}
   if(!packed)least=finest=std::max(finest,2);                            // too little memory: the page can be read all the same, not as large
  }
  const long all=fseek(file,0,SEEK_END)?-1:ftell(file);const uint32_t mine=packs?u32(h+16):expected;
  if(all<0||(in.bytes?in.bytes<mine||in.from>uint32_t(all)||mine>uint32_t(all)-in.from:in.from||uint32_t(all)!=mine)){error="This page is damaged.";return false;}
  in.bytes=mine;for(int l=0;l<4;++l)if(raw(l))begins[l]+=in.from;         // from here on they are places in the file
  fullBytes=expected-32;
  // With `finest` above 0 the workspace holds only the coarser pictures, which lie at the file's end.
  const uint32_t skip=finest?offsets[finest]-32:0;
  if(workspace && capacity>=fullBytes-skip){full=workspace-skip;fseek(file,begins[3],SEEK_SET);}
  else if(workspace && capacity>=CacheBytes)for(have=0;have<Slots;++have)slots[have].pixels=reinterpret_cast<uint16_t*>(workspace)+have*TilePixels;
  else if(lent){
   if(lentCount<LeastSlots){error=MANUAL_NO_MEMORY_TEXT;return false;}
   for(have=0;have<std::min(lentCount,int(Slots));++have)slots[have].pixels=lent[have];
  }
  else {
   own.reset(new(std::nothrow) uint16_t[Slots*TilePixels]);if(!own){error=MANUAL_NO_MEMORY_TEXT;return false;}
   for(have=0;have<Slots;++have)slots[have].pixels=own.get()+have*TilePixels;
  }
  return true;
 }
 // The same page was read ahead somewhere else: what is there is taken over. (After prepare(): the small store takes what the view needs.)
 void take(const ManualTiles&a){
  if(!a.full||a.fullBytes!=fullBytes||a.readLevel>=a.finest)return;
  if(!full){
   for(int n=0;n<needed;++n){
    const Key k=needs[n];if(k.level<a.finest||find(k)>=0)continue;
    const int slot=place(k);if(slot<0)return;
    memcpy(slots[slot].pixels,a.full+offsets[k.level]-32+(k.y*((dimension(width,k.level)+63)/64)+k.x)*TilePixels*2,TilePixels*2);
   }
   return;
  }
  const uint32_t skip=offsets[a.finest]-32;memcpy(full+skip,a.full+skip,fullBytes-skip);
  for(int l=a.finest;l<4;++l)loaded[l]=true;
  received=fullBytes-skip;levelReceived=0;readLevel=a.finest-1;if(raw(readLevel))fseek(file,begins[readLevel],SEEK_SET);
 }
 int place(Key k){   // a slot the view does not need; -1: none
  int slot=0;while(slot<have&&wanted(slots[slot].key))++slot;
  if(slot==have)return -1;
  const Key old=slots[slot].key;
  if(old.level>=0)lookup[old.level][old.y*16+old.x]=-1;
  slots[slot].key=k;lookup[k.level][k.y*16+k.x]=slot;return slot;
 }
 bool raw(int l)const{return !packs||l>1;}                                // its tiles lie in the file as they are
 static int dimension(int n,int l){return (n+(1<<l)-1)>>l;}
 // The most tiles a screen shows of mip l at this scale, with the last mip.
 int most(int l,int scale)const{
  const auto across=[&](int screen,int n,int m){return std::min((dimension(n,m)+63)/64,(screen*256-1)/std::max(1,(scale<<m)*64)+2);};
  return across(256,width,l)*across(192,height,l)+((dimension(width,3)+63)/64)*((dimension(height,3)+63)/64);
 }
 int find(Key k)const{return k.level>=0&&k.level<4&&k.x>=0&&k.x<16&&k.y>=0&&k.y<16?lookup[k.level][k.y*16+k.x]:-1;}
 bool wanted(Key k)const{for(int i=0;i<needed;++i)if(needs[i]==k)return true;return false;}
 void prepare(const GameCover::View&v){
  needed=0;level=0;while(level<3&&((v.scale<<level)<192||level<least))++level;
  if(full)return;
  // Fewer tiles than a view at this scale can touch, wherever it stands: the next mip, for the whole scale, so that
  // panning never changes between two.
  while(level<3&&most(level,v.scale)>have)++level;
  // Last mip is always resident and covers gaps while zooming/panning.
  for(int y=0;y<(dimension(height,3)+63)/64;++y)for(int x=0;x<(dimension(width,3)+63)/64;++x)needs[needed++]={3,x,y};
  const int l=level;
  const auto tile=[l](int p,int n,bool end){
   const int mip=dimension(n,l);
   return std::clamp((std::clamp(p,0,n*256)*mip/n-(end?1:0))/256,0,mip-1)/64;
  };
  const int left=v.rasterLeft(),top=v.rasterTop();
  const int x0=tile(left,width,false),x1=tile(left+256*65536/v.scale,width,true);
  const int y0=tile(top,height,false),y1=tile(top+192*65536/v.scale,height,true);
  if(l!=3)for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){if(needed<MaxNeeds)needs[needed++]={l,x,y};}
 }
 bool complete()const{if(full)return received==fullBytes;for(int i=0;i<needed;++i)if(find(needs[i])<0)return false;return needed>0;}
 bool enough()const{return full?loaded[level]:complete();}   // for the view asked for last
 bool readable()const{return full?loaded[3]:complete();}
 // The coarsest picture is there: the page can be shown, if not clearly.
 bool coarse()const{if(full)return loaded[3];for(int i=0;i<needed;++i)if(needs[i].level==3&&find(needs[i])<0)return false;return needed>0;}
 // Use one complete mip for the whole repaint; a partially loaded fine mip
 // must not leave patches at a different scale along tile boundaries.
 int paintLevel()const{
  if(full){for(int l=level;l<4;++l)if(loaded[l])return l;return 3;}
  return complete()?level:3;
 }
 uint16_t texel(int l,int x,int y)const{
  if(x<0||y<0||x>=dimension(width,l)||y>=dimension(height,l))return 0x8c63;
  if(full){
   const uint32_t tile=(y/64)*((dimension(width,l)+63)/64)+x/64;
   const uint32_t offset=offsets[l]-32+(tile*TilePixels+(y%64)*64+x%64)*2;
   return full[offset]|uint16_t(full[offset+1])<<8;
  }
  const int slot=find({l,x/64,y/64});
  return slot>=0?slots[slot].pixels[(y%64)*64+x%64]:0xffff;
 }
 // Resolve a tiled scanline once per row, outside the weighted pixel loop.
 const uint8_t *row(int l,int y,int tileX)const{
  if(full){
   const uint32_t tile=(y/64)*((dimension(width,l)+63)/64)+tileX;
   return full+offsets[l]-32+tile*TilePixels*2+(y%64)*64*2;
  }
  const int slot=find({l,tileX,y/64});
  return slot>=0?reinterpret_cast<const uint8_t*>(slots[slot].pixels+(y%64)*64):nullptr;
 }
 // Tile `at` of a packed size; `on`: the ones after it are wanted next.
 bool unpack(int l,int at,bool on,uint16_t *to){
  if(!packed)return false;const int first=ManualPacked::number(width,height,l,0);
  return packed->whole(file,page,width,height,l,first+at,on?first+ManualPack::many(width,height,l)-1:first+at,to,in);
 }
 bool step(){
  if(error||!file)return false;
  if(full){
   if(received==fullBytes||readLevel<finest)return false;
   const uint32_t levelEnd=readLevel==3?fullBytes+32:offsets[readLevel+1];
   const uint32_t count=std::min(uint32_t(8192),levelEnd-offsets[readLevel]-levelReceived);
   uint8_t *const to=full+offsets[readLevel]-32+levelReceived;
   if(raw(readLevel)?fread(to,1,count,file)!=count:!unpack(readLevel,int(levelReceived/(TilePixels*2)),true,reinterpret_cast<uint16_t*>(to))){error="";return false;}
   seen(reinterpret_cast<uint16_t*>(full+offsets[readLevel]-32+levelReceived),count/2,filter);
   received+=count;levelReceived+=count;
   if(offsets[readLevel]+levelReceived==levelEnd){
    loaded[readLevel]=true;levelReceived=0;--readLevel;
    if(readLevel>=0 && raw(readLevel) && fseek(file,begins[readLevel],SEEK_SET)){error="";return false;}
   }
   return true;
  }
  for(int n=0;n<needed;++n){
   Key k=needs[n];if(find(k)>=0)continue;
   const int at=k.y*((dimension(width,k.level)+63)/64)+k.x;const uint32_t pos=begins[k.level]+at*TilePixels*2;
   const int slot=place(k);if(slot<0){error="Not enough memory.";return false;}
   if(raw(k.level)?fseek(file,pos,SEEK_SET)||fread(slots[slot].pixels,2,TilePixels,file)!=TilePixels:!unpack(k.level,at,false,slots[slot].pixels)){
    lookup[k.level][k.y*16+k.x]=-1;slots[slot].key={};             // it is not there: nobody may take what lies in it for the page
    error="";return false;}
   seen(slots[slot].pixels,TilePixels,filter);
   return true;
  }
  return false;
 }
 uint16_t sample(int x,int y)const{
  if(x<0||y<0||x>=width||y>=height)return 0x8c63;
  if(full){
   for(int l=level;l<4;++l)if(loaded[l]){
    const int px=x>>l,py=y>>l;
    const uint32_t tile=(py/64)*((dimension(width,l)+63)/64)+px/64;
    const uint32_t offset=offsets[l]-32+(tile*TilePixels+(py%64)*64+px%64)*2;
    return full[offset]|uint16_t(full[offset+1])<<8;
   }
   return 0xffff;
  }
  for(int l=level;l<=3;++l){const int px=x>>l,py=y>>l;const int slot=find({l,px/64,py/64});
   if(slot>=0)return slots[slot].pixels[(py%64)*64+px%64];}
  return 0xffff;
 }
};
