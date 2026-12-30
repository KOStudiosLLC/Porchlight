// B takes a move back (navFileOpsBack.h), with the menu's own planner, order store and card adapter on host files. Run by nav_undo_back_test.py.
#include "navFileOpsBack.h"
#include "navFileOpsCard.h"
#include "navFileOpsSession.h"
#include "navFolderOrderStore.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <unistd.h>
using namespace NavFileOps;
using Names = std::vector<std::string>;

static CardIo io;
static Context ctx;
static Session *session;
static int bad = 0;
static void check(const char *what, bool ok) { if (!ok) { ++bad; std::printf("FAIL: %s\n", what); } }
static bool exists(const std::string &p) { Info st; assert(io.info(p, st)); return st.exists; }
static void put(const std::string &p, const std::string &b) { assert(io.create(p, b) == Err::Ok); }
static std::unique_ptr<NavFolderOrder::Store> orders() { auto o = std::make_unique<NavFolderOrder::Store>(); o->setPath("sd:/_nds/TWiLightMenu/extras/gameorder.ini"); return o; }
static Names order(const std::string &folder) { Names v; orders()->get(folder, v); return v; }
static bool run(const Outcome &out) {
	if (out.refusal || !session->queue(out)) return false;
	while (!session->service(true, ctx)) {}
	return session->result().kind == Result::Done;
}

// As navUndo.cpp does it: queued(), then back().
static Plan offer;
static RowBefore was;
static bool forward(const Outcome &out) {
	auto o = orders();
	was.laid.clear(); o->get(out.plan.from, was.laid);
	was.toHadNone = givesFirstOrder(out.plan, *o);
	const bool ok = run(out);
	offer = session->plan();
	return ok;
}
static bool back() {
	Planner planner(io, ctx);
	std::string name = offer.name;
	if (offer.op == Op::DropCreate)
		for (const Note &n : offer.notes)
			if (n.kind == NoteKind::OrderSet && !n.list.empty()) name = n.list.back();
	Outcome out = offer.op == Op::Rename ? planner.rename(offer.from, offer.insideOrder.front(), offer.name) : offer.op == Op::Move ? planner.move(offer.to, offer.name, offer.from) : planner.moveAllOut(offer.from, offer.name, {});
	if (!out.refusal) onlyWhatWent(out.plan, offer, name, was);
	return run(out);
}

int main(int, char **argv) {
	assert(chdir(argv[1]) == 0);
	for (auto d : {"sd:", "sd:/_nds", "sd:/_nds/TWiLightMenu", "sd:/_nds/TWiLightMenu/extras", "sd:/g", "sd:/g/T", "sd:/g/T/saves", "sd:/g/saves"}) assert(io.makeDir(d) == Err::Ok);
	ctx.files = NoteFiles::on("sd:"); ctx.gameExtensions = {".nds"};
	FollowNotes notes(io, ctx.files);
	Session s(io, notes);
	session = &s;
	Planner planner(io, ctx);
	for (std::string g : {"A", "B", "C", "D"}) put("sd:/g/" + g + ".nds", g);
	put("sd:/g/saves/B.sav", "B's save");

	const Names row = {"D.nds", "C.nds", "B.nds", "A.nds", "T"};
	orders()->save("sd:/g", row);
	check("a move and its way back", forward(planner.move("sd:/g", "B.nds", "sd:/g/T")) && !exists("sd:/g/saves/B.sav") && back());
	check("the game and its save are home", exists("sd:/g/B.nds") && exists("sd:/g/saves/B.sav") && !exists("sd:/g/T/B.nds") && !exists("sd:/g/T/saves/B.sav"));
	check("the order is as it was laid", order("sd:/g") == row && !orders()->aside("sd:/g"));

	{ auto o = orders(); o->putAside("sd:/g", true); assert(o->keepAside("sd:/g")); }
	check("the same with an order that lies aside", forward(planner.move("sd:/g", "B.nds", "sd:/g/T")) && back());
	check("it lies aside still, as it was", orders()->aside("sd:/g") && order("sd:/g") == row);
	check("and with a folder of two", forward(planner.dropCreate("sd:/g", "C.nds", "D.nds", "C", "D")) && back());
	check("it lies aside even then, as it was", orders()->aside("sd:/g") && order("sd:/g") == row);
	orders()->reset("sd:/g");

	put("sd:/g/T/Z.nds", "z");
	check("lifted out into a row nobody has laid, and back", forward(planner.move("sd:/g/T", "Z.nds", "sd:/g", {"T", "A.nds", "Z.nds", "B.nds", "C.nds", "D.nds"})) && orders()->has("sd:/g") && back());
	check("that row has no order of its own again", !orders()->has("sd:/g") && exists("sd:/g/T/Z.nds"));
	orders()->save("sd:/g", row);
	check("the same into a row somebody has laid", forward(planner.move("sd:/g/T", "Z.nds", "sd:/g", {"D.nds", "Z.nds", "C.nds", "B.nds", "A.nds", "T"})) && back() && order("sd:/g") == row);
	orders()->reset("sd:/g");

	put("sd:/g/T/A.nds", "the other A"); put("sd:/g/T/saves/A.sav", "progress of the other A");
	check("a deleted game's save waits in the folder", run(planner.putAway("sd:/g/T", "A.nds")) && exists("sd:/g/T/saves/A.sav"));
	check("another game of that name goes there and comes back", forward(planner.move("sd:/g", "A.nds", "sd:/g/T")) && back() && exists("sd:/g/A.nds"));
	check("without the other one's save", exists("sd:/g/T/saves/A.sav") && !exists("sd:/g/saves/A.sav"));
	check("which the deleted game finds again", run(planner.putBack("sd:", "A.nds")) && exists("sd:/g/T/A.nds") && exists("sd:/g/T/saves/A.sav"));

	const std::string icons = ctx.files.icons; assert(io.makeDir(icons) == Err::Ok);
	orders()->save("sd:/g", row);
	put(icons + "/T.png", "T's picture"); put(icons + "/B.nds.png", "a game's");
	check("a new name for a folder", forward(planner.rename("sd:/g", "T", "Quiet")) && exists("sd:/g/Quiet/A.nds") && exists(icons + "/Quiet.png") && !exists(icons + "/T.png"));
	check("and its old one again, with its picture", back() && exists("sd:/g/T/A.nds") && exists(icons + "/T.png") && !exists(icons + "/Quiet.png") && order("sd:/g") == row);
	put(icons + "/Loud.png", "left over from a Loud before");
	check("a name that had a picture before", forward(planner.rename("sd:/g", "T", "Loud")) && exists(icons + "/T.png") && back());
	check("that picture stays with that name", exists(icons + "/Loud.png") && exists(icons + "/T.png") && exists("sd:/g/T/A.nds"));
	assert(io.remove(icons + "/T.png") == Err::Ok);
	check("the same for a folder without one", forward(planner.rename("sd:/g", "T", "Loud")) && back() && exists("sd:/g/T/A.nds"));
	check("it takes nothing home that it had not", exists(icons + "/Loud.png") && !exists(icons + "/T.png") && exists(icons + "/B.nds.png"));

	const std::string longest(253, 'L'); assert(io.makeDir("sd:/g/" + longest) == Err::Ok);   // made on a computer: no picture can have that name
	check("the longest name can be made shorter", run(planner.rename("sd:/g", longest, "Short")) && exists("sd:/g/Short"));

	Names longRow = {"C.nds", "D.nds"};
	for (int i = 0; i < 420; ++i) longRow.push_back("A game with a name of some length " + std::to_string(1000 + i) + ".nds");
	assert(orders()->save("sd:/g", longRow));
	check("a folder of two in a row of 422 laid by hand, and back", forward(planner.dropCreate("sd:/g", "C.nds", "D.nds", "C", "D")) && back());
	check("that row is as it was", order("sd:/g") == longRow && exists("sd:/g/C.nds") && exists("sd:/g/D.nds"));
	check("nothing is left over for the next start", int(recover(io, notes, "sd:").kind) == 0);
	return bad != 0;
}
