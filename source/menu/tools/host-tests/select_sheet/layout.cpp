#include <nds.h>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <vector>
#include <string>
#include <cstring>
#include "navSelectSheet.h"
#include "navSelectSheetText.h"
#include "fixtures.hpp"
using namespace NavSelectSheet;
// Exercise direct NFTR loading; Home theme packs are covered by theme_pack_test.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}
int main(int argc,char**argv){
 if(argc!=3)return 2;FontGraphic small(argv[1],false),compact(argv[2],false);unsigned cases=0;
 auto testPage=[&](const PageData &p,Page kind,int count,const char **values,Style style,bool rtl){
  Layout l=layout(style,kind,count);TextRun runs[5],vruns[5];std::u16string words[5],vals[5];
  for(int i=0;i<count;++i){words[i]=FontGraphic::utf8to16(p.words[i]);if(values)vals[i]=FontGraphic::utf8to16(values[i]);}
  for(int i=0;i<count&&l.icons;++i)if(!fitText(words[i],168,small,compact).font)l.icons=false;
  l.labelX=l.icons?58:23;l.valueRight=233;
  for(int i=0;i<count;++i){
   vruns[i]=fitText(vals[i],120,small,compact);
   runs[i]=fitText(words[i],l.valueRight-l.labelX-(values&&!vals[i].empty()?vruns[i].width+12:0),small,compact);
  }
  auto title=FontGraphic::utf8to16(p.title),hint=FontGraphic::utf8to16(p.hint),foot=std::u16string(u"\uE001 Back   \uE000 Select   \uE003 Preferences");
  if(kind==Page::Preferences)foot=u"\uE07E Change   \uE000 Open   \uE001 Back";
  auto hr=fitText(title,210,small,compact),sr=fitText(hint,210,small,compact),fr=fitText(foot,216,small,compact);
  bool two=!hint.empty()&&hr.width+sr.width+12>210;if(two)twoLineHeader(l);
#ifdef NEGATE_HEADER_GRID
  if(two)for(int i=0;i<5;++i)l.axis[i]=54+26*i;
#endif
  std::array<uint8_t,256*192> page{};uint8_t scratch[256*24];
  auto add=[&](const std::u16string &s,TextRun run,int anchor,int axis,Alignment align,const char *kind){
   if(!run.font){std::fprintf(stderr,"missing face %s %s\n",p.lang,kind);std::exit(1);}
   std::memset(FontGraphic::textBuf[0],0,256*192);
   if(!paintText(s,run,anchor,axis,scratch,FontPalette::dialog,align)){std::fprintf(stderr,"cannot paint %s %s\n",p.lang,kind);std::exit(1);}
   int left=256,right=-1,top=192,bottom=-1;
   for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(FontGraphic::textBuf[0][y*256+x]){
    if(page[y*256+x]){std::fprintf(stderr,"overlap %s %s (%d,%d)\n",p.lang,kind,x,y);std::exit(1);}
    page[y*256+x]=FontGraphic::textBuf[0][y*256+x];
    left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);
   }
   if((align==Alignment::left&&left!=anchor)||(align==Alignment::right&&right!=anchor-1)||(align==Alignment::center&&left!=(256-(right-left+1))/2)||top<14||bottom>191){std::fprintf(stderr,"grid %s %s (%d,%d,%d,%d)\n",p.lang,kind,left,right,top,bottom);std::exit(1);}
  };
  add(title,hr,rtl?233:23,l.header,rtl?Alignment::right:Alignment::left,"title");
  if(!hint.empty())add(hint,sr,rtl?23:233,two?36:l.header,rtl?Alignment::left:Alignment::right,"new-folder");
  for(int i=0;i<count;++i){
   if(l.top(i)<14 || l.bottom(i)>=170){std::fprintf(stderr,"band crosses frame %s row%d\n",p.lang,i);std::exit(1);}
   add(words[i],runs[i],rtl?256-l.labelX:l.labelX,l.axis[i],rtl?Alignment::right:Alignment::left,"row");
   if(values&&!vals[i].empty())add(vals[i],vruns[i],rtl?256-l.valueRight:l.valueRight,l.axis[i],rtl?Alignment::left:Alignment::right,"value");
  }
  add(foot,fr,0,181,Alignment::center,"footer");++cases;
 };
 for(const auto &p:pages)for(auto style:{Style::Glide,Style::Spring})for(bool rtl:{false,true})
  testPage(p,Page::Menu,p.words[4][0]?5:4,nullptr,style,rtl);
 const unsigned menuCases=cases;
 // Preferences is currently English in every locale. Exercise every value,
 // an optional fourth row, both directions and actual theme faces.
 for(const char *start:{"Recent","Folders","Last used"})for(const char *preview:{"Gameplay","Game case","Cover"})
 for(const char *sound:{"On","Off"})for(const char *link:{"On","Off"})for(bool dev:{false,true}){
  PageData p={"preferences","Preferences","",{"Start screen","Preview","Preview sound",nullptr,nullptr}};
  const char *values[5]={start,preview,sound,nullptr,nullptr};int count=3;
  if(dev){p.words[count]="One more";values[count++]=link;}
  for(auto style:{Style::Glide,Style::Spring})for(bool rtl:{false,true})testPage(p,Page::Preferences,count,values,style,rtl);
 }
 // The shared Home menu has a restricted item list and transient Preferences.
 for(auto style:{Style::Glide,Style::Spring})for(bool rtl:{false,true}){
  PageData home={"home","SELECT menu","",{"Preferences",nullptr,nullptr,nullptr,nullptr}};
  testPage(home,Page::Menu,1,nullptr,style,rtl);
  home.words[0]="Back";testPage(home,Page::Menu,1,nullptr,style,rtl);
  for(const auto &prefs:homePages)
  for(const char *start:{"Recent","Folders","Last used"})for(const char *preview:{"Game case","Cover"})for(const char *sound:{"On","Off"}) {
   const char *values[]={start,preview,sound,nullptr,nullptr};
   testPage(prefs,Page::Preferences,3,values,style,rtl);
  }
 }
 if(fitText(u"\uFFFF",210,small,compact).font){std::fprintf(stderr,"missing glyph silently accepted\n");return 1;}
 std::printf("PASS %u full pages (%u menu, %u Preferences); exact ink anchors, whole covered runs, no overlaps, band/frame clearance\n",cases,menuCases,cases-menuCases);
}
