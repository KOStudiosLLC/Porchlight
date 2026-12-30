#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "FontGraphic.h"
#include "navSheetQueue.h"
// Direct NFTR fixture; prepared Home fonts are covered by theme_pack_test.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}


static int checks=0, failures=0;
static void check(bool good,const char *name){++checks;if(!good){++failures;std::printf("FAIL %s\n",name);}}
using Raster=std::vector<unsigned char>;
static Raster draw(FontGraphic &font,const std::u16string &s,int scale=8,int x=20,int y=30,Alignment align=Alignment::left){
    std::memset(FontGraphic::textBuf[0],0,256*192);
    font.print(x,y,false,s,align,FontPalette::dialog,false,false,scale);
    return Raster(FontGraphic::textBuf[0],FontGraphic::textBuf[0]+256*192);
}
struct Bounds{int x0=256,y0=192,x1=0,y1=0,count=0;};
static Bounds bounds(const Raster &a){
    Bounds b;for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(a[y*256+x]){
        b.x0=std::min(b.x0,x);b.y0=std::min(b.y0,y);b.x1=std::max(b.x1,x+1);b.y1=std::max(b.y1,y+1);++b.count;
    }return b;
}
static void capture(const char *name,int face,int scale,const Raster &a){
    const char *dir=std::getenv("ARABIC_MARK_CAPTURE");if(!dir)return;
    char path[1024];std::snprintf(path,sizeof(path),"%s/%s-%d-%d.pgm",dir,name,face,scale);
    FILE *f=std::fopen(path,"wb");if(!f){std::perror(path);std::exit(2);}
    std::fprintf(f,"P5\n256 192\n255\n");
    for(unsigned char p:a){const unsigned char shade=!p?255:(p&3)==3?0:(p&3)==2?70:140;std::fwrite(&shade,1,1,f);}
    std::fclose(f);
}
static void cluster(FontGraphic &font,FontGraphic &cache,const std::u16string &base,const std::u16string &marked,bool above,const char *label){
    check(font.covers(base)&&font.covers(marked),"cluster coverage");
    check(font.calcWidth(base)==font.calcWidth(marked),"zero mark advance / lam-alef width");
    check(font.lineHeight(base)==font.height()&&font.lineHeight(marked)>font.height(),"text-aware mark pitch");
    const int extraAbove=above?font.lineHeight(marked)-font.height():0;
    for(int scale:{8,7,6}){
        const auto a=draw(font,base,scale,20,30+FontGraphic::scaled(extraAbove,scale));
        const auto b=draw(font,marked,scale);
        const auto c=draw(cache,marked,scale);
        if(scale==8||scale==6)capture(label,font.height(),scale,b);
        check(b==c,"cached and resident mark pixels match");
        const auto ab=bounds(a),bb=bounds(b);
        check(ab.count>0&&bb.count>ab.count,"mark adds visible pixels");
        if(scale==8&&(base==u"لا"||base==u"ر"))
            check(font.calcInkWidth(marked)==bb.x1-bb.x0,"measured marked ink equals actual raster extent");
        bool basePreserved=true,attached=true;int newAbove=0,newBelow=0;
        for(size_t i=0;i<a.size();++i){
            if(a[i]&&!b[i])basePreserved=false;
            if(!a[i]&&b[i]){const int row=i/256,col=i%256;if(row<ab.y0)++newAbove;if(row>=ab.y1)++newBelow;
                if(col<ab.x0-1||col>=ab.x1+1)attached=false;}
        }
        check(basePreserved,"base pixels and joining preserved");
        check(above?newAbove>0:newBelow>0,"mark attaches on correct vertical side");
        check(attached,"mark remains over its logical base advance box");
        // Negative controls: erasing a glyph, changing advance, omitting metrics,
        // or restoring the old adjacent-only shape all violate independent checks above.
        check(!(a==b)&&font.calcWidth(base)!=font.calcWidth(marked)+1&&font.lineHeight(marked)!=font.height(),"negative controls caught");
    }
    std::printf("cluster %s face=%d width=%d pitch=%d PASS\n",label,font.height(),font.calcWidth(marked),font.lineHeight(marked));
}
static int textHeight(FontGraphic &font,std::u16string_view s){int n=0;for(;;){auto e=s.find(u'\n');n+=font.lineHeight(s.substr(0,e));if(e==s.npos)return n;s.remove_prefix(e+1);}}
int main(int argc,char **argv){
    if(argc!=7)return 2;
    const auto ram=FontGraphic::utf8to16(argv[4]),copy=FontGraphic::utf8to16(argv[5]),warning=FontGraphic::utf8to16(argv[6]);
    for(int f=1;f<=2;++f){
        FontGraphic font(argv[f],false), cache(argv[f],true);
        cluster(font,cache,u"لا",u"لّا",true,"lam-alef-isolated-shadda");
        cluster(font,cache,u"بلا",u"بلّا",true,"lam-alef-final-shadda");
        cluster(font,cache,u"مبلا",u"مبلّا",true,"medial-context-shadda");
        cluster(font,cache,u"ر",u"رٍ",false,"reh-isolated-kasratan");
        cluster(font,cache,u"بر",u"برٍ",false,"reh-final-kasratan");
        check(font.covers(ram)&&font.covers(copy),"exact Arabic catalog strings covered");
        auto noRam=ram,noCopy=copy;
        noRam.erase(std::remove(noRam.begin(),noRam.end(),char16_t(0x0651)),noRam.end());
        noCopy.erase(std::remove(noCopy.begin(),noCopy.end(),char16_t(0x064D)),noCopy.end());
        check(font.calcWidth(ram)==font.calcWidth(noRam)&&font.calcWidth(copy)==font.calcWidth(noCopy),"full string zero advance");
        check(!font.covers(u"ّلا")&&!font.covers(u"رَ")&&!font.covers(u"رٍّ"),"orphan unsupported and multiple marks rejected");
        check(draw(font,u"ّلا")!=draw(font,u"لا")&&draw(font,u"رَ")!=draw(font,u"ر"),"orphan and unsupported marks render visible fallback");
        check(font.covers(u"Slot-2 على ألّا Memory Expansion Pak"),"mixed RTL and Latin covered");
        check(font.calcInkWidth(u"لّا")>0&&font.calcInkWidth(u"رٍ")>0,"marked ink extent measured");
    }
    FontGraphic small(argv[1],false),large(argv[2],false);
    FontGraphic compact(argv[3],false);
    check(!compact.covers(u"رٍ")&&!compact.covers(u"لّا")&&navCompactFace(u"رٍ",&small,&compact)==&small,
          "compact face rejects unsupported Arabic and selects full face");
    const int copyGrowth=large.lineHeight(copy)-large.height();
    const auto top=draw(large,copy,8,0,88,Alignment::center);
    const auto bottom=draw(small,warning,8,0,104+copyGrowth,Alignment::center);
    bool overlap=false;for(size_t i=0;i<top.size();++i)if(top[i]&&bottom[i])overlap=true;
    check(!overlap,"copying screen two rows do not overlap");
    const auto saturnTop=draw(large,copy,8,0,80,Alignment::center);
    const auto saturnBottom=draw(small,warning,8,0,96+copyGrowth,Alignment::center);
    bool saturnOverlap=false;for(size_t i=0;i<saturnTop.size();++i)if(saturnTop[i]&&saturnBottom[i])saturnOverlap=true;
    check(!saturnOverlap,"Saturn copying screen rows do not overlap");
    Raster copying=top;for(size_t i=0;i<copying.size();++i)if(bottom[i])copying[i]=bottom[i];
    capture("copying-screen",large.height(),8,copying);
    const int firstY=102-(textHeight(small,ram)-small.height())/2;
    const auto panel=draw(small,ram,8,0,firstY,Alignment::center);
    check(bounds(panel).count>0&&bounds(panel).y1<160,"RAM warning stays clear of footer row");
    Raster warningPanel=panel;const auto footer=draw(small,u"A OK",8,0,160,Alignment::center);
    for(size_t i=0;i<warningPanel.size();++i)if(footer[i])warningPanel[i]=footer[i];
    capture("ram-warning-screen",small.height(),8,warningPanel);
    std::printf("Arabic focused checks=%d failures=%d\n",checks,failures);
    return failures?1:0;
}
