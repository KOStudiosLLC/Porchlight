#include "navFileOpsRows.h"
#include "navFileOpsCard.h"
#include "navFileOpsSession.h"
#include "../source/navFileOpsRowMotion.h"
#include <cassert>
#include <unistd.h>
using namespace NavFileOps;
struct Entry { std::string name; bool isDirectory = false; int position = 0; bool customPos = false; unsigned fileSize = 0, fatTime = 0; };
static Rows<Entry> rows;
static CardIo card;
static unsigned parts = 0;
static bool readEntry(const std::string &p, Entry &e, bool &visible) {
 Info info;
 if (!card.info(p, info)) return false;
 e.name = nameOf(p); e.isDirectory = info.dir; e.fileSize = info.size;
 visible = info.exists && !info.hidden && (info.dir || (e.name.size()>4 && e.name.substr(e.name.size()-4)==".nds"));
 return true;
}
static void committed(const Plan &p) { assert(rows.committed(p, readEntry)); ++parts; }
static std::vector<std::string> names(const std::string &folder) {
 auto *r = rows.find(folder); assert(r);
 std::vector<std::string> out; for (const auto &e : r->entries) out.push_back(e.name); return out;
}
static Entry e(const std::string &name, bool dir=false) { Entry value; value.name=name; value.isDirectory=dir; return value; }
int main(int argc, char **argv) {
 assert(argc==2 && chdir(argv[1])==0);
 assert(card.makeDir("sd:")==Err::Ok);
 assert(card.makeDir("sd:/games")==Err::Ok);
 for (const char *name : {"A.nds","Blue.nds","Red.nds","Z.nds","Blue.sav","Red.sav"})
  assert(card.create(std::string("sd:/games/")+name,"kept")==Err::Ok);
 rows.keep("sd:/games", {e("..",true),e("A.nds"),e("Blue.nds"),e("Red.nds"),e("Z.nds")});
 Context ctx; ctx.files=NoteFiles::on("sd:"); ctx.gameExtensions={".nds"};
 FollowNotes notes(card,ctx.files); Session session(card,notes); Planner planner(card,ctx);
 auto execute=[&](const Outcome &out) {
  assert(!out.refusal && session.queue(out));
  const auto unchanged=names("sd:/games"); const auto was=parts;
  for (int i=0;i<10;++i) assert(!session.service(false,ctx,committed));
  assert(parts==was && names("sd:/games")==unchanged);
  unsigned limit=10000;
  while (!session.service(true,ctx,committed)) assert(--limit);
  assert(session.result().kind==Result::Done && parts>was);
 };
 // Deleted and brought back: it leaves the row, its save stays, and it stands where it stood, in a row nobody ever ordered by hand too.
 rows.keep("sd:/games", {e("..",true),e("Z.nds"),e("Blue.nds"),e("A.nds"),e("Red.nds")});
 const auto stood=names("sd:/games");
 execute(planner.putAway("sd:/games","Blue.nds"));
 assert((names("sd:/games")==std::vector<std::string>{"..","Z.nds","A.nds","Red.nds"}));
 Info lies; assert(card.info("sd:/games/Blue.sav",lies) && lies.exists);
 assert(card.info(deletedFolder("sd:")+"/Blue.nds",lies) && lies.exists);
 rows.was=stood;
 execute(planner.putBack("sd:","Blue.nds"));
 rows.was.clear();
 assert(names("sd:/games")==stood);
 rows.keep("sd:/games", {e("..",true),e("A.nds"),e("Blue.nds"),e("Red.nds"),e("Z.nds")});
 auto create=planner.createFolder("sd:/games",{"A.nds","Blue.nds","Red.nds","Z.nds"},1);
 const auto quietly=parts; assert(session.queue(create)); session.cancelQueued(); assert(parts==quietly);
 execute(create);
 assert((names("sd:/games")==std::vector<std::string>{"..","A.nds","New folder","Blue.nds","Red.nds","Z.nds"}));
 execute(planner.dropCreate("sd:/games","Blue.nds","Red.nds","Pokemon Blue","Pokemon Red"));
 assert((names("sd:/games")==std::vector<std::string>{"..","A.nds","New folder","Pokemon","Z.nds"}));
 assert((names("sd:/games/Pokemon")==std::vector<std::string>{"..","Red.nds","Blue.nds"}));
 execute(planner.move("sd:/games/Pokemon","Red.nds","sd:/games",{"A.nds","New folder","Red.nds","Pokemon","Z.nds"}));
 assert((names("sd:/games")==std::vector<std::string>{"..","A.nds","New folder","Red.nds","Pokemon","Z.nds"}));
 assert((names("sd:/games/Pokemon")==std::vector<std::string>{"..","Blue.nds"}));
 // A clashing destination is rejected without touching the projected rows.
 assert(card.create("sd:/games/Blue.nds","clash")==Err::Ok);
 const auto before=names("sd:/games");
 assert(planner.move("sd:/games/Pokemon","Blue.nds","sd:/games").refusal);
 assert(names("sd:/games")==before);
 assert(card.remove("sd:/games/Blue.nds")==Err::Ok);
 execute(planner.moveAllOut("sd:/games","Pokemon"));
 assert(!rows.find("sd:/games/Pokemon"));
 assert((names("sd:/games")==std::vector<std::string>{"..","A.nds","New folder","Red.nds","Blue.nds","Z.nds"}));
 execute(planner.deleteGame("sd:/games","Red.nds"));
 Info save; assert(card.info("sd:/games/Red.sav",save)&&save.exists);
 execute(planner.deleteFolder("sd:/games","New folder"));
 assert((names("sd:/games")==std::vector<std::string>{"..","A.nds","Blue.nds","Z.nds"}));
 // Missing snapshots stay unknown: never invent the untouched contents of a
 // destination which was not visited. A known nested row follows a moved dir.
 assert(card.makeDir("sd:/games/Dir")==Err::Ok);
 assert(card.makeDir("sd:/games/Dir/Sub")==Err::Ok);
 assert(card.makeDir("sd:/games/Target")==Err::Ok);
 rows.keep("sd:/games/Dir/Sub",{e("..",true)});
 execute(planner.move("sd:/games","Dir","sd:/games/Target"));
 assert(rows.find("sd:/games/Target/Dir/Sub") && !rows.find("sd:/games/Target"));
 // Each large-batch part is applied, not just the last journal plan.
 execute(planner.createFolder("sd:/games"));
 for(int i=0;i<120;++i) {
  const auto stem="sd:/games/New folder/Batch "+std::to_string(i);
  assert(card.create(stem+".nds","game")==Err::Ok);
  assert(card.create(stem+".sav","save")==Err::Ok);
 }
 const auto previous=parts;
 execute(planner.moveAllOut("sd:/games","New folder"));
 assert(parts>previous+1);
 assert(names("sd:/games").size()==124);
 // Read failure is loud, never a silently missing row entry.
 assert(!rows.changed("sd:/games/A.nds",[](const std::string &,Entry &,bool &){return false;}));
 for(int offset : {-500,-58,-7,0,7,58,500}) {
  NavFileOpsRowMotion::State motion; motion.offset[2]=offset;
  int last=offset, ticks=0;
  while(motion.busy()) { assert(motion.tick()); assert(++ticks<30); assert(std::abs(motion.offset[2])<std::abs(last)); last=motion.offset[2]; }
  assert(!motion.tick());
 }
 puts("PASS in-RAM file-operation rows: create, shared folder, UP, move-all, delete, cache rekey, refusal, cancel, multipart and monotone existing row easing");
}
