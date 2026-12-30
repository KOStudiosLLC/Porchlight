#!/usr/bin/env python3
"""Actual Home admission prefixes/rows/modal and CardIo; disposable host files only."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os, re, subprocess, tempfile
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'romsel_dsimenutheme/arm9/source'
INC=SRC.parent/'include'

def prefix(text,start,end):
    body=text.split(start,1)[1]
    return body.split(end,1)[0]

def admission(browse,library,menu):
    flags='const bool carryHere ='+prefix(browse,'const bool carryHere =','const bool backTileFirst')
    gates={
      'carry':prefix(browse,'auto carryRun = [&](bool byTouch, bool byOwner) -> CarryEnd {','std::vector<DirEntry> &listing'),
      'queue':prefix(browse,'const std::vector<DirEntry> &row, const std::vector<DirEntry> *origin = nullptr) {','if (out.refusal)'),
      'quiet':prefix(browse,'static bool navFileOpsQuietStep(bool writeQuiet) {','if (!writeQuiet'),
      'recent':prefix(library,'bool navLibraryRemoveRecent(const std::string &path) {','if (!navLibraryRecent()'),
      'save':prefix(library,'void navLibrarySave() {','if (!dirty'),
      'begin':prefix(menu,'bool navFileOpsBegin(const NavFileOps::Outcome &out) {','ColdFiles page;'),
    }
    assert 'if (HG_WRITE_VALUE(true, false) && (((ownX & pressed)' in browse,'read-only hide/delete admission missing (X must not fall through)'
    assert 'const bool holdLifts = carryByX || holdRefusal != NavRefusal::None;' in browse and 'carryRun(true, true)' in browse and 'carryRun(false, true)' in browse
    assert 'if (HG_WRITE_VALUE(navNewFolderRequested, (navNewFolderRequested = false)))' in browse
    # In a Home that may not write, the browser's own X is Recent's alone ("Remove", kept as a note for the menu), and never while a game
    # is held: then X is the question about closing it, before anything else looks at the key
    assert 'const unsigned ownX = HG_WRITE_VALUE(pressed & ~navHookOtherKeys() & KEY_X, navLibraryRecent() ? pressed & KEY_X : 0u);' in browse and browse.count('const unsigned ownX = ')==1
    held=browse.find('if ((pressed & KEY_X) && !homeMenuStayed()')
    assert 0<held<browse.find('if ((pressed & KEY_X) && HG_WRITE_VALUE(false, true) && !(navLibraryRecent() && HomeNotes::can()) && !homeThenAsk(HOME_THEN_X))')<browse.find('const unsigned ownX = ')
    assert 'if (ownX && (pressed & KEY_X) && navLibraryRecent()' in browse
    remove=library[library.index('bool navLibraryRemoveRecent('):];remove=remove[:remove.index('\n}\n')]
    assert '#ifdef HOME_GUEST\n        if (HG_WRITE_VALUE(false, true)) saved = HomeNotes::keepGone(path); else\n#endif\n' in remove and remove.count('navLibrarySave()')==1
    # A half done change is put right by the menu's start, and by a Home that was built anew for it; by no other Home
    recovery=prefix(menu,'bool navFileOpsRecover() {','\n}')
    assert 'recover(card,' not in recovery and 'recover(card,' in prefix(menu,'static bool putRight() {','\n}')
    assert 0<recovery.find('if (!homeMenuReopenFinishes()) return true;')<recovery.find('putRight()')<recovery.find('hgSdWriteNoMore();')
    out=r'''
#include <cassert>
#include <string>
#include <cstdio>
#include "common/homeGuestFixed.h"
#include "common/navShortcutTable.h"
enum class CarryEnd {None, Dropped};
struct Settings {int theme=0,sortMethod=0;bool kioskMode=false,preventDeletion=false;} settings;
namespace TWLSettings {enum {EThemeSaturn=1,EThemeHBL=2,ESortCustom=3};}
Settings &ms(){return settings;}
bool libraryOn=false,recentOn=false,dirInfoIniFound=false;
bool navLibraryEnabled(){return libraryOn;}bool navLibraryRecent(){return recentOn;}
int effects=0;
bool mayWrite=false, working=false;                 // HOME_WRITES: the game is closed and the loader writes (hgSdMayWrite())
extern "C" bool hgSdMayWrite(){return mayWrite;}
bool navBrowseWorks(){return working;}
namespace NavUndo { bool here(){return false;} }   // "Deleted": where nothing is lifted (nav_undo_test.py)
void navOrderKeepAsides(){}   // Sort's marks, kept beside the same file: none in Home
'''
    for name,body in gates.items():
        result='CarryEnd' if name=='carry' else 'void' if name=='save' else 'bool'
        tail='return CarryEnd::Dropped;' if name=='carry' else '' if name=='save' else 'return true;'
        out+=result+' gate_'+name+'(){'+body+'++effects;'+tail+'}\n'
    out+='bool carryAdmission(bool touch,bool up){'+flags+'return touch?carryByX:up?carryByUp:carryByX;}\n'
    out+=r'''
int main(){
 for(int may=0;may<=MAY;++may){mayWrite=may;effects=0;
 const bool home=HG_GUEST_VALUE(false,true)&&!may;unsigned cases=0;
 for(int theme=0;theme<4;++theme)for(int bits=0;bits<32;++bits){
  settings.theme=theme;libraryOn=bits&1;recentOn=bits&2;dirInfoIniFound=bits&4;
  settings.kioskMode=bits&8;settings.sortMethod=(bits&16)?TWLSettings::ESortCustom:0;
  for(bool touch:{false,true})for(bool up:{false,true}){
   bool expected=!home && theme!=TWLSettings::EThemeSaturn && theme!=TWLSettings::EThemeHBL && !recentOn && !dirInfoIniFound &&
       ((touch||!up)?libraryOn&&!settings.kioskMode:!libraryOn&&settings.sortMethod==TWLSettings::ESortCustom);
   assert(carryAdmission(touch,up)==expected);++cases;
  }
 }
 gate_carry();gate_queue();gate_quiet();gate_save();gate_begin();
 assert(effects==(home?0:5));
 if(home&&MAY){working=true;gate_quiet();assert(effects==1);working=false;effects=0;}   // what has begun is seen through to its answer, also when the card stops taking it
 gate_recent();assert(effects==(home?1:6));   // asked in Home too: a note where it may not write, no file (above)
 for(unsigned cond=0;cond<(1u<<NavArb::FCondCount);++cond) {
  for(const auto &row:NavArb::kShortcuts){
   bool live=(cond&row.needs)==row.needs && !(cond&row.unless);
   switch(row.action){
    case NavArb::ActLift:case NavArb::ActHidePrompt:case NavArb::ActRemoveRecent:
    case NavArb::ActCarryDrop:case NavArb::ActCarryHidePrompt:case NavArb::ActCarryDropDown:
    case NavArb::ActCarryTouch:case NavArb::ActDeleteGame:case NavArb::ActHideToggle:
    case NavArb::ActDefaultFolder:case NavArb::ActNewFolder:if(cond&NavArb::FReadOnly)assert(!live);break;
    case NavArb::ActActivate:case NavArb::ActBack:case NavArb::ActMoveLeft:case NavArb::ActMoveRight:
    case NavArb::ActPagePrev:case NavArb::ActPageNext:assert(!(row.unless&NavArb::FReadOnly));break;
   }
  }++cases;
 }
 printf("PASS production carry admission, dispatch prefixes and registry: home=%d cases=%u effects=%d\n",home,cases,effects);
 }
}
'''
    return out

CARD=r'''
#include "navFileOpsCard.h"
#include <cassert>
#include <fstream>
#include <sys/stat.h>
int main(int argc,char**argv){
 assert(argc==2);std::string p=argv[1],file=p+"/original",renamed=p+"/renamed",fresh=p+"/fresh",dir=p+"/dir";
 mkdir(dir.c_str(),0700);{std::ofstream out(file);out<<"keep";}
 NavFileOps::CardIo io;using NavFileOps::Err;
 assert(io.makeDir(p+"/newdir")==Err::Locked);assert(io.removeDir(dir)==Err::Locked);
 assert(io.remove(file)==Err::Locked);assert(io.rename(file,renamed)==Err::Locked);
 assert(io.setHidden(file,true)==Err::Locked);assert(io.create(fresh,"changed")==Err::Locked);
 assert(io.overwrite(file,0,"bad")==Err::Locked);
 std::string bytes;assert(io.read(file,bytes)&&bytes=="keep");NavFileOps::Info st;
 assert(io.info(dir,st)&&st.exists&&st.dir);assert(io.info(fresh,st)&&!st.exists);assert(io.info(renamed,st)&&!st.exists);
 std::vector<NavFileOps::DirEntry> entries;assert(io.list(p,entries)&&entries.size()==2);
 puts("PASS all seven production card writers refuse Home; info/list/read and original bytes preserved");
}
'''
# The same seven once the game is closed: they are the menu's own then.
CARD_WRITES=r'''
#include "navFileOpsCard.h"
#include <cassert>
#include <fstream>
#include <sys/stat.h>
bool may=false;extern "C" bool hgSdMayWrite(){return may;}
int main(int argc,char**argv){
 assert(argc==2);std::string p=argv[1],file=p+"/original",renamed=p+"/renamed",fresh=p+"/fresh",dir=p+"/dir";
 {std::ofstream out(file);out<<"keep";}
 NavFileOps::CardIo io;using NavFileOps::Err;
 assert(io.makeDir(dir)==Err::Locked);assert(io.create(fresh,"new")==Err::Locked);assert(io.rename(file,renamed)==Err::Locked);
 may=true;NavFileOps::Info st;
 assert(io.makeDir(dir)==Err::Ok);assert(io.info(dir,st)&&st.exists&&st.dir);
 assert(io.create(fresh,"new")==Err::Ok);assert(io.overwrite(fresh,0,"NEW")==Err::Ok);
 std::string bytes;assert(io.read(fresh,bytes)&&bytes=="NEW");
 assert(io.rename(file,renamed)==Err::Ok);assert(io.info(file,st)&&!st.exists);assert(io.remove(renamed)==Err::Ok);assert(io.removeDir(dir)==Err::Ok);
 may=false;assert(io.remove(fresh)==Err::Locked);
 puts("PASS once the game is closed the card writers write, and stop when the loader stops");
}
'''

def main():
    browse=(SRC/'fileBrowse.cpp').read_text();library=(SRC/'navLibrary.cpp').read_text();menu=(SRC/'navFileOpsMenu.cpp').read_text()
    with tempfile.TemporaryDirectory(prefix='home-readonly-') as td:
        t=Path(td);cxx=os.environ.get('CXX','clang++')
        flags=['-std=c++17','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-DHG_HOST_TEST',
               '-I'+str(ROOT/'universal/include'),'-I'+str(ROOT/'universal/home_guest/include'),'-I'+str(INC)]
        def compile_run(name,code,home=True,extra=(),negative=False,writes=False):
            source=t/(name+'.cpp');source.write_text(code);binary=t/name
            subprocess.run([cxx,*flags,*(['-DHOME_GUEST'] if home else []),*(['-DHOME_WRITES=1','-DMAY=1'] if writes else ['-DMAY=0']),str(source),*map(str,extra),'-o',str(binary)],check=True)
            files=t/(name+'-files');files.mkdir()
            run=subprocess.run([str(binary),str(files)],capture_output=True,text=True)
            if negative:
                assert run.returncode!=0 and 'Assertion failed' in run.stderr,(name,run.returncode,run.stdout,run.stderr)
                print('REJECTED compiled',name,flush=True)
            else:
                assert run.returncode==0,(name,run.returncode,run.stdout,run.stderr)
                print(run.stdout.strip(),flush=True)
        code=admission(browse,library,menu)
        compile_run('admission-home',code);compile_run('admission-normal',code,home=False);compile_run('admission-home-writes',code,writes=True)
        for tag,old,new in [('carry-gate','HG_UNWRITTEN_RETURN(CarryEnd::None);',''),
                            ('touch-admission','HG_WRITE_VALUE(true, false) && ms().theme','ms().theme'),
                            ('queue-gate','HG_UNWRITTEN_RETURN(false); // Refuse before queueing or promising a landing.','')]:
            assert old in browse
            compile_run(tag,admission(browse.replace(old,new,1),library,menu),negative=True)
            compile_run(tag+'-writes',admission(browse.replace(old,new,1),library,menu),negative=True,writes=True)
        compile_run('card-home',CARD,extra=[SRC/'navFileOpsCard.cpp'])
        compile_run('card-home-writes',CARD_WRITES,extra=[SRC/'navFileOpsCard.cpp'],writes=True)
        # Each of the seven refusals taken out alone must be seen
        card=(SRC/'navFileOpsCard.cpp').read_text();gate='if (!cardWritesAllowed) return Err::Locked;'
        assert card.count(gate)==7,card.count(gate)
        at=-1
        for n in range(7):
            at=card.index(gate,at+1);open_card=t/('card-without-%d.cpp'%n);open_card.write_text(card[:at]+card[at+len(gate):])
            compile_run('card-without-refusal-%d'%n,CARD,extra=[open_card],negative=True)
        modal=(SRC/'navDialogInput.h').read_text()
        modal='\n'.join(line for line in modal.splitlines() if not line.startswith('#'))
        pre=r'''
#include <cassert>
#include <cstdio>
#include "common/navShortcutTable.h"
bool hgSdMayWrite(){return false;}
struct NavDpadPause{void end(){}};void navPadBackToRow(){}unsigned bits=NavArb::FReadOnly;
unsigned navArbiterContext(){return NavArb::CtxBrowse;}unsigned navArbiterConditionBits(){return bits;}
unsigned navKeyCatcherResync(){return 0;}void navArbiterEnter(unsigned,unsigned b,unsigned=0){bits=b;}
void navArbiterJudge(){}void navArbiterConditions(unsigned b){bits=b;}unsigned navDialogTake(){return 0;}bool gameWaitQuestion(bool){return false;}
'''
        post='\nint main(){NavDialogInput d(NavArb::CtxPrompt,NavArb::FCanDelete);d.shown();assert(bits&NavArb::FReadOnly);puts("PASS actual modal preserves read-only capability");}\n'
        compile_run('modal',pre+modal+post,home=False)
        assert '((base & ~NavArb::FReadOnly) | readOnly(base | conditions))' in modal
        compile_run('modal-drops-capability',pre+modal.replace('((base & ~NavArb::FReadOnly) | readOnly(base | conditions))','base')+post,home=False,negative=True)
    print('PASS Home read-only admission/backend guard; no write capability or emulator claim',flush=True)

if __name__=='__main__':main()
