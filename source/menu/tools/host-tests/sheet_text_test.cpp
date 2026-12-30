#include <nds.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <list>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "navSheetQueue.h"
#include "navSelectMenuItems.h"
#include "navGameTitle.h"
#include "common/homeGuestFixed.h"
#define STRING(key, value) std::string STR_##key;
#include "language.inl"
#undef STRING
#define ARM9 1
#include "navFileOps.h"
#undef ARM9

// This harness loads NFTR files directly; no prepared Home theme pack exists.
bool themePackTakeFont(FontGraphic &, const char *) { return false; }
void themePackRecordFont(const FontGraphic &, const char *) {}

static int checks=0, failures=0, scenes=0, loss=0, outside=0, overlap=0, glyphs=0;
static bool probe=false;
static std::set<std::string> reported;
static std::list<TextEntry> text;
static FontGraphic *smallFont, *largeFont, *compactFont;
struct Item { std::string where, value; };
static std::map<std::string,std::map<std::string,Item>> catalogs;
static void check(bool ok,const char *what) { ++checks; if(!ok){++failures;std::printf("FAIL invariant: %s\n",what);} }
static std::string unescape(std::string_view s) {
    std::string out;
    for(size_t i=0;i<s.size();++i) {
        if(s[i]=='\\' && i+1<s.size()) {char c=s[++i];out+=c=='n'?'\n':c=='r'?'\r':c=='t'?'\t':c;}
        else out+=s[i];
    }
    return out;
}
static std::vector<std::string> fields(const std::string &s) {
    std::vector<std::string> out;size_t a=0;
    for(size_t i=0;i<=s.size();++i)if(i==s.size()||s[i]=='\t'){out.push_back(unescape(std::string_view(s).substr(a,i-a)));a=i+1;}
    return out;
}
static std::string escaped(std::string_view s) {
    std::string out;for(char c:s)if(c=='\n')out+="\\n";else if(c=='\t')out+="\\t";else if(c=='\r')out+="\\r";else out+=c;return out;
}
static void fail(const std::string &locale,const std::string &key,const std::string &where,const std::string &scene,const char *why,const std::u16string &value) {
    ++failures;
    const std::string id=locale+'\t'+key+'\t'+where+'\t'+scene+'\t'+why;
    if(!probe && reported.insert(id).second)std::printf("FAIL\t%s\nTEXT\t%s\n",id.c_str(),escaped(NavGameTitle::utf8(value)).c_str());
}
static std::string lookup(const std::string &locale,const std::string &key) {
    if(key.empty())return {};
    if(key[0]=='@')return key.substr(1);
    auto l=catalogs.find(locale);if(l==catalogs.end())return {};
    auto k=l->second.find(key);return k==l->second.end()?std::string{}:k->second.value;
}
static void setLocale(const std::string &locale) {
#define STRING(key, value) STR_##key=lookup(locale,#key);
#include "language.inl"
#undef STRING
}
static void printSmall(bool,int x,int y,std::u16string_view s,Alignment a=Alignment::left,FontPalette p=FontPalette::dialog) {text.emplace_back(false,x,y,s,a,p);}
static void printSmall(bool top,int x,int y,std::string_view s,Alignment a=Alignment::left,FontPalette p=FontPalette::dialog) {printSmall(top,x,y,FontGraphic::utf8to16(s),a,p);}
static void printLarge(bool,int x,int y,std::string_view s,Alignment a=Alignment::left,FontPalette p=FontPalette::dialog) {text.emplace_back(true,x,y,FontGraphic::utf8to16(s),a,p);}
static void printLarge(bool,int x,int y,std::u16string_view s,Alignment a=Alignment::left,FontPalette p=FontPalette::dialog) {text.emplace_back(true,x,y,s,a,p);}
static int calcSmallFontWidth(std::u16string_view s) {return smallFont->calcWidth(s);}
static int calcLargeFontWidth(std::u16string_view s) {return largeFont->calcWidth(s);}
static int smallFontHeight(){return smallFont->height();}
static int compactFontHeight(){return compactFont->height();}
static int calcCompactFontWidth(std::u16string_view s){return compactFont->calcWidth(s);}
static int calcSmallFontHeight(const std::string &s){return (1+std::count(s.begin(),s.end(),'\n'))*smallFontHeight();}
namespace TWLSettings { enum { EThemeSaturn=4, ESortRecent=1, ESortMostPlayed=2, ESortFileType=3, ESortCustom=4 }; }
struct Settings {int theme=0,sortMethod=0;bool gameSfx=true;};
static Settings settings;
static Settings &ms(){return settings;}
static void warning(const std::string &,const char *,int,const char *);
static std::string replaceAll(std::string,const std::string &,const std::string &);
#include "sheet_fixture.inc"

// A separate oracle: each original run owns its row until the next row at
// least six pixels below. Same-row peers must have disjoint ink, and every
// glyph must remain inside the declared screen/row/art bounds. The production
// fitter's own Rects are deliberately not used to decide its verdict.
static void audit(const std::string &locale,const std::string &scene,const std::vector<std::string> &keys={},bool icon=false,bool apply=true,bool preserve=true) {
    ++scenes;
    const auto before=text;
    if(apply && !(baselineLayout && scene=="SD error screen")) {
        if(baselineLayout)navLayoutBefore(text,smallFont,largeFont,compactFont,icon,locale=="ar"||locale=="he");
        else navLayoutSheetText(text,smallFont,largeFont,compactFont,icon,locale=="ar"||locale=="he");
    }
    check(before.size()==text.size(),"fitter retains every run");
    std::vector<unsigned char> occupied(256*192);
    std::vector<unsigned char> raster(256*192,255);
    if(icon)for(int y=24;y<56;++y)for(int x=locale=="ar"||locale=="he"?200:24;x<(locale=="ar"||locale=="he"?232:56);++x)occupied[y*256+x]=1;
    auto old=before.begin();size_t index=0;
    for(auto &e:text) {
        if(old==before.end())break;
        std::string key=index<keys.size()?keys[index]:scene;
        std::string where="production scene";
        if(index>=keys.size())for(const auto &v:catalogs[locale])if(FontGraphic::utf8to16(v.second.value)==old->message){key=v.first;break;}
        auto found=catalogs[locale].find(key);if(found!=catalogs[locale].end())where=found->second.where;
        auto bad=[&](const char *why){fail(locale,key,where,scene,why,old->message);};
        if(preserve && NavSheet::content(e.message)!=NavSheet::content(old->message)){++loss;bad("text shortened");}
        auto *font=e.compact?compactFont:e.large?largeFont:smallFont;
        if(!font->covers(e.message,e.control)){++glyphs;bad("font lacks a required glyph");}
        int bottom=178;
        for(const auto &next:before)if(next.y>=old->y+6)bottom=std::min(bottom,next.y);
        NavSheet::Rect box{16,std::max(16,old->y),240,bottom};
        if(old->align==Alignment::left)box.left=std::max(box.left,old->x);
        if(old->align==Alignment::right)box.right=std::min(box.right,old->x);
        bool out=false,hit=false;int ink=0,outX=0,outY=0;
        memset(FontGraphic::textBuf[0],0,256*192);
        font->print(e.x,e.y,false,e.message,e.align,e.palette,false,e.control,e.scale);
        for(int y=0;y<192;++y)for(int x=0;x<256;++x)if(FontGraphic::textBuf[0][y*256+x]) {
            ++ink;if(!NavSheet::contains(box,x,y)){out=true;outX=x;outY=y;}hit|=occupied[y*256+x]!=0;occupied[y*256+x]=1;
            raster[y*256+x]=255-(FontGraphic::textBuf[0][y*256+x]&3)*85;
        }
        if(out){++outside;bad("ink outside its row/box");if(std::getenv("SHEET_TEXT_VERBOSE"))std::printf("OUT %s %s at %d,%d box %d,%d,%d,%d font %d scale %d run %d,%d\n",locale.c_str(),key.c_str(),outX,outY,box.left,box.top,box.right,box.bottom,font->height(),e.scale,e.x,e.y);}
        if(hit){++overlap;bad("ink overlaps another run/art");}
        if(scene=="cheat note")for(int i=169*256;i<192*256;++i)if(FontGraphic::textBuf[0][i]){bad("ink on the keyline (row 170)");break;}
        if(!ink && !NavSheet::content(old->message).empty())bad("nonempty run disappeared");
        // Width/height also catch characters silently rejected by print's
        // screen bounds checks; a pixel-only check cannot see missing ink.
        std::u16string_view remaining=e.message;
        do {
            const auto end=remaining.find(u'\n');
            if(FontGraphic::scaled(font->calcWidth(remaining.substr(0,end),e.control),e.scale)>box.right-box.left)bad("advance exceeds box width");
            if(end==remaining.npos)break;
            remaining.remove_prefix(end+1);
        } while(!remaining.empty());
        ++old;++index;
    }
    static std::set<std::string> captures;
    const char *destination=std::getenv("SHEET_TEXT_CAPTURE");
    if(destination && !probe && (scene=="card format"||locale=="en"||locale=="ar"||locale=="he"||locale=="ja"||locale=="kk"||locale=="zh-CN") && (scene=="card format"||scene=="per-game row"||scene=="preferences"||scene=="Home preferences"||scene=="SD error screen"||scene=="game sheet/delete")) {
        std::string id=locale+"-"+scene;std::replace(id.begin(),id.end(),'/','-');std::replace(id.begin(),id.end(),' ','-');
        if(captures.insert(id).second){std::ofstream out(std::string(destination)+"/"+id+".pgm",std::ios::binary);out<<"P5\n256 192\n255\n";out.write(reinterpret_cast<const char*>(raster.data()),raster.size());}
    }
    text.clear();
}
static void warning(const std::string &locale,const char *key,int y,const char *) {
    // titleUpdate's game title and icon are above these warning bodies.
    if(y>=56)printLarge(false,0,24,"Game",Alignment::center);
    printSmall(false,0,y,lookup(locale,key),Alignment::center);
    const bool format=!strcmp(key,"BAD_CLUSTER_SIZE");   // comes once per card: nothing to switch off
    printSmall(false,0,160,format?STR_B_BACK+"  "+STR_A_OK:STR_B_A_OK_X_DONT_SHOW,Alignment::center);
    audit(locale,format?"card format":"warning",{},y>=56);
}
static std::string replaceAll(std::string s,const std::string &from,const std::string &to) {
    size_t at=0;while((at=s.find(from,at))!=s.npos){s.replace(at,from.size(),to);at+=to.size();}return s;
}
static void auditPrompt(const std::string &locale,const std::string &scene,const std::string &key,
                        const std::string &body,const std::vector<std::string> &choices,int selected,const std::string &detail={}) {
    const auto original=FontGraphic::utf8to16(body);
    TextEntry planned(false,18,32,original,Alignment::left,FontPalette::dialog);
    const unsigned pages=baselineLayout?1:navFitPromptBody(planned,smallFont,largeFont,compactFont,{18,32,238,detail.empty()?108:84},0);
    std::u16string combined;
    for(unsigned page=0;page<pages;++page){
        vblankCount=page*300;
        filePrompt(original,choices,selected,detail);
        if(!text.empty())combined+=text.front().message;
        if(!baselineLayout)check(choices.size()==1||(text.size()>choices.size()&&text.back().message.substr(2)==FontGraphic::utf8to16(choices.back())),"a question's choices are on its page");
        audit(locale,scene,{key});
        // One that only says something, in a look without the strip: its key stands at the page's foot.
        if(!baselineLayout&&choices.size()==1)for(const char16_t *close:{static_cast<const char16_t *>(nullptr),u"\uE000 Restart"}){
            filePrompt(original,choices,selected,detail,close);
            check(text.back().y!=160,"with the strip nothing stands at the page's foot");text.clear();
            footerThere=false;filePrompt(original,choices,selected,detail,close);footerThere=true;
            check(text.back().y==160&&text.back().message==(close?close:u"\uE001 Close"),"without the strip the page names its key");
            audit(locale,scene,{key});
        }
    }
    if(NavSheet::content(original)!=NavSheet::content(combined))fail(locale,key,"fileBrowse.cpp:navFileOpsQuestion",scene,"prompt pages lost words",original);
}
static void perGame(const std::string &locale,const std::vector<std::string> &row,int y) {
    const bool rtl=locale=="ar"||locale=="he";
    auto first=lookup(locale,row[0])+row[1],second=lookup(locale,row[2])+row[3];
    const auto start=rtl?Alignment::right:Alignment::left,end=rtl?Alignment::left:Alignment::right;
    auto queue=[&](int Y,int pitch) {
        // The pointer is no text any more: it is drawn left of the label (columns 20 to 24), which starts at 30.
        printCompact(false,row[4]=="center"?0:rtl?226:30,Y,first,row[4]=="center"?Alignment::center:start,FontPalette::dialog);
        if(!second.empty())printCompact(false,rtl?20:236,Y,second,end,FontPalette::dialog);
        if(Y==94){printCompact(false,30,Y+pitch,"Next row",Alignment::left,FontPalette::dialog);printCompact(false,236,Y+pitch,"9",Alignment::right,FontPalette::dialog);}
        printSmall(false,20,153,"40/40");printSmall(false,236,153,STR_X_CHEATS_B_BACK,Alignment::right);
    };
    queue(y,15);
    if(!baselineLayout && navSheetRowsNeedMoreRoom(text,smallFont,largeFont,compactFont,94,153,rtl)) {
        text.clear();queue(y==94?94:124,30);
    }
    audit(locale,"per-game row",{row[0],row[2]});
}
static void prompts(const std::string &locale) {
    const std::string name="Super Princess Peach 日本語 العربية עברית";
    const std::string detail="Super Princess Peach 日本語 العربية עברית.nds\nSuper Princess Peach — A very long duplicate title Ελληνικά Кириллица (USA) (En,Fr,De,Es,It).nds";
    std::string cjk,extended;for(int i=0;i<255;++i){cjk+="日";extended+="Ә";}
    for(const auto &filename:{cjk,extended,name}) {
        const auto full=FontGraphic::utf8to16(filename);
        std::vector<bool> seen(full.size());
        for(size_t offset=0;offset<full.size();++offset){
            const auto shown=NavGameTitle::window(full,90+10*offset,calcCompactSheetFontWidth);
            size_t start=calcCompactSheetFontWidth(full)<=220?0:offset;
            if(start && full[start]>=0xdc00 && full[start]<=0xdfff)--start;
            check(!shown.empty()&&shown==full.substr(start,shown.size()),"filename scroll retains original scalars");
            for(size_t j=start;j<start+shown.size()&&j<seen.size();++j)seen[j]=true;
        }
        check(std::all_of(seen.begin(),seen.end(),[](bool v){return v;}),"every filename scalar is reachable while scrolling");
        for(unsigned age:{0u,400u,90u+10u*unsigned(full.size()-1)}){
            vblankCount=age;filePrompt(u"File action",{STR_FO_CANCEL},0,filename);audit(locale,"filename detail");
        }
    }
    // A game: no words lost over the pages of its name, and the question whole on ONE page (navHideDeletePrompt's own promise).
    for(const auto &title:{name,std::string(255,'W'),cjk,extended})for(const auto &under:{std::string{},detail})for(const auto &hide:{STR_FO_HIDE,STR_FO_SHOW})for(bool offer:{false,true})for(int screen=0;screen<(offer?3:1);++screen) {
        const bool holding=screen==2;
        const std::string scene=holding?"game sheet/delete":"game sheet/hide";
        vblankCount=0;hideDeleteSheet(title,under,hide,offer,screen%2,holding);
        const auto original=holding?hideDeleteSure:FontGraphic::utf8to16(title);
        TextEntry planned(false,18,32,original,Alignment::left,FontPalette::dialog);
        const unsigned pages=navFitPromptBody(planned,smallFont,largeFont,compactFont,{18,32,238,under.empty()?108:84},0);
        // Open: the name is cut at 56 letters whatever their width, so one of about 40 wide (Japanese) letters or more
        // turns the page here. Its words are all shown (below); only Latin names are held to one page.
        const bool latin=std::all_of(title.begin(),title.end(),[](char c){return static_cast<unsigned char>(c)<0x80;});
        if(holding&&latin&&pages!=1)fail(locale,"FO_DELETE_SURE","fileBrowse.cpp:navHideDeletePrompt",scene,"what a delete does is a page turn away",original);
        std::u16string combined;
        for(unsigned page=0;page<pages;++page){
            text.clear();vblankCount=page*300;hideDeleteSheet(title,under,hide,offer,screen%2,holding);
            combined+=text.front().message;audit(locale,scene,{holding?"FO_DELETE_SURE":"game name"});
        }
        if(NavSheet::content(original)!=NavSheet::content(combined))fail(locale,"FO_DELETE_SURE","fileBrowse.cpp:navHideDeletePrompt",scene,"sheet pages lost words",original);
    }
    for(const auto *key:{"FO_DELETE_FOLDER"})for(int mode=0;mode<3;++mode)for(const auto &title:{name,std::string(255,'W'),cjk,extended}) {
        const auto body=deleteFolderQuestion(title);
        const auto expected=replaceAll(lookup(locale,key),"%s",title);
        if(body!=expected)fail(locale,key,"fileBrowse.cpp:delete question","file prompt formatter","title or fixed copy truncated before layout",FontGraphic::utf8to16(expected));
        auditPrompt(locale,std::string("file prompt/")+key,key,body,
            {STR_FO_CANCEL,mode==0?STR_FO_MOVE_ALL:STR_FO_DELETE,mode==2?STR_FO_SHOW:STR_FO_HIDE},mode,mode==0?detail:std::string{});
    }
    using namespace NavFileOps;
    for(int why=int(Why::NameTaken);why<=int(Why::SharedName);++why)for(int variant=0;variant<2;++variant) {
        Refusal r;r.why=Why(why);r.name=name;r.other="Mario 日本語";r.place=variant?"My games":placeName("sd:/");r.device=variant?"fat:":"sd:";r.contents={12,3,4,5,6};r.problem=NameProblem::TooLong;
        const auto value=say(r);if(value.empty())continue;
        auditPrompt(locale,"file refusal/"+std::to_string(why),"navFileOps.h:say(Refusal)",value,{STR_FO_CANCEL,STR_FO_MOVE_ALL},0,variant?detail:std::string{});
    }
    for(int problem=int(NameProblem::Empty);problem<=int(NameProblem::NotText);++problem) {
        Refusal r;r.why=Why::BadName;r.problem=NameProblem(problem);const auto value=say(r);if(value.empty())continue;
        auditPrompt(locale,"file name refusal","navFileOps.h:BadName",value,{STR_FO_CANCEL},0);
    }
    for(auto kind:{Recovery::Undone,Recovery::Unfinished,Recovery::Stopped,Recovery::Anomaly})for(int variant=0;variant<3;++variant) {
        Recovery r;r.kind=kind;r.plan.title=name;r.plan.name="My games";r.plan.op=variant?Op::Move:Op::MoveAllOut;r.where="sd:/Games/Game.nds";r.settleError=variant?Err::Damaged:Err::Failed;r.anomaly=variant==0?State::Lost:variant==1?State::CrossLinked:State::Replaced;r.refusal.why=Why::CardFull;r.refusal.device="sd:";
        auditPrompt(locale,"file recovery/"+std::to_string(kind),"navFileOps.h:say(Recovery)",say(r),{STR_FO_CANCEL},0,detail);
    }
}
static void selectMenu(const std::string &locale) {
    NavSelectMenu::Console c;c.dsiFeatures=true;const auto menu=NavSelectMenu::items(c);
    const bool rtl=locale=="ar"||locale=="he";
    const std::string labels[]={STR_LEAVE_TO_SYSTEM_MENU,STR_TWLMENU_SETTINGS,STR_LAUNCH_SLOT_1,STR_OPEN_MANUAL};
    for(int selected=0;selected<menu.count;++selected){
        printSmall(false,0,16,STR_FO_NEW_SHORTCUT,Alignment::center);
        printSmall(false,rtl?232:24,menu.iconY+2+selected*28,rtl?"<":">",rtl?Alignment::right:Alignment::left);
        for(int i=0;i<menu.count;++i)printSmall(false,rtl?192:64,menu.iconY+4+i*28,labels[i],rtl?Alignment::right:Alignment::left);
        printSmall(false,0,160,STR_SELECT_B_BACK_A_SELECT,Alignment::center);audit(locale,"select menu");
    }
    for(const char *key:{"3DS_HOME_MENU","SWITCH_TO_MICRO_SD","SWITCH_TO_SD","SWITCH_TO_SLOT_1","NO_SLOT_1"}) {
        printSmall(false,rtl?192:64,menu.iconY+4,lookup(locale,key),rtl?Alignment::right:Alignment::left);
        printSmall(false,0,menu.iconY+32,"Next row",Alignment::center);audit(locale,"select menu variant",{key});
    }
}
static void notice(const std::string &locale) {
    for(const auto &pair:noticeText){
        const int w=std::min(188,std::max(compactFont->calcWidth(pair[0]),compactFont->calcWidth(pair[1]))+20);
        for(int row=0;row<2;++row){
            auto value=FontGraphic::utf8to16(pair[row]);
            if(strlen(pair[row])>24)fail(locale,"order notice","fileBrowse.cpp:navOrderNotice","HUD capsule","24-byte notice storage truncates words",value);
            int x=(w-compactFont->calcWidth(value))/2,y=4+12*row;
            memset(FontGraphic::textBuf[0],0,256*192);compactFont->print(x,y,false,value,Alignment::left,FontPalette::dialog);
            bool out=false;for(int Y=0;Y<192;++Y)for(int X=0;X<256;++X)if(FontGraphic::textBuf[0][Y*256+X])out|=X<2||X>=w-2||Y<4+row*12||Y>=std::min(31,16+row*12);
            if(out)fail(locale,"order notice","fileBrowse.cpp:navOrderNotice","HUD capsule","ink outside capsule row",value);
        }
    }
}
static void rasterControls() {
    // Compare each scaled glyph to an independent max-coverage reduction of
    // its 8/8 raster. Includes the CJK/RTL faces the compact font cannot draw.
    for(auto *font:{smallFont,largeFont,compactFont})for(auto c:{u'A',u'M',u'א',u'日'}) {
        std::u16string s(1,c);if(!font->covers(s))continue;
        memset(FontGraphic::textBuf[0],0,256*192);font->print(0,0,false,s,Alignment::left,FontPalette::dialog);
        std::vector<unsigned char> original(FontGraphic::textBuf[0],FontGraphic::textBuf[0]+256*192);
        for(int scale:{6,7,8}) {
            std::vector<unsigned char> expected(256*192);
            for(int y=0;y<font->height();++y)for(int x=0;x<font->calcWidth(s)+16;++x)if(original[y*256+x]){
                auto &p=expected[(y*scale/8)*256+x*scale/8];p=std::max(p,original[y*256+x]);
            }
            memset(FontGraphic::textBuf[0],0,256*192);font->print(0,0,false,s,Alignment::left,FontPalette::dialog,false,false,scale);
            check(std::equal(expected.begin(),expected.end(),FontGraphic::textBuf[0]),"scaled glyph preserves source strokes");
        }
    }
    check(smallFont->covers(u"日本語 العربية עברית")&&!compactFont->covers(u"日本語 العربية"),"negative compact coverage differs from full face");
}
int main(int argc,char **argv) {
    if(argc!=7)return 2;
    setvbuf(stdout,nullptr,_IOLBF,0);
    FontGraphic small(argv[1],false),large(argv[2],false),compact(argv[3],false);
    smallFont=&small;largeFont=&large;compactFont=&compact;
    std::ifstream input(argv[4]);std::string line;
    while(std::getline(input,line)){auto f=fields(line);if(f.size()!=4)return 2;catalogs[f[0]][f[1]]={f[2],languageText(f[3])};}
    std::vector<std::vector<std::string>> rows;std::ifstream rowFile(argv[5]);while(std::getline(rowFile,line)){auto f=fields(line);if(f.size()!=5)return 2;rows.push_back(f);}
    check(catalogs.size()==34&&!rows.empty(),"all 34 catalogs and production per-game pairs loaded");
    rasterControls();
    for(const auto &locale:catalogs){
        setLocale(locale.first);
        // Actual Home legacy body: every supported value and cursor state,
        // full localized lifetime hint.
        for(int row=0;row<preferencesCount();++row)
        for(int start=0;start<3;++start)for(int preview:{1,2})for(bool sound:{false,true}) {
            settings.gameSfx=sound;
            preferences(row,start,preview,true);audit(locale.first,"Home preferences");
        }
        if(std::getenv("HOME_PREFERENCES_ONLY"))continue;
        // Superset check: every key, even strings currently used only during
        // launch/progress. Exact sheet scenes below are the acceptance cases.
        for(const auto &item:locale.second){
            auto value=replaceAll(replaceAll(replaceAll(item.second.value,"%s","5.65535"),"%d","65535"),"%i","65535");
            printSmall(false,18,24,value);printSmall(false,0,160,STR_B_BACK,Alignment::center);audit(locale.first,"catalog body",{item.first,"B_BACK"});
        }
        for(bool extended:{false,true}){errorScreen(extended);audit(locale.first,"SD error screen");}
        warningScenes(locale.first);
        for(const auto &row:rows)for(int y:{94,139})perGame(locale.first,row,y);
        for(auto key:footerKeys){
            const auto value=lookup(locale.first,key);
            const bool cheat=std::string(key).find("CHEATS_")==0;
            const bool tall=!baselineLayout && cheat && !navSheetTextFits(FontGraphic::utf8to16(value),smallFont,largeFont,compactFont,224,18);
            printSmall(false,0,tall?150:160,tall?navSheetFooterText(FontGraphic::utf8to16(value),smallFont,largeFont,compactFont):FontGraphic::utf8to16(value),Alignment::center);
            if(cheat)for(int i=0;i<(tall?7:8);++i){printSmall(false,15,60+i*12,i%2?"x":">");printSmall(false,28,60+i*12,"Cheat entry");}
            audit(locale.first,"dialog footer",{key});
        }
        // A note over the cheat list's keys: they are in the strip, so only the names and the note share the sheet.
        for(const auto *key:{"CHEATS_NO_ROOM","CHEATS_LEFT_OUT"})for(int rows:{7,8}){
            for(int i=0;i<rows;++i){printSmall(false,15,60+i*12,i%2?"x":">");printSmall(false,28,60+i*12,"Cheat entry");}
            printCompact(false,0,60+rows*12,lookup(locale.first,key),Alignment::center,FontPalette::dialog);audit(locale.first,"cheat note");
        }
        for(bool hidden:{false,true})for(bool deletion:{false,true}){
            printSmall(false,240,160,(hidden?STR_Y_UNHIDE:STR_Y_HIDE)+"  "+(deletion?STR_A_DEL+"  ":"")+STR_B_NO,Alignment::right);
            audit(locale.first,"legacy hide/delete footer",{hidden?"Y_UNHIDE+A_DEL+B_NO":"Y_HIDE+A_DEL+B_NO"});
        }
        printLarge(false,0,30,STR_CHEATS,Alignment::center);printSmall(false,0,100,STR_NO_CHEATS_FOUND,Alignment::center);printSmall(false,0,160,STR_B_BACK,Alignment::center);audit(locale.first,"cheat dialog");
        printLarge(false,0,30,STR_CHEATS,Alignment::center);printSmall(false,0,96-((calcSmallFontHeight(STR_CHEATS_DISCARD_CHANGES)-smallFontHeight())/2),STR_CHEATS_DISCARD_CHANGES,Alignment::center);printSmall(false,0,160,STR_CHEATS_DISCARD_BUTTONS,Alignment::center);audit(locale.first,"cheat discard");
        for(const auto *key:{"LOADING","SAVING"}){printSmall(false,0,100,lookup(locale.first,key),Alignment::center);printSmall(false,0,160,STR_B_BACK,Alignment::center);audit(locale.first,"cheat progress",{key,"B_BACK"});}
        for(const char *key:{"DEFAULT_DIR_SET","DEFAULT_DIR_ALREADY"})for(const char *place:{"LOCATION_SLOT_1","LOCATION_MICRO_SD","LOCATION_SD"}){
            printLarge(false,0,32,"Games",Alignment::center);printSmall(false,0,56,lookup(locale.first,place),Alignment::center);
            const auto value=lookup(locale.first,key);printSmall(false,0,98-((calcSmallFontHeight(value)-smallFontHeight())/2),value,Alignment::center);
            printSmall(false,0,144,STR_X_SET_DEFAULT_DIR,Alignment::center);printSmall(false,0,160,STR_Y_DISABLE+"    "+STR_B_BACK,Alignment::center);audit(locale.first,"default directory");
        }
        for(int selected=0;selected<6;++selected){
            const bool rtl=locale.first=="ar"||locale.first=="he";
            printLarge(false,20,30,STR_REMAP_BUTTONS,Alignment::center);printSmall(false,0,160,STR_B_BACK,Alignment::center);
            printSmall(false,rtl?240:16,68+selected*14,rtl?"<":">",rtl?Alignment::right:Alignment::left);
            for(int i=0;i<6;++i){printSmall(false,rtl?232:24,68+i*14,keyText[i],rtl?Alignment::right:Alignment::left);printSmall(false,0,68+i*14,rtl?"<-":"->",Alignment::center);printSmall(false,rtl?24:232,68+i*14,keyText[11-i],rtl?Alignment::left:Alignment::right);}
            audit(locale.first,"button remap");
        }
        prompts(locale.first);selectMenu(locale.first);notice(locale.first);
        recentQuestion();audit(locale.first,"Recent removal");recentFailure();audit(locale.first,"Recent failure");
        for(int row=0;row<preferencesCount();++row)for(int mode=0;mode<3;++mode){
            settings.gameSfx=mode%2;
            artAsMade=mode&1;preferences(row,mode,mode);audit(locale.first,"preferences");
        }
        std::printf("INFO completed locale %s\n",locale.first.c_str());
    }
    const int contractFailures=failures;
    // The deliberately too-long localized message must fail on text loss even
    // though the renderer keeps every remaining pixel safely inside its box.
    probe=true;const int oldLoss=loss,oldOut=outside,oldHit=overlap;
    printSmall(false,18,140,std::string(500,'W'));printSmall(false,0,160,"Footer",Alignment::center);audit("en","negative long text");
    const bool caughtLong=loss>oldLoss;
    printSmall(false,8,70,"MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM");printSmall(false,8,70,"MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM");audit("en","negative bounds/overlap",{},false,false);
    const bool caughtBounds=outside>oldOut&&overlap>oldHit;
    const int negativeFailures=failures-contractFailures;
    failures=contractFailures;probe=false;
    check(caughtLong,"negative: too-long words are rejected");
    check(caughtBounds,"negative: outside box and overlapping runs rejected");
    // Every integer panel offset, including entry and exit. A static text
    // plane fails this same independent moving-panel condition.
    int staticFailures=0;
    for(int offset=-192;offset<=192;++offset)for(int y=16;y<178;y+=7)for(int x=16;x<240;x+=11){
        const NavSheet::Rect panel{8,offset+8,248,offset+184};int Y=y+offset;
        if(Y>=0&&Y<192)check(NavSheet::contains(panel,x,Y),"moving text remains panel-local");
        if(offset&&!NavSheet::contains(panel,x,y))++staticFailures;
    }
    check(staticFailures>0&&negativeFailures>0,"negative: static/late text rejected");
    std::printf("%s sheet text: locales=%zu keys=%zu per-game variants=%zu scenes=%d checks=%d failures=%d unique_findings=%zu; negative controls caught\n",failures?"FAIL":"PASS",catalogs.size(),catalogs.begin()->second.size(),rows.size(),scenes,checks,failures,reported.size());
    return failures?1:0;
}
