#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>
#include <string>
#include <cassert>

struct Loan { void *p; size_t bytes, charged; };
static Loan loans[8192];
static bool active; static size_t used, peak, cap, failures, largest;
static Loan *find(void *p) {for(auto &x:loans)if(x.p==p)return &x;return nullptr;}
static void *take(size_t n) {
    if(!active)return std::malloc(n?n:1);
    assert(n<=0xffffffffu-15u);
    // Conservative 32-bit chunk charge: 8-byte alignment plus 8-byte header.
    const size_t charged=(n+15u)&~size_t(7);
    if(charged>cap-used){++failures;if(n>largest)largest=n;return nullptr;}
    void *p=std::malloc(n?n:1);assert(p);
    for(auto &x:loans)if(!x.p){x={p,n,charged};used+=charged;if(used>peak)peak=used;return p;}
    std::abort();
}
static void drop(void *p) {if(!p)return;for(auto &x:loans)if(x.p==p){used-=x.charged;x={};break;}std::free(p);}
void *operator new(size_t n){if(void *p=take(n))return p;throw std::bad_alloc();}
void *operator new[](size_t n){return ::operator new(n);}
void operator delete(void *p) noexcept{drop(p);} void operator delete[](void *p) noexcept{drop(p);}
void operator delete(void *p,size_t) noexcept{drop(p);} void operator delete[](void *p,size_t) noexcept{drop(p);}
void *lodepng_malloc(size_t n){return take(n);} void lodepng_free(void *p){drop(p);}
void *lodepng_realloc(void *p,size_t n){
    if(!p)return take(n); if(!n){drop(p);return nullptr;}
    Loan *x=find(p);assert(x);const size_t old=x->bytes;
    if(n<=old){x->bytes=n;return p;} // no optimistic shrink credit
    void *q=take(n);if(!q)return nullptr;std::memcpy(q,p,old);drop(p);return q;
}
#include "common/inifile.h"
#include "common/homeSettingsStore.h"
#include "homeGuestRuntime.h"
#include "home_settings_service.h"
#include <cassert>
#include <cstdio>
#include <cstring>
static HomeGuestBoot boot;
static HsvSettingsMap map;
static HgsRecordWork work;
static unsigned char sectors[512][512];
static unsigned prefix=512, writes, failRead, reads, readyFailure;
static int readRecord(void*,uint32_t lba,uint8_t*out){assert(lba>=1000&&lba<1512);if(++reads==failRead)return 0;memcpy(out,sectors[lba-1000],512);return 1;}
static int writeRecord(void*,uint32_t lba,const uint8_t*in){assert(lba>=1000&&lba<1512);++writes;memcpy(sectors[lba-1000],in,prefix);return prefix==512;}
static int ready(void*){return !readyFailure;}
static HgsRecordIo io={nullptr,readRecord,writeRecord,ready};
extern "C" bool hgSdBusy(){return readyFailure != 0;}
extern "C" const HomeGuestBoot *hgBoot(){return &boot;}
extern "C" uint32_t hgSettingsRecord(unsigned op,unsigned index,void*record){
 if(!boot.settingsRecords)return HGA_SD_WRITES_OFF;
 if(op==HGS_SD_READ){if(index>=512)return HGA_SD_BAD_REQUEST;if(!ready(nullptr))return HGS_SD_UNCERTAIN;return readRecord(nullptr,map.sectors[index],(uint8_t*)record)?HGA_SD_OK:HGA_SD_IO_ERROR;}
 assert(op==HGS_SD_COMMIT);memcpy(work.candidate,record,512);return hgsCommitRecord(&map,index,&work,&io);
}
static const char *path="sd:/_nds/TWiLightMenu/gamesettings/private-missing-title.nds.ini";

#include <memory>
#include "common/lodepng.h"
#include "graphics/FontGraphic.h"
#include "gameCaseTrayCache.h"
#include "gameCaseItem.h"
bool themePackTakeFont(FontGraphic&,const char*){return false;}
void themePackRecordFont(const FontGraphic&,const char*){}
#include "details-store.inc"
const char *const testKeys[29] = {
    "DIRECT_BOOT", "DSI_MODE", "PHAT_COLORS", "LANGUAGE", "REGION", "SAVE_NUMBER", "RAM_DISK",
    "BOOST_CPU", "BOOST_VRAM", "CARD_READ_DMA", "ASYNC_CARD_READ", "BOOTSTRAP_FILE", "WIDESCREEN",
    "DSIWARE_BOOTER", "USE_BOOTSTRAP", "FC_GAME_LOADER", "SAVE_RELOCATION",
    "REMAPPED_KEY_A", "REMAPPED_KEY_B", "REMAPPED_KEY_SELECT", "REMAPPED_KEY_START",
    "REMAPPED_KEY_RIGHT", "REMAPPED_KEY_LEFT", "REMAPPED_KEY_UP", "REMAPPED_KEY_DOWN",
    "REMAPPED_KEY_R", "REMAPPED_KEY_L", "REMAPPED_KEY_X", "REMAPPED_KEY_Y"
};


#include "common/homeBoxArtPixels.h"
#include "graphics/navSheetQueue.h"
#include <algorithm>
static FontGraphic *smallFont,*largeFont;
static int calcSmallFontWidth(std::u16string_view s){return smallFont->calcWidth(s);}
static int calcLargeFontWidth(std::u16string_view s){return largeFont->calcWidth(s);}
struct Settings {bool secondaryDevice=false;} settings;
static Settings &ms(){return settings;}
static char gameTid[1][5]={"A2DE"};
#define CURPOS 0
#define HG_HOST_TEST
#include "common/homeGuestFixed.h"
static_assert(HG_GUEST_VALUE(false,true), "Home must use the real cached-font selection");
#include "overview-wrap.inc"
#include "option-rows.inc"
static uint16_t background[256*192],caseCover[128*128];
static unsigned draws;
static void drawQueue(std::list<TextEntry>& text,FontGraphic &reading){
 navLayoutSheetText(text,smallFont,largeFont,&reading,true,false);
 for(const auto &e:text){(e.large?largeFont:smallFont)->print(e.x,e.y,false,e.message,e.align,e.palette,false,e.control,e.scale);++draws;}
 text.clear();
}
static void report(const char *phase){printf("%s used=%zu peak=%zu remaining=%zu failures=%zu\n",phase,used,peak,cap-used,failures);fflush(stdout);assert(!failures);}
int main(int argc,char **argv){
 assert(argc==4||argc==5);const bool eager=argc==5;
 FontGraphic small(argv[2],true),large(argv[3],true);smallFont=&small;largeFont=&large;
 assert(sizeof(DetailsStore)==227144);cap=296912;
 boot.settingsRecords=256;work.enabled=1;map.magic=HGS_MAP_MAGIC;for(unsigned i=0;i<512;++i)map.sectors[i]=1000+i;map.crc=hgsMapCrc(&map);
 for(int pass=0;pass<3;++pass){
 active=true;
 {
  const std::string filename(255,'a');
  #include "overview-owners.inc"
  std::unique_ptr<unsigned char[]> protectedText(new unsigned char[256*192]);
  std::unique_ptr<DetailsStore> details;
  if(eager)details.reset(new DetailsStore); // retained rejecting R8 ordering
  report("METADATA_AND_TEXT");
  {std::vector<unsigned char> image;unsigned w=0,h=0;
   assert(!lodepng::decode(image,w,h,argv[1]));assert(w==128&&h==115&&image.size()==58880);
   std::unique_ptr<uint16_t[]> pixels(new uint16_t[w*h]);
   assert(homeBoxArtPixels(image.data(),image.size(),w,h,background,256*192,nullptr,pixels.get(),w*h));
   // The synchronous case-front copy owns its own resident destination.
   for(int y=0;y<128;++y)for(int x=0;x<128;++x)caseCover[y*128+x]=pixels[(y*h/128)*w+x*w/128];
   report("PNG_AND_CONVERSION");
  }
  {std::unique_ptr<uint16_t[]> staging(new uint16_t[34816]); // actual TexturePixels: 2 faces + spine
   std::fill(staging.get(),staging.get()+34816,0xA55A);report("SLEEVE");
  }
  details.reset(new DetailsStore);report("INTERIOR");
  auto render=[&]{
   std::list<TextEntry> text;
   for(size_t i=0;i<std::min(size_t(2),titleLines.size());++i)text.emplace_back(true,20,16+i*large.height(),titleLines[i],Alignment::left,FontPalette::regular);
   text.emplace_back(false,20,162,std::string_view("\xEE\x80\x80 Open"),Alignment::left,FontPalette::regular);
   text.emplace_back(false,0,162,std::string_view("\xEE\x80\x83 Options"),Alignment::center,FontPalette::regular);
   text.emplace_back(false,236,162,std::string_view("\xEE\x80\x81 Back"),Alignment::right,FontPalette::regular);
   drawQueue(text,readingFont);
   readingFont.print(20,44,false,metadata,Alignment::left,FontPalette::regular);
   for(size_t i=0;i<body.size();++i)readingFont.print(20,64+(i%6)*13,false,body[i],Alignment::left,FontPalette::regular);
   memcpy(protectedText.get(),FontGraphic::textBuf[0],256*192);
  };
  render();report("DETAILS_WRAP_LAYOUT_DRAW");
  for(int reopen=0;reopen<3;++reopen){
   protectedText.reset(); // exact production dead snapshot phase before options
   {
    const std::string filenameForInfo=filename,dirContName=filename,argumentFilename=filename;
    const std::string longPath=std::string("sd:/_nds/TWiLightMenu/gamesettings/")+filename+".ini";
    CIniFile options(longPath);
    for(unsigned i=0;i<29;++i)options.SetInt("GAMESETTINGS",testKeys[i],0);
    for(const auto &row:optionRows){
     std::list<TextEntry> text;
     text.emplace_back(false,16,66,dirContName,Alignment::left,FontPalette::dialog);
     text.emplace_back(false,16,80,std::string_view("SDK ver: 5.0"),Alignment::left,FontPalette::dialog);
     text.emplace_back(false,240,80,std::string_view("TID: A2DE"),Alignment::right,FontPalette::dialog);
     text.emplace_back(false,16,160,std::string_view("40/9999"),Alignment::left,FontPalette::dialog);
     text.emplace_back(false,16,98,std::string_view(">"),Alignment::left,FontPalette::dialog);
     // Four visible rows, each using this actual production branch's words.
     // Exhausting every branch also covers labels longer than the NSMB rows.
     for(int i=0;i<4;++i){text.emplace_back(false,row.center?0:24,98+i*14,std::string_view(row.label),row.center?Alignment::center:Alignment::left,FontPalette::dialog);
      if(!row.center)text.emplace_back(false,232,98+i*14,std::string_view(row.value),Alignment::right,FontPalette::dialog);}
     drawQueue(text,readingFont);
    }
    assert(homeSettingsSave(options,longPath)==1);
    options.SetInt("GAMESETTINGS","LANGUAGE",1+(pass*3+reopen)%7);prefix=20;
    assert(homeSettingsSave(options,longPath)==0);assert(*homeSettingsError());
    {CIniFile reopened(longPath);assert(reopened.GetInt("GAMESETTINGS","LANGUAGE",-9)==0);}
    prefix=512;assert(homeSettingsSave(options,longPath)==1);
    {CIniFile reopened(longPath);assert(reopened.GetInt("GAMESETTINGS","LANGUAGE",-9)==1+(pass*3+reopen)%7);}
    report("OPTIONS_ALL_ROWS_SAVE_FAIL_RETRY");
   }
   protectedText.reset(new unsigned char[256*192]);render();report("RETURN_DETAILS");
  }
 }
 assert(used==0&&failures==0);active=false;
 }
 printf("PASS bounded production-owner replay: peak=%zu cap=%zu margin=%zu, %u queued text draws; actual metadata/wrap/cache/layout/decoder/converter/store; three reopen cycles and nine options transactions; libc/fileIO reserved16384 separately\n",peak,cap,cap-peak,draws);
}
