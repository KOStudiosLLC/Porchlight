// Focused host proof for one rule (home-busy-hide-20260927): while a game is
// paused, its ROM, its saves and the folders containing them may not have
// their hidden attribute altered any more than they can be moved, renamed or
// deleted. Proved against the menu's own header - navFileOps.h included, not
// modelled - on a small in-memory card whose only writes are the hidden
// attribute itself, so "the refusal changed nothing" is exact.
//
// The planner has always refused a busy path (Planner::busy_: samePath(b, path)
// || within(b, path) - the exact path or a folder containing it) and
// setHiddenChecked(Io&, path, bool) never saw the Context at all. This test
// calls the context-aware entry the menu wires in; until the header offers one
// it falls back to the context-blind call, which is the hole - so the same
// test FAILS before the fix and PASSES after it.
//
//   Part 1  the interface exists, and the hole it closes
//   Part 2  what is protected: exact ROM and save, containing folders, any
//           ancestor; what is not: unrelated siblings, entries the planner
//           does not match either (empty, relative, device-less busy strings)
//   Part 3  the refusal's shape and ordering: Gone before Busy (as the
//           planner), nothing-to-do before Busy (its Nothing), CardError,
//           and nothing written by any refusal
//   Part 4  backwards compatibility: an empty Context::busy behaves exactly
//           as the untouched 3-argument call, which stays source-compatible
//   Part 5  agreement with the planner: same Context::busy, the same yes/no
//           on delete, move, move-all-out and hide
//
// Built and run by nav_file_ops_busy_hide_test.py. Prints PASS/FAIL per
// check and exits 1 on any FAIL.

#include "navFileOps.h"

#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace NavFileOps;

static int failures = 0;
static void check(bool ok, const std::string &what) {
	std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what.c_str());
	if (!ok) ++failures;
}

// The card, in memory: names compared without case as FatFs does, one entry
// each. Reads answer like the real Io (a path that is not there is a true
// answer with exists == false); every write is counted, and only setHidden
// ever succeeds - so any other write, or any setHidden behind a refusal, is
// visible in the counters.
class MockIo : public Io {
public:
	struct Entry { std::string path; Info info; };
	std::vector<Entry> entries;
	int setHiddenCalls = 0;
	int writes = 0;
	bool failInfo = false;
	std::string lastSetHidden;

	void add(const std::string &path, bool dir, bool hidden = false) {
		Entry e;
		e.path = path;
		e.info.exists = true;
		e.info.dir = dir;
		e.info.hidden = hidden;
		e.info.size = dir ? 0 : 4096;
		e.info.id = (uint32_t)(entries.size() + 1);
		entries.push_back(e);
	}
	Info stateOf(const std::string &path) const {
		const std::string f = foldName(folderForm(path));
		for (const Entry &e : entries)
			if (foldName(folderForm(e.path)) == f) return e.info;
		return Info();
	}
	void setInitialHidden(const std::string &path) {
		const std::string f = foldName(folderForm(path));
		for (Entry &e : entries)
			if (foldName(folderForm(e.path)) == f) e.info.hidden = true;
	}

	bool info(const std::string &path, Info &out) override {
		if (failInfo) return false;
		out = Info();
		const std::string f = foldName(folderForm(path));
		for (const Entry &e : entries)
			if (foldName(folderForm(e.path)) == f) { out = e.info; return true; }
		return true;
	}
	bool list(const std::string &folder, std::vector<DirEntry> &out) override {
		out.clear();
		const std::string f = foldName(folderForm(folder));
		for (const Entry &e : entries) {
			const std::string self = foldName(folderForm(e.path));
			if (self == f) continue;
			if (foldName(folderForm(parentOf(e.path))) == f) {
				DirEntry d;
				d.name = nameOf(e.path);
				d.dir = e.info.dir;
				d.hidden = e.info.hidden;
				out.push_back(d);
			}
		}
		return true;
	}
	bool read(const std::string &, std::string &) override { return false; }   // no journal on the card
	bool freeBytes(uint64_t &out) override { out = 16 * 1024 * 1024; return true; }
	Err makeDir(const std::string &) override { ++writes; return Err::Failed; }
	Err removeDir(const std::string &) override { ++writes; return Err::Failed; }
	Err rename(const std::string &, const std::string &) override { ++writes; return Err::Failed; }
	Err remove(const std::string &) override { ++writes; return Err::Failed; }
	Err create(const std::string &, const std::string &) override { ++writes; return Err::Failed; }
	Err overwrite(const std::string &, uint32_t, const std::string &) override { ++writes; return Err::Failed; }
	Err setHidden(const std::string &path, bool hidden) override {
		++writes;
		++setHiddenCalls;
		lastSetHidden = path;
		const std::string f = foldName(folderForm(path));
		for (Entry &e : entries)
			if (foldName(folderForm(e.path)) == f) { e.info.hidden = hidden; return Err::Ok; }
		return Err::Missing;
	}
};

// The menu's integration point: the context-aware entry when the header
// offers one, the context-blind 3-argument call when it does not - that
// fallback is the hole, so the checks below measure the protection the menu
// can actually get, before the fix and after it.
template <typename C>
struct HasContextAwareHide {
	template <typename K>
	static auto probe(int) -> decltype(setHiddenChecked(std::declval<Io &>(), std::declval<const K &>(),
	                                                    std::declval<const std::string &>(), false),
	                                   std::true_type {});
	template <typename K> static std::false_type probe(...);
	static constexpr bool value = std::is_same<decltype(probe<C>(0)), std::true_type>::value;
};
template <typename C>
static Refusal hideCheckedImpl(std::true_type, Io &io, const C &ctx, const std::string &path, bool hidden) {
	return setHiddenChecked(io, ctx, path, hidden);
}
template <typename C>
static Refusal hideCheckedImpl(std::false_type, Io &io, const C &, const std::string &path, bool hidden) {
	return setHiddenChecked(io, path, hidden);
}
static Refusal hideChecked(Io &io, const Context &ctx, const std::string &path, bool hidden) {
	return hideCheckedImpl<Context>(std::integral_constant<bool, HasContextAwareHide<Context>::value>(), io, ctx, path, hidden);
}

static Context menuCtx() {
	Context ctx;
	ctx.gameExtensions = {".nds", ".gba"};
	return ctx;
}

// sd:/roms          the paused game's folder (and its parent sd:/)
// sd:/roms/Mario.nds    the paused game
// sd:/roms/saves/Mario.sav  its save
// sd:/roms/Kirby.nds, sd:/roms/saves/Kirby.sav, sd:/other/Jigglypuff.nds  unrelated
// sd:/roms/Deep/Pikachu.nds a game one level deeper
// fat:/Tetris.nds   a game on the other card
static void addCard(MockIo &io) {
	io.add("sd:/", true);
	io.add("sd:/roms", true);
	io.add("sd:/roms/Mario.nds", false);
	io.add("sd:/roms/saves", true);
	io.add("sd:/roms/saves/Mario.sav", false);
	io.add("sd:/roms/saves/Kirby.sav", false);
	io.add("sd:/roms/Kirby.nds", false);
	io.add("sd:/roms/Deep", true);
	io.add("sd:/roms/Deep/Pikachu.nds", false);
	io.add("sd:/other", true);
	io.add("sd:/other/Jigglypuff.nds", false);
	io.add("fat:/", true);
	io.add("fat:/Tetris.nds", false);
}

static const char *ROM = "sd:/roms/Mario.nds";
static const char *SAVE = "sd:/roms/saves/Mario.sav";
static const char *FOLDER = "sd:/roms";
static const char *SAVES = "sd:/roms/saves";
static const char *DEEP = "sd:/roms/Deep/Pikachu.nds";
static const char *SIBLING = "sd:/roms/Kirby.nds";
static const char *ELSEWHERE = "sd:/other/Jigglypuff.nds";
static const char *ROOT = "sd:/";
static const char *CARD2 = "fat:/Tetris.nds";

// Every hide of a busy path must end refused, with nothing written and the
// attribute untouched; the refusal says which game to quit.
static void refusedBusy(const std::string &path, const std::vector<std::string> &busy, const std::string &quitName,
                        const std::string &label) {
	MockIo io;
	addCard(io);
	Context ctx = menuCtx();
	ctx.busy = busy;
	const bool wasHidden = io.stateOf(path).hidden;
	const Refusal r = hideChecked(io, ctx, path, !wasHidden);
	const bool ok = r.why == Why::Busy && r.name == quitName && r.device == deviceOf(path) && io.setHiddenCalls == 0 &&
	                io.writes == 0 && io.stateOf(path).hidden == wasHidden && say(r) == "Close \"" + quitName + "\" first.";
	if (ok) {
		check(true, label + ": refused Why::Busy \"Close \"" + quitName + "\" first.\", nothing written, attribute untouched");
	} else {
		check(false, label + ": refused Why::Busy \"Close \"" + quitName + "\" first.\", nothing written, attribute untouched" +
		                 " (actual: why=" + std::to_string((int)r.why) + " name=\"" + r.name + "\" device=\"" + r.device +
		                 "\" setHiddenCalls=" + std::to_string(io.setHiddenCalls) + " writes=" + std::to_string(io.writes) +
		                 " hidden=" + std::to_string((int)io.stateOf(path).hidden) + " say=\"" + say(r) + "\")");
	}
}

// Every hide of a path the busy list does not reach must go through, once.
static void allowedHide(const std::string &path, const std::vector<std::string> &busy, const std::string &label) {
	MockIo io;
	addCard(io);
	Context ctx = menuCtx();
	ctx.busy = busy;
	const bool wasHidden = io.stateOf(path).hidden;
	const Refusal r = hideChecked(io, ctx, path, !wasHidden);
	const bool ok = !r && io.setHiddenCalls == 1 && io.stateOf(path).hidden == !wasHidden;
	check(ok, label + ": allowed, the attribute changes once");
}

// ------------------------------------------------------------ Part 1 --------
static void part1() {
	check(HasContextAwareHide<Context>::value,
	      "the header offers the context-aware entry setHiddenChecked(Io&, const Context&, path, hidden)");
	refusedBusy(ROM, {ROM}, "Mario.nds", "a paused game cannot be hidden (the hole: the context-blind call flips it anyway)");
	refusedBusy(ROM, {ROM}, "Mario.nds", "a paused game cannot be un-hidden either");
	// The same game spelled in another case, with the busy entry in another
	// case too: the same names rule FatFs and Planner::busy_ use.
	{
		MockIo io;
		addCard(io);
		Context ctx = menuCtx();
		ctx.busy = {"SD:/ROMS/MARIO.NDS"};
		const Refusal r = hideChecked(io, ctx, "sd:/roms/mario.nds", true);
		check(r.why == Why::Busy && io.setHiddenCalls == 0, "a busy match folds case, both ways, as Planner::busy_ does");
	}
}

// ------------------------------------------------------------ Part 2 --------
static void part2() {
	refusedBusy(SAVE, {ROM, SAVE}, "Mario.sav", "a paused game's own save, when the menu lists it, cannot be hidden");
	refusedBusy(SAVES, {ROM, SAVE}, "Mario.sav", "the saves folder holding a paused game's save cannot be hidden");
	refusedBusy(FOLDER, {ROM}, "Mario.nds", "the folder containing a paused game cannot be hidden (its games would vanish with it)");
	refusedBusy(SAVES, {SAVE}, "Mario.sav", "a folder containing a paused game's save cannot be hidden");
	refusedBusy(ROOT, {ROM, SAVE}, "Mario.nds", "the whole card cannot be hidden while anything on it is paused");
	refusedBusy(FOLDER, {DEEP}, "Pikachu.nds", "any ancestor of a paused game is protected, not just its own folder");
	refusedBusy(FOLDER, {"sd:/roms/"}, "roms", "a busy folder's trailing slash is the same folder (folderForm)");
	// The planner's exact reach: a busy entry protects itself and its
	// ancestors - within(b, path) never matches a busy ancestor onto a
	// descendant. A device root in the list therefore protects the root
	// itself; contents are protected by the entries naming them (as they
	// are for move, delete and rename).
	refusedBusy(ROOT, {ROOT}, "the SD card", "the busy root entry protects the root itself, named as the owner names it");
	allowedHide(ROM, {ROOT}, "a busy device-root entry alone does not cover its contents - exactly Planner::busy_");

	allowedHide(SIBLING, {ROM, SAVE}, "an unrelated sibling game is untouched by the rule");
	allowedHide("sd:/roms/saves/Kirby.sav", {ROM, SAVE}, "a sibling's save in the same saves folder is allowed");
	allowedHide(ELSEWHERE, {ROM, SAVE}, "a game in another folder is allowed");
	allowedHide(CARD2, {ROM}, "a game on the other card is allowed");
	// The planner's own boundary, kept exact: a file is protected only by an
	// entry the planner matches too - its own path, or one inside it.
	allowedHide(SAVE, {ROM}, "a save the busy list does not name matches Planner::busy_ in no direction, so it may hide (the owner lists ROM and save)");
	// Malformed busy strings protect nothing and crash nothing - the same
	// no-match the planner's busy_ makes for them.
	allowedHide(ROM, {""}, "an empty busy entry protects nothing (planner semantics)");
	allowedHide(ROM, {"Mario.nds"}, "a relative busy entry protects nothing (planner semantics: canonical paths)");
	allowedHide(ROM, {"sd:"}, "a device-less busy entry protects nothing (planner semantics)");
}

// ------------------------------------------------------------ Part 3 --------
static void part3() {
	// Gone before Busy, as every planner operation reports it.
	{
		MockIo io;
		addCard(io);
		Context ctx = menuCtx();
		ctx.busy = {"sd:/roms/Gone.nds"};
		const Refusal r = hideChecked(io, ctx, "sd:/roms/Gone.nds", true);
		check(r.why == Why::Gone && r.name == "Gone.nds" && io.setHiddenCalls == 0,
		      "a path that is not there reports Gone, not Busy, as the planner does");
	}
	// A card that cannot be read reports CardError before anything else.
	{
		MockIo io;
		addCard(io);
		io.failInfo = true;
		Context ctx = menuCtx();
		ctx.busy = {ROM};
		const Refusal r = hideChecked(io, ctx, ROM, true);
		check(r.why == Why::CardError && io.setHiddenCalls == 0, "a card that cannot be read reports CardError");
	}
	// The nothing-to-do case stays a silent success ahead of Busy - the
	// planner's own order (rename onto the same name, a drop where it was),
	// and it writes nothing either way.
	{
		MockIo io;
		addCard(io);
		io.setInitialHidden(ROM);   // the card already says hidden
		Context ctx = menuCtx();
		ctx.busy = {ROM};
		const Refusal r = hideChecked(io, ctx, ROM, true);
		check(!r && io.setHiddenCalls == 0 && io.writes == 0 && io.stateOf(ROM).hidden,
		      "asking for the state the entry already has stays a no-op ahead of Busy (the planner's Nothing order), and writes nothing");
	}
	// The first busy entry that matches names the game to quit, in order.
	{
		MockIo io;
		addCard(io);
		Context ctx = menuCtx();
		ctx.busy = {ROM, SAVE};
		const Refusal r = hideChecked(io, ctx, ROM, true);
		check(r.why == Why::Busy && r.name == "Mario.nds", "the refusal names the matched busy path");
	}
}

// ------------------------------------------------------------ Part 4 --------
static void part4() {
	// An empty Context::busy is exactly the old call: same answer, same card.
	struct Case { const char *path; bool hidden; };
	const Case cases[] = {{ROM, true}, {ROM, false}, {SIBLING, true}, {"sd:/roms/Gone.nds", true}, {FOLDER, false}};
	for (const Case &c : cases) {
		MockIo withCtx, plain;
		addCard(withCtx);
		addCard(plain);
		Context ctx = menuCtx();   // busy stays empty
		const Refusal a = hideChecked(withCtx, ctx, c.path, c.hidden);
		const Refusal b = setHiddenChecked(plain, c.path, c.hidden);
		const bool same = a.why == b.why && a.name == b.name && a.device == b.device &&
		                  withCtx.setHiddenCalls == plain.setHiddenCalls && withCtx.stateOf(c.path).hidden == plain.stateOf(c.path).hidden;
		check(same, std::string("an empty busy list behaves exactly as the untouched 3-argument call: ") + c.path +
		                (c.hidden ? " hide" : " show"));
	}
	// The 3-argument entry itself is unchanged: source-compatible for every
	// caller that has no pause context (the documented integration is that
	// the menu's hide lane gains the Context).
	{
		MockIo io;
		addCard(io);
		const Refusal r = setHiddenChecked(io, ROM, true);
		check(!r && io.setHiddenCalls == 1 && io.stateOf(ROM).hidden, "the 3-argument call keeps its existing behavior for callers without a Context");
	}
}

// ------------------------------------------------------------ Part 5 --------
static void part5() {
	// Same Context::busy in the planner and in the hide entry: the same yes
	// or no on the same path.
	MockIo io;
	addCard(io);
	Context ctx = menuCtx();
	ctx.busy = {ROM, SAVE};
	struct Pair { const char *what; Why planner; Why hide; };
	std::vector<Pair> pairs;
	{
		Planner p(io, ctx);
		pairs.push_back({"a paused game: delete", p.deleteGame("sd:/roms", "Mario.nds").refusal.why, hideChecked(io, ctx, ROM, true).why});
		pairs.push_back({"a paused game: rename", p.rename("sd:/roms", "Mario.nds", "Luigi.nds").refusal.why, hideChecked(io, ctx, ROM, true).why});
		pairs.push_back({"a paused game: move", p.move("sd:/roms", "Mario.nds", "sd:/other").refusal.why, hideChecked(io, ctx, ROM, true).why});
		pairs.push_back({"a sibling: move", p.move("sd:/roms", "Kirby.nds", "sd:/other").refusal.why, hideChecked(io, ctx, SIBLING, true).why});
		pairs.push_back({"a sibling: delete", p.deleteGame("sd:/roms", "Kirby.nds").refusal.why, hideChecked(io, ctx, SIBLING, true).why});
		pairs.push_back({"the folder holding a paused game: move", p.move("sd:/", "roms", "sd:/other").refusal.why, hideChecked(io, ctx, FOLDER, true).why});
		pairs.push_back({"the folder holding a paused game: move everything out", p.moveAllOut("sd:/", "roms").refusal.why, hideChecked(io, ctx, FOLDER, true).why});
	}
	for (const Pair &x : pairs)
		check(x.planner == x.hide && (x.planner == Why::Busy) == (x.hide == Why::Busy),
		      std::string("the planner and the hide entry agree: ") + x.what + " (planner " + std::to_string((int)x.planner) +
		          ", hide " + std::to_string((int)x.hide) + ")");
	// And the planner's refusal for the paused game is still the same words.
	{
		Planner p(io, ctx);
		const Refusal r = p.deleteGame("sd:/roms", "Mario.nds", "Super Mario").refusal;
		check(r.why == Why::Busy && say(r) == "Close \"Super Mario\" first.", "the planner's own busy refusal is untouched");
	}
	// Planning reads only; busy refusals write nothing. The two allowed
	// sibling hides are the only card writes - one flip each at most.
	check(io.writes == io.setHiddenCalls && io.setHiddenCalls == 1 && !io.stateOf(ROM).hidden && !io.stateOf(SAVE).hidden &&
	          !io.stateOf(FOLDER).hidden,
	      "planning and every busy refusal wrote nothing: the only card write is the allowed sibling's flip");
}

int main() {
	std::printf("== busy-file hide protection (home-busy-hide-20260927) ==\n");
	part1();
	part2();
	part3();
	part4();
	part5();
	if (failures)
		std::printf("FAILURES: %d\n", failures);
	else
		std::printf("ALL PASS\n");
	return failures ? 1 : 0;
}
