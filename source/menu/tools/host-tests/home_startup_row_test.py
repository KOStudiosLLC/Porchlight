#!/usr/bin/env python3
"""Exercise the actual getFileInfo path with deterministic page/service mocks."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
tmp = tempfile.TemporaryDirectory()   # HOME_STARTUP_TEST_OUT keeps the files
out = Path(os.environ.get('HOME_STARTUP_TEST_OUT') or tmp.name)
out.mkdir(parents=True, exist_ok=True)
source = (root/'romsel_dsimenutheme/arm9/source/fileBrowse.cpp').read_text()
start = source.index('void getFileInfo(')
begin = source.index('{', start)
depth = 0
for end in range(begin, len(source)):
    depth += (source[end] == '{') - (source[end] == '}')
    if depth == 0:
        function = source[start:end+1]
        break
else:
    raise AssertionError('unterminated getFileInfo')
harness = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
using std::vector; using u32=uint32_t; using SwitchState=int;
#ifdef HOME_GUEST
#define HG_GUEST_VALUE(normal, guest) (guest)
#else
#define HG_GUEST_VALUE(normal, guest) (normal)
#endif
struct DirEntry { bool isDirectory; std::string name; };
struct TWLSettings { enum { EThemeDSi, EThemeSaturn, EThemeHBL }; };
struct Settings { bool navTwoPhase=false; int theme=TWLSettings::EThemeDSi; } settings;
Settings &ms(){return settings;}
int PAGENUM=0,CURPOS=0,file_count=0,spawnedtitleboxes=0,progressBarLength=0;
bool nowLoadingDisplaying=false,showProgressBar=false,showProgressIcon=false,fadeType=true;
int navTwoPhaseWindow=0;
bool navFolderTiles[40],navBackTiles[40],isDirectory[40],navSlotReady[40];
u32 vblankCount=0,navBgOpsObjTicks=0,navBgOpsSndTicks=0;
bool preparing=false,holding=false,carry=false,cached=false,resident=false,homePageStill=false;
vector<int> filled,icons; vector<bool> services; static bool slotReadCard=true;   // every tile here comes from the card, none from memory
int deferred=0;
static bool loading=false;   // the "now loading" picture stands: the page fades it out
static bool folderLeft=false;   // B: the page is the row the folder stands in
static bool rowUnseen=false;   // Home comes back on another row: that row is read behind the closed page
bool homeMenuPreparing(){return preparing;}
bool navTransitionHolding(){return holding;}
bool navCarryRowHeld(){return carry;}
bool navTrace(){return false;} bool navEnabled(){return true;} bool library=true;bool navLibraryEnabled(){return library;}
u32 navTicks(){return 0;} u32 navTicksToUs(u32 n){return n;}
enum {NavSpanInfoPage};
void navSpanBegin(int){} void navSpanEnd(int){} void navLogNote(const char*){}
void clearText(){} void displayNowLoading(bool){}
bool folderOpens=false; int beats=0; bool navObjectFolderOpens(){return folderOpens;}   // its games fly by themselves: the page takes no turn of the menu's meanwhile, only the sound's
struct Sound{bool streamCanWait(){return false;} void updateStream(){}}; Sound &snd(){static Sound s;return s;} void gameSfxTick(){++beats;} void gamePreviewExitTick(bool){}
bool navPageUsable(int,int){return cached;}
bool navPageAllResident(const vector<DirEntry>&,int,int){return resident;}
void navSlotWindow(int &first,int &count){first=CURPOS<=1?0:CURPOS>=37?35:CURPOS-2;count=CURPOS<=1||CURPOS>=37?5:6;}
void navPageReset(int){std::fill_n(navSlotReady,40,false);}
void navTwoPhaseArm(u32 n){deferred=n;}
void navFillSlotBody(const vector<DirEntry>&,int i){filled.push_back(i);++vblankCount;}
void navIconUpdate(const vector<DirEntry>&,int i){assert(navSlotReady[i]);icons.push_back(i);++vblankCount;}
void bgOperations(bool wait){services.push_back(wait);if(wait)++vblankCount;}
'''
tests = r'''
struct Result { vector<int> filled,icons; vector<bool> services; int boxes,deferred; };
Result run(bool home,int count,int cursor,int page,bool cache,bool inMemory,bool held,bool carried,bool twoPhase){
    preparing=home;holding=held;carry=carried;cached=cache;resident=inMemory;
    file_count=count;CURPOS=cursor;PAGENUM=page;settings.navTwoPhase=twoPhase;
    filled.clear();icons.clear();services.clear();vblankCount=0;spawnedtitleboxes=99;
    nowLoadingDisplaying=loading;progressBarLength=0;
    vector<vector<DirEntry>> entries(1);
    for(int i=0;i<count;++i)entries[0].push_back({i%2==0,i==0?"..":"entry"});
    getFileInfo(0,entries,true);
    const int available=std::min(40,std::max(0,count-page*40));
    assert(spawnedtitleboxes==available);
    for(int i=0;i<available;++i){
        assert(isDirectory[i]==entries[0][page*40+i].isDirectory);
        const bool back=isDirectory[i]&&entries[0][page*40+i].name=="..";
        assert(navBackTiles[i]==back);
        assert(navFolderTiles[i]==(isDirectory[i]&&(!back||library)));
    }
    return {filled,icons,services,spawnedtitleboxes,deferred};
}
int main(){
    struct Case {int count,cursor,page;vector<int> icons;};
    const Case cases[]={{0,0,0,{}},{3,0,0,{0,1,2}},{40,0,0,{0,1,2,3,4}},{40,1,0,{0,1,2,3,4}},{40,10,0,{8,9,10,11,12,13}},
        {40,38,0,{35,36,37,38,39}},{43,0,1,{0,1,2}}};
    unsigned checked=0;
    for(const auto &c:cases)for(int cacheMode=0;cacheMode<3;++cacheMode)
    for(int hold=0;hold<3;++hold)for(bool twoPhase:{false,true})for(bool lib:{false,true}){
        library=lib;
        auto normal=run(false,c.count,c.cursor,c.page,cacheMode==1,cacheMode==2,hold==1,hold==2,twoPhase);
        auto home=run(true,c.count,c.cursor,c.page,cacheMode==1,cacheMode==2,hold==1,hold==2,twoPhase);
        assert(normal.icons==c.icons&&home.icons==c.icons);
        assert(home.filled==normal.filled&&home.boxes==normal.boxes&&home.deferred==normal.deferred);
        assert(home.services.size()==normal.services.size()); // required service must still run
        const auto waited=[](const Result&r){return std::count(r.services.begin(),r.services.end(),true);};
        const int ordinaryWaits=cacheMode==0&&hold==0?int(c.icons.size()):0;
        assert(waited(normal)==ordinaryWaits);
#ifdef HOME_GUEST
        if(waited(home)!=0){
            fprintf(stderr,"initial Home still waited %ld times: count=%d cursor=%d page=%d\n",long(waited(home)),c.count,c.cursor,c.page);
            return 1;
        }
#else
        assert(home.services==normal.services); // no ordinary-build behavior change
        // The menu makes Home's page for the game it starts, both screens under the paper: every icon and service, and no wait.
        homePageStill=true;
        auto page=run(false,c.count,c.cursor,c.page,cacheMode==1,cacheMode==2,hold==1,hold==2,twoPhase);
        homePageStill=false;
        assert(waited(page)==0&&page.icons==c.icons&&page.filled==normal.filled&&page.services.size()==normal.services.size());
#endif
        // Under a held picture Home's icons go up behind it, without a service of their own.
#ifdef HOME_GUEST
        const size_t iconServices=hold==1?0:home.icons.size();
#else
        const size_t iconServices=home.icons.size();
#endif
        if(cacheMode==0)assert(home.services.size()==home.filled.size()+iconServices);
        else for(bool wait:home.services)assert(!wait);
        ++checked;
    }
    // Home back on another row: the same icons in the same slots, no waits, and the row's fade is not asked for.
    for(const auto &c:cases)for(bool twoPhase:{false,true}){
        loading=true;fadeType=true;auto seen=run(false,c.count,c.cursor,c.page,false,false,false,false,twoPhase);
        assert(!fadeType);rowUnseen=true;fadeType=true;auto unseen=run(false,c.count,c.cursor,c.page,false,false,false,false,twoPhase);rowUnseen=loading=false;
        assert(unseen.filled==seen.filled&&unseen.icons==c.icons&&unseen.services.size()==seen.services.size());
        for(bool wait:unseen.services)assert(!wait);
        assert(fadeType);
        ++checked;
    }
    // Out of a folder the row comes first: under a held picture a page from memory gives the others every second refresh, not each.
    // For that one page only, and nothing else about it changes.
    for(const auto &c:cases)for(int cacheMode=0;cacheMode<3;++cacheMode)for(bool held:{false,true}){
        const auto page=[&]{return run(false,c.count,c.cursor,c.page,cacheMode==1,cacheMode==2,held,false,false);};
        const auto usual=page();folderLeft=true;const auto left=page();assert(!folderLeft);const auto next=page();
        assert(left.filled==usual.filled&&left.icons==c.icons&&left.deferred==usual.deferred&&next.services==usual.services);
        if(cacheMode&&held)assert(left.services.size()==usual.services.size()/2);
        else if(!held)assert(left.services==usual.services);
        ++checked;
    }
    // A folder that opens moves by itself: under the held picture the page gets every icon and slot as ever, the sound its beat, and nothing else runs between.
    for(const auto &c:cases)for(int cacheMode=0;cacheMode<3;++cacheMode)for(bool held:{false,true}){
        const auto page=[&]{return run(false,c.count,c.cursor,c.page,cacheMode==1,cacheMode==2,held,false,false);};
        const auto usual=page();beats=0;folderOpens=true;const auto opens=page();folderOpens=false;
        assert(opens.filled==usual.filled&&opens.icons==usual.icons&&opens.deferred==usual.deferred&&opens.boxes==usual.boxes);
        if(held)assert(opens.services.size()+beats==usual.services.size()&&(!cacheMode||beats>0||usual.services.empty()));
        else assert(!beats&&opens.services==usual.services);
        ++checked;
    }
#ifdef HOME_GUEST
    printf("PASS guest: %u actual getFileInfo cases; hidden Home waits removed, all icons/slots/services retained\n",checked);
#else
    printf("PASS ordinary: %u actual getFileInfo cases; behavior unchanged\n",checked);
#endif
}
'''
def run(tag, body, guest, caught=False):
    cpp=out/(tag+'.cpp')
    cpp.write_text(harness+'\n'+body+'\n'+tests)
    exe=out/tag
    cmd=['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror',
         '-fsanitize=address,undefined','-fno-sanitize-recover=all']
    if guest:cmd+=['-DHOME_GUEST']
    subprocess.run(cmd+[str(cpp),'-o',str(exe)],check=True)
    done=subprocess.run([str(exe)],capture_output=caught,text=True)
    if caught:
        assert done.returncode and ('Assertion failed' in done.stderr or 'still waited' in done.stderr),tag+' was not caught'
        print('PASS: caught:',tag)
    else:assert done.returncode==0,tag
run('startup-row-ordinary',function,False)
run('startup-row-guest',function,True)
for tag,old,new,guest in [
    ('home-waits-again','\n\t                   && !HG_GUEST_VALUE(homePageStill, homeMenuPreparing())','',True),
    ('page-ahead-waits','HG_GUEST_VALUE(homePageStill, homeMenuPreparing())','HG_GUEST_VALUE(false, homeMenuPreparing())',False),
    ('unseen-row-waits',' && !rowUnseen\n','\n',False),
    ('unseen-row-fades','!navTransitionHolding() && !rowUnseen && ms()','!navTransitionHolding() && ms()',False),
    ('menu-stops-waiting','pageService(iconWait)','pageService(iconWait && homeMenuPreparing())',False),
    ('folder-left-as-ever','folderLeft && navTransitionHolding() ? 2 : 1','1',False),
    ('folder-left-unheld','folderLeft && navTransitionHolding() ? 2 : 1','folderLeft ? 2 : 1',False),
    ('folder-left-for-good','\tfolderLeft = false;\n','',False),
    ('folder-opens-unheld','navObjectFolderOpens() && navTransitionHolding()','navObjectFolderOpens()',False),
    ('folder-opens-silent','gameSfxTick(); ','',False),
    ('service-left-out','else pageService(iconWait);','else if (!homeMenuPreparing()) pageService(iconWait);',True)]:
    assert function.count(old)==1,(tag,function.count(old))
    run(tag,function.replace(old,new),guest,True)
