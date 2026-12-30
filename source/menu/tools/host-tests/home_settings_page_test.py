#!/usr/bin/env python3
"""Run the page's actual error and Back branches, without an ARM GUI."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib,subprocess,sys,tempfile
tmp=tempfile.TemporaryDirectory()   # a folder as argument keeps the files
root=pathlib.Path(__file__).resolve().parents[2];out=pathlib.Path(sys.argv[1] if len(sys.argv)>1 else tmp.name);out.mkdir(parents=True,exist_ok=True)
s=(root/'romsel_dsimenutheme/arm9/source/perGameSettings.cpp').read_text()
s=s[s.index('static void perGameSettingsPage'): ]
def block(at):
 start=s.index('{',at);n=1;i=start+1
 while n:n+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[at:i]
error=block(s.index('if (saveFailed) {',s.index('} while (!action);')))
back=block(s.index('if (action == NavArb::ActSetBack) {',s.index('case 18:',s.index('} while (!action);'))))
code=r'''
#include <cassert>
#include <string>
#include <cstdio>
namespace NavArb {enum {ActSetAccept=1,ActSetBack,ActSetCheats};}
static bool saveFailed,loadFailed,perGameSettingsChanged,saveOk,canLeave,readError;
static unsigned saved,loaded;
static std::string filename="fixture.nds";
struct Sound {void playBack(){} void playWrong(){}} sound;
Sound &snd(){return sound;}
bool savePerGameSettings(std::string){saved++;return saveOk;}
void loadPerGameSettings(std::string){loaded++;}
const char *homeSettingsError(){return readError?"read failed":"";}
bool homeSettingsCanLeave(){return canLeave;}
int step(unsigned action){for(unsigned pass=0;pass<2;pass++){if(pass)return 1;
'''+error+'\n'+back+r'''
return 2;}return 0;}
int main(){
 perGameSettingsChanged=true;saveOk=false;assert(step(NavArb::ActSetBack)==1);assert(saveFailed&&perGameSettingsChanged&&saved==1);
 assert(step(NavArb::ActSetBack)==1);assert(!saveFailed&&perGameSettingsChanged&&saved==1);
 assert(step(NavArb::ActSetBack)==1);saveOk=true;assert(step(NavArb::ActSetAccept)==0);assert(!perGameSettingsChanged&&saved==3);
 saveFailed=loadFailed=readError=true;canLeave=false;assert(step(NavArb::ActSetBack)==1);assert(step(NavArb::ActSetAccept)==1&&loadFailed&&loaded==1);
 readError=false;assert(step(NavArb::ActSetAccept)==1&&!loadFailed&&!saveFailed);assert(step(NavArb::ActSetBack)==0);
 saveFailed=true;loadFailed=false;perGameSettingsChanged=true;canLeave=false;assert(step(NavArb::ActSetCheats)==1&&perGameSettingsChanged);canLeave=true;assert(step(NavArb::ActSetCheats)==0&&!perGameSettingsChanged);
 saveFailed=perGameSettingsChanged=readError=true;loadFailed=false;assert(step(NavArb::ActSetCheats)==1&&perGameSettingsChanged&&saveFailed);readError=false; // reloading failed: nothing is given up
 saveFailed=loadFailed=true;assert(step(NavArb::ActSetBack)==0); // unavailable store can close without editing defaults
 puts("PASS actual page branches: failed Back remains dirty/open, edit/retry success, read-error retry/Back, unresolved-card Reload blocked");
}
'''
def run(tag,text,caught=False):
 p=out/(tag+'.cpp');p.write_text(text);subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined',str(p),'-o',str(out/tag)],check=True)
 done=subprocess.run([str(out/tag)],capture_output=caught,text=True)
 if caught:assert done.returncode and 'ssertion' in done.stderr,tag+' was not caught';print('PASS: caught:',tag)
 else:assert done.returncode==0,tag
run('page-test',code)
for tag,old,new in [
 ('failed-save-closes','snd().playWrong(); saveFailed = true; continue;','snd().playWrong(); saveFailed = true; perGameSettingsChanged = false; break;'),
 ('unread-settings-edited','if (homeSettingsError()[0]) continue;',''),
 ('left-with-a-card-unsure','if (!homeSettingsCanLeave()) continue;','')]:
 assert code.count(old)==1,(tag,code.count(old));run(tag,code.replace(old,new),True)
