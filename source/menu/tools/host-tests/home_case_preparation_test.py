#!/usr/bin/env python3
"""Home prepares a case one thing at a time (cover, then sleeve, then the opened case's
store) and shows it exactly as the menu does."""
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
for tid,source,limit in [('ASPE','ABCE',None),('A2DE','CRDE',None),('TRNE','ABCE',32+8192)]:
 data=bytearray((q/'sd/_nds/TWiLightMenu/caseart'/f'{source}.bin').read_bytes());data[8:12]=tid.encode()
 (q/'sd/_nds/TWiLightMenu/caseart'/f'{tid}.bin').write_bytes(data[:limit])
current=(src/'gameCase.cpp').read_text()
base=(kit/'harness.cpp').read_text()
checks=r"""
// Home's row asks both (gameCase.cpp): another game than the held one is selected here, and no arrow is held.
bool homeMenuPausedSelection() { return false; }
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }
static void coverBoundaryCheck() {
    for(int i=0;i<128*128;++i)cover[i]=0xffff;
    selectGame("ASPE",3);boxArtLoaded=true;
    for(int i=0;i<100 && assetRead!=24576;++i){++vblankCount;gameCaseTick();}
    assert(asset && staging && assetRead==24576 && !strcmp(assetId,"ASPE") && !details);
    const auto complete=fnv(current.pixels,sizeof(current.pixels));
    // The actual failure: selection changes before another case tick. Decode
    // must release the old loan itself, not rely on a future tick or Details.
    ms().cursorPosition[0]=4;memcpy(gameTid[4],"A2DE",5);isValid[4]=true;
    boxArtLoaded=false;
    {GameCaseCoverScope cover;
     assert(!asset && !staging && !store);
     assert(fnv(current.pixels,sizeof(current.pixels))==complete);
     // A callback may service the case during either fallback decode.
     boxArtLoaded=true;
     for(int i=0;i<3;++i){++vblankCount;gameCaseTick();assert(!staging);}
     {GameCaseCoverScope fallback;++vblankCount;gameCaseTick();assert(!staging);}
     boxArtLoaded=false;
    }
    // Delayed/missing cover releases the old loan even before decode starts.
    ms().cursorPosition[0]=3;boxArtLoaded=true;
    for(int i=0;i<100&&!staging;++i){++vblankCount;gameCaseTick();}
    assert(staging);boxArtLoaded=false;++vblankCount;gameCaseTick();assert(!staging && !asset);
    for(int i=0;i<8;++i){++vblankCount;gameCaseTick();assert(!staging);}
    assert(fnv(current.pixels,sizeof(current.pixels))==complete);
    boxArtLoaded=true;
    for(int i=0;i<100;++i){++vblankCount;gameCaseTick();}
    assert(!asset && !staging && !strcmp(attemptedId,"ASPE"));
    selectGame("TRNE",5);boxArtLoaded=true;
    for(int i=0;i<150 && strcmp(current.id,"TRNE");++i){++vblankCount;gameCaseTick();}
    assert(!strcmp(current.id,"TRNE"));const auto fallback=fnv(current.pixels,sizeof(current.pixels));
    for(int i=0;i<100;++i){++vblankCount;gameCaseTick();}
    assert(!asset && !staging && !strcmp(attemptedId,"TRNE"));
    assert(fnv(current.pixels,sizeof(current.pixels))==fallback);
    puts("PASS exact ASPE partial sleeve at24576 -> NSMB cover boundary, nested fallback scope, delayed cover cancellation/restart, truncated sleeve preserves complete pixels");
}

// Details as its page opens it: nothing of the inside before the page stands.
static void openDetails() { gameCaseSetDetails(true); for(int i=0;i<3;++i){++vblankCount;gameCaseTick();assert(!store);} gameCasePausePaint(false); }

static void lifetimeCheck() {
    for(int i=0;i<128*128;++i)cover[i]=0xffff;
    selectGame("ABCE",3);boxArtLoaded=true;
    for(int i=0;i<4;++i){++vblankCount;gameCaseTick();}
    assert(asset && staging && !store);
    const auto complete=fnv(current.pixels,sizeof(current.pixels));
    boxArtLoaded=false;gameCaseSetDetails(true);
    assert(!asset && !staging && !store && !contents && !plastic);
    assert(fnv(current.pixels,sizeof(current.pixels))==complete);
    assert(!gameCaseTake());gameCasePausePaint(false);
    for(int i=0;i<12;++i){++vblankCount;gameCaseTick();assert(!store && !asset && !staging);}
    assert(!gameCaseBack());gameCaseSetDetails(false); // cancels retained Open
    for(int pass=0;pass<3;++pass){
        boxArtLoaded=false;openDetails();assert(!store);
        assert(!gameCaseTake());
        for(int i=0;i<9;++i){++vblankCount;gameCaseTick();assert(!store && !asset);}
        gameCaseFront(cover,nullptr,128,128);boxArtLoaded=true;
        bool sleeve=false;
        for(int i=0;i<80;++i){++vblankCount;gameCaseTick();
            assert(!(store && staging));if(staging)sleeve=true;
        }
        assert(store && plasticDrawn && contentsRead==ContentsBytes && !contentsFile);
        assert(gameCaseInteriorView()==1); // the early Open was not dropped
        auto *owned=store;const auto art=fnv(current.pixels,sizeof(current.pixels));
        gameCaseSetDetails(true);gameCasePausePaint(true); // options over Details
        for(int i=0;i<5;++i){++vblankCount;gameCaseTick();assert(store==owned);}
        assert(fnv(current.pixels,sizeof(current.pixels))==art);
        gameCasePausePaint(false);gameCaseSetDetails(false);
        assert(!store && !contents && !plastic && !contentsFile && !contentsId[0]);
        for(int i=0;i<10;++i){++vblankCount;gameCaseTick();assert(!store);}
    }
    // Missing sleeve completes the preparation phase and still admits contents.
    selectGame("NOCE",4);boxArtLoaded=false;openDetails();gameCaseTake();
    for(int i=0;i<4;++i){++vblankCount;gameCaseTick();assert(!store);}
    boxArtLoaded=true;
    for(int i=0;i<160;++i){++vblankCount;gameCaseTick();assert(!(store&&staging));}
    assert(store && gameCaseInteriorView()==1);gameCaseSetDetails(false);
    // Cancel while a fresh sleeve is live; it may complete in Browse, but no
    // stale pending Open may reacquire an interior after Details has gone.
    selectGame("CRDE",5);boxArtLoaded=true;
    for(int i=0;i<120&&!asset;++i){++vblankCount;gameCaseTick();}
    boxArtLoaded=false;gameCaseSetDetails(true);gameCaseTake();gameCaseSetDetails(false);
    boxArtLoaded=true;for(int i=0;i<100;++i){++vblankCount;gameCaseTick();assert(!store);}
    assert(gameCaseBeginQuickLaunch());assert(store);
    for(int i=0;i<40;++i){++vblankCount;gameCaseTick();}
    gameCaseCancelQuickLaunch();gameCaseEndQuickLaunch(false);assert(!store && !contents && !plastic);
    puts("PASS actual case preparation: interrupted sleeve, delayed cover, retained Open, cancel/reopen x3, missing sleeve, options ownership and quick cancel; no sleeve/interior overlap");
}
"""

sys.path.insert(0,str(Path(__file__).resolve().parent));import home_beside_menu
def build(label,code,home):
 d=q/label;shutil.copytree(kit/'stubs',d);(d/'gameCase.cpp').write_text(code)
 h=home_beside_menu.ready_sleeve(d,base)
 if home:
  h=h.replace('int main(int argc, char **argv) {',checks+'\nint main(int argc, char **argv) {')
  h=h.replace('const std::vector<Scenario> all = scenarios();','if (!strcmp(argv[3],"boundary")) { coverBoundaryCheck(); return 0; }\n    if (!strcmp(argv[3],"lifetime")) { lifetimeCheck(); return 0; }\n    const std::vector<Scenario> all = scenarios();')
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
def passes(label,scenario):
 rc,text=run(label,scenario);assert rc==0 or ('assert' in text.lower() and 'fail' in text.lower()),(label,scenario,rc,text[-400:]);return rc==0
for scenario in ['lifetime','boundary']:
 assert passes('home',scenario),run('home',scenario)[1][-400:];print(run('home',scenario)[1].strip())
wait='(details && !detailsComing && boxArtLoaded && !asset && !next.id[0]\n         && selectedCase() && !strcmp(attemptedId, current.id))'
for label,old,new,scenario in [
 ('store-beside-the-sleeve',wait,'details','lifetime'),
 ('cover-beside-the-sleeve','{ ++coverReaders; prepareCover(); }','{ ++coverReaders; }','boundary'),
 ('sleeve-read-during-a-cover','{ ++coverReaders; prepareCover(); }','{ prepareCover(); }','boundary')]:
 assert current.count(old)==1,(label,current.count(old));code=current.replace(old,new)
 build(label,code,True);assert not passes(label,scenario),label+' was not caught';print('PASS: caught:',label)
print('PASS Home case preparation; host only')
