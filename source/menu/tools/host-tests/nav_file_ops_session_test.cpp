#include "navFileOpsCard.h"
#include "navFileOpsSession.h"
#include <cassert>
#include <cstdio>
#include <unistd.h>
using namespace NavFileOps;
int main(int argc, char **argv) {
 assert(argc == 2 && chdir(argv[1]) == 0);
 CardIo io;
 assert(io.makeDir("sd:") == Err::Ok);
 assert(io.makeDir("sd:/games") == Err::Ok);
 Context ctx; ctx.files = NoteFiles::on("sd:"); ctx.gameExtensions = {".nds"};
 FollowNotes notes(io, ctx.files);
 Session session(io, notes);
 auto execute = [&](const Outcome &out) {
  assert(!out.refusal && session.queue(out));
  for (int i = 0; i < 20; ++i) assert(!session.service(false, ctx));
  unsigned limit = 10000;
  while (!session.service(true, ctx)) assert(--limit);
  if (session.result().kind != Result::Done) {
   fprintf(stderr, "op=%d name=%s result=%d why=%d %s\n", int(out.plan.op), out.plan.name.c_str(), int(session.result().kind), int(session.result().refusal.why), say(session.result().refusal).c_str());
   for (const auto &s : out.plan.steps) fprintf(stderr, "step %d state %d %s -> %s\n",int(s.kind),int(stateOf(io,s)),s.a.c_str(),s.b.c_str());
   fprintf(stderr,"settle=%d apply=%d\n",int(notes.settle()),int(notes.apply(out.plan.notes)));
  }
  assert(session.result().kind == Result::Done);
 };
 auto exists = [&](const std::string &p) { Info st; assert(io.info(p, st)); return st.exists; };
 Planner planner(io, ctx);
 const auto newFolder = planner.createFolder("sd:/games");
 assert(!newFolder.refusal && session.queue(newFolder));
 for (int i=0;i<20;++i) assert(!session.service(false,ctx));
 assert(!exists("sd:/_nds") && !exists("sd:/games/New folder"));
 session.cancelQueued();
 assert(!session.busy() && !exists("sd:/_nds"));
 execute(newFolder);
 assert(exists("sd:/games/New folder"));
 assert(io.create("sd:/games/Pokemon Red.nds", "red") == Err::Ok);
 assert(io.create("sd:/games/Pokemon Red.sav", "save") == Err::Ok);
 assert(io.create("sd:/games/Pokemon Blue.nds", "blue") == Err::Ok);
 execute(planner.dropCreate("sd:/games", "Pokemon Red.nds", "Pokemon Blue.nds", "Pokemon Red", "Pokemon Blue"));
 assert(exists("sd:/games/Pokemon/Pokemon Red.nds") && exists("sd:/games/Pokemon/Pokemon Red.sav"));
 execute(planner.move("sd:/games/Pokemon", "Pokemon Red.nds", "sd:/games"));
 assert(exists("sd:/games/Pokemon Red.nds") && exists("sd:/games/Pokemon Red.sav"));
 assert(!notes.pending.empty());
 auto notEmpty = planner.deleteFolder("sd:/games", "Pokemon");
 assert(notEmpty.refusal.why == Why::NotEmpty);
 execute(planner.moveAllOut("sd:/games", "Pokemon"));
 assert(!exists("sd:/games/Pokemon") && exists("sd:/games/Pokemon Blue.nds"));
 // The oldest of the deleted ones goes before the next one comes: two changes, one after the other, and the second is the one to be told of.
 assert(io.create("sd:/games/Old.nds", "old") == Err::Ok);
 execute(planner.putAway("sd:/games", "Old.nds"));
 assert(io.create("sd:/games/Next.nds", "next") == Err::Ok);
 Outcome both = planner.putAway("sd:/games", "Next.nds", {}, true);
 both.first = {planner.removeDeleted("sd:", "Old.nds").plan};
 execute(both);
 assert(!exists("sd:/Deleted/Old.nds") && exists("sd:/Deleted/Next.nds") && !exists("sd:/games/Next.nds") && session.plan().op == Op::PutAway);
 const auto went = session.went();   // said once, and not again by the next change
 assert(went.op == Op::RemoveDeleted && went.name == "Old.nds" && session.went().name.empty());
 execute(planner.deleteGame("sd:/games", "Pokemon Red.nds"));
 assert(!exists("sd:/games/Pokemon Red.nds") && exists("sd:/games/Pokemon Red.sav"));
 execute(planner.deleteFolder("sd:/games", "New folder"));
 assert(!exists("sd:/games/New folder"));
 // Boot resumes a partial real-card-adapter operation and captures its notes.
 auto recoverPlan = planner.createFolder("sd:/games");
 Runner interrupted(io, notes); assert(interrupted.start(recoverPlan.plan));
 auto recovered = recover(io, notes, "sd:", [&](const Plan &p) { return planner.moveAllOut(p.to,p.name,p.insideOrder); });
 assert(recovered.kind == Recovery::Finished && exists("sd:/games/New folder"));
 assert(recover(io, notes, "sd:").kind == Recovery::Nothing);
 // More than one journal part: the menu owner must continue, not leave a
 // Continue record behind after the first quiet Runner completes.
 for (int i = 0; i < 120; ++i) {
  const auto name = "Batch " + std::to_string(i);
  assert(io.create("sd:/games/New folder/" + name + ".nds", "game") == Err::Ok);
  assert(io.create("sd:/games/New folder/" + name + ".sav", "save") == Err::Ok);
 }
 const auto batch = planner.moveAllOut("sd:/games", "New folder");
 assert(batch.plan.more);
 execute(batch);
 assert(session.moved() == 240 && session.total() == 240);
 assert(!exists("sd:/games/New folder"));
 for (int i = 0; i < 120; ++i) {
  const auto name = "Batch " + std::to_string(i);
  assert(exists("sd:/games/" + name + ".nds") && exists("sd:/games/" + name + ".sav"));
 }
 assert(recover(io, notes, "sd:").kind == Recovery::Nothing);
 puts("PASS session: no writes before quiet, cancel, shared-title folder, saves move/stay, move-all, boot recovery");
}
