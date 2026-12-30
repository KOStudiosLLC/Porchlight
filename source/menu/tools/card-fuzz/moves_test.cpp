// What may move and delete the owner's games: the notes on the card that say what was under way (nav-fileops.jnl, nav-deleted.jnl)
// and what follows a game (its folder's order, Recent, the play counts). One of these files is strange; then the menu starts
// (recover()), a row is laid by hand, a game is moved, deleted and brought back. No game may be gone, whatever the file says, and
// the changes go through: a strange note is passed over.
// The file: which one, how (bit 0: its check sums are put right, bit 1: a folder has its name, bit 2: 600 KB longer), two for nothing, the bytes.
// sources: universal/source/common/inifile.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "card.h"
#undef ARM9                       // the card of the console asks for the hidden mark, too; the rest is the same
#include "../../romsel_dsimenutheme/arm9/source/navFileOpsCard.cpp"
#include "navFileOps.h"
#include "navFolderOrderStore.h"
#include <cstdarg>
std::string formatString(const char *form, ...) { char s[64]; va_list a; va_start(a, form); vsnprintf(s, sizeof s, form, a); va_end(a); return s; }
using namespace NavFileOps;
using Card::Bytes;
const unsigned headerBytes = 4 + 64;
static const std::string Base = "sd:/_nds/TWiLightMenu/";
static const char *const Files[] = {"nav-fileops.jnl", "nav-deleted.jnl", "extras/gameorder.ini", "nav-library.ini", "extras/recentlyplayed.ini", "extras/timesplayed.ini", "nav-settings-follow.ini", "settings.ini", "extras/gameorder.ini.tmp", "nav-library.ini.bak"};
constexpr int Kinds = sizeof Files / sizeof *Files;
static const std::string Games[] = {"One.nds", "Two.nds", "Three.nds"};
static Context context() {
	Context c;
	c.gameExtensions = {".nds"};
	c.files = NoteFiles::on("sd:");
	return c;
}
static std::string text(const Plan &plan, Phase phase) { std::string b = journalSlotBytes(7, recordBytes(phase, plan)); b.resize(JournalBytes); return b; }
void seeds(const Add &add) {
	const auto file = [&](int kind, int how, const std::string &s) { add(std::string{char(kind), char(how), 0, 0} + s); };
	Plan p;
	p.op = Op::Move; p.from = "sd:/a"; p.to = "sd:/b"; p.name = "One.nds"; p.title = "One";
	Step s; s.kind = StepKind::Rename; s.a = "sd:/a/One.nds"; s.b = "sd:/b/One.nds"; s.size = 700; p.steps = {s};
	Note n; n.kind = NoteKind::OrderInsert; n.a = "sd:/b"; n.b = "One.nds"; n.pos = 0; n.list = {"x"}; p.notes = {n};
	for (const Phase phase : {Phase::Forward, Phase::Undo, Phase::Continue, Phase::Done}) for (int how : {0, 1}) file(0, how, text(p, phase).substr(0, 400 + JournalHeaderBytes));
	p.op = Op::MoveAllOut; p.more = true; p.name = "b"; p.from = "sd:/b"; p.to = "sd:/"; file(0, 1, text(p, Phase::Continue));
	DeletedGame g; g.seq = 1; g.copy = DeletedGame::Pair; g.home = Base + Files[1]; std::string list = g.bytes();
	g.seq = 2; g.copy = 0; g.size = 700; g.home = "sd:/a/Gone.nds"; list += g.bytes(); file(1, 0, list); file(1, 1, list);
	file(2, 0, "[ORDER]\r\nsd:/a = Two.nds:One.nds\r\nsd:/b = Three.nds\r\n\r\n[ASIDE]\r\nsd:/b = 1\r\n");
	file(3, 0, "[RECENT]\r\n0 = sd:/a/One.nds\r\n1 = sd:/b/Three.nds\r\n[BROWSE]\r\nFOLDER_SD = sd:/a\r\n");
	file(4, 0, "[RECENT]\r\nsd:/a = One.nds:Two.nds\r\n"); file(5, 0, "[sd:/a]\r\nOne.nds = 7\r\n[sd:/b]\r\nThree.nds = 2\r\n");
	file(6, 0, "[BEFORE]\r\nROM_PATH = sd:/a/One.nds\r\n[AFTER]\r\nROM_PATH = sd:/b/One.nds\r\n"); file(7, 0, "[SRLOADER]\r\nROM_PATH = sd:/a/One.nds\r\nROM_FOLDER = sd:/a\r\n");
	file(8, 0, withTrailer("[ORDER]\r\nsd:/a = Two.nds:One.nds\r\n")); file(9, 0, "[RECENT]\r\n0 = sd:/a/One.nds\r\n");
	for (int kind = 0; kind < Kinds; ++kind) { file(kind, 2, ""); file(kind, 4, "x"); }
}
static std::string game(int n) { return std::string(700 + n, 'A' + n); }
static void cards() {
	for (const char *f : {"sd:/_nds/TWiLightMenu/extras", "sd:/a", "sd:/b", "sd:/Deleted"}) Card::folder(f);
	Card::put("sd:/a/One.nds", game(0)); Card::put("sd:/a/Two.nds", game(1)); Card::put("sd:/b/Three.nds", game(2)); Card::put("sd:/Deleted/Gone.nds", game(3));
	Card::put("sd:/a/One.sav", "the save");
}
static int found(const std::string &folder, const std::string &what, std::string *where = nullptr) {
	int n = 0;
	if (DIR *d = opendir(folder.c_str())) {
		while (const dirent *e = readdir(d)) {
			const std::string name = e->d_name;
			if (name == "." || name == ".." || name == "_nds") continue;
			if (e->d_type == DT_DIR) n += found(folder + name + "/", what, where);
			else if (Card::slurp(folder + name) == what) { ++n; if (where) *where = folder + name; }
		}
		closedir(d);
	}
	return n;
}
static void clear(const std::string &folder) {      // the test's own card, in its own folder
	Card::must(folder.compare(0, 4, "sd:/") == 0, "not the test's card");
	if (DIR *d = opendir(folder.c_str())) {
		std::vector<std::pair<std::string, bool>> all;
		while (const dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) all.push_back({folder + e->d_name, e->d_type == DT_DIR});
		closedir(d);
		for (const auto &e : all) { if (e.second) { clear(e.first + "/"); rmdir(e.first.c_str()); } else unlink(e.first.c_str()); }
	}
}
static void repair(int kind, std::string &b) {
	const auto word = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = v >> (8 * i); };
	if (kind == 0) for (size_t at = 0; at + JournalHeaderBytes <= b.size(); at += JournalSlotBytes) {
		uint32_t n = std::min<size_t>(b.size() - at - JournalHeaderBytes, JournalSlotBytes - JournalHeaderBytes), said;
		memcpy(&said, &b[at + 12], 4);
		if (said > n) word(at + 12, n); else n = said;
		memcpy(&b[at], "NFOJ\1\0", 6);
		word(at + 16, crc32(b.substr(at + 4, 12) + b.substr(at + JournalHeaderBytes, n)));
	}
	if (kind == 1) for (size_t at = 0; at + DeletedSlotBytes <= b.size(); at += DeletedSlotBytes) word(at, crc32(b.substr(at + 4, DeletedSlotBytes - 4)));
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const int kind = data[0] % Kinds, how = data[1] & 7;
	std::string bytes((const char *)data + 4, size - 4);
	if (how & 1) repair(kind, bytes);
	cards();
	const std::string path = Base + Files[kind];
	if (how & 2) { Card::folder(path + "/"); if (data[2] & 1) Card::put(path + "/inside", "x"); }
	else { Card::put(path, bytes); if (how & 4) truncate(path.c_str(), 600 * 1024); }

	CardIo io;
	const Context c = context();
	FileNotes notes(io, c.files);
	const bool sums = (how & 1) && kind < 2;     // a note with a right check sum is the menu's own word: it is followed
	const Recovery r = recover(io, notes, "sd:", [&](const Plan &part) { return Planner(io, c).moveAllOut(part.to, part.name, part.insideOrder); });
	say(r); say(r.refusal);
	if (!sums) Card::must(r.kind == Recovery::Nothing || r.kind == Recovery::Anomaly || r.kind == Recovery::Finished || r.kind == Recovery::Undone, "a strange note: every start says that a change could not be finished");
	{
		NavFolderOrder::Store store;
		store.setPath(c.files.order);
		std::vector<std::string> names;
		store.get("sd:/a", names);
		store.save("sd:/a", {"Two.nds", "One.nds"});
		store.get("sd:/b", names);
	}
	if (!sums) {
		std::string where;
		for (int g = 0; g < 4; ++g) Card::must(found("sd:/", game(g)) == 1, "a game is gone after a start");
		Card::must(found("sd:/", game(0), &where) == 1, "the game is gone");
		const std::string folder = parentOf(where), to = folder == "sd:/b" ? "sd:/a" : "sd:/b";
		const bool may = kind > 1 || !(how & 6);   // with something else in the journal's or the list's place no change can begin
		const Outcome o = Planner(io, c).move(folder, nameOf(where), to);
		if (!o.refusal) {
			Runner run(io, notes);
			const Result res = run.run(o.plan);
			// (a journal whose cut-off end was nothing but zeros is whole again once it has its size: the next start finishes what it says)
			if (may && kind != 1) Card::must(res.kind == Result::Done || (!kind && res.refusal.why == Why::Unfinished), "a game can no longer be moved");
		}
		std::vector<std::string> gone;
		const Result away = putAway(io, notes, c, to, "One.nds", "One", gone);
		if (may && kind > 1) Card::must(away.kind == Result::Done, "a game can no longer be deleted");
		Card::must(gone.empty(), "another game was removed for good");
		for (int g = 0; g < 4; ++g) Card::must(found("sd:/", game(g)) == 1, "a game is gone after a change");
		Card::must(found("sd:/", "the save") == 1, "a save is gone");
	}
	clear("sd:/");
}
