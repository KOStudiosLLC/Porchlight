#!/usr/bin/env python3
"""Home owns the opened case's heap only while Details or a quick launch has it, and
shows the case exactly as the menu does."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess,importlib.util,shutil,sys,tempfile
import argparse
p=argparse.ArgumentParser(description='Focused actual Home case-store lifetime and raster regression checks; host only.')
tmp=tempfile.TemporaryDirectory()
p.add_argument('--output',type=Path,default=Path(tmp.name)/'out',help='a new folder that keeps the files')
a=p.parse_args()
r=Path(__file__).resolve().parents[2];q=a.output.resolve();q.mkdir(parents=True,exist_ok=False)
src=r/'romsel_dsimenutheme/arm9/source';kit=r/'tools/host-tests/case_power_tap'
spec=importlib.util.spec_from_file_location('case_fixture',r/'tools/host-tests/power_tap_states_test.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
m.write_assets(q/'sd')
current=(src/'gameCase.cpp').read_text()
base=(kit/'harness.cpp').read_text()
checks=r"""
// Home's row asks both (gameCase.cpp): another game than the held one is selected here, and no arrow is held.
bool homeMenuPausedSelection() { return false; }
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }
static void lifetimeCheck() {
    for(int i=0;i<128*128;++i)cover[i]=0xffff;
    selectGame("ABCE",3);boxArtLoaded=true;
    for(int i=0;i<60;++i){++vblankCount;gameCaseTick();}
    assert(!store && !contents && !plastic);
    for(int pass=0;pass<3;++pass){
        gameCaseSetDetails(true); assert(!store);   // the sleeve first, and the page has to stand
        for(int i=0;i<4;++i){++vblankCount;gameCaseTick();assert(!store);}
        gameCasePausePaint(false);
        for(int i=0;i<60&&!store;++i){++vblankCount;gameCaseTick();}
        assert(store && contents && !plastic);   // the old tray has a block of its own, made only when it is drawn
        auto *owned=store;
        gameCasePausePaint(true); ++vblankCount;gameCaseTick(); assert(store==owned);
        gameCasePausePaint(false);
        for(int i=0;i<50;++i){++vblankCount;gameCaseTick();}
        assert(contentsRead==ContentsBytes && !contentsFile);
        gameCaseSetDetails(false);
        assert(!store && !contents && !plastic && !contentsFile && !contentsId[0]);
        for(int i=0;i<10;++i){++vblankCount;gameCaseTick();assert(!store);}
    }
    assert(gameCaseBeginQuickLaunch());assert(store);
    for(int i=0;i<40;++i){++vblankCount;gameCaseTick();}
    gameCaseCancelQuickLaunch();gameCaseEndQuickLaunch(false);
    assert(!store && !contents && !plastic && !contentsFile);
    hostPreviewOwns=true;
    for(int i=0;i<5;++i){++vblankCount;gameCaseTick();assert(!store);}
    puts("PASS actual gameCase.cpp: closed Browse, Details reopen x3, paused settings ownership, full contents, quick cancel and preview takeover lifetime");
}
"""
sys.path.insert(0,str(Path(__file__).resolve().parent));import home_beside_menu
def build(label,code,home):
 d=q/label;shutil.copytree(kit/'stubs',d);(d/'gameCase.cpp').write_text(code)
 h=home_beside_menu.ready_sleeve(d,base)
 if home:
  h=h.replace('int main(int argc, char **argv) {',checks+'\nint main(int argc, char **argv) {')
  h=h.replace('const std::vector<Scenario> all = scenarios();','if (!strcmp(argv[3],"lifetime")) { lifetimeCheck(); return 0; }\n    const std::vector<Scenario> all = scenarios();')
 (d/'harness.cpp').write_text('#include <cassert>\n'+h)
 cmd=['clang++','-std=c++17','-O1','-w','-fsanitize=address,undefined','-fno-sanitize-recover=all','-DMENU_POWER_TAP_REPLY=1','-I',str(d),'-I',str(src),'-I',str(r/'romsel_dsimenutheme/arm9/include'),'-I',str(r/'universal/include')]+(['-DHOME_GUEST'] if home else [])
 with (d/'build.log').open('w') as log:subprocess.run(cmd+[str(d/'harness.cpp'),'-o',str(d/'harness')],stdout=log,stderr=subprocess.STDOUT,check=True)
def run(label,scenario,ready=False):
 d=q/label
 path=d/(scenario+('-ready' if ready else '')+'.log')
 with path.open('w') as log:rc=subprocess.run([str(d/'harness'),str(q/'sd'),str(m.NITRO),scenario,'-',*(['ready'] if ready else [])],stdout=log,stderr=subprocess.STDOUT).returncode
 return rc,path.read_text()
build('menu',current,False);build('home',current,True)

home_beside_menu.cold_arrivals(run)
ticks=closed=0
for scenario in ['browse-next-game','details-full-case','details-card-only','preview-owns']:
 seen=[]
 for label in ['menu','home']:
  rc,text=run(label,scenario,True);assert rc==0,(label,scenario,rc,text[-400:]);seen.append(text)
 n,c=home_beside_menu.compare(*seen,scenario);ticks+=n;closed+=c
assert (ticks,closed)==(2040,1126),(ticks,closed)
print("PASS sleeve ready: Home and the menu agree at all 2040 selected host ticks; raster and alpha identical at the 1126 with the case closed")
def passes(label):
 rc,text=run(label,'lifetime');assert rc==0 or ('assert' in text.lower() and 'fail' in text.lower()),(label,rc,text[-400:]);return rc==0
assert passes('home'),run('home','lifetime')[1][-400:];print(run('home','lifetime')[1].strip())
want='if (!store && !storeRefused && (quickLaunch ||'
for label,old,new in [
 ('store-while-browsing',want,'if (!store && !storeRefused && (true ||'),
 ('store-at-the-press','if (active && !details) prepareCover();','if (active && !details) { prepareCover(); ensureStore(); }'),
 ('store-kept-after-details','if (!active) releaseClosedStore();','')]:
 assert current.count(old)==1,(label,current.count(old))
 build(label,current.replace(old,new),True);assert not passes(label),label+' was not caught';print('PASS: caught:',label)
print('PASS Home case store lifetime; host only')
