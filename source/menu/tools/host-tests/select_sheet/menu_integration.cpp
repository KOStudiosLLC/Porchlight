// Actual selectMenu/navLibraryPreferences bodies are supplied by the driver.
// Hardware drawing and the input source are stubs; control flow is production.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <cstring>
#include <algorithm>
#include <unistd.h>
#include "navSelectMenuItems.h"
#include "navSelectSheet.h"
#include "navOrder.h"
#include "navThemeLine.h"
#include "common/navShortcutTable.h"
#include "home_then.h"
#if HOME_GUEST
#define HG_GUEST_VALUE(e,v) (v)
#define HG_NOT_IN_GUEST(e) ((void)0)
#define HG_WRITE_VALUE(e,v) (v)   // a game waits: nothing goes to the card
#define HG_IF_WRITES(e) ((void)0)
#define HG_GUEST_SKIP() return
#define HG_WRITE_VALUE(e,v) (v)   // Home as it is on a card it may not write; what it does where it may is tools/host-tests/home_readonly_test.py's
#define HG_IF_WRITES(e) ((void)0)
#else
#define HG_GUEST_VALUE(e,v) (e)
#define HG_NOT_IN_GUEST(e) e
#define HG_WRITE_VALUE(e,v) (e)
#define HG_IF_WRITES(e) e
#define HG_GUEST_SKIP()
#define HG_WRITE_VALUE(e,v) (e)
#define HG_IF_WRITES(e) e
#endif
using u8=unsigned char;
struct TWLSettings {
 enum TSortMethod : int { ESortAlphabetical, ESortFileType = 3 };
 std::string romfolder[2]={"sd:/games",""};
 int sortMethod=0,groupBy=0;
 enum { EThemeDSi, EThemeSaturn, EThemeHBL, EGbaGbar2=1 };
 int theme=EThemeDSi,consoleModel=0,gbaBooter=0,gameSfx=2;
 bool kioskMode=false,showBoxArt=false,secondaryDevice=false,showMicroSd=false,macroMode=false,gamePreview=false;
 bool rtl(){return false;} void saveSettings();
} settings;
TWLSettings &ms(){return settings;}
struct Sys {bool isRegularDS(){return false;}} systemObject;
Sys &sys(){return systemObject;}
struct Dldi {struct {unsigned features=0;} disc;} dldi;
Dldi *io_dldi_data=&dldi;
constexpr unsigned FEATURE_SLOT_GBA=1;
int REG_SCFG_MC=0x11;
static bool slot1Silent=false;   // fileBrowse.cpp: a card was asked and nothing answered
static bool slot1Empty() { return (REG_SCFG_MC & 1) || slot1Silent; }
static bool slot1Answers() { return !(REG_SCFG_MC & 1); }
bool dsiFeatures(){return true;} bool bothSDandFlashcard(){return false;}
bool flashcardFound(){return false;} bool isDSiMode(){return true;}
int navLibraryGrouping(){return ms().groupBy;}
namespace NavGames{bool grouped(){return false;} int letter(){return -1;}std::string mark(){return "..";}}
bool browseAll=false,browseChanged=false;bool navLibraryBrowseGames(){return !browseAll;}
bool navLibraryEnabled(){return true;} bool navLibraryRecent(){return false;}
bool caseAvailable=true,caseArt=false;
bool gameCaseAvailable(){return caseAvailable;} bool navLibraryCaseArt(){return caseArt;}
int navHookHoldLive(){return 0;}
enum class Alignment {left,right,center};
enum class FontPalette {dialog};
struct Ini {int GetInt(const char*,const char*,int d){return d;}void SetInt(const char*,const char *key,int v){if(std::string(key)=="CASE_ART")caseArt=v;if(std::string(key)=="BROWSE_ALL")browseAll=v;}} library;
struct Order {bool made=false;bool has(const std::string&){return made;}bool put=false;bool aside(const std::string&){return put;}void putAside(const std::string&,bool on){put=on;}bool keepAside(const std::string&){return true;}} navOrderStore;
bool navOrderKeepAside(Order &orders,const std::string &folder){return orders.keepAside(folder);}
namespace NavGames { bool on(){return true;} }
bool inSelectMenu=false,dbox_showIcon=false,fadeType=false,displayGameIcons=true,dbox_selectMenu=false,showdialogbox=false;
bool rocketVideo_playVideo=false,boxArtLoaded=false,dirInfoIniFound=false,navNewFolderRequested=false;
bool deferredSaveSettings=false,dirty=false,navChoiceDue=false;   // a choice of the sheet, to be written before a clip starts
int currentBg=0;unsigned vblankCount=0,navFileOpsConfirmVb=0;
char path[PATH_MAX];
unsigned launches=0,saves=0,deferred=0,viewCount=0,viewRow=0,draws=0;
bool viewActive=false;
struct Sound {void playStartup(){}void playSelect(){}void playBack(){}void playWrong(){}} sound;
Sound &snd(){return sound;}
void TWLSettings::saveSettings(){++saves;}
void navLibrarySave(){++saves;}void navDeferPreferencesSave(){++deferred;}
void navFlushSaveSettings(){++saves;deferredSaveSettings=false;}
// The theme line's own file has theme_line_test.py; here it is the names alone, and what the list does with its answers.
NavThemeNames themes;bool themesThere=false,themeHere=false,themeAsked=false;int themeKind=1,themeSteps=0;std::string themeUsed,themeAgain,themeFoot;
bool themeLineThere(){return themesThere;}
void themeLineAt(bool here){themeHere=here;if(!here){themes.at=themes.set;themeAsked=false;}}
void themeLineTurn(int by){themes.turn(by);themeAsked=false;}
bool themeLineStep(){++themeSteps;return false;}
std::string themeLineSays(){return "‹ "+themeLineName()+" ›";}
std::string themeLineName(){return themes.names.empty()?"":themes.names[themes.at];}
std::string themeLineKeys(){return !themeHere?"":themes.other()?themeAsked?"again":"use":"others";}
bool themeLineAnswers(){return true;}
ThemeLine themeLineTake(){
 if(!themes.other())return ThemeLine::Same;
 if(!themeKind){const bool said=themeAsked;themeAsked=true;return said?ThemeLine::Restart:ThemeLine::Ask;}
 themeUsed=themeLineName();themes.set=themes.at;return ThemeLine::Comes;}
void menuAgain(const std::string &name){themeAgain=name;}
void launchSettings(){++launches;}void launchManual(){++launches;}void exitToSystemMenu(){++launches;}
void launchGba(){++launches;}void switchDevice(){++launches;}
void clearBoxArt(){}void clearText(){}void updateText(bool){}bool screenFadedIn(){return true;}
void bgOperations(bool){assert(++draws<1000);++vblankCount;}
void navArbiterBrightnessService(bool){}
void navSelectViewSuspend(bool){}
constexpr unsigned KEY_SELECT=4;
bool navEarlyTake(unsigned){return false;}   // no sheet begins before its loop here
bool navSelectViewBegin(){viewActive=NAV_SELECT_SHEET!=0;return viewActive;}
bool navSelectViewActive(){return viewActive;}
bool navSelectViewEnabled(){return NAV_SELECT_SHEET!=0;}
bool lifted=false,rowHasGames=true;int valueRow=-1;std::string happened;   // w: the page's words, r: the row goes into its order, b: words for behind the sheet, t: the title anew, g: back on the game it began with
static bool stayed=false;   // a Home that closed its game
int turnRow=-1;
void navSelectViewValue(int row,bool lifts,int turns=-1){turnRow=turns;valueRow=row;assert(lifts==(rowHasGames&&!stayed));}
int turned=9;void navSelectViewTurn(int dir){turned=dir;lifted=rowHasGames;}
bool navSelectViewLifted(){return lifted;}
static bool navRowHasGames(){return rowHasGames;}
void navDeferSaveSettings(){++deferred;}
using SwitchState=int;struct DirEntry {std::string name;bool isDirectory=false;};
static const std::string &navEntryIdentity(const DirEntry &e){return e.name;}
int CURPOS=0,PAGENUM=0;std::string sortWord;
void titleUpdate(bool,const std::string &name,int num,bool=false){assert(name=="kart"&&num==CURPOS);happened+='t';}
void navSelectViewPage(NavSelectSheet::Page,int n,int row){viewCount=n;viewRow=row;}
namespace HomeNotes {   // the records of a loader that takes them (homeNotes.h; its own test is home_notes_test)
struct Preferences { int start, caseArt, browseAll, preview, sfx; };
bool takes=false, full=false, refused=false; std::vector<Preferences> notes;
bool can(){return takes;}
bool keep(const Preferences &p){if(!takes||full){refused=true;return false;}notes.push_back(p);return true;}
}
unsigned hintDraws=0;std::vector<std::string> previewValues;
bool navSelectViewText(const std::string &title,const std::string &hint,const std::string*,const std::string *values,const int*,const std::string&footer){
 if(title!="Preferences"&&values){happened+='w';themeFoot=footer;if(valueRow>=0){sortWord=values[valueRow];assert((footer.find("Change")!=std::string::npos)==lifted);}}
 if(title=="Preferences"){
  if(HomeNotes::takes)assert(hint==(HomeNotes::refused?"Couldn't save":""));
  else assert(hint==(HOME_GUEST?"STR_HOME_PREFERENCES_TRANSIENT":""));
  if(HOME_GUEST)++hintDraws;
  if(values)previewValues.push_back(values[2]);
 }
 return true;
}
int turnedOn=-2;int navSelectViewTurned(){return turnedOn==-2?int(viewRow):turnedOn;}   // -2: the row the bar is on
int navSelectViewRow(){return viewRow;}int navSelectViewChosen(){return viewRow;}
void navSelectViewBehind(void (*words)()){assert(viewActive);happened+='b';words();}
bool themeLiveUnder(){return false;}
void navSelectViewEnd(void (*other)()=nullptr,bool=false){viewActive=false;showdialogbox=false;lifted=false;if(other)other();}
void printSmall(bool,int x,int y,const std::string &word,Alignment,FontPalette){
 if(y==42&&x==0){assert(HOME_GUEST && word==(HomeNotes::refused?"Couldn't save":"STR_HOME_PREFERENCES_TRANSIENT"));++hintDraws;}
 if(x==238 && y==100)previewValues.push_back(word);
}
template<class... A>void printLarge(A&&...){}
struct Step {unsigned action,row;};std::vector<Step> inputs;size_t at=0;
class NavDialogInput {
public:
 explicit NavDialogInput(unsigned, uint32_t=0){}
 void shown(){} void backToRow(){}
 unsigned take(){assert(at<inputs.size());auto it=inputs[at++];viewRow=it.row;return it.action;}
};
void navLibraryPreferences();
static unsigned selectOn=0;
#undef NAV_RENAME_PROTOTYPE
#define NAV_RENAME_PROTOTYPE 1
static std::string navRenameSelected; static bool navRenameRequested=false; int folderSheets=0;   // the sheet a chosen folder has of its own
int navRenameFolderMenu(const std::string&){++folderSheets;return 0;}   // left with B
std::vector<unsigned> asked;   // what it asked of the whole menu
bool homeMenuStayed(){return stayed;}
bool homeThenAsk(unsigned what){if(!stayed)return false;asked.push_back(what);return true;}
static uint32_t navArbiterBrowseConditions(){return NavArb::FLibrary|HG_GUEST_VALUE(0,NavArb::FReadOnly);}
static int pageLines=0; static void refreshShoulders(){assert(inSelectMenu);++pageLines;}   // the page line on the upper screen, once an order has been chosen
namespace NavArtwork{bool kept=false;bool originals(){return kept;}void choose(bool other){kept=other;}}   // which version of the boxes (nav_own_box_test)
#if HOME_GUEST == 2
#define HOME_GUEST_HW 1
#define COLD_TILES 1
struct ColdPlaceTwoFor { ColdPlaceTwoFor(bool,int){} };
enum {ColdPageSettings, ColdPageList};
static bool coldPageInstead(int){return true;}
static void coldPlaceTwoRests(){}
static bool coldPageIs(int){return true;}
static bool navLibraryPending(){return false;}
static bool navHistoryPending(){return false;}
static bool homePageOpens(int,bool);
// Exercise the production dispatch and confirmation. Only the display, card
// and final loader call are stubs. The latter returns refusal to avoid exit.
namespace HomePage {
enum class Result { Failed, Back, Changed, System, SystemChanged, Updates, UpdatesChanged }; bool visible=false;
Result answer=Result::Back; unsigned settingsCount=0, manualCount=0;
Result settings(){++settingsCount;return answer;}
bool manual(){++manualCount;return true;}
}
static unsigned closedAsked=0, sent=0, refreshed=0, destination=0;
static bool canStay=true, mapped=true, confirm=false;
static std::string planPath;
static const std::vector<DirEntry>*homeRow=nullptr;
static uint32_t homeThenTile(const DirEntry&e){return homeThenMark(e.name.c_str());}
static void homeMenuReopen(uint32_t tile){assert(tile==homeThenMark("kart"));++refreshed;}
static bool homeMenuCanStay(){return canStay;}
static bool homeMenuPlan(HomeSwitchRequest&r,const std::string&path,uint32_t,bool,unsigned what){
    assert(!stayed);destination=what;planPath=path;r.magic=HOME_SWITCH_MAGIC;return mapped;
}
static bool homeMenuSend(const HomeSwitchRequest&r){assert(stayed&&canStay&&mapped&&confirm&&r.magic==HOME_SWITCH_MAGIC);++sent;return false;}
template<class Leave>static void homeEndDialog(const std::string&target,bool unavailable,Leave leave){
    assert(target.empty()&&!stayed&&unavailable==(!canStay||!mapped)&&!leave());
    ++closedAsked;if(confirm&&!unavailable)stayed=true;
}
static void coverJobDrop(){}static void gamePreviewRelease(bool){}static void gameSfxRelease(){}
static void homeSoundFadeOut(){}static void homeSoundFadeBack(){}static void swiWaitForVBlank(){abort();}
static void homePageLeave(unsigned,bool);
#endif
static void updateBoxArt(){}   // the box comes again behind the list after "Close NAME first?"
#include "menu_functions.inc"
static bool rowStays=false;   // another row by now: it cannot be laid
static bool navOrderRow(SwitchState,std::vector<std::vector<DirEntry>> &,bool){happened+='r';lifted=rowHasGames;return !rowStays;}
static void navOrderBack(SwitchState,std::vector<std::vector<DirEntry>> &,const std::string &game){assert(game=="kart");happened+='g';}
std::vector<std::vector<DirEntry>> listing{{{"kart"}}};
bool selectMenu(){valueRow=-1;happened.clear();return selectMenu(0,listing);}
void reset(std::initializer_list<Step> seq){inputs=seq;at=0;draws=0;launches=saves=deferred=pageLines=0;viewRow=0;navNewFolderRequested=false;settings.kioskMode=false;}
int main(){
 using namespace NavArb;
 reset({{ActMenuClose,0}});selectMenu();assert(at==1&&!viewActive&&!inSelectMenu);
#if HOME_GUEST
 // Preferences is the same Y route as the ordinary menu.
 reset({{ActPreferences,0},{ActPrefNext,0},{ActPrefClose,0},{ActMenuClose,0}});
 selectMenu();assert(!launches&&!saves&&!deferred&&!navNewFolderRequested);
 assert(at==(NAV_SELECT_SHEET?4u:3u));
 // Defensive dispatch refusal even if an unadmitted X bypassed the arbiter.
 reset({{ActNewFolder,0},{ActMenuClose,0}});selectMenu();assert(!navNewFolderRequested&&!launches&&!saves);
 if(NAV_SELECT_SHEET){reset({{ActMenuChoose,0},{ActMenuClose,0}});settings.kioskMode=true;selectMenu();assert(!launches&&!saves&&at==2);}
#if HOME_GUEST == 2
 if(NAV_SELECT_SHEET){
  homeRow=&listing[0];
  for (auto result:{HomePage::Result::Back,HomePage::Result::Changed,HomePage::Result::System,HomePage::Result::SystemChanged,HomePage::Result::Failed}){
   HomePage::answer=result;closedAsked=refreshed=sent=HomePage::settingsCount=0;
   reset({{ActMenuChoose,1},{ActMenuClose,1}});selectMenu();
   assert(!stayed&&!sent&&!saves&&!launches&&HomePage::settingsCount==1);
   assert(refreshed==(result==HomePage::Result::Changed||result==HomePage::Result::SystemChanged));
   assert(closedAsked==(result==HomePage::Result::System||result==HomePage::Result::SystemChanged));
   assert(!closedAsked||destination==HOME_THEN_SYSTEM_SETTINGS);
   assert(at==(result==HomePage::Result::Failed?2u:1u));
  }
  closedAsked=0;reset({{ActMenuChoose,3}});selectMenu();assert(HomePage::manualCount==1&&!closedAsked&&!stayed&&!sent);
  for (unsigned item:{0u,2u})for (int flags=0;flags<16;++flags){
   canStay=flags&1;mapped=flags&2;confirm=flags&4;const bool longPath=flags&8;
   settings.romfolder[0]=longPath?"sd:/"+std::string(250,'a'):"sd:/games";
   closedAsked=sent=destination=0;reset({{ActMenuChoose,item},{ActMenuClose,item}});selectMenu();
   assert(closedAsked==1&&stayed==(canStay&&mapped&&confirm)&&sent==unsigned(stayed));
   assert(!canStay||(destination==HOME_THEN_ROW+item&&planPath==(longPath?"sd:/..":"sd:/games/..")));
   assert(at==(stayed?1u:2u)&&!launches&&!saves&&!deferred);
   stayed=false;
  }
  canStay=mapped=true;confirm=false;
 }
#endif
 assert(asked.empty());
 // Its game closed: every row, Preferences and New folder go to the whole menu, and Home itself still writes and starts nothing.
 if(NAV_SELECT_SHEET){
  stayed=true;NavSelectMenu::Console c;c.dsiFeatures=true;const auto rows=NavSelectMenu::items(c);assert(rows.count>=4);
  for(unsigned i=0;i<unsigned(rows.count);++i){
   reset({{ActMenuChoose,i}});asked.clear();selectMenu();
   assert(asked.size()==1&&asked[0]==HOME_THEN_ROW+unsigned(rows.op[i])&&!launches&&!saves&&!deferred);
  }
  reset({{ActPreferences,0}});asked.clear();selectMenu();assert(asked==std::vector<unsigned>{HOME_THEN_PREFERENCES}&&!saves&&!deferred);
  reset({{ActNewFolder,0}});asked.clear();selectMenu();assert(asked==std::vector<unsigned>{HOME_THEN_NEW_FOLDER}&&!navNewFolderRequested&&!saves);
  // Sort as well, back or on: Home lays no row that nobody would keep.
  for(auto [key,what]:{std::pair<unsigned,unsigned>{ActMenuChoose,HOME_THEN_ROW+NavSelectMenu::Sort},{ActPrefNext,HOME_THEN_ROW+NavSelectMenu::Sort},{ActPrefPrevious,HOME_THEN_SORT_BACK}}){
   const int before=settings.sortMethod;reset({{key,4}});asked.clear();selectMenu();
   assert(asked==std::vector<unsigned>{what}&&happened.find('r')==std::string::npos&&settings.sortMethod==before&&!saves&&!deferred);
  }
  // A loader that takes notes: Preferences stays here and what was changed is noted once, on the way out; nothing changed, nothing noted.
  HomeNotes::takes=true;
  reset({{ActPreferences,0},{ActPrefNext,0},{ActPrefClose,0},{ActMenuClose,0}});asked.clear();selectMenu();
  assert(asked.empty()&&HomeNotes::notes.size()==1&&!saves&&!deferred&&at==4);
  reset({{ActPreferences,0},{ActPrefClose,0},{ActMenuClose,0}});selectMenu();assert(asked.empty()&&HomeNotes::notes.size()==1);
  // New folder still goes to the whole menu.
  reset({{ActNewFolder,0}});selectMenu();assert(asked==std::vector<unsigned>{HOME_THEN_NEW_FOLDER});
  stayed=false;
 }
 // One that cannot be kept says so once, and the next Back leaves.
 HomeNotes::takes=HomeNotes::full=true;HomeNotes::notes.clear();
 if(NAV_SELECT_SHEET){viewActive=true;reset({{ActPrefNext,0},{ActPrefClose,0},{ActPrefClose,0}});navLibraryPreferences();assert(at==3&&HomeNotes::refused&&HomeNotes::notes.empty());}
 HomeNotes::takes=HomeNotes::full=HomeNotes::refused=false;HomeNotes::notes.clear();
#else
 // A row it asked for that is not done unseen: the sheet does it without a press.
 if(NAV_SELECT_SHEET){selectOn=HOME_THEN_ROW+NavSelectMenu::Settings;reset({});selectMenu();assert(!selectOn&&launches==1);}
 // On a folder too: the row asked for comes, not the folder's own sheet, and nothing is left for the next SELECT.
 navRenameSelected="A folder";
 if(NAV_SELECT_SHEET){selectOn=HOME_THEN_ROW+NavSelectMenu::Settings;reset({});selectMenu();assert(!folderSheets&&!selectOn&&launches==1);}
 // Sort, asked for there: the sheet draws itself up and the order goes one on, or one back, before any press.
 if(NAV_SELECT_SHEET){
  rowHasGames=true;navOrderStore.made=false;std::string words[2];
  for(int back:{0,1}){settings.sortMethod=0;turned=9;selectOn=back?HOME_THEN_SORT_BACK:HOME_THEN_ROW+NavSelectMenu::Sort;reset({{ActMenuClose,4}});selectMenu();
   assert(!folderSheets&&!selectOn&&turned==-back&&happened.find('r')!=std::string::npos&&deferred==1);words[back]=sortWord;}
  assert(words[0]!=words[1]&&words[0]!="‹ Name ›"&&words[1]!="‹ Name ›");settings.sortMethod=0;
 }
 reset({});selectMenu();assert(folderSheets==1&&!launches);
 navRenameSelected.clear();reset({{ActMenuClose,0}});selectMenu();assert(!launches&&at==1);
 // What such a Home asked for: the sheet opens on Preferences without a press.
 selectOn=HOME_THEN_PREFERENCES;reset({{ActPrefNext,0},{ActPrefClose,0},{ActMenuClose,0}});
 selectMenu();assert(!selectOn&&(NAV_SELECT_SHEET?deferred==1:saves==2));
 reset({{ActPreferences,0},{ActPrefNext,0},{ActPrefClose,0},{ActMenuClose,0}});
 selectMenu();assert(NAV_SELECT_SHEET?deferred==1:saves==2);
 if(NAV_SELECT_SHEET){reset({{ActMenuChoose,1}});selectMenu();assert(launches==1);}
 reset({{ActNewFolder,0}});selectMenu();assert(navNewFolderRequested);
 // Sort: the last line, and the bar begins on it. Every press is an order at once and saved later; its word first, then the row;
 // the title is written anew only when the row has changed. A hand-made order is put aside and comes back with the others untouched.
 if(NAV_SELECT_SHEET)for(bool games:{true,false})for(bool made:{false,true}){
  rowHasGames=games;navOrderStore.made=made;settings.sortMethod=0;navOrderStore.put=false;navAsidesDue.clear();navChoiceDue=false;
  reset({{ActMenuClose,4}});selectMenu();assert(valueRow==4&&viewRow==4&&happened=="w"&&!deferred&&!navChoiceDue&&!pageLines);
  assert(sortWord==(made?"‹ Custom ›":"‹ Name ›"));
  reset({{ActMenuChoose,4},{ActPrefNext,4},{ActMenuClose,4}});selectMenu();
  assert(happened=="wwrbtwrbtt"&&deferred==2&&navChoiceDue&&pageLines&&!launches&&!saves&&settings.sortMethod==(made?1:2));
  assert(navOrderIsAside(path)==made);
  reset({{ActPrefPrevious,4},{ActPrefPrevious,4},{ActMenuClose,4}});selectMenu();
  assert(settings.sortMethod==0&&!navOrderIsAside(path));assert(navOrderInForce(path)==(made?NavOrder::By::Mine:NavOrder::By::Name));
  assert(happened.find('g')==std::string::npos);
  // The order it began with again: the game it began with too, once, when the sheet goes. By any way round.
  reset({{ActPrefNext,4},{ActPrefPrevious,4},{ActMenuClose,4}});selectMenu();assert(happened=="wwrbtwrbtgt"&&navOrderInForce(path)==(made?NavOrder::By::Mine:NavOrder::By::Name));
  reset({{ActPrefNext,3},{ActMenuClose,3}});selectMenu();assert(happened=="ww"&&!deferred);   // only that line has a value
  // A row that could not be laid stands as it stood: so do the setting, the mark of the owner's order and the word.
  rowStays=true;reset({{ActMenuChoose,4},{ActMenuClose,4}});selectMenu();rowStays=false;
  assert(happened=="wwrbtwgt"&&settings.sortMethod==0&&!navOrderIsAside(path)&&sortWord==(made?"‹ Custom ›":"‹ Name ›"));
  assert(navOrderInForce(path)==(made?NavOrder::By::Mine:NavOrder::By::Name));
 }
 rowHasGames=true;navOrderStore.made=false;settings.sortMethod=0;
 // Theme: over Sort, which stays the last line and has the bar at the start. Left and right turn the name, B and another line put the
 // one that is set back, A takes the name: at once, or where it needs the restart only after the page has said so.
 if(NAV_SELECT_SHEET){
  themesThere=true;themes.take({"white","Yoshi","Persona 5","mario"},"mario");assert(themes.names==(std::vector<std::string>{"mario","Persona 5","white","Yoshi"})&&!themes.set);
  const auto list=[&](std::initializer_list<Step> keys){reset(keys);themeUsed=themeAgain="";themeSteps=0;selectMenu();assert(!themeHere&&!viewActive&&!inSelectMenu&&!launches);};
  list({{ActMenuClose,5}});assert(viewCount==6&&valueRow==5&&turnRow==4&&happened=="w"&&themeFoot.find("Select")!=std::string::npos);
  list({{ActMenuUp,4},{ActMenuClose,4}});assert(happened=="ww"&&themeFoot=="others"&&themeSteps==0);
  list({{ActMenuUp,4},{ActPrefNext,4},{ActMenuClose,4}});assert(themeFoot=="use"&&themes.at==0&&themeUsed.empty()&&!deferred);
  list({{ActMenuUp,4},{ActPrefPrevious,4},{ActMenuDown,5},{ActMenuClose,5}});assert(themes.at==0&&themeUsed.empty()&&themeFoot.find("Select")!=std::string::npos);
  list({{ActMenuUp,4},{ActPrefPrevious,4},{0,4},{ActMenuChoose,4}});assert(themeUsed=="Yoshi"&&themeAgain.empty()&&themes.set==3);
  list({{ActMenuUp,4},{ActMenuChoose,4}});assert(themeUsed.empty()&&themeAgain.empty());                // the one that is set: the list closes
  themeKind=0;list({{ActMenuUp,4},{ActPrefNext,4},{ActMenuChoose,4},{ActMenuClose,4}});assert(themeFoot=="again"&&themeUsed.empty()&&themeAgain.empty()&&themes.at==3);
  list({{ActMenuUp,4},{ActPrefNext,4},{ActMenuChoose,4},{ActMenuChoose,4}});assert(themeAgain=="mario"&&themeUsed.empty());
  // Right on the name and at once down to Sort: the name turns, not the order; and nothing at all where the key's own line has no value.
  settings.sortMethod=0;turnedOn=4;list({{ActPrefNext,5},{ActMenuClose,5}});assert(settings.sortMethod==0&&happened=="ww"&&themeFoot=="use"&&!deferred);
  turnedOn=-1;list({{ActPrefNext,5},{ActMenuClose,5}});assert(settings.sortMethod==0&&happened=="ww"&&!deferred);turnedOn=-2;
  themesThere=false;themeKind=1;list({{ActMenuClose,4}});assert(viewCount==5&&turnRow==-1);
 }
#endif
 // Browse: Games or All. Remembered and told only when it is another one at the end.
 for(int presses:{1,2,3}){
  reset({});browseAll=browseChanged=false;viewActive=NAV_SELECT_SHEET!=0;
  if(!NAV_SELECT_SHEET)inputs.push_back({ActPrefDown,1});
  inputs.insert(inputs.end(),presses,{ActPrefNext,1});inputs.push_back({ActPrefClose,1});
  navLibraryPreferences();
  assert(browseAll==(presses&1) && browseChanged==(presses&1));
 }
 browseAll=browseChanged=false;
#if !HOME_GUEST
 // Artwork: the last line, one of two, kept with the rest. (Home has no such line: 4 rows, sheet_text_test.)
 for(int presses:{1,2}){
  reset({});NavArtwork::kept=false;viewActive=NAV_SELECT_SHEET!=0;
  if(!NAV_SELECT_SHEET)inputs.insert(inputs.end(),4,{ActPrefDown,4});
  inputs.insert(inputs.end(),presses,{ActPrefNext,4});inputs.push_back({ActPrefClose,4});
  navLibraryPreferences();
  assert(NavArtwork::kept==(presses&1) && (NAV_SELECT_SHEET?deferred==1:saves==2));
 }
 NavArtwork::kept=false;
#endif
 // Production setter and visible values, including repeated wrap in both
 // directions, unavailable case art, and the legacy row-navigation route.
 for(bool available:{false,true})for(bool art:{false,true})for(bool gameplay:{false,true})
 for(unsigned action:{unsigned(ActPrefPrevious),unsigned(ActPrefNext),unsigned(ActPrefChange)}){
  reset({});caseAvailable=available;caseArt=art;settings.gamePreview=gameplay;
  viewActive=NAV_SELECT_SHEET!=0;hintDraws=0;previewValues.clear();
  if(!NAV_SELECT_SHEET)inputs.insert(inputs.end(),2,{ActPrefDown,2});
  for(int i=0;i<6;++i)inputs.push_back({action,2});
  inputs.push_back({ActPrefClose,2});
  navLibraryPreferences();
  assert(!previewValues.empty());
  if(HOME_GUEST)assert(!saves && !deferred && hintDraws>0);
  else assert(hintDraws==0 && (NAV_SELECT_SHEET?deferred==1:saves==2));
  if(ClipsHere){   // the menu, and Home on a console: what stands there is what is set, and it can be chosen again
   assert((previewValues.front()=="Gameplay")==gameplay);
   assert(std::find(previewValues.begin(),previewValues.end(),"Gameplay")!=previewValues.end());
   assert(settings.gamePreview==(previewValues.back()=="Gameplay"));
  }else{           // the painted Home has no clips
   assert(!settings.gamePreview);
   for(const auto &v:previewValues)assert(v!="Gameplay");
  }
  // Every supported alternative remains selectable, not a blanket disable.
  assert(std::find(previewValues.begin(),previewValues.end(),"Cover")!=previewValues.end());
  if(available)assert(std::find(previewValues.begin(),previewValues.end(),"Game case")!=previewValues.end());
 }
 printf("PASS actual Menu/Preferences flow: HOME_GUEST=%d clips=%d NAV_SELECT_SHEET=%d\n",HOME_GUEST,int(ClipsHere),NAV_SELECT_SHEET);
}
