#include <tuple>
#include "navFileOpsDisplay.h"
#include "navFileOpsCard.h"
#include "navFolderPreview.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <unistd.h>
namespace fs=std::filesystem;
std::string formatString(const char *fmt, ...) {
 char b[512]; va_list a; va_start(a,fmt); vsnprintf(b,sizeof b,fmt,a); va_end(a); return b;
}
static void put(const std::string &p,const std::vector<unsigned char> &b) {
 std::ofstream f(p,std::ios::binary); f.write((const char*)b.data(),b.size()); assert(f.good());
}
static void rom(const std::string &path,const std::u16string &title, int version=1, int lang=1) {
 std::vector<unsigned char> b(0x200+0xa40,0);
 b[0x69]=2; b[0x200]=version&255; b[0x201]=version>>8;
 for (size_t i=0;i<title.size() && i<127;++i) { b[0x200+0x240+lang*256+i*2]=title[i]&255; b[0x200+0x241+lang*256+i*2]=title[i]>>8; }
 put(path,b);
}
int main(int argc,char **argv) {
 assert(argc==2 && chdir(argv[1])==0);
 fs::create_directories("sd:/games/inside"); fs::create_directories("sd:/target"); fs::create_directories("sd:/icons");
 using namespace NavFileOps;
 CardIo io; Context ctx; ctx.gameExtensions={".nds",".gba",".argv"};
 NavGameTitle::Options o;
 auto read=[&](const std::string &p){ return NavGameTitle::read(p,o); };
 const std::string p="sd:/games";
 rom(p+"/Super Princess Peach (USA).nds",u"Super Princess\nPeach\nNintendo");
 assert(read(p+"/Super Princess Peach (USA).nds")=="Super Princess Peach");
 auto label=NavFileDisplay::game(io,ctx,p,"Super Princess Peach (USA).nds",read);
 assert(label.title=="Super Princess Peach" && label.detail.empty());
 rom("sd:/target/elsewhere.nds",u"Super Princess\nPeach\nNintendo");
 assert(NavFileDisplay::game(io,ctx,p,"Super Princess Peach (USA).nds",read).detail.empty());
 rom(p+"/Peach Europe.nds",u"Super Princess\nPeach\nNintendo");
 label=NavFileDisplay::game(io,ctx,p,"Super Princess Peach (USA).nds",read);
 assert(label.title=="Super Princess Peach" && label.detail=="Super Princess Peach (USA).nds");
 put(p+"/No banner (USA).gba",{});
 label=NavFileDisplay::game(io,ctx,p,"No banner (USA).gba",read);
 assert(label.title=="No banner (USA)" && label.detail.empty());
 rom(p+"/No banner (USA).nds",u"");
 assert(NavFileDisplay::game(io,ctx,p,"No banner (USA).gba",read).detail=="No banner (USA).gba");
 assert(NavGameTitle::body(u"Mario & Luigi\nPartners in Time\nNintendo")=="Mario & Luigi Partners in Time");
 assert(NavGameTitle::body(u"Pokémon\n雪 ❄\nUnknown Maker")==u8"Pokémon 雪 ❄");
 // A maker's name on two lines, and one that begins behind the title's end.
 for (const auto &[banner, title, maker] : {std::tuple{u"AVALON CODE\nMarvelous\nEntertainment USA", "AVALON CODE", "Marvelous Entertainment USA"},
  {u"LEGO® Battles\nWarner Bros.\nInteractive Entertainment", "LEGO® Battles", "Warner Bros. Interactive Entertainment"},
  {u"LEGO® Batman™: The\nVideogame / Warner Bros.\nInteractive Entertainment", "LEGO® Batman™: The Videogame", "Warner Bros. Interactive Entertainment"},
  {u"Game\nInteractive Entertainment", "Game", "Interactive Entertainment"}, {u"Touch\nGames\nWB Games Inc.", "Touch Games", "WB Games Inc."}})
  assert(NavGameTitle::body(banner)==title && NavGameTitle::maker(banner)==maker);
 // A wide space between two Latin words is a plain one; a Japanese title keeps its own.
 assert(NavGameTitle::body(u"NARUTO\nNINJA\u3000COUNCIL\nTOMY")=="NARUTO NINJA COUNCIL" && NavGameTitle::body(u"太鼓\u3000鉄人\nnamco")==u8"太鼓\u3000鉄人");
 for (const auto &[was, is] : {std::pair<const char16_t *, const char *>{u"PhoenixWright:AceAttorney\nTrials and Tribulations\nCAPCOM", "Phoenix Wright: Ace Attorney Trials and Tribulations"}, {u"PhoenixWright:AceAttorney\nJustice For All\nCAPCOM", "Phoenix Wright: Ace Attorney Justice For All"},
   {u"BEYBLADE:Metal Fusion\nHudson Entertainment, Inc.", "BEYBLADE: Metal Fusion"}, {u"Call of Duty®:\nModern Warfare®:Mobilized\nActivision", "Call of Duty®: Modern Warfare®: Mobilized"}, {u"KINGDOM HEARTS\nRe:coded\nSQUARE ENIX", "KINGDOM HEARTS Re:coded"},
   {u"WarioWare: Touched!\nNintendo", "WarioWare: Touched!"}, {u"WarioWare:Touched!\nNintendo", "WarioWare: Touched!"}, {u"PictoChat\nNintendo", "PictoChat"}, {u":A", ":A"}, {u":", ":"}, {u"A:", "A:"}, {u"A:B", "A: B"}, {u"MapleStoryDS\nNEXON", "MapleStoryDS"}, {u"SaGa 2: Legend of the Relics\nGODDESSES OF DESTINY\nSQUARE ENIX", "SaGa 2: Legend of the Relics GODDESSES OF DESTINY"}}) assert(NavGameTitle::body(was) == is);
 assert(NavGameTitle::firstLine(u"PhoenixWright:AceAttorney\nJustice For All\nCAPCOM") == "Phoenix Wright: Ace Attorney"); assert(NavGameTitle::maker(u"MapleStory:DS\nAceMaker:NEXON") == "AceMaker:NEXON");
 { std::u16string row=u"PhoenixWright:AceAttorney\nJustice For All\nCAPCOM"; assert(NavGameTitle::takeMaker(row)==u"CAPCOM" && row==u"Phoenix Wright: Ace Attorney\nJustice For All"); }      // the row, line by line
 { std::u16string row=u"MySims\n©2007 Electronic Arts Inc."; assert(NavGameTitle::takeMaker(row)==u"Electronic Arts Inc." && row==u"MySims"); } // the row says what Details says
 // The last line of two or more is the maker's, whoever that is.
 assert(NavGameTitle::body(u"One Line Only")=="One Line Only" && NavGameTitle::maker(u"One Line Only").empty());
 assert(NavGameTitle::body(u"BLOOD of BAHAMUT\n  SQUARE ENIX\n")=="BLOOD of BAHAMUT" && NavGameTitle::maker(u"BLOOD of BAHAMUT\n  SQUARE ENIX\n")=="SQUARE ENIX");
 assert(NavGameTitle::body(u"\nLate Title")=="Late Title" && NavGameTitle::maker(u"\nLate Title").empty());
 assert(NavGameTitle::maker(u"Peach\n(c)NIS America")=="NIS America" && NavGameTitle::maker(u"Rock\n© 2007 Electronic Arts Inc.")=="Electronic Arts Inc.");
 assert(NavGameTitle::maker(u"Game\n2K Games")=="2K Games" && NavGameTitle::maker(u"Game\n1980 ").size()==4);
 assert(NavGameTitle::maker(nullptr).empty() && NavGameTitle::maker(u"").empty() && NavGameTitle::maker(u"\n\n").empty());
 assert(NavGameTitle::body(u"\n  \t").empty());
 // A damaged banner is no title: half a character, no character, a control mark.
 for (const char16_t *bad : {u"\xffff\xffff\xffff", u"Game\xd800 One\nMaker", u"\xdc00", u"Ga\x0003me"}) assert(NavGameTitle::body(bad).empty() && NavGameTitle::maker(bad).empty() && NavGameTitle::firstLine(bad).empty());
 assert(!NavGameTitle::body(u"\xe001 Button Game\tTwo").empty());   // the console's own signs are letters
 // Game-on-game folders keep being named from the banner FIRST lines.
 const char16_t *sky=u"Pokémon Mystery Dungeon\nExplorers of Sky\nNintendo", *time=u"Pokémon Mystery Dungeon\nExplorers of Time\nNintendo";
 assert(NavGameTitle::firstLine(sky)==u8"Pokémon Mystery Dungeon");
 assert(sharedTitleWords(NavGameTitle::firstLine(sky),NavGameTitle::firstLine(time))==u8"Pokémon Mystery Dungeon");
 assert(sharedTitleWords(NavGameTitle::body(sky),NavGameTitle::body(time))!=u8"Pokémon Mystery Dungeon"); // why body() is not used there
 assert(NavGameTitle::body(u"A\xD83D\xDE00")==u8"A😀");
 rom(p+"/language.nds",u"Japanese\nNintendo",0x103,0); o.gameLanguage=7;
 assert(read(p+"/language.nds")=="Japanese");
 o.gameLanguage=1;
 std::vector<unsigned char> side(0xa40,0); side[0]=1;
 std::u16string sideTitle=u"Sidecar\nSubtitle\nNintendo";
 for (size_t i=0;i<sideTitle.size();++i) {side[0x340+i*2]=sideTitle[i]&255;side[0x341+i*2]=sideTitle[i]>>8;}
 put("sd:/icons/language.nds.bin",side); o.custom=true; o.icons="sd:/icons";
 assert(read(p+"/language.nds")=="Sidecar Subtitle");
 o.custom=false;
 rom("sd:/target/Peach Europe.nds",u"Target edition\nNintendo");
 auto r=NavFileDisplay::refusal(io,ctx,refuse(Why::NameTaken,"Peach Europe.nds","target"),p,"sd:/target",read);
 assert(r.name=="Target edition" && r.detail.empty());
 r=NavFileDisplay::refusal(io,ctx,refuse(Why::SharedSave,"Super Princess Peach (USA).nds",{},"Peach Europe.nds"),p,p,read);
 assert(r.name=="Super Princess Peach" && r.other==r.name && r.detail.find("Peach Europe.nds")!=r.detail.npos);
 rom(p+"/inside/C.nds",u"Child title\nNintendo"); rom(p+"/C.nds",u"Parent title\nNintendo");
 r=NavFileDisplay::refusal(io,ctx,refuse(Why::NameTaken,"C.nds","games"),p+"/inside",p,read);
 assert(r.name=="Parent title"); // Move everything out collision
 r=NavFileDisplay::refusal(io,ctx,refuse(Why::SaveTaken,"C.sav","games","C.sav"),p+"/inside",p,read);
 assert(r.other=="C.sav");
 fs::create_directory(p+"/Folder.nds");
 r=NavFileDisplay::refusal(io,ctx,refuse(Why::NameTaken,"Folder.nds"),p,p,read);
 assert(r.name=="Folder.nds");
 r=NavFileDisplay::refusal(io,ctx,refuse(Why::Gone,"Removed.nds"),p,p,read);
 assert(r.name=="Removed");
 std::u16string longName(120,u'W'); longName+=u"THE-END.nds";
 auto measure=[](std::u16string_view s){return s.size()*6;};
 bool sawEnd=false;
 for (unsigned age=0;age<2000;++age) {auto w=NavGameTitle::window(longName,age,measure);assert(measure(w)<=220);sawEnd|=w.find(u"THE-END.nds")!=w.npos;}
 assert(sawEnd);
 puts("PASS title body, language/sidecar parity, stem fallback, duplicate-only detail, move/clash/delete/Move-all naming, full filename scrolling");

 fs::create_directories("old"); put("old/Game.gba",{});
 std::string_view extensions[]={".gba"}; NavFolderPreview::Policy policy;
 policy.extensions=extensions;policy.extensionCount=1;policy.showDirectories=true;
 const uint8_t *icon=nullptr;
 NavFolderPreview::queue(2,(fs::current_path()/"old").c_str(),1,0,policy,&icon);
 assert(NavFolderPreview::pendingInRange(2,1));
 NavFolderPreview::service(true,2);
 assert(NavFolderPreview::pendingInRange(2,1)); // queued -> in-flight is still pending
 for(int step=0;NavFolderPreview::pendingInRange(2,1);++step){assert(step<100);NavFolderPreview::service(true,2);}
 assert(NavFolderPreview::hasIcon(2));
 fs::rename("old","renamed"); NavFolderPreview::resetPage();
 NavFolderPreview::queue(2,(fs::current_path()/"renamed").c_str(),2,0,policy,&icon);
 bool held=true; int frames=0;
 while(NavFolderPreview::pendingInRange(2,1)) {
  assert(held || NavFolderPreview::hasIcon(2)); // old picture remains the displayed one
  NavFolderPreview::service(true,2); assert(++frames<100);
 }
 held=false; assert(!held && frames>0 && NavFolderPreview::hasIcon(2));
 fs::create_directory("empty"); NavFolderPreview::queue(3,(fs::current_path()/"empty").c_str(),1,0,policy,&icon);
 while(NavFolderPreview::pendingInRange(3,1)) {NavFolderPreview::service(true,3); assert(++frames<200);}
 assert(NavFolderPreview::known(3) && !NavFolderPreview::hasIcon(3));
 NavFolderPreview::queue(4,(fs::current_path()/"unreadable").c_str(),1,0,policy,&icon);
 while(NavFolderPreview::pendingInRange(4,1)) {NavFolderPreview::service(true,4);assert(++frames<300);}
 assert(!NavFolderPreview::known(4));
 puts("PASS actual preview state machine: new path, in-flight wait, empty folder, read failure terminates");
}
