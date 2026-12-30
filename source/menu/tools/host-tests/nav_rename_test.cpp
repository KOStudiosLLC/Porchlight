#include "navRenameModel.h"
#include "navFileOpsCard.h"
#include "navFileOpsSession.h"
#include "navFileOpsRows.h"
#include <cassert>
#include <set>
#include <unistd.h>

using namespace NavFileOps;
struct Entry { std::string name; bool isDirectory=false; int position=0; bool customPos=false; };
static Rows<Entry> rows;
static CardIo card;
static void committed(const Plan &plan) {
 assert(rows.committed(plan, [](const std::string &p, Entry &e, bool &visible) {
  Info i; if (!card.info(p,i)) return false;
  e.name=nameOf(p); e.isDirectory=i.dir; visible=i.exists; return true;
 }));
}
int main(int argc,char **argv) {
 using namespace NavRename;
 const auto names=suggestions("New folder",{"Pokemon Blue","Pokemon Red"},{".nds",".nds"});
 assert((names==std::vector<std::string>{"Pokemon","Nintendo DS","Favorites","New folder"}));
 assert((suggestions("Favorites",{}, {})==std::vector<std::string>{"Favorites"}));
 for (const auto &s:suggestions("Old",{"Bad/name","Bad/name"},{".nds",".gba"}))
  assert(checkNewName(s)==NameProblem::None);
 Editor editor(names);
 assert(editor.selected==0 && editor.field.text=="Pokemon" && editor.field.selectedAll);
 auto initial=keys(editor.caps,editor.symbols,names,"Cancel","Rename");
 assert(editor.activate(initial[0])==Save && editor.field.text=="Pokemon");
 assert(editor.activate(initial[names.size()])==Letter && editor.field.text=="Q");
 assert(!editor.field.selectedAll && !editor.caps);
 Field field; field.text="Old"; assert(field.insert("é") && field.text=="é");
 assert(field.insert("🙂") && field.text=="é🙂"); field.erase(); assert(field.text=="é");
 field.erase(); assert(field.text.empty()); field.erase();
 assert(field.replace("A/B"));
 assert(!field.replace(std::string(256,'x')) && field.text=="A/B");
 assert(!field.replace(std::string(1,char(0xc0))) && field.text=="A/B");
 field.selectedAll=true; field.erase(); assert(field.text.empty());
 for (bool caps:{false,true}) for (bool symbols:{false,true}) {
  const auto k=keys(caps,symbols,names,"Cancel","Rename");
  assert(k[0].kind==Suggestion && k[3].kind==Suggestion && k[4].kind==Letter);
  for (size_t i=0;i<k.size();++i) {
   const auto r=k[i].rect;
   assert(r.left>=NavSheet::Left && r.right<=NavSheet::Right && r.top>=NavSheet::Top && r.bottom<=NavSheet::Bottom);
   assert(hit(k,(r.left+r.right)/2,(r.top+r.bottom)/2)==int(i));
   for(size_t j=i+1;j<k.size();++j) assert(!NavSheet::intersects(r,k[j].rect));
  }
  assert(hit(k,0,0)==-1);
  std::set<int> reached{0};
  for(size_t n=0;n<k.size();++n) {
   const auto was=reached;
   for(int from:was) for(auto d:std::vector<std::pair<int,int>>{{-1,0},{1,0},{0,-1},{0,1}})
    reached.insert(move(k,from,d.first,d.second));
  }
  assert(reached.size()==k.size());
 }
 const auto measure=[](std::u16string_view s){return int(s.size())*6;};
 const std::u16string full=u"A very long refusal with 日本語 and a \"long file name\".";
 const auto wrapped=lines(full,40,measure);std::u16string joined;
 for(const auto &line:wrapped){assert(measure(line)<=40);joined+=line;}
 assert(joined==full);
 std::set<char16_t> seen;
 for(unsigned age=0;age<3000;age+=12)for(auto c:window(full,40,age,false,measure))seen.insert(c);
 for(auto c:full)assert(seen.count(c));
 assert(argc==2 && chdir(argv[1])==0);
 assert(card.makeDir("sd:")==Err::Ok && card.makeDir("sd:/games")==Err::Ok);
 assert(card.makeDir("sd:/games/New folder")==Err::Ok);
 assert(card.makeDir("sd:/games/New folder/Sub")==Err::Ok);
 assert(card.makeDir("sd:/games/Favourites")==Err::Ok);
 for(const char *suffix:{".nds",".sav"})
  assert(card.create(std::string("sd:/games/New folder/Pokemon Blue")+suffix,"untouched")==Err::Ok);
 rows.keep("sd:/games",{{"..",true},{"New folder",true},{"Favourites",true}});
 rows.keep("sd:/games/New folder",{{"..",true},{"Pokemon Blue.nds",false},{"Sub",true}});
 rows.keep("sd:/games/New folder/Sub",{{"..",true}});
 Context ctx; ctx.files=NoteFiles::on("sd:"); ctx.gameExtensions={".nds"};
 FollowNotes notes(card,ctx.files); Session session(card,notes); Planner planner(card,ctx);
 for(const std::string bad:{"", "Favourites", "fAvOuRiTeS", "Bad/name", "Bad:name", "Bad?name"}) {
  const auto out=planner.rename("sd:/games","New folder",bad);
  assert(out.refusal && !say(out.refusal).empty() && !session.queue(out));
  Info i; assert(card.info("sd:/games/New folder",i) && i.exists);
  assert(rows.find("sd:/games")->entries[1].name=="New folder");
 }
 const auto out=planner.rename("sd:/games","New folder","Pokemon");
 assert(!out.refusal && session.queue(out));
 for(int i=0;i<8;++i) assert(!session.service(false,ctx,committed));
 unsigned limit=10000;
 while(!session.service(true,ctx,committed)) assert(--limit);
 assert(session.result().kind==Result::Done);
 assert(rows.find("sd:/games")->entries[1].name=="Pokemon");
 assert(!rows.find("sd:/games/New folder") && rows.find("sd:/games/Pokemon/Sub"));
 for(const char *suffix:{".nds",".sav"}) {
  std::string data; assert(card.read(std::string("sd:/games/Pokemon/Pokemon Blue")+suffix,data) && data=="untouched");
 }
 puts("PASS rename: suggestions, UTF-8 focused field, stylus/D-pad paths, non-overlapping keys, one-press suggestion and replace-on-type, lossless refusal pagination, refusals, quiet session, stable row, nested-cache rekey, untouched contents/saves");
}
