#include <nds.h>
#include <cstdio>
#include <cstring>
#include <list>
#include <map>
#include <array>
#include <vector>
#include <string>
#include <string_view>
#define private public
#include "FontGraphic.h"
#undef private
#include "navSheetQueue.h"
#include "navRenameLayout.h"
#include "rename_languages.inc"
// This standalone font harness has no prepared Home theme pack. Exercise the
// real NFTR reader for both cached and uncached modes.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}
static int failures=0,checks=0;
static void check(bool ok,const std::string &why) {
 ++checks;if(!ok){if(failures<35)printf("FAIL %s\n",why.c_str());++failures;}
}
int main(int argc,char **argv) {
 if(argc!=3)return 2;
 std::string root=argv[1];
 const std::string path=argv[2];
 for(bool cached:{false,true}) {
  FontGraphic small(path.c_str(),cached),compact((root+"/romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr").c_str(),false);
  printf("font %s height=%d compact=%d\n",path.c_str(),small.height(),compact.height());
  auto measure=[&](std::u16string_view s){return small.calcWidth(s);};
  auto tiny=[&](std::u16string_view s){return compact.calcWidth(s);};
  auto utf=[](std::string_view s){return FontGraphic::utf8to16(s);};
  auto audit=[&](const std::string &id,const auto &runs) {
   std::vector<bool> used(256*192);
   for(const auto &run:runs) {
    FontGraphic &font=run.compact?compact:small;
    check(font.calcWidth(run.text)<=run.bounds.right-run.bounds.left,id+" whole text fits width");
    std::list<TextEntry> queue;queue.emplace_back(false,run.x,run.y,run.text,Alignment::left,FontPalette::dialog);queue.back().compact=run.compact;
    navLayoutSheetText(queue,&small,&small,&compact);
    const auto &e=queue.front();
    check(e.message==run.text,id+" shared fitter preserved every character");
    check(e.x==run.x && e.y==run.y,id+" shared fitter preserved authored position");
    memset(FontGraphic::textBuf[0],0,256*192);
    font.print(e.x,e.y,false,e.message,e.align,e.palette);
    bool outside=false,overlap=false,ink=false;
    for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(FontGraphic::textBuf[0][y*256+x]) {
     ink=true;outside|=!NavSheet::contains(run.bounds,x,y);overlap|=used[y*256+x];used[y*256+x]=true;
    }
    check(!outside,id+" pixels inside text slot");check(!overlap,id+" no overlap");
    check(ink || run.text.empty() || run.text.find_first_not_of(u' ')==run.text.npos,id+" nonempty label visible");
   }
  };
  for(const auto &l:locales) {
   for(size_t i=1;i<l.size();++i) {
    const auto text=utf(l[i]);
    for(size_t j=0;j<text.size();++j) {
     const auto c=small.arabicForm(text[j],j?text[j-1]:0,j+1<text.size()?text[j+1]:0);
     if(c=='\n')continue;
     check(small.fontMap[small.getCharIndex(c)]==c,l[0]+" glyph coverage U+"+std::to_string(c));
    }
   }
   const std::vector<std::string> names={"Pokemon","Nintendo DS",l.back(),"日本語 Ελληνικά Кириллица — a very long original folder name"};
   NavRename::Editor e(names);
   for(bool caps:{false,true})for(bool symbols:{false,true}) {
    auto keys=NavRename::keys(caps,symbols,names,"\xee\x80\x81 "+l[6],"\xee\x80\x83 "+l[2]);
    for(unsigned age:{0u,100u,260u})audit(l[0]+" keyboard",NavRename::layout(l[1],e.field,keys,{},0,age,false,small.height(),compact.height(),measure,tiny,utf));
   }
   e.field.text=names.back();
   for(unsigned age:{0u,100u,260u})for(bool selected:{false,true}) {
    e.field.selectedAll=selected;
    const auto keys=NavRename::keys(false,false,names,"\xee\x80\x81 "+l[6],"\xee\x80\x83 "+l[2]);
    audit(l[0]+" long name",NavRename::layout(l[1],e.field,keys,{},0,age,false,small.height(),compact.height(),measure,tiny,utf));
   }
   for(bool carry:{false,true}) {
    const std::vector<NavRename::Key> actions={{{20,77,236,100},l[1],NavRename::Save},{{20,108,236,131},carry?l[7]+" / "+l[8]:l[5],NavRename::MenuOptions},{{20,157,236,177},"\xee\x80\x81 "+l[6],NavRename::Cancel}};
    audit(l[0]+" menu",NavRename::layout(l[9],e.field,actions,{},0,0,true,small.height(),compact.height(),measure,tiny,utf));
   }
   const std::vector<NavRename::Key> refused={{{20,157,125,177},"\xee\x80\x81 "+l[6],NavRename::Cancel},{{131,157,236,177},"\xee\x80\x80 "+l[3],NavRename::Save}};
   for(size_t i=10;i<l.size();++i) {
    const auto full=utf(l[i]+" "+names.back()+" "+std::string(180,'W'));
    const auto reason=NavRename::lines(full,204,measure);std::u16string reconstructed;
    for(const auto &line:reason)reconstructed+=line;
    std::u16string normalized=full;normalized.erase(std::remove(normalized.begin(),normalized.end(),u'\n'),normalized.end());
    check(reconstructed==normalized,l[0]+" lossless refusal pages");
    for(size_t page=0;page<(reason.size()+NavRename::LinesPerPage-1)/NavRename::LinesPerPage;++page)
     audit(l[0]+" refusal",NavRename::layout(l[4],e.field,refused,reason,page,0,false,small.height(),compact.height(),measure,tiny,utf));
   }
  }
  // Deliberately overlong fixed text must be detected, not silently shortened.
  const auto bad=NavRename::layout(std::string(100,'W'),NavRename::Field(),{}, {},0,0,false,small.height(),compact.height(),measure,tiny,utf);
  check(measure(bad[0].text)>bad[0].bounds.right-bad[0].bounds.left,"negative control: fixed-label overflow detected");
 }
 printf("%s rename real fonts: %zu locales, cached and uncached font, %d checks, %d failures; fixed labels intact, lossless refusal pages\n",failures?"FAIL":"PASS",locales.size(),checks,failures);
 return failures?1:0;
}
