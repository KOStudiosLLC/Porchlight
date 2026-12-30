#include "navFileOpsCard.h"
#include "navFileOpsSession.h"
#include <cstdio>
#include <memory>

// Only the settings singleton is a stand-in. The included function and its
// gates are extracted verbatim from navFileOpsMenu.cpp by the guard.
struct Settings {
 std::string romPath[2],romfolder[2],defaultRomfolder[2];
} settings;
Settings &ms(){return settings;}
std::unique_ptr<NavFileOps::FollowNotes> notes;
#include "rename_settings_owner.inc"

int main() {
 using namespace NavFileOps;
 CardIo io;NoteFiles files;notes.reset(new FollowNotes(io,files));
 std::string *values[]={&settings.romPath[0],&settings.romPath[1],
  &settings.romfolder[0],&settings.romfolder[1],
  &settings.defaultRomfolder[0],&settings.defaultRomfolder[1]};
 const char *keys[]={"ROM_PATH","SECONDARY_ROM_PATH","ROM_FOLDER",
  "SECONDARY_ROM_FOLDER","INITIAL_ROM_FOLDER","INITIAL_SECONDARY_ROM_FOLDER"};
 auto path=[](int i,const char *folder) {
  return std::string(i%2?"fat:/":"sd:/")+folder+(i<2?"/game.nds":"");
 };
 for(int i=0;i<6;++i) {
  *values[i]=path(i,"Old");
  notes->savedSettings.set("BEFORE",keys[i],*values[i]);
  notes->savedSettings.set("AFTER",keys[i],path(i,"New"));
 }
 if(!navFileOpsFollowSettings())return 2;
 for(int i=0;i<6;++i)if(*values[i]!=path(i,"New"))return 3;
 // A later navigation/choice may deliberately reuse the original path while
 // its durable acknowledgement is still waiting for the quiet settings save.
 for(int i=0;i<6;++i)*values[i]=path(i,"Old");
 if(navFileOpsFollowSettings()) {
  puts("FAIL: recovery mapping reapplied to a later user navigation");return 1;
 }
 for(int i=0;i<6;++i)if(*values[i]!=path(i,"Old"))return 4;
 // A fresh operation must follow its own notes even if the record on disk
 // still describes the original, already-consumed recovery.
 for(const char *device:{"sd:","fat:"}) {
  Note n;n.kind=NoteKind::RecentRekey;n.a=std::string(device)+"/Old";
  n.b=std::string(device)+"/Chosen";notes->pending.push_back(n);
 }
 if(!navFileOpsFollowSettings())return 5;
 for(int i=0;i<6;++i)if(*values[i]!=path(i,"Chosen"))return 6;
 if(navFileOpsFollowSettings() || !notes->pending.empty())return 7;
 puts("PASS real settings owner: all six fields, recovery once per boot, reused names stay chosen, fresh live notes follow once");
}
