#pragma once
// Folder and file operations: what the owner decided on 2026-09-22, and the
// safety model that lets them run on a battery-powered console's SD card.
//
//    7. Folders are made from the menu, or by dropping a game onto another game.
//    8. A new folder gets an automatic name (renaming comes later).
//    9. Deleting a game keeps its save.
//   10. A folder with anything in it is never deleted in one go: the menu says
//       what is inside and offers "Move everything out".
//   11. A name clash when moving is refused, and the reason is given.
//   12. Hidden games are not shown in Recent (navFileOpsNotes.h, recentShows()).
//   13. UP while carrying lifts the item to the parent folder (a Move).
// And from the reorder decisions: moving into or out of a folder MOVES THE
// FILE - one rename on the card, never a copy - and its saves, its place in the
// hand-made orders, Recent and its play history follow it.
//
// The shape of every operation:
//   plan  - reads only. Every refusal is found here, before anything is
//           written, so a refused operation has changed nothing.
//   start - the plan is written to the journal (navFileOpsIo.h) and is on the
//           card BEFORE the first change.
//   steps - one card change each (a rename, a new folder, a removal), in an
//           order where every point between two of them is one the journal can
//           finish or undo. The menu may run them one per quiet frame.
//   notes - the order file, Recent, settings and play history, each replaced
//           whole (never rewritten in place), all safe to apply again.
//   done  - a Done record goes into the journal.
// At boot, before anything else writes to the card, recover() reads the journal
// and finishes an operation a power cut interrupted (or undoes one that had
// started to undo itself), then marks it Done. SAFETY.md has the model and every
// state a power cut can leave; tools/host-tests/nav_file_ops_test.py cuts the
// power at every card write of every operation and checks the card after.
//
// Plain C++17, no libnds; the card is reached only through Io.
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "navFileOpsIo.h"
#include "navBeside.h"
#include "navFileOpsNames.h"
#include "navFileOpsNotes.h"
#ifdef ARM9
#include "language.h"
#define NAV_FILE_WORD(key, english) (STR_##key.empty() ? (english) : STR_##key.c_str())
#else
#define NAV_FILE_WORD(key, english) english
#endif

namespace NavFileOps {

// ---------------------------------------------------------------------------
// What the menu tells the operations
// ---------------------------------------------------------------------------
struct Context {
	// The endings the menu lists as games (its extension list: ".nds", ".dsi",
	// ".gba", ...). A file ending in one is a game; any other file is not.
	std::vector<std::string> gameExtensions;
	// Paths that may not move or be deleted right now (a paused game, once Home
	// can pause one while the menu runs).
	std::vector<std::string> busy;
	// Free space the card must keep: a folder that has to grow by a cluster,
	// the notes' new copies. Below it the card counts as full.
	uint64_t reserveBytes = 256 * 1024;
	// Where the notes live (the card the menu runs from).
	NoteFiles files;
};

inline bool endsWithNoCase(const std::string &s, const std::string &suffix) {
	if (s.size() < suffix.size()) return false;
	for (size_t i = 0; i < suffix.size(); ++i) {
		char a = s[s.size() - suffix.size() + i], b = suffix[i];
		if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
		if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
		if (a != b) return false;
	}
	return true;
}

// NavListing::nameEndsWith(), for files: a macOS "._" sidecar is never a game.
inline bool isGame(const Context &ctx, const std::string &name) {
	if (name.size() >= 2 && name.compare(0, 2, "._") == 0) return false;
	for (const std::string &ext : ctx.gameExtensions)
		if (name.size() > ext.size() && endsWithNoCase(name, ext)) return true;
	return false;
}

// ---------------------------------------------------------------------------
// What moves with a game (INVENTORY.md has the file:line of every rule)
// ---------------------------------------------------------------------------
// The folders beside a game that hold its files: its saves (ESavesFolder, the
// default) and its RAM disks. "" is the game's own folder.
constexpr const char *SavesFolder = "saves";
constexpr const char *RamdisksFolder = "ramdisks";

// The names the menu itself gives a game's files (perGameSettings.cpp
// getSavExtension() .. getImgExtension(), applied with replaceAll()):
//   saves/    .sav .sav1-9  .pub .pu1-9  .prv .pr1-9  .bnr .bn1-9   (slots 0-9)
//   beside    .sav .pub .prv .bnr     (EGamesFolder; GBA native saves; the
//                                      flash-card and Unlaunch relocations)
//              .menu.ini .menu.png .menu.pv   (what a game brings for the menu, navBeside.h)
//   ramdisks/ .img .img1-9            (RAM disk 0-9)
inline std::vector<std::string> ownNames(const std::string &game, const std::string &sub) {
	std::vector<std::string> out;
	std::vector<std::string> exts;
	if (sub == SavesFolder) {
		for (const char *e : {".sav", ".pub", ".prv", ".bnr"}) exts.push_back(e);
		for (int n = 1; n <= 9; ++n) {
			exts.push_back(".sav" + std::to_string(n));
			exts.push_back(".pu" + std::to_string(n));
			exts.push_back(".pr" + std::to_string(n));
			exts.push_back(".bn" + std::to_string(n));
		}
	} else if (sub.empty()) {
		for (const char *e : {".sav", ".pub", ".prv", ".bnr"}) exts.push_back(e);
	} else if (sub == RamdisksFolder) {
		exts.push_back(".img");
		for (int n = 1; n <= 9; ++n) exts.push_back(".img" + std::to_string(n));
	}
	for (const std::string &e : exts) {
		const std::string n = menuSaveName(game, e);
		if (!n.empty() && n != game) out.push_back(n);
	}
	if (sub.empty())
		for (const auto &k : NavBeside::Kinds) out.push_back(NavBeside::file(game, k.kind));
	return out;
}

// Whether file `f`, found in `sub` beside `game`, is one of the game's own.
// Besides the menu's own names, a file with the game's base name is its: an
// emulator's save or state, a patch, a manual ("Mario.srm", "Mario.ips"), and
// so is one named after the whole file ("Mario.nds.sav"). The menu passes the
// ROM path to emulators and computes no save path for them
// (romsel_dsimenutheme/arm9/source/main.cpp:2646-2867), so this rule is what
// keeps their saves with their games. It errs toward keeping a same-named file
// with its game: two games sharing one is refused, never split.
inline bool belongsTo(const std::string &game, const std::string &sub, const std::string &f) {
	if (sub.empty() && sameName(f, game)) return false;
	for (const std::string &own : ownNames(game, sub))
		if (sameName(f, own)) return true;
	if (sameName(baseOf(f), baseOf(game))) return true;
	const std::string fg = foldName(game) + ".", ff = foldName(f);
	return ff.size() > fg.size() && ff.compare(0, fg.size(), fg) == 0;
}

// One file that travels with a game: `sub` is "" (beside it), "saves" or
// "ramdisks"; `name` is its name there.
struct Part {
	std::string sub, name;
	uint32_t id = 0;
	uint64_t size = 0;
};

// Everything in one folder that the operations look at: its entries, and the
// entries of its saves/ and ramdisks/ folders.
inline int subIndex(const std::string &sub) { return sub == SavesFolder ? 1 : sub == RamdisksFolder ? 2 : 0; }
inline const char *subOf(int i) { return i == 1 ? SavesFolder : i == 2 ? RamdisksFolder : ""; }

struct Folder {
	std::string path;
	std::vector<DirEntry> lists[3];   // the folder, its saves/, its ramdisks/
	std::map<std::string, size_t> folded[3];   // each list's names, folded: name -> index
	bool hasSaves = false, hasRamdisks = false;
	bool fixedList = false;   // dirInfo.twlm.ini: the folder is listed from a file, not its entries
	const std::vector<DirEntry> &entries() const { return lists[0]; }
	const std::vector<DirEntry> &in(const std::string &sub) const { return lists[subIndex(sub)]; }
	const DirEntry *findIn(int sub, const std::string &name) const {
		const auto it = folded[sub].find(foldName(name));
		return it == folded[sub].end() ? nullptr : &lists[sub][it->second];
	}
	const DirEntry *find(const std::string &name) const { return findIn(0, name); }
	void index() {
		for (int i = 0; i < 3; ++i) {
			folded[i].clear();
			for (size_t k = 0; k < lists[i].size(); ++k) folded[i].emplace(foldName(lists[i][k].name), k);
		}
	}
};

inline bool readFolder(Io &io, const std::string &path, Folder &out) {
	out = Folder();
	out.path = folderForm(path);
	if (!io.list(out.path, out.lists[0])) return false;
	for (const DirEntry &e : out.lists[0]) {
		if (e.dir && sameName(e.name, SavesFolder)) {
			out.hasSaves = true;
			if (!io.list(join(out.path, e.name), out.lists[1])) return false;
		} else if (e.dir && sameName(e.name, RamdisksFolder)) {
			out.hasRamdisks = true;
			if (!io.list(join(out.path, e.name), out.lists[2])) return false;
		} else if (!e.dir && sameName(e.name, "dirInfo.twlm.ini")) {
			out.fixedList = true;
		}
	}
	out.index();
	return true;
}

// Which games of one folder claim which file names, built once per folder so
// a big folder is planned in one pass (belongsTo() for every pair would be
// games x files x games folds - seconds on the DSi's ARM9).
class Claims {
public:
	Claims(const Context &ctx, const Folder &f) {
		for (const DirEntry &g : f.entries()) {
			if (g.dir || !isGame(ctx, g.name)) continue;
			const size_t i = games_.size();
			games_.push_back(g.name);
			full_[foldName(g.name)].push_back(i);
			const std::string base = baseOf(g.name), ext = extOf(g.name);
			base_[foldName(base)].push_back(i);
			// A name that holds its ending once ("Mario.nds") gives save and RAM disk
			// names with its own base name, and base_ claims those already: only the
			// files brought for the menu ("Mario.menu.ini") are looked up by name.
			// Spelling out every slot's name took 70 frames for a folder of 60 games.
			if (ext.empty() || g.name.find(ext) == base.size())
				for (const auto &k : NavBeside::Kinds) own_[0][foldName(NavBeside::file(g.name, k.kind))].push_back(i);
			else for (int sub = 0; sub < 3; ++sub)
				for (const std::string &own : ownNames(g.name, subOf(sub))) own_[sub][foldName(own)].push_back(i);
		}
	}
	const std::string &game(size_t i) const { return games_[i]; }
	// The games that claim file `name`, found in list `sub` of the folder (see
	// belongsTo(); a macOS "._" copy is claimed by whoever claims the file it
	// copies, and "._<game>" by the game itself).
	std::vector<size_t> claimants(int sub, const std::string &name) const {
		std::vector<size_t> out;
		auto add = [&out](const std::vector<size_t> &v) {
			for (size_t i : v)
				if (std::find(out.begin(), out.end(), i) == out.end()) out.push_back(i);
		};
		const bool sidecar = name.size() > 2 && name.compare(0, 2, "._") == 0;
		const std::string n = sidecar ? name.substr(2) : name;
		const std::string fn = foldName(n);
		auto hit = [&](const std::map<std::string, std::vector<size_t>> &m, const std::string &key) {
			const auto it = m.find(key);
			if (it != m.end()) add(it->second);
		};
		if (sidecar && sub == 0) hit(full_, fn);
		hit(own_[sub], fn);
		hit(base_, foldName(baseOf(n)));
		for (size_t p = fn.find('.'); p != std::string::npos; p = fn.find('.', p + 1)) hit(full_, fn.substr(0, p));
		// A file never claims itself.
		if (!sidecar && sub == 0) {
			const auto it = full_.find(fn);
			if (it != full_.end())
				for (size_t self : it->second) out.erase(std::remove(out.begin(), out.end(), self), out.end());
		}
		return out;
	}

private:
	std::vector<std::string> games_;
	std::map<std::string, std::vector<size_t>> full_, base_, own_[3];
};

// The spelling of `sub` in this folder ("Saves" if that is what it is called).
inline std::string subName(const Folder &f, const std::string &sub) {
	if (sub.empty()) return std::string();
	for (const DirEntry &e : f.entries())
		if (e.dir && sameName(e.name, sub)) return e.name;
	return sub;
}

// ---------------------------------------------------------------------------
// Plans
// ---------------------------------------------------------------------------
enum class Op : uint8_t { CreateFolder = 1, DropCreate, Move, DeleteGame, DeleteFolder, MoveAllOut, Rename, PutAway, PutBack, RemoveDeleted };

enum class StepKind : uint8_t { MakeDir = 1, Rename, Remove, RemoveDir };

struct Step {
	StepKind kind = StepKind::MakeDir;
	std::string a, b;   // MakeDir/Remove/RemoveDir: a. Rename: a -> b.
	uint32_t id = 0;    // the data a Rename or Remove acts on (Info::id when planned)
	uint64_t size = 0;
};

struct Plan {
	Op op = Op::Move;
	std::string from, to;     // the folders it works between (for the words, and a batch's next part)
	std::string name;         // what the owner acted on: a file or folder name
	std::string title;        // how the menu shows it, when that is not the name
	std::vector<Step> steps;
	std::vector<Note> notes;
	std::vector<std::string> insideOrder;   // MoveAllOut: the folder's own order, for the part that ends it
	bool more = false;        // MoveAllOut: another part follows this one
};

inline void writePlan(ByteWriter &w, const Plan &p) {
	w.u8((uint8_t)p.op);
	w.str(p.from);
	w.str(p.to);
	w.str(p.name);
	w.str(p.title);
	w.u8(p.more ? 1 : 0);
	w.strs(p.insideOrder);
	w.u16((uint16_t)p.steps.size());
	for (const Step &s : p.steps) {
		w.u8((uint8_t)s.kind);
		w.str(s.a);
		w.str(s.b);
		w.u32(s.id);
		w.u64(s.size);
	}
	w.u16((uint16_t)p.notes.size());
	for (const Note &n : p.notes) writeNote(w, n);
}
inline bool readPlan(ByteReader &r, Plan &p) {
	p = Plan();
	p.op = (Op)r.u8();
	p.from = r.str();
	p.to = r.str();
	p.name = r.str();
	p.title = r.str();
	p.more = r.u8() != 0;
	p.insideOrder = r.strs();
	const uint16_t steps = r.u16();
	for (uint16_t i = 0; i < steps && r.ok; ++i) {
		Step s;
		s.kind = (StepKind)r.u8();
		s.a = r.str();
		s.b = r.str();
		s.id = r.u32();
		s.size = r.u64();
		p.steps.push_back(s);
	}
	const uint16_t notes = r.u16();
	for (uint16_t i = 0; i < notes && r.ok; ++i) p.notes.push_back(readNote(r));
	return r.ok;
}

// The journal's record: where an operation stands, and its plan.
//   Forward  - under way; boot finishes it (or undoes it, when it cannot finish)
//   Undo     - it failed and is putting everything back; boot finishes the undo
//   Continue - one part of a "Move everything out" is done and more follow;
//              boot plans the next part from the card and goes on
//   Done     - nothing open
enum class Phase : uint8_t { Forward = 1, Undo, Done, Continue };

inline std::string recordBytes(Phase phase, const Plan &plan) {
	ByteWriter w;
	w.u8((uint8_t)phase);
	if (phase != Phase::Done) writePlan(w, plan);
	return w.out;
}

// Whether the journal lets a new plan start: nothing open, or the next part of
// the very batch a Continue record is waiting on.
inline bool journalAllows(const JournalRecord &rec, bool any, const Plan *next) {
	if (!any || rec.payload.empty()) return true;
	const Phase phase = (Phase)(uint8_t)rec.payload[0];
	if (phase == Phase::Done) return true;
	if (phase != Phase::Continue || !next || next->op != Op::MoveAllOut) return false;
	Plan open;
	ByteReader r(rec.payload, 1);
	return readPlan(r, open) && open.op == Op::MoveAllOut && samePath(open.from, next->from);
}

// A plan that fits one journal slot, with room to spare.
constexpr size_t PlanBudgetBytes = JournalSlotBytes - JournalHeaderBytes - 1024;
inline size_t planBytes(const Plan &plan) {
	ByteWriter w;
	writePlan(w, plan);
	return w.out.size() + 1;
}

// ---------------------------------------------------------------------------
// Refusals, and the words for them
// ---------------------------------------------------------------------------
enum class Why : uint8_t {
	None,
	NameTaken,     // decision 11: something with that name (in any case) is already there
	SaveTaken,     // one of the game's saves would land on a save already there
	SharedSave,    // two games here share a save file: moving one would split it
	OtherCard,     // between the SD card and a game card
	IntoItself,    // a folder into itself or a folder inside it
	TooDeep,       // a path would pass MaxPathBytes
	CardFull,
	CardLocked,
	CardError,
	FixedList,     // the folder is listed from dirInfo.twlm.ini
	Gone,          // it is not there any more
	OnlyGames,     // a folder dropped onto a game
	Busy,          // a paused game
	NeedsCheck,    // two names share one cluster chain (SAFETY.md): a disk check first
	Unfinished,    // a change the journal holds is not finished (boot recovery did not run)
	NotEmpty,      // decision 10: not a refusal but the question - say what is inside
	Nothing,       // nothing to do (dropped where it was)
	BadName,       // a new name the card or the menu cannot take (NameProblem)
	SharedName,    // a new name would share another game's saves
};

struct Contents {
	int games = 0, hiddenGames = 0, folders = 0, saves = 0, files = 0;
	bool empty() const { return !games && !hiddenGames && !folders && !saves && !files; }
};

inline std::string counted(int n, const char *one, const char *many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

// A short contents list: games, hidden games, folders, saves and other files.
inline std::string describe(const Contents &c) {
	std::vector<std::string> parts;
	if (c.games) parts.push_back(counted(c.games, NAV_FILE_WORD(FO_WORD_3, "game"), NAV_FILE_WORD(FO_WORD_4, "games")));
	if (c.hiddenGames) parts.push_back(counted(c.hiddenGames, NAV_FILE_WORD(FO_WORD_5, "hidden game"), NAV_FILE_WORD(FO_WORD_6, "hidden games")));
	if (c.folders) parts.push_back(counted(c.folders, NAV_FILE_WORD(FO_WORD_7, "folder"), NAV_FILE_WORD(FO_WORD_8, "folders")));
	if (c.saves) parts.push_back(counted(c.saves, NAV_FILE_WORD(FO_WORD_9, "save"), NAV_FILE_WORD(FO_WORD_10, "saves")));
	if (c.files) parts.push_back(counted(c.files, NAV_FILE_WORD(FO_WORD_11, "other file"), NAV_FILE_WORD(FO_WORD_12, "other files")));
	std::string out;
	for (size_t i = 0; i < parts.size(); ++i) {
		if (i) out += (i + 1 == parts.size()) ? NAV_FILE_WORD(FO_WORD_13, " and ") : ", ";
		out += parts[i];
	}
	return out;
}

struct Refusal {
	Why why = Why::None;
	std::string name;    // the item (its title when the menu gave one)
	std::string place;   // the folder, as the owner sees it
	std::string other;   // the second name, when there is one
	std::string device;  // "sd:" or "fat:"
	std::string detail;  // UI-only duplicate-title filename; never journalled
	Contents contents;   // NotEmpty
	NameProblem problem = NameProblem::None;   // BadName
	explicit operator bool() const { return why != Why::None; }
};

// How a folder is named to the owner: its own name, or the card for a root.
inline std::string placeName(const std::string &folder) {
	if (isRoot(folder)) return deviceOf(folder) == "fat:" ? NAV_FILE_WORD(FO_WORD_15, "the game card") : NAV_FILE_WORD(FO_WORD_16, "the SD card");
	return nameOf(folder);
}
inline std::string cardName(const std::string &device) { return device == "fat:" ? NAV_FILE_WORD(FO_WORD_17, "game card") : NAV_FILE_WORD(FO_WORD_18, "SD card"); }

// A folder's own name stands in quotes, a card does not.
inline std::string quotedPlace(const std::string &place) {
	return (place == placeName("sd:/") || place == placeName("fat:/")) ? place : "\"" + place + "\"";
}

// The preposition follows the kind of place, including translated card names.
inline std::string inPlace(const std::string &place) {
	return ((place == placeName("sd:/") || place == placeName("fat:/")) ? NAV_FILE_WORD(FO_WORD_21, " on ") : NAV_FILE_WORD(FO_WORD_22, " in ")) + quotedPlace(place);
}
inline std::string capitalized(std::string s) {
	if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = (char)(s[0] - 32);
	return s;
}

// The words the owner reads. Short, plain, and they say what to do when there
// is something to do. (English here; the wiring moves them into language.inl.)
inline std::string say(const Refusal &r) {
	const std::string q = "\"";
	switch (r.why) {
	case Why::None: return std::string();
	case Why::NameTaken: return NAV_FILE_WORD(FO_WORD_23, "There's already a ") + q + r.name + q + inPlace(r.place) + ".";
	case Why::SaveTaken: return capitalized(quotedPlace(r.place)) + NAV_FILE_WORD(FO_WORD_24, " already has a save named ") + q + r.other + q + ".";
	case Why::SharedSave: return q + r.name + q + NAV_FILE_WORD(FO_WORD_25, " and ") + q + r.other + q + NAV_FILE_WORD(FO_WORD_26, " share a save, so they have to stay together.");
	case Why::SharedName: return NAV_FILE_WORD(FO_WORD_67, "With that name, ") + q + r.name + q + NAV_FILE_WORD(FO_WORD_27, " would share a save with ") + q + r.other + q + NAV_FILE_WORD(FO_WORD_28, ".");
	case Why::OtherCard: return NAV_FILE_WORD(FO_WORD_29, "You can't move games between the SD card and a flashcard.");
	case Why::IntoItself: return NAV_FILE_WORD(FO_WORD_30, "You can't put a folder inside itself.");
	case Why::TooDeep: return NAV_FILE_WORD(FO_WORD_31, "That's too many folders deep.");
	case Why::CardFull: return NAV_FILE_WORD(FO_WORD_32, "The ") + cardName(r.device) + NAV_FILE_WORD(FO_WORD_33, " is full.");
	case Why::CardLocked: return NAV_FILE_WORD(FO_WORD_34, "The ") + cardName(r.device) + NAV_FILE_WORD(FO_WORD_35, " or this file is locked.");
	case Why::CardError: return NAV_FILE_WORD(FO_WORD_36, "Something went wrong with the ") + cardName(r.device) + NAV_FILE_WORD(FO_WORD_37, ". Nothing was changed.");
	case Why::FixedList: return NAV_FILE_WORD(FO_WORD_69, "Porchlight adds games to ") + quotedPlace(r.place) + NAV_FILE_WORD(FO_WORD_38, " automatically.");
	case Why::Gone: return q + r.name + q + NAV_FILE_WORD(FO_WORD_39, " isn't there anymore.");
	case Why::OnlyGames: return NAV_FILE_WORD(FO_WORD_40, "To make a folder, drop a game onto another game.");
	case Why::Busy: return NAV_FILE_WORD(FO_WORD_41, "Close ") + q + r.name + q + NAV_FILE_WORD(FO_WORD_42, " first.");
	case Why::NeedsCheck: return NAV_FILE_WORD(FO_WORD_43, "There's a problem with your ") + cardName(r.device) + NAV_FILE_WORD(FO_WORD_44, ". Check it on a computer.");
	case Why::Unfinished: return NAV_FILE_WORD(FO_WORD_45, "Restart to finish your last change.");
	case Why::NotEmpty: return r.name + NAV_FILE_WORD(FO_WORD_46, " has ") + describe(r.contents) + NAV_FILE_WORD(FO_WORD_47, " in it.");
	case Why::Nothing: return std::string();
	case Why::BadName:
		switch (r.problem) {
		case NameProblem::Empty: return NAV_FILE_WORD(FO_WORD_48, "Enter a name.");
		case NameProblem::TooLong: return NAV_FILE_WORD(FO_WORD_49, "That name is too long.");
		case NameProblem::BadCharacter: return NAV_FILE_WORD(FO_WORD_50, "Names can't include \\ / : * ? \" < > or |");
		case NameProblem::BadEnd: return NAV_FILE_WORD(FO_WORD_51, "Names can't end with a period or a space.");
		case NameProblem::LeadingSpace: return NAV_FILE_WORD(FO_WORD_52, "Names can't start with a space.");
		case NameProblem::Reserved: return NAV_FILE_WORD(FO_WORD_53, "That name can't be used.");
		case NameProblem::MenuName: return NAV_FILE_WORD(FO_WORD_54, "That name can't be used.");
		case NameProblem::NotText: return NAV_FILE_WORD(FO_WORD_55, "Some characters can't be used.");
		case NameProblem::None: return std::string();
		}
		return std::string();
	}
	return std::string();
}

inline Refusal refuse(Why why, const std::string &name = std::string(), const std::string &place = std::string(),
                      const std::string &other = std::string()) {
	Refusal r;
	r.why = why;
	r.name = name;
	r.place = place;
	r.other = other;
	return r;
}

// A refusal that is about the card, not about what is on it: worth trying
// again at the next boot rather than giving up on the owner's request.
inline bool cardTrouble(Why why) {
	return why == Why::CardError || why == Why::CardLocked || why == Why::NeedsCheck || why == Why::Unfinished;
}

inline Why whyOf(Err e) {
	switch (e) {
	case Err::Exists: return Why::NameTaken;
	case Err::Full: return Why::CardFull;
	case Err::Locked: return Why::CardLocked;
	case Err::Damaged: return Why::NeedsCheck;
	default: return Why::CardError;
	}
}

// ---------------------------------------------------------------------------
// Planning: reads only
// ---------------------------------------------------------------------------
struct Outcome {
	Refusal refusal;   // set: nothing may be written
	Plan plan;
	std::vector<Plan> first;   // one, or none: a change of its own that has to be done before (Session). Not in place: an Outcome lies several times on the menu's 13.8 KB stack
};

class Planner {
public:
	Planner(Io &io, const Context &ctx) : io_(io), ctx_(ctx) {}

	// Menu > New folder (decision 7). `row`, when the menu gives one, is the
	// folder's row as names (the Back tile left out) and `position` where in it
	// the new folder goes (the cursor): together they become the folder's
	// hand-made order. Empty: the global sort places it. The new folder's name
	// (decision 8) comes back in plan.name.
	Outcome createFolder(const std::string &folder, std::vector<std::string> row = {}, int position = -1, const std::string &wanted = std::string()) {
		Outcome out;
		const std::string f = folderForm(folder);
		Folder here;
		if (!readFolder(io_, f, here)) return fail(out, Why::CardError, f);
		if (!checkCard(out, f)) return out;
		std::vector<std::string> taken;
		for (const DirEntry &e : here.entries()) taken.push_back(e.name);
		const std::string name = autoFolderName(taken, wanted);
		if (name.empty()) return fail(out, Why::CardError, f);
		const std::string path = join(f, name);
		if (path.size() > MaxPathBytes) return fail(out, Why::TooDeep, f, name);
		if (!free_(out, path, name, f)) return out;
		out.plan.op = Op::CreateFolder;
		out.plan.from = out.plan.to = f;
		out.plan.name = name;
		out.plan.steps.push_back(makeDir(path));
		if (!row.empty()) {
			const size_t at = (position < 0 || (size_t)position > row.size()) ? row.size() : (size_t)position;
			row.insert(row.begin() + (long)at, name);
			out.plan.notes.push_back(orderSet(f, row));
		}
		return out;
	}

	// A game dropped onto another game (decision 7): a new folder in their
	// place, the target first and the dropped game after it. `titleA/B` are
	// the games' titles (first line), for the folder's name.
	Outcome dropCreate(const std::string &folder, const std::string &dropped, const std::string &target,
	                   const std::string &titleDropped = std::string(), const std::string &titleTarget = std::string()) {
		Outcome out;
		const std::string f = folderForm(folder);
		if (sameName(dropped, target)) return fail(out, Why::Nothing, f, dropped);
		Folder here;
		if (!readFolder(io_, f, here)) return fail(out, Why::CardError, f);
		if (!checkCard(out, f)) return out;
		const DirEntry *a = here.find(dropped), *b = here.find(target);
		if (!a) return fail(out, Why::Gone, f, titleOr(titleDropped, dropped));
		if (!b) return fail(out, Why::Gone, f, titleOr(titleTarget, target));
		if (a->dir || b->dir || !isGame(ctx_, a->name) || !isGame(ctx_, b->name)) return fail(out, Why::OnlyGames, f);
		if (here.fixedList) return fail(out, Why::FixedList, f, dropped, placeName(f));
		if (busy_(out, join(f, a->name), titleOr(titleDropped, a->name)) || busy_(out, join(f, b->name), titleOr(titleTarget, b->name))) return out;
		std::vector<std::string> taken;
		for (const DirEntry &e : here.entries()) taken.push_back(e.name);
		const std::string name = autoFolderName(taken, sharedTitleWords(titleDropped, titleTarget));
		if (name.empty()) return fail(out, Why::CardError, f);
		const std::string nf = join(f, name);
		if (!free_(out, nf, name, f)) return out;
		out.plan.op = Op::DropCreate;
		out.plan.from = f;
		out.plan.to = nf;
		out.plan.name = name;
		out.plan.steps.push_back(makeDir(nf));
		// Both games move into a folder that does not exist yet, so nothing can
		// clash there - except their own files with each other's.
		std::vector<Part> pb, pa;
		const Claims claims(ctx_, here);
		if (!gameParts(out, here, claims, b->name, titleOr(titleTarget, b->name), pb)) return out;
		if (!gameParts(out, here, claims, a->name, titleOr(titleDropped, a->name), pa)) return out;
		for (const Part &x : pb)
			for (const Part &y : pa)
				if (x.sub == y.sub && sameName(x.name, y.name)) return fail(out, Why::SharedSave, f, titleOr(titleDropped, a->name), titleOr(titleTarget, b->name));
		Folder empty;
		empty.path = nf;
		if (!gameSteps(out, here, empty, *b, pb, titleOr(titleTarget, b->name), out.plan.steps)) return out;
		if (!gameSteps(out, here, empty, *a, pa, titleOr(titleDropped, a->name), out.plan.steps)) return out;
		Note replace;
		replace.kind = NoteKind::OrderReplace;
		replace.a = f;
		replace.b = b->name;
		replace.list = {name};
		out.plan.notes.push_back(replace);
		out.plan.notes.push_back(orderRemove(f, a->name));
		out.plan.notes.push_back(orderSet(nf, {b->name, a->name}));
		for (const DirEntry *g : {b, a}) {
			out.plan.notes.push_back(recentRename(join(f, g->name), join(nf, g->name)));
			out.plan.notes.push_back(playedMove(f, nf, g->name));
		}
		return out;
	}

	// Move a game or a folder from one folder to another (a carry dropped on a
	// folder tile, into the row of another folder, or lifted with UP -
	// decision 13). `destOrder`, when given, is the destination's row after
	// the drop, as names: it becomes that folder's hand-made order. Otherwise
	// the item goes to the end of the destination's hand-made order, if it
	// has one, or wherever the global sort puts it.
	Outcome move(const std::string &from, const std::string &item, const std::string &to,
	             std::vector<std::string> destOrder = {}, const std::string &title = std::string()) {
		Outcome out;
		const std::string f = folderForm(from), t = folderForm(to);
		const std::string shown = titleOr(title, item);
		if (samePath(f, t)) return fail(out, Why::Nothing, f, shown);
		if (deviceOf(f) != deviceOf(t) || deviceOf(f).empty()) return fail(out, Why::OtherCard, f, shown);
		Folder here, there;
		if (!readFolder(io_, f, here)) return fail(out, Why::CardError, f);
		const DirEntry *e = here.find(item);
		if (!e) return fail(out, Why::Gone, f, shown);
		const std::string src = join(f, e->name);
		if (e->dir && within(t, src)) return fail(out, Why::IntoItself, f, shown);
		if (e->dir && menuName(e->name)) return fail(out, Why::Gone, f, shown);
		Info ti;
		if (!io_.info(t, ti)) return fail(out, Why::CardError, f);
		if (!ti.exists || !ti.dir) return fail(out, Why::Gone, f, placeName(t));
		if (!readFolder(io_, t, there)) return fail(out, Why::CardError, f);
		if (!checkCard(out, f)) return out;
		if (here.fixedList) return fail(out, Why::FixedList, f, shown, placeName(f));
		if (there.fixedList) return fail(out, Why::FixedList, f, shown, placeName(t));
		if (busy_(out, src, shown)) return out;
		const std::string dst = join(t, e->name);
		if (there.find(e->name)) return fail(out, Why::NameTaken, f, e->name, placeName(t));
		if (samePath(dst, deletedFolder(deviceOf(dst)))) return fail(out, Why::NameTaken, f, e->name, placeName(t));   // the menu's own (free_)
		out.plan.op = Op::Move;
		out.plan.from = f;
		out.plan.to = t;
		out.plan.name = e->name;
		out.plan.title = title;
		if (e->dir) {
			if (!deepOk_(out, src, dst, shown)) return out;
			Info si;
			if (!io_.info(src, si)) return fail(out, Why::CardError, f);
			Step s = rename(src, dst);
			s.id = si.id;
			out.plan.steps.push_back(s);
			out.plan.notes.push_back(orderRemove(f, e->name));
			out.plan.notes.push_back(destOrder.empty() ? orderInsert(t, e->name, -1) : orderSet(t, destOrder));
			out.plan.notes.push_back(orderRekey(src, dst, true));
			out.plan.notes.push_back(recentRekey(src, dst));
			out.plan.notes.push_back(playedRekey(src, dst, true));
			return out;
		}
		std::vector<Part> parts;
		const Claims claims(ctx_, here);
		if (!gameParts(out, here, claims, e->name, shown, parts)) return out;
		if (!gameSteps(out, here, there, *e, parts, shown, out.plan.steps)) return out;
		out.plan.notes.push_back(orderRemove(f, e->name));
		out.plan.notes.push_back(destOrder.empty() ? orderInsert(t, e->name, -1) : orderSet(t, destOrder));
		out.plan.notes.push_back(recentRename(src, dst));
		out.plan.notes.push_back(playedMove(f, t, e->name));
		return out;
	}

	// Delete a game (decision 9: its save stays). Only the game's own file goes.
	Outcome deleteGame(const std::string &folder, const std::string &game, const std::string &title = std::string()) {
		Outcome out;
		const std::string f = folderForm(folder);
		const std::string shown = titleOr(title, game);
		Folder here;
		if (!readFolder(io_, f, here)) return fail(out, Why::CardError, f);
		const DirEntry *e = here.find(game);
		if (!e || e->dir) return fail(out, Why::Gone, f, shown);
		if (!checkCard(out, f, false)) return out;
		const std::string path = join(f, e->name);
		if (busy_(out, path, shown)) return out;
		Info i;
		if (!io_.info(path, i)) return fail(out, Why::CardError, f);
		out.plan.op = Op::DeleteGame;
		out.plan.from = out.plan.to = f;
		out.plan.name = e->name;
		out.plan.title = title;
		Step s;
		s.kind = StepKind::Remove;
		s.a = path;
		s.id = i.id;
		s.size = i.size;
		out.plan.steps.push_back(s);
		out.plan.notes.push_back(orderRemove(f, e->name));
		out.plan.notes.push_back(recentDrop(path));
		return out;
	}

	// Delete a game so that it can come back: it goes into its card's Deleted folder, whatever its size; its save and all other
	// files of its own stay where they are, its lines in the row's order and in Recent too (navFileOpsNotes.h, "Deleted games").
	// CardFull: 60 games lie there already, or the card has no room for the folder: remove one for good first (putAway() below).
	// `oneGoes`: one of them is removed before this runs.
	Outcome putAway(const std::string &folder, const std::string &game, const std::string &title = std::string(), bool oneGoes = false) {
		Outcome out;
		const std::string f = folderForm(folder), dev = deviceOf(f), d = deletedFolder(dev);
		const std::string shown = titleOr(title, game);
		Folder here;
		if (!readFolder(io_, f, here)) return fail(out, Why::CardError, f);
		const DirEntry *e = here.find(game);
		if (!e || e->dir) return fail(out, Why::Gone, f, shown);
		if (within(join(f, e->name), d)) return fail(out, Why::Nothing, f, shown);
		if (!checkCard(out, f, false)) return out;
		const std::string path = join(f, e->name);
		if (busy_(out, path, shown)) return out;
		Info i, di;
		DeletedList list(io_, dev);
		if (!io_.info(path, i) || !io_.info(d, di) || !list.read()) return fail(out, Why::CardError, f);
		if (di.exists && !di.dir) return fail(out, Why::NameTaken, f, DeletedFolder, placeName(parentOf(d)));
		size_t there = 0;
		for (const DeletedGame &g : list.games()) {
			Info x;
			if (!io_.info(g.path(), x)) return fail(out, Why::CardError, f);
			there += x.exists;
		}
		if (there > DeletedMost + oneGoes) return fail(out, Why::CardFull, f, shown);
		int copy = 0;
		std::string to;
		for (;; copy = copy ? copy + 1 : 2) {
			to = join(d, DeletedGame::nameWith(e->name, copy));
			if (path.size() > MaxPathBytes || to.size() > MaxPathBytes || copy > 999) return fail(out, Why::TooDeep, f, shown);
			Info x;
			if (!io_.info(to, x)) return fail(out, Why::CardError, f);
			if (!x.exists) break;
		}
		out.plan.op = Op::PutAway;
		out.plan.from = f;
		out.plan.to = d;
		out.plan.name = e->name;
		out.plan.title = title;
		if (!di.exists) out.plan.steps.push_back(makeDir(d));
		Step s = rename(path, to);
		s.id = i.id;
		s.size = i.size;
		out.plan.steps.push_back(s);
		Note n;
		n.kind = NoteKind::DeletedAdd;
		n.a = path;
		n.pos = copy;
		n.list = {std::to_string(i.size)};
		out.plan.notes.push_back(n);
		return out;
	}

	// The way back for `name` in Deleted: a new move the other way, planned from what is on the card now, so days may lie between.
	// Gone: no line says where it came from (a computer put it there): it is a game in a folder, to be moved like any other.
	Outcome putBack(const std::string &device, const std::string &name) {
		Outcome out;
		const std::string d = deletedFolder(device);
		DeletedList list(io_, device);
		if (!list.read()) return fail(out, Why::CardError, d);
		DeletedGame g;
		Info i;
		if (!list.find(name, g)) return fail(out, Why::Gone, d, name);
		if (!io_.info(g.path(), i)) return fail(out, Why::CardError, d);
		if (!i.exists || i.dir) return fail(out, Why::Gone, d, name);
		if (!checkCard(out, d, false)) return out;
		// Folders moved, renamed or emptied here took the home along (FileNotes::deleted()). One a computer removed: the next above it.
		std::string h = parentOf(g.home);
		for (Info x; !isRoot(h); h = parentOf(h)) {
			if (!io_.info(h, x)) return fail(out, Why::CardError, d);
			if (x.exists && x.dir) break;
		}
		const std::string to = join(h, nameOf(g.home));
		if (!free_(out, to, nameOf(g.home), h)) return out;
		out.plan.op = Op::PutBack;
		out.plan.from = d;
		out.plan.to = h;
		out.plan.name = nameOf(g.home);
		Step s = rename(g.path(), to);
		s.id = i.id;
		s.size = i.size;
		out.plan.steps.push_back(s);
		out.plan.notes.push_back(deletedDrop(g.path()));
		return out;
	}

	// Remove a game in Deleted for good; its save stays. Only what the menu itself put there and nobody changed since.
	Outcome removeDeleted(const std::string &device, const std::string &name) {
		Outcome out;
		const std::string d = deletedFolder(device);
		DeletedList list(io_, device);
		if (!list.read()) return fail(out, Why::CardError, d);
		DeletedGame g;
		Info i, home;
		if (!list.find(name, g)) return fail(out, Why::Gone, d, name);
		if (!io_.info(g.path(), i) || !io_.info(g.home, home)) return fail(out, Why::CardError, d);
		if (!i.exists || i.dir || i.size != g.size) return fail(out, Why::Gone, d, name);
		if (sharesData(i, home) || list.hasTwoNames(i.id)) return fail(out, Why::NeedsCheck, d, name);
		if (!checkCard(out, d, false) || busy_(out, g.path(), name)) return out;
		out.plan.op = Op::RemoveDeleted;
		out.plan.from = out.plan.to = d;
		out.plan.name = g.name();
		Step s;
		s.kind = StepKind::Remove;
		s.a = g.path();
		s.id = i.id;
		s.size = i.size;
		out.plan.steps.push_back(s);
		out.plan.notes.push_back(deletedDrop(g.path()));
		// Its lines go now, unless a game with its name has taken its place, or an older one of that name still waits in Deleted.
		bool wanted = home.exists;
		for (const DeletedGame &x : list.games()) wanted |= samePath(x.home, g.home) && !sameName(x.name(), g.name());
		if (!wanted) {
			out.plan.notes.push_back(orderRemove(parentOf(g.home), nameOf(g.home)));
			out.plan.notes.push_back(recentDrop(g.home));
		}
		return out;
	}

	// What is in a folder, as the owner would count it (decision 10).
	bool contents(const std::string &folder, Contents &c) {
		c = Contents();
		Folder in;
		if (!readFolder(io_, folder, in)) return false;
		const Claims claims(ctx_, in);
		for (const DirEntry &e : in.entries()) {
			if (e.dir) {
				if (sameName(e.name, SavesFolder) || sameName(e.name, RamdisksFolder)) continue;
				++c.folders;
			} else if (junk(e.name, in)) {
				continue;
			} else if (isGame(ctx_, e.name)) {
				if (e.hidden || e.name[0] == '.') ++c.hiddenGames;
				else ++c.games;
			} else if (!claims.claimants(0, e.name).empty()) {
				++c.saves;
			} else {
				++c.files;
			}
		}
		for (int si : {1, 2})
			for (const DirEntry &e : in.lists[si]) c.saves += !junk(e.name, in, si);
		return true;
	}

	// Delete a folder. Only an empty one (decision 10): anything in it and the
	// answer is Why::NotEmpty with what is inside, and the menu offers
	// moveAllOut(). Empty saves/ and ramdisks/ folders inside it, and macOS
	// "._" leftovers of files no longer there and .DS_Store, do not count and go with it.
	Outcome deleteFolder(const std::string &parent, const std::string &name) {
		Outcome out;
		const std::string p = folderForm(parent);
		Folder up;
		if (!readFolder(io_, p, up)) return fail(out, Why::CardError, p);
		const DirEntry *e = up.find(name);
		if (!e || !e->dir || menuName(e->name)) return fail(out, Why::Gone, p, name);
		const std::string f = join(p, e->name);
		if (!checkCard(out, p, false)) return out;
		Contents c;
		if (!contents(f, c)) return fail(out, Why::CardError, p);
		if (!c.empty()) {
			out.refusal = refuse(Why::NotEmpty, e->name, placeName(p));
			out.refusal.contents = c;
			out.refusal.device = deviceOf(p);
			return out;
		}
		Folder in;
		if (!readFolder(io_, f, in)) return fail(out, Why::CardError, p);
		out.plan.op = Op::DeleteFolder;
		out.plan.from = f;
		out.plan.to = p;
		out.plan.name = e->name;
		if (!clear(in, false, out.plan.steps)) return fail(out, Why::CardError, p);
		for (const DirEntry &x : in.entries())
			if (x.dir) {
				Step s;
				s.kind = StepKind::RemoveDir;
				s.a = join(f, x.name);
				out.plan.steps.push_back(s);
			}
		Step s;
		s.kind = StepKind::RemoveDir;
		s.a = f;
		out.plan.steps.push_back(s);
		out.plan.notes.push_back(orderRemove(p, e->name));
		out.plan.notes.push_back(orderDrop(f));
		out.plan.notes.push_back(recentRekey(f, p));
		out.plan.notes.push_back(playedDrop(f));
		return out;
	}

	// "Move everything out" (decision 10): every game with its files, every
	// folder, every loose save and file goes up into the folder's parent, and
	// then the empty folder goes. Every clash is found first; with one, nothing
	// moves. `insideOrder`, when the menu gives one, is the folder's row as
	// names: in the parent's hand-made order they take the folder's place. A
	// big folder goes in parts that each fit the journal (plan.more).
	Outcome moveAllOut(const std::string &parent, const std::string &name, std::vector<std::string> insideOrder = {}) {
		Outcome out;
		const std::string p = folderForm(parent);
		Folder up;
		if (!readFolder(io_, p, up)) return fail(out, Why::CardError, p);
		const DirEntry *e = up.find(name);
		if (!e || !e->dir || menuName(e->name)) return fail(out, Why::Gone, p, name);
		const std::string f = join(p, e->name);
		Folder in;
		if (!readFolder(io_, f, in)) return fail(out, Why::CardError, p);
		if (!checkCard(out, p, true, f)) return out;
		if (in.fixedList) return fail(out, Why::FixedList, p, e->name, e->name);
		if (up.fixedList) return fail(out, Why::FixedList, p, e->name, placeName(p));
		for (const std::string &b : ctx_.busy)
			if (within(b, f)) return fail(out, Why::Busy, p, nameOf(b));
		out.plan.op = Op::MoveAllOut;
		out.plan.from = f;
		out.plan.to = p;
		out.plan.name = e->name;
		out.plan.insideOrder = insideOrder;
		// Units in order: games with their files, folders, then whatever is
		// left - loose saves, RAM disks and other files.
		std::vector<std::vector<Step>> units;
		std::set<std::string> claimed[3];   // folded names already in a unit: the folder, saves/, ramdisks/
		const Claims claims(ctx_, in);
		for (const DirEntry &g : in.entries()) {
			if (g.dir || !isGame(ctx_, g.name)) continue;
			std::vector<Part> parts;
			if (!gameParts(out, in, claims, g.name, g.name, parts)) return out;
			std::vector<Step> steps;
			if (!gameSteps(out, in, up, g, parts, g.name, steps, false)) return out;
			claimed[0].insert(foldName(g.name));
			for (const Part &x : parts) claimed[subIndex(x.sub)].insert(foldName(x.name));
			units.push_back(steps);
		}
		for (const DirEntry &d : in.entries()) {
			if (!d.dir || sameName(d.name, SavesFolder) || sameName(d.name, RamdisksFolder)) continue;
			if (up.find(d.name)) return fail(out, Why::NameTaken, p, d.name, placeName(p));
			Info di;
			if (!io_.info(join(f, d.name), di)) return fail(out, Why::CardError, p);
			Step s = rename(join(f, d.name), join(p, d.name));
			s.id = di.id;
			units.push_back({s});
		}
		std::vector<Step> dirs;   // made once, before the first file that needs them
		for (const char *sub : {"", SavesFolder, RamdisksFolder}) {
			const std::string s(sub);
			const std::vector<DirEntry> &list = in.in(s);
			for (const DirEntry &x : list) {
				if (x.dir && s.empty()) continue;   // the folder's own folders are units above
				if (claimed[subIndex(s)].count(foldName(x.name))) continue;
				if (s.empty() && isGame(ctx_, x.name)) continue;
				if (macView(x.name)) continue;   // it goes with the folder it is about
				const std::string srcDir = s.empty() ? f : join(f, subName(in, s));
				const std::string dstDir = s.empty() ? p : join(p, subName(up, s));
				if (up.findIn(subIndex(s), x.name)) return fail(out, s.empty() ? Why::NameTaken : Why::SaveTaken, p, x.name, placeName(p), x.name);
				if (!s.empty() && !(s == SavesFolder ? up.hasSaves : up.hasRamdisks)) {
					bool made = false;
					for (const Step &d : dirs)
						if (d.a == dstDir) made = true;
					if (!made) dirs.push_back(makeDir(dstDir));
				}
				Info xi;
				if (!io_.info(join(srcDir, x.name), xi)) return fail(out, Why::CardError, p);
				Step st = rename(join(srcDir, x.name), join(dstDir, x.name));
				st.id = xi.id;
				units.push_back({st});
			}
		}
		// Game units need saves/ramdisks folders too: gameSteps() asked for them
		// through `need_`; make them first, once.
		for (const std::string &d : need_) {
			bool made = false;
			for (const Step &x : dirs)
				if (x.a == d) made = true;
			if (!made) dirs.push_back(makeDir(d));
		}
		need_.clear();
		std::vector<Step> closing;
		if (!clear(in, true, closing)) return fail(out, Why::CardError, p);
		if (in.hasSaves) {
			Step s;
			s.kind = StepKind::RemoveDir;
			s.a = join(f, subName(in, SavesFolder));
			closing.push_back(s);
		}
		if (in.hasRamdisks) {
			Step s;
			s.kind = StepKind::RemoveDir;
			s.a = join(f, subName(in, RamdisksFolder));
			closing.push_back(s);
		}
		Step last;
		last.kind = StepKind::RemoveDir;
		last.a = f;
		closing.push_back(last);
		// The closing part's notes, first: their size is room the steps cannot
		// use. The folder's row order is carried once per record (in the notes
		// of the last part, in plan.insideOrder before it); a row too long for
		// that is left to the global sort in the parent.
		std::vector<std::string> order = insideOrder;
		if (order.empty()) readOrder(f, order);
		size_t orderBytes = 0;
		for (const std::string &o : order) orderBytes += o.size() + 2;
		if (orderBytes > PlanBudgetBytes / 3) order.clear();
		std::vector<Note> notes;
		Note replace;
		replace.kind = NoteKind::OrderReplace;
		replace.a = p;
		replace.b = e->name;
		replace.list = order;
		notes.push_back(replace);
		notes.push_back(orderRekey(f, p, false));
		Note drop;
		drop.kind = NoteKind::OrderDrop;
		drop.a = f;
		notes.push_back(drop);
		notes.push_back(recentRekey(f, p));
		notes.push_back(playedRekey(f, p, false));
		Note merge;
		merge.kind = NoteKind::PlayedMerge;
		merge.a = f;
		merge.b = p;
		notes.push_back(merge);
		Plan closingPart = out.plan;
		closingPart.insideOrder = order;
		closingPart.notes = notes;
		closingPart.steps = closing;
		const size_t fixedBytes = planBytes(closingPart);
		// Pack: the folders to make, then units until a part is full. The part
		// with the last unit closes the folder and carries the notes.
		Plan part = out.plan;
		part.insideOrder = order;
		part.steps = dirs;
		for (const std::vector<Step> &u : units) {
			Plan trial = part;
			trial.steps.insert(trial.steps.end(), u.begin(), u.end());
			if (planBytes(trial) + fixedBytes > PlanBudgetBytes && !part.steps.empty()) {
				part.more = true;
				out.plan = part;
				return out;   // the next part is planned from the card when this one is done
			}
			part = trial;
		}
		part.steps.insert(part.steps.end(), closing.begin(), closing.end());
		part.notes = notes;
		part.insideOrder.clear();
		part.more = false;
		if (planBytes(part) > PlanBudgetBytes) return fail(out, Why::CardError, p);
		out.plan = part;
		return out;
	}

	// Rename a game or a folder where it is (for the keyboard, later - owner
	// decision 8). A name that differs only in case is the same entry on FAT
	// and is allowed. A game's own files take the new name with it ("Old.sav"
	// becomes "New.sav"), and so do its notes. The files the menu keeps under
	// _nds/TWiLightMenu by file name (gamesettings/<name>.ini, icons, box art,
	// manuals, widescreen) are NOT renamed here: they are shared by every game
	// of that file name on the card (INVENTORY.md). A folder's own picture goes
	// with the folder: folderPicture().
	Outcome rename(const std::string &folder, const std::string &item, const std::string &newName, const std::string &title = std::string()) {
		Outcome out;
		const std::string f = folderForm(folder);
		const std::string shown = titleOr(title, item);
		Folder here;
		if (!readFolder(io_, f, here)) return fail(out, Why::CardError, f);
		const DirEntry *e = here.find(item);
		if (!e || (e->dir && menuName(e->name))) return fail(out, Why::Gone, f, shown);
		if (newName == e->name) return fail(out, Why::Nothing, f, shown);
		const NameProblem problem = checkNewName(newName);
		if (problem != NameProblem::None) {
			fail(out, Why::BadName, f, shown);
			out.refusal.problem = problem;
			return out;
		}
		const bool caseOnly = sameName(newName, e->name);
		if (!caseOnly && here.find(newName)) return fail(out, Why::NameTaken, f, newName, placeName(f));
		if (!checkCard(out, f)) return out;
		if (here.fixedList) return fail(out, Why::FixedList, f, shown, placeName(f));
		const std::string src = join(f, e->name), dst = join(f, newName);
		if (busy_(out, src, shown)) return out;
		if (!caseOnly && !free_(out, dst, newName, f)) return out;
		if (dst.size() > MaxPathBytes) return fail(out, Why::TooDeep, f, shown);
		Info si;
		if (!io_.info(src, si)) return fail(out, Why::CardError, f);
		out.plan.op = Op::Rename;
		out.plan.from = out.plan.to = f;
		out.plan.name = e->name;
		out.plan.title = title;
		out.plan.insideOrder = {newName};
		Step first = rename(src, dst);
		first.id = si.id;
		first.size = si.size;
		if (e->dir) {
			if (!deepOk_(out, src, dst, shown) || !folderPicture(out, f, e->name, newName)) return out;
			out.plan.steps.push_back(first);
			Note n;
			n.kind = NoteKind::OrderRename;
			n.a = f;
			n.b = e->name;
			n.list = {newName};
			out.plan.notes.push_back(n);
			out.plan.notes.push_back(orderRekey(src, dst, true));
			out.plan.notes.push_back(recentRekey(src, dst));
			out.plan.notes.push_back(playedRekey(src, dst, true));
			return out;
		}
		// A new name must not give the game another game's saves: another
		// game here with the same base name would share them from now on.
		for (const DirEntry &g : here.entries())
			if (!g.dir && !sameName(g.name, e->name) && isGame(ctx_, g.name) && sameName(baseOf(g.name), baseOf(newName)))
				return fail(out, Why::SharedName, f, newName, std::string(), g.name);
		std::vector<Part> parts;
		const Claims claims(ctx_, here);
		if (!gameParts(out, here, claims, e->name, shown, parts)) return out;
		out.plan.steps.push_back(first);
		for (const Part &x : parts) {
			const std::string newPart = renamedPart(x.name, e->name, newName);
			if (newPart == x.name) continue;
			const std::string dir = x.sub.empty() ? f : join(f, subName(here, x.sub));
			const std::string to = join(dir, newPart);
			if (to.size() > MaxPathBytes) return fail(out, Why::TooDeep, f, shown);
			if (!sameName(newPart, x.name)) {
				if (here.findIn(subIndex(x.sub), newPart))
					return fail(out, x.sub.empty() ? Why::NameTaken : Why::SaveTaken, f, newPart, placeName(f), newPart);
				if (!free_(out, to, newPart, f)) return out;
			}
			Step s = rename(join(dir, x.name), to);
			s.id = x.id;
			s.size = x.size;
			out.plan.steps.push_back(s);
		}
		Note n;
		n.kind = NoteKind::OrderRename;
		n.a = f;
		n.b = e->name;
		n.list = {newName};
		out.plan.notes.push_back(n);
		out.plan.notes.push_back(recentRename(src, dst));
		Note played = n;
		played.kind = NoteKind::PlayedRename;
		out.plan.notes.push_back(played);
		return out;
	}

	// A folder's own picture is found by the folder's name (icons/<name>.png, or a banner in <name>.bin): it takes the new name
	// too. BEFORE the folder does, so that whatever becomes of the picture's own rename, the folder stands whole under the name
	// that its notes have. It stays where it is when the new name has a picture already (that one is shown from now on), when
	// either name could be a game's (that picture is every such game's on the card), and when the menu runs from the other card:
	// the journal and all that it speaks of are on one card. Another folder of the old name, elsewhere, shares the picture with
	// this one and is without it afterwards; nobody can tell without reading the whole card.
	bool folderPicture(Outcome &out, const std::string &f, const std::string &oldName, const std::string &newName) {
		const std::string &dir = ctx_.files.icons;
		if (dir.empty() || deviceOf(dir) != deviceOf(f) || sameName(oldName, newName) || isGame(ctx_, oldName) || isGame(ctx_, newName)) return true;
		std::vector<Step> go;
		Info i;
		for (const char *end : {".bin", ".png"}) {
			Step s = rename(join(dir, oldName + end), join(dir, newName + end));
			if (checkNewName(oldName + end) == NameProblem::TooLong) continue;   // there is none, and the card would answer with an error
			if (!io_.info(s.a, i)) return fail(out, Why::CardError, f), false;
			if (!i.exists || i.dir) continue;
			if (s.b.size() > MaxPathBytes || checkNewName(newName + end) == NameProblem::TooLong) return true;   // no picture can have that name
			s.id = i.id;
			s.size = i.size;
			go.push_back(s);
		}
		for (const char *end : {".bin", ".png"}) {
			if (go.empty()) break;
			if (!io_.info(join(dir, newName + end), i)) return fail(out, Why::CardError, f), false;
			if (i.exists) go.clear();
		}
		out.plan.steps.insert(out.plan.steps.end(), go.begin(), go.end());
		return true;
	}

	// A game's own file, renamed with the game: the menu's save names follow
	// its rule, a same-base or whole-name file keeps its ending, and a macOS
	// "._" copy follows the file it copies.
	static std::string renamedPart(const std::string &part, const std::string &oldName, const std::string &newName) {
		if (part.size() > 2 && part.compare(0, 2, "._") == 0) return "._" + renamedPart(part.substr(2), oldName, newName);
		for (const char *sub : {"", SavesFolder, RamdisksFolder}) {
			const std::vector<std::string> olds = ownNames(oldName, sub), news = ownNames(newName, sub);
			for (size_t i = 0; i < olds.size() && i < news.size(); ++i)
				if (sameName(part, olds[i])) return news[i];
		}
		if (part.size() > oldName.size() && part[oldName.size()] == '.' && sameName(part.substr(0, oldName.size()), oldName))
			return newName + part.substr(oldName.size());
		if (sameName(baseOf(part), baseOf(oldName))) return baseOf(newName) + extOf(part);
		return part;
	}

private:
	static std::string titleOr(const std::string &title, const std::string &name) { return title.empty() ? name : title; }

	Outcome &fail(Outcome &out, Why why, const std::string &folder, const std::string &name = std::string(),
	              const std::string &place = std::string(), const std::string &other = std::string()) {
		out.refusal = refuse(why, name, place, other);
		out.refusal.device = deviceOf(folder);
		return out;
	}

	// The card can take the change: not full (unless the change frees room),
	// and no earlier change is waiting in the journal.
	bool checkCard(Outcome &out, const std::string &folder, bool needsRoom = true, const std::string &emptying = std::string()) {
		const std::string dev = deviceOf(folder);
		if (dev.empty()) {
			fail(out, Why::CardError, folder);
			return false;
		}
		Journal j(io_, dev);
		JournalRecord rec;
		bool any = false;
		if (!j.newest(rec, any)) {
			fail(out, Why::CardError, folder);
			return false;
		}
		Plan batch;
		batch.op = Op::MoveAllOut;
		batch.from = emptying;
		if (!journalAllows(rec, any, emptying.empty() ? nullptr : &batch)) {
			fail(out, Why::Unfinished, folder);
			return false;
		}
		if (needsRoom) {
			uint64_t freeBytes = 0;
			if (!io_.freeBytes(freeBytes)) {
				fail(out, Why::CardError, folder);
				return false;
			}
			if (freeBytes < ctx_.reserveBytes) {
				fail(out, Why::CardFull, folder);
				return false;
			}
		}
		return true;
	}

	bool free_(Outcome &out, const std::string &path, const std::string &name, const std::string &folder) {
		Info i;
		if (!io_.info(path, i)) {
			fail(out, Why::CardError, folder);
			return false;
		}
		if (i.exists || samePath(path, deletedFolder(deviceOf(path)))) {   // "Deleted" at the top of a card is the menu's own
			fail(out, Why::NameTaken, folder, name, placeName(folder));
			return false;
		}
		return true;
	}

	bool busy_(Outcome &out, const std::string &path, const std::string &shown) {
		for (const std::string &b : ctx_.busy)
			if (samePath(b, path) || within(b, path)) {
				fail(out, Why::Busy, parentOf(path), shown);
				if (!samePath(b, path)) out.refusal.other = nameOf(b);   // it lies in that folder
				return true;
			}
		return false;
	}

	// What macOS notes about how a folder it has shown looks there; nothing of the player's.
	static bool macView(const std::string &name) { return sameName(name, ".DS_Store") || sameName(name, "._.DS_Store"); }
	// That, or macOS's "._" copy of attributes of a file no longer here (`si`: which of the folder's three lists).
	static bool junk(const std::string &name, const Folder &in, int si = 0) {
		if (macView(name)) return true;
		if (name.size() < 3 || name.compare(0, 2, "._") != 0) return false;
		return in.findIn(si, name.substr(2)) == nullptr;
	}
	// The steps that take a folder's leftovers away, those of its saves and ramdisks folders too; `views`: macView() only.
	bool clear(const Folder &in, bool views, std::vector<Step> &steps) {
		for (int si = 0; si < 3; ++si) {
			const std::string dir = si == 0 ? in.path : join(in.path, subName(in, std::string(subOf(si))));
			for (const DirEntry &x : in.lists[si]) {
				if (x.dir || !(views ? macView(x.name) : junk(x.name, in, si))) continue;
				Info i;
				if (!io_.info(join(dir, x.name), i)) return false;
				Step s;
				s.kind = StepKind::Remove;
				s.a = join(dir, x.name);
				s.id = i.id;
				s.size = i.size;
				steps.push_back(s);
			}
		}
		return true;
	}

	// The files of game `game` in `in`, and a refusal when another game there
	// claims one of them too.
	bool gameParts(Outcome &out, const Folder &in, const Claims &claims, const std::string &game, const std::string &shown,
	               std::vector<Part> &parts) {
		parts.clear();
		for (int si = 0; si < 3; ++si) {
			const std::string s(subOf(si));
			for (const DirEntry &x : in.lists[si]) {
				if (x.dir) continue;
				if (si == 0 && (sameName(x.name, game) || isGame(ctx_, x.name))) continue;
				const std::vector<size_t> who = claims.claimants(si, x.name);
				bool mine = false;
				for (size_t i : who)
					if (sameName(claims.game(i), game)) mine = true;
				if (!mine) continue;
				for (size_t i : who)
					if (!sameName(claims.game(i), game)) {
						fail(out, Why::SharedSave, in.path, shown, std::string(), claims.game(i));
						return false;
					}
				const std::string dir = s.empty() ? in.path : join(in.path, subName(in, s));
				Info i;
				if (!io_.info(join(dir, x.name), i)) {
					fail(out, Why::CardError, in.path);
					return false;
				}
				Part p;
				p.sub = s;
				p.name = x.name;
				p.id = i.id;
				p.size = i.size;
				parts.push_back(p);
			}
		}
		return true;
	}

	// The steps that move game `g` and its parts from `in` to `there`: the
	// saves/ and ramdisks/ folders it needs there first (unless `makeDirs` is
	// false: the caller collects them in need_), then the game, then its files.
	// The game goes first so that between steps no launcher can find the game
	// where its saves are not (SAFETY.md, "Step order").
	bool gameSteps(Outcome &out, const Folder &in, const Folder &there, const DirEntry &g, const std::vector<Part> &parts,
	               const std::string &shown, std::vector<Step> &steps, bool makeDirs = true) {
		const std::string src = join(in.path, g.name), dst = join(there.path, g.name);
		if (src.size() > MaxPathBytes || dst.size() > MaxPathBytes) {
			fail(out, Why::TooDeep, in.path, shown);
			return false;
		}
		Info gi;
		if (!io_.info(src, gi)) {
			fail(out, Why::CardError, in.path);
			return false;
		}
		std::vector<Step> made, moves;
		for (const Part &x : parts) {
			const std::string dir = x.sub.empty() ? there.path : join(there.path, subName(there, x.sub));
			const std::string to = join(dir, x.name);
			if (to.size() > MaxPathBytes) {
				fail(out, Why::TooDeep, in.path, shown);
				return false;
			}
			if (there.findIn(subIndex(x.sub), x.name)) {
				fail(out, x.sub.empty() ? Why::NameTaken : Why::SaveTaken, in.path, x.name, placeName(there.path), x.name);
				return false;
			}
			// The card's own lookup as well: FatFs also matches a file's short
			// 8.3 name, which no listing shows.
			if (there.path != "" && (x.sub.empty() || (x.sub == SavesFolder ? there.hasSaves : there.hasRamdisks))) {
				Info ti;
				if (!io_.info(to, ti)) {
					fail(out, Why::CardError, in.path);
					return false;
				}
				if (ti.exists) {
					fail(out, x.sub.empty() ? Why::NameTaken : Why::SaveTaken, in.path, x.name, placeName(there.path), x.name);
					return false;
				}
			}
			if (!x.sub.empty()) {
				const bool exists = x.sub == SavesFolder ? there.hasSaves : there.hasRamdisks;
				if (!exists) {
					bool listed = false;
					for (const Step &m : made)
						if (m.a == dir) listed = true;
					for (const Step &m : steps)
						if (m.kind == StepKind::MakeDir && m.a == dir) listed = true;
					if (!listed) {
						if (makeDirs) made.push_back(makeDir(dir));
						else if (std::find(need_.begin(), need_.end(), dir) == need_.end()) need_.push_back(dir);
					}
				}
			} else if (there.find(x.name)) {
				fail(out, Why::NameTaken, in.path, x.name, placeName(there.path));
				return false;
			}
			const std::string from = join(x.sub.empty() ? in.path : join(in.path, subName(in, x.sub)), x.name);
			Step s = rename(from, to);
			s.id = x.id;
			s.size = x.size;
			moves.push_back(s);
		}
		Info di;
		if (there.find(g.name) || (io_.info(dst, di) && di.exists)) {
			fail(out, Why::NameTaken, in.path, g.name, placeName(there.path));
			return false;
		}
		steps.insert(steps.end(), made.begin(), made.end());
		Step s = rename(src, dst);
		s.id = gi.id;
		s.size = gi.size;
		steps.push_back(s);
		steps.insert(steps.end(), moves.begin(), moves.end());
		return true;
	}

	// Every path inside a folder still fits once the folder has moved.
	bool deepOk_(Outcome &out, const std::string &src, const std::string &dst, const std::string &shown) {
		if (dst.size() <= src.size()) return true;
		const size_t grow = dst.size() - src.size();
		std::vector<std::string> todo = {src};
		while (!todo.empty()) {
			const std::string d = todo.back();
			todo.pop_back();
			std::vector<DirEntry> list;
			if (!io_.list(d, list)) {
				fail(out, Why::CardError, parentOf(src));
				return false;
			}
			for (const DirEntry &e : list) {
				const std::string p = join(d, e.name);
				if (p.size() + grow > MaxPathBytes) {
					fail(out, Why::TooDeep, parentOf(src), shown);
					return false;
				}
				if (e.dir) todo.push_back(p);
			}
		}
		return true;
	}

	void readOrder(const std::string &folder, std::vector<std::string> &names) {
		names.clear();
		std::string text;
		Info i;
		if (ctx_.files.order.empty() || !io_.info(ctx_.files.order, i) || !i.exists || !io_.read(ctx_.files.order, text)) return;
		IniText ini;
		ini.parse(text);
		std::string v;
		if (ini.get(Edit::OrderSection, folder, v)) names = splitNames(v);
	}

	static Step makeDir(const std::string &path) {
		Step s;
		s.kind = StepKind::MakeDir;
		s.a = path;
		return s;
	}
	static Step rename(const std::string &a, const std::string &b) {
		Step s;
		s.kind = StepKind::Rename;
		s.a = a;
		s.b = b;
		return s;
	}
	static Note orderRemove(const std::string &folder, const std::string &name) {
		Note n;
		n.kind = NoteKind::OrderRemove;
		n.a = folder;
		n.b = name;
		return n;
	}
	static Note orderInsert(const std::string &folder, const std::string &name, int pos) {
		Note n;
		n.kind = NoteKind::OrderInsert;
		n.a = folder;
		n.b = name;
		n.pos = pos;
		return n;
	}
	static Note orderSet(const std::string &folder, const std::vector<std::string> &names) {
		Note n;
		n.kind = NoteKind::OrderSet;
		n.a = folder;
		n.list = names;
		return n;
	}
	static Note orderRekey(const std::string &from, const std::string &to, bool self) {
		Note n;
		n.kind = NoteKind::OrderRekey;
		n.a = from;
		n.b = to;
		n.pos = self ? 1 : 0;
		return n;
	}
	static Note orderDrop(const std::string &folder) {
		Note n;
		n.kind = NoteKind::OrderDrop;
		n.a = folder;
		return n;
	}
	static Note recentRename(const std::string &from, const std::string &to) {
		Note n;
		n.kind = NoteKind::RecentRename;
		n.a = from;
		n.b = to;
		return n;
	}
	static Note recentRekey(const std::string &from, const std::string &to) {
		Note n;
		n.kind = NoteKind::RecentRekey;
		n.a = from;
		n.b = to;
		return n;
	}
	static Note recentDrop(const std::string &path) {
		Note n;
		n.kind = NoteKind::RecentDrop;
		n.a = path;
		return n;
	}
	static Note deletedDrop(const std::string &path) {
		Note n;
		n.kind = NoteKind::DeletedDrop;
		n.a = path;
		return n;
	}
	static Note playedMove(const std::string &from, const std::string &to, const std::string &name) {
		Note n;
		n.kind = NoteKind::PlayedMove;
		n.a = from;
		n.b = to;
		n.list = {name};
		return n;
	}
	static Note playedRekey(const std::string &from, const std::string &to, bool self) {
		Note n;
		n.kind = NoteKind::PlayedRekey;
		n.a = from;
		n.b = to;
		n.pos = self ? 1 : 0;
		return n;
	}
	static Note playedDrop(const std::string &folder) {
		Note n;
		n.kind = NoteKind::PlayedDrop;
		n.a = folder;
		return n;
	}

	Io &io_;
	const Context &ctx_;
	std::vector<std::string> need_;
};

// ---------------------------------------------------------------------------
// Steps on the card
// ---------------------------------------------------------------------------
// Where one step stands, judged from the card alone - which is all a boot after
// a power cut has.
enum class State : uint8_t {
	NotDone,
	Done,
	Blocked,       // something else is in the way (it appeared since the plan)
	Lost,          // a rename left the data under neither name (SAFETY.md)
	CrossLinked,   // under both names at once
	Replaced,      // a different file stands where the step's file was
	Unreadable,
};

inline bool sameData(const Info &i, uint32_t id, uint64_t size) {
	if (id != 0 && i.id != 0) return i.id == id;
	return i.size == size;
}

inline State stateOf(Io &io, const Step &s) {
	Info a, b;
	if (!io.info(s.a, a)) return State::Unreadable;
	switch (s.kind) {
	case StepKind::MakeDir:
		return !a.exists ? State::NotDone : a.dir ? State::Done : State::Blocked;
	case StepKind::RemoveDir:
		return !a.exists ? State::Done : a.dir ? State::NotDone : State::Blocked;
	case StepKind::Remove:
		if (!a.exists) return State::Done;
		// The size too: a file put there from a computer can begin at the very cluster the old one left.
		return (!a.dir && a.size == s.size && sameData(a, s.id, s.size)) ? State::NotDone : State::Replaced;
	case StepKind::Rename:
		if (sameName(s.a, s.b)) {
			// A rename that only changes case: one entry, two spellings. Done
			// once the folder lists it the new way.
			std::vector<DirEntry> list;
			if (!io.list(parentOf(s.a), list)) return State::Unreadable;
			for (const DirEntry &e : list)
				if (sameName(e.name, nameOf(s.a))) return e.name == nameOf(s.b) ? State::Done : State::NotDone;
			return State::Lost;
		}
		if (!io.info(s.b, b)) return State::Unreadable;
		if (a.exists && b.exists) {
			if (a.id != 0 && a.id == b.id) return State::CrossLinked;
			return State::Blocked;
		}
		if (a.exists) return sameData(a, s.id, s.size) || a.dir ? State::NotDone : State::Replaced;
		if (b.exists) return (s.id == 0 || b.id == 0 || b.id == s.id) ? State::Done : State::Lost;
		return State::Lost;
	}
	return State::Unreadable;
}

inline Err doStep(Io &io, const Step &s) {
	switch (s.kind) {
	case StepKind::MakeDir: return io.makeDir(s.a);
	case StepKind::RemoveDir: return io.removeDir(s.a);
	case StepKind::Remove: return io.remove(s.a);
	case StepKind::Rename: return io.rename(s.a, s.b);
	}
	return Err::Failed;
}

// Undo a step that is done. A removed file cannot come back, which is why a
// removal is always an operation's only step, or its last ones.
inline Err undoStep(Io &io, const Step &s) {
	switch (s.kind) {
	case StepKind::MakeDir: return io.removeDir(s.a);
	case StepKind::RemoveDir: return io.makeDir(s.a);
	case StepKind::Remove: return Err::Failed;
	case StepKind::Rename: return io.rename(s.b, s.a);
	}
	return Err::Failed;
}

// The files have moved; what is left is a line in Recent, a place in a row. A card without room for those loses them, and the
// operation is over: left open, it would hold up every start and every later change until there is room.
inline bool notesSettled(Err e) { return e == Err::Ok || e == Err::Full; }

// A folder this operation made, into which nothing has been moved yet, is made
// again before anything goes in. f_mkdir's final flush writes the parent's new
// entry before the FAT link and the zeroed cluster (SAFETY.md, "Inside one card
// call"): a power cut there leaves a folder whose cluster the FAT calls free. It
// is empty until something moves in, so it is removed and made fresh.
inline Err remakeUnused(Io &io, const Plan &plan, size_t i) {
	const Step &m = plan.steps[i];
	for (size_t k = i + 1; k < plan.steps.size(); ++k) {
		const Step &s = plan.steps[k];
		if (s.kind == StepKind::Rename && within(s.b, m.a) && stateOf(io, s) != State::NotDone) return Err::Ok;
	}
	std::vector<DirEntry> list;
	if (!io.list(m.a, list)) return Err::Failed;
	if (!list.empty()) return Err::Ok;
	Err e = io.removeDir(m.a);
	if (e != Err::Ok && e != Err::Missing) return e;
	return io.makeDir(m.a);
}

// ---------------------------------------------------------------------------
// Running a plan
// ---------------------------------------------------------------------------
struct Result {
	enum Kind { Done, Refused, Undone, Unfinished, Anomaly } kind = Done;
	Refusal refusal;
	Plan plan;
};

// Runs a plan one card change at a time: start(), then next() until it says
// finished. The menu calls next() only when the screen is still (writes wait
// for the object to be quiet - fileBrowse.cpp's writeQuiet), or run() does it
// all at once.
class Runner {
public:
	Runner(Io &io, Notes &notes) : io_(io), notes_(notes) {}

	// Write the intent. Refused (with nothing changed) when the journal cannot
	// be written; then nothing may start.
	bool start(const Plan &plan) {
		plan_ = plan;
		result_ = Result();
		result_.plan = plan;
		done_ = false;
		device_ = plan.steps.empty() ? deviceOf(plan.from) : deviceOf(plan.steps[0].a);
		journal_.reset(new Journal(io_, device_));
		Err e = journal_->ensure();
		JournalRecord rec;
		bool any = false;
		if (e == Err::Ok && !journal_->newest(rec, any)) e = Err::Failed;
		if (e == Err::Ok && !journalAllows(rec, any, &plan_)) return refused(Why::Unfinished);
		if (e == Err::Ok) e = journal_->write(recordBytes(Phase::Forward, plan_));
		if (e != Err::Ok) return refused(whyOf(e));
		if (plan_.op == Op::PutAway) {
			// The list of the deleted games, before the first of them moves; made while the journal is open, so that only a start that
			// finds it open has to look whether the list was cut off while it was made (recover()).
			DeletedList list(io_, device_);
			e = list.read() ? list.ensure() : Err::Failed;
			if (e != Err::Ok) {
				journal_->write(recordBytes(Phase::Done, plan_));
				return refused(whyOf(e));
			}
		}
		phase_ = Phase::Forward;
		i_ = 0;
		return true;
	}

	// One card change. False once the operation has finished (result()).
	bool next() {
		if (done_) return false;
		if (phase_ == Phase::Forward) {
			if (i_ < plan_.steps.size()) {
				const Step &s = plan_.steps[i_];
				const State st = stateOf(io_, s);
				if (st == State::Done) {
					++i_;
					return true;
				}
				Err e = st == State::NotDone ? doStep(io_, s) : Err::Failed;
				if (e == Err::Ok) {
					++i_;
					return true;
				}
				failure_ = st == State::Blocked ? Why::NameTaken : whyOf(e);
				return beginUndo();
			}
			const Err e = notes_.apply(plan_.notes);
			if (!notesSettled(e)) {
				// The move itself is complete; its notes are retried at the next
				// boot from the journal, which stays open for that.
				return finish(Result::Unfinished, whyOf(e));
			}
			if (journal_->write(recordBytes(plan_.more ? Phase::Continue : Phase::Done, plan_)) != Err::Ok)
				return finish(Result::Unfinished, Why::CardError);
			return finish(Result::Done, Why::None);
		}
		// Undo: back through the steps that were done, newest first.
		while (i_ > 0) {
			const Step &s = plan_.steps[i_ - 1];
			const State st = stateOf(io_, s);
			// Not done - or not done with something now in its way: nothing to put back.
			if (st == State::NotDone || st == State::Blocked) {
				--i_;
				continue;
			}
			if (st != State::Done) return finish(Result::Unfinished, failure_);
			if (s.kind == StepKind::Remove) {   // gone for good, and it was only a leftover: nothing to put back
				--i_;
				continue;
			}
			const Err e = undoStep(io_, s);
			if (e != Err::Ok) return finish(Result::Unfinished, failure_);
			--i_;
			return true;
		}
		if (journal_->write(recordBytes(Phase::Done, plan_)) != Err::Ok) return finish(Result::Unfinished, failure_);
		return finish(Result::Undone, failure_);
	}

	Result run(const Plan &plan) {
		if (start(plan))
			while (next()) {}
		return result_;
	}

	const Result &result() const { return result_; }
	size_t stepIndex() const { return i_; }
	bool undoing() const { return phase_ == Phase::Undo; }

private:
	bool refused(Why why) {
		result_.kind = Result::Refused;
		result_.refusal = refuse(why, plan_.title.empty() ? plan_.name : plan_.title);
		result_.refusal.device = device_;
		done_ = true;
		return false;
	}
	bool beginUndo() {
		// The decision to undo goes into the journal first, so a power cut in
		// the middle of undoing is undone further at boot, not finished.
		if (journal_->write(recordBytes(Phase::Undo, plan_)) != Err::Ok) return finish(Result::Unfinished, failure_);
		phase_ = Phase::Undo;
		return true;
	}
	bool finish(Result::Kind kind, Why why) {
		result_.kind = kind;
		if (why != Why::None) {
			result_.refusal = refuse(why, plan_.title.empty() ? plan_.name : plan_.title);
			result_.refusal.device = device_;
		}
		done_ = true;
		return false;
	}

	Io &io_;
	Notes &notes_;
	Plan plan_;
	Result result_;
	std::string device_;
	std::unique_ptr<Journal> journal_;
	Phase phase_ = Phase::Forward;
	size_t i_ = 0;
	Why failure_ = Why::None;
	bool done_ = true;
};

// ---------------------------------------------------------------------------
// Deleted: room for new things
// ---------------------------------------------------------------------------
// Removes the game that was deleted first, for good. Refused with Nothing when none is left that the menu may remove.
inline Result removeOldest(Io &io, Notes &notes, const Context &ctx, const std::string &device) {
	Result res;
	res.kind = Result::Refused;
	res.refusal.why = Why::Nothing;
	DeletedList list(io, device);
	if (!list.read()) res.refusal.why = Why::CardError;
	for (const DeletedGame &g : list.games()) {
		Planner planner(io, ctx);
		const Outcome o = planner.removeDeleted(device, g.name());
		if (o.refusal) {
			if (cardTrouble(o.refusal.why) && o.refusal.why != Why::NeedsCheck) {
				res.refusal = o.refusal;
				return res;
			}
			continue;   // changed by a computer, or its data is in doubt: not the menu's to remove
		}
		Runner run(io, notes);
		return run.run(o.plan);
	}
	return res;
}

// Runs `write`, which writes `bytes` and leaves nothing behind when it returns Full: then the oldest in Deleted goes and it is run
// again. `gone` says what went. Nothing goes when all of them together would not be enough, and nothing more than was asked for.
// The card is not asked how much is free: the number it keeps can be wrong, the true one is a walk through its whole table.
template <class Write>
Err withRoom(Io &io, Notes &notes, const Context &ctx, const std::string &device, uint64_t bytes, Write write, std::vector<std::string> &gone) {
	Err e = write();
	if (e != Err::Full) return e;
	const uint64_t need = bytes + 65536;   // the last cluster, one for the folder
	uint64_t could = 0;
	DeletedList list(io, device);
	if (!list.read()) return e;
	for (const DeletedGame &g : list.games()) {
		Planner planner(io, ctx);
		if (!planner.removeDeleted(device, g.name()).refusal) could += g.size;
	}
	if (could < need) return e;
	for (uint64_t freed = 0; e == Err::Full && freed < need;) {
		const Result res = removeOldest(io, notes, ctx, device);
		if (res.kind != Result::Done) return e;
		gone.push_back(res.plan.name);
		freed += res.plan.steps[0].size;
		e = write();
	}
	return e;
}

// Planner::putAway() and its run; when there is no room for it the oldest in Deleted goes.
inline Result putAway(Io &io, Notes &notes, const Context &ctx, const std::string &folder, const std::string &game, const std::string &title,
                      std::vector<std::string> &gone) {
	for (bool again = true;; again = false) {
		Planner planner(io, ctx);
		Result res;
		res.kind = Result::Refused;
		const Outcome o = planner.putAway(folder, game, title);
		res.refusal = o.refusal;
		if (!o.refusal) {
			Runner run(io, notes);
			res = run.run(o.plan);
		}
		if (!again || res.kind == Result::Done || res.kind == Result::Unfinished || res.refusal.why != Why::CardFull) return res;
		const Result old = removeOldest(io, notes, ctx, deviceOf(folder));
		if (old.kind != Result::Done) return res;
		gone.push_back(old.plan.name);
	}
}

// ---------------------------------------------------------------------------
// Boot: finish or undo what a power cut interrupted
// ---------------------------------------------------------------------------
struct Recovery {
	enum Kind {
		Nothing,     // no operation was open
		Finished,    // it was finished (the owner sees what he asked for)
		Undone,      // it was undone (everything is where it was)
		Unfinished,  // the card could not be read or written: tried again next boot
		Anomaly,     // a power cut inside one card call left something only a computer can fix
		Stopped,     // a "Move everything out" could not go on (refusal says why); the rest stayed in
	} kind = Nothing;
	Plan plan;
	Refusal refusal;
	Err settleError = Err::Ok;   // a note file could not be put right (Damaged: a disk check is needed)
	State anomaly = State::NotDone;
	std::string where;   // the path the anomaly is about
};

// What the owner is told after a boot that had to recover, if anything.
inline std::string say(const Recovery &r, const std::string &whereTitle = {}) {
	const std::string q = "\"";
	const std::string name = r.plan.title.empty() ? r.plan.name : r.plan.title;
	const std::string whereName = whereTitle.empty() ? nameOf(r.where) : whereTitle;
	switch (r.kind) {
	case Recovery::Nothing:
	case Recovery::Finished: return std::string();
	case Recovery::Undone:
		if (r.plan.op == Op::MoveAllOut) return NAV_FILE_WORD(FO_WORD_56, "Your DSi turned off while moving games. They're back in ") + q + name + q + NAV_FILE_WORD(FO_WORD_57, ".");
		return NAV_FILE_WORD(FO_WORD_58, "Your DSi turned off while moving ") + q + name + q + NAV_FILE_WORD(FO_WORD_59, ". It's back where it was.");
	case Recovery::Unfinished:
		if (r.settleError == Err::Damaged) return NAV_FILE_WORD(FO_WORD_60, "There's a problem with your SD card. Check it on a computer.");
		return NAV_FILE_WORD(FO_WORD_61, "Couldn't finish your last change. Porchlight will try again next time.");
	case Recovery::Stopped: return NAV_FILE_WORD(FO_WORD_62, "Some files couldn't be moved out of ") + q + r.plan.name + q + ". " + say(r.refusal);
	case Recovery::Anomaly:
		if (r.anomaly == State::Lost)
			return q + whereName + q + NAV_FILE_WORD(FO_WORD_63, " went missing when your DSi turned off. Checking the SD card on a computer may bring it back.");
		if (r.anomaly == State::CrossLinked) return q + whereName + q + NAV_FILE_WORD(FO_WORD_64, " is showing up twice. If you delete one, you'll lose both. Back it up on a computer, then check your SD card.");
		return q + whereName + q + NAV_FILE_WORD(FO_WORD_66, " was changed, so it wasn't moved.");
	}
	return std::string();
}

// The rest of a Move everything out, each part planned again from the card.
// Every plan checks everything still in the folder, so something in the way
// (it appeared while the power was off) stops the very first part planned
// here: the batch closes, the rest stays in the folder, and the owner is told
// why. Trouble with the card itself leaves the batch open for the next boot.
template <class PlanNext>
Recovery continueBatch(Io &io, Notes &notes, Journal &journal, const Plan &done, PlanNext planNext, Recovery &out) {
	out.kind = Recovery::Finished;
	for (Plan next = done; next.more;) {
		const Outcome o = planNext(next);
		if (o.refusal && cardTrouble(o.refusal.why)) {
			out.kind = Recovery::Unfinished;
			out.refusal = o.refusal;
			return out;
		}
		if (o.refusal) {
			// The parts run since wrote their own records: number after them.
			JournalRecord rec;
			bool any = false;
			if (!journal.newest(rec, any) || journal.write(recordBytes(Phase::Done, next)) != Err::Ok) {
				out.kind = Recovery::Unfinished;
				return out;
			}
			out.kind = Recovery::Stopped;
			out.refusal = o.refusal;
			return out;
		}
		Runner run(io, notes);
		const Result res = run.run(o.plan);
		if (res.kind != Result::Done) {
			out.kind = res.kind == Result::Undone ? Recovery::Undone : Recovery::Unfinished;
			return out;
		}
		next = o.plan;
	}
	return out;
}

// Run once at boot, for each card, before anything else writes to it: a file
// written first could take the clusters a cut-off removal had already freed
// (SAFETY.md). `planNext` continues a "Move everything out" that was cut off
// between two of its parts.
template <class PlanNext>
Recovery recover(Io &io, Notes &notes, const std::string &device, PlanNext planNext) {
	Recovery out;
	// First of all, before any step or note can make a new file or folder: a
	// removal cut off inside its flush must be finished before anything can
	// take the clusters it had already freed. The note files are settled on
	// every boot - navLibrary's own save uses the same .tmp/.bak names.
	out.settleError = notes.settle();
	const bool settled = out.settleError == Err::Ok;
	Journal journal(io, device);
	JournalRecord rec;
	bool any = false;
	bool read = journal.newest(rec, any);
	if (!any) read = journal.settle() == Err::Ok && journal.newest(rec, any);
	if (!read) {
		out.kind = Recovery::Unfinished;
		return out;
	}
	if (!any || rec.payload.empty()) return out;
	ByteReader r(rec.payload, 1);
	const Phase phase = (Phase)(uint8_t)rec.payload[0];
	if (phase == Phase::Done) return out;
	if ((phase != Phase::Forward && phase != Phase::Undo && phase != Phase::Continue) || !readPlan(r, out.plan)) {
		// A record that passed its CRC but cannot be read was written by some
		// other version: leave the card alone and say nothing was done.
		out.kind = Recovery::Unfinished;
		return out;
	}
	const Plan &plan = out.plan;
	DeletedList list(io, device);
	if (!settled || !list.read() || list.settle() != Err::Ok) {
		out.kind = Recovery::Unfinished;
		return out;
	}
	if (phase == Phase::Continue) return continueBatch(io, notes, journal, plan, planNext, out);
	std::vector<State> states;
	for (const Step &s : plan.steps) {
		const State st = stateOf(io, s);
		if (st == State::Unreadable) {
			out.kind = Recovery::Unfinished;
			return out;
		}
		if (st == State::Lost || st == State::CrossLinked || st == State::Replaced) {
			// Never "fixed" by a removal or a rename over it: report, and close
			// the journal so the rest of the card works.
			if (st == State::CrossLinked && !notesSettled(notes.twoNames(s.a, s.id))) {
				out.kind = Recovery::Unfinished;
				return out;
			}
			out.kind = Recovery::Anomaly;
			out.anomaly = st;
			out.where = st == State::Lost ? s.b : s.a;
			journal.write(recordBytes(Phase::Done, plan));
			return out;
		}
		states.push_back(st);
	}
	bool forward = phase == Phase::Forward;
	if (forward)
		for (const State st : states)
			if (st == State::Blocked) forward = false;
	if (forward) {
		for (size_t i = 0; i < plan.steps.size(); ++i) {
			const Step &s = plan.steps[i];
			if (s.kind == StepKind::MakeDir && stateOf(io, s) == State::Done) {
				const Err e = remakeUnused(io, plan, i);
				if (e != Err::Ok) {
					out.kind = Recovery::Unfinished;
					return out;
				}
			}
			const State st = stateOf(io, s);
			if (st == State::Done) continue;
			if (st != State::NotDone || doStep(io, s) != Err::Ok) {
				forward = false;
				break;
			}
		}
	}
	if (!forward) {
		if (journal.write(recordBytes(Phase::Undo, plan)) != Err::Ok) {
			out.kind = Recovery::Unfinished;
			return out;
		}
		for (size_t i = plan.steps.size(); i-- > 0;) {
			const Step &s = plan.steps[i];
			const State st = stateOf(io, s);
			// Not done - or not done with something now in its way: nothing to put back.
			if (st == State::NotDone || st == State::Blocked) continue;
			if (st == State::Done && s.kind == StepKind::Remove) continue;   // as in Runner::next
			// Ours are out of it again; what is still in it somebody put there meanwhile, and keeps the folder.
			std::vector<DirEntry> theirs;
			if (st == State::Done && s.kind == StepKind::MakeDir && io.list(s.a, theirs) && !theirs.empty()) continue;
			if (st != State::Done || undoStep(io, s) != Err::Ok) {
				out.kind = Recovery::Unfinished;
				return out;
			}
		}
		if (journal.write(recordBytes(Phase::Done, plan)) != Err::Ok) {
			out.kind = Recovery::Unfinished;
			return out;
		}
		out.kind = Recovery::Undone;
		return out;
	}
	if (!notesSettled(notes.apply(plan.notes))) {
		out.kind = Recovery::Unfinished;
		return out;
	}
	// A part of a batch that more parts follow is closed as Continue, so a cut
	// while the rest goes on is picked up again at the next boot.
	if (journal.write(recordBytes(plan.more ? Phase::Continue : Phase::Done, plan)) != Err::Ok) {
		out.kind = Recovery::Unfinished;
		return out;
	}
	out.kind = Recovery::Finished;
	if (plan.more) return continueBatch(io, notes, journal, plan, planNext, out);
	return out;
}

// Hide or show a game (the FAT hidden attribute, as the menu has always done
// it: fileBrowse.cpp FAT_setAttr). One directory entry changes in place, so
// there is nothing to journal. Recent follows by itself (recentShows()).
inline Refusal setHiddenChecked(Io &io, const std::string &path, bool hidden) {
	Info i;
	Refusal r;
	r.device = deviceOf(path);
	if (!io.info(path, i)) {
		r.why = Why::CardError;
		return r;
	}
	if (!i.exists) {
		r.why = Why::Gone;
		r.name = nameOf(path);
		return r;
	}
	if (i.hidden == hidden) return r;
	const Err e = io.setHidden(path, hidden);
	if (e != Err::Ok) r.why = whyOf(e);
	return r;
}

// The same for a menu that knows what is playing (Context::busy, the same
// canonical paths the planner refuses move, delete and rename with): a
// paused game, one of its saves, or any folder containing one of them keeps
// its hidden attribute too - hiding the folder would hide the game with it.
// The refusal is found before anything is written, with the planner's own
// rule (busy_: the exact path or a folder containing it) and its order:
// Gone and CardError first, the nothing-to-do case ahead of Busy as the
// planner's Nothing is. With an empty busy list this answers exactly as the
// call above, which stays for callers that have no pause context.
// tools/host-tests/nav_file_ops_busy_hide_test.cpp proves it, the planner
// agreement included.
inline Refusal setHiddenChecked(Io &io, const Context &ctx, const std::string &path, bool hidden) {
	Info i;
	Refusal r;
	r.device = deviceOf(path);
	if (!io.info(path, i)) {
		r.why = Why::CardError;
		return r;
	}
	if (!i.exists) {
		r.why = Why::Gone;
		r.name = nameOf(path);
		return r;
	}
	if (i.hidden == hidden) return r;   // nothing to do, as in the planner's Nothing
	for (const std::string &b : ctx.busy)
		if (samePath(b, path) || within(b, path)) {
			r.why = Why::Busy;
			r.name = nameOf(b);
			if (r.name.empty()) r.name = placeName(b);   // a busy device root is named as the owner names it
			if (!samePath(b, path)) r.other = nameOf(b);
			return r;
		}
	const Err e = io.setHidden(path, hidden);
	if (e != Err::Ok) r.why = whyOf(e);
	return r;
}

// "Move everything out", all parts, one after another (plan, run, plan the
// next from the card). The menu can do the same one part at a time.
inline Result moveAllOutAll(Io &io, Notes &notes, const Context &ctx, const std::string &parent, const std::string &name,
                            const std::vector<std::string> &insideOrder = {}) {
	Result last;
	for (int part = 0; part < 10000; ++part) {
		Planner planner(io, ctx);
		const Outcome o = planner.moveAllOut(parent, name, insideOrder);
		if (o.refusal) {
			// The first plan checks everything in the folder, so a later part can
			// only be refused by the card itself: the batch stays open (its last
			// record is Continue) and the next boot goes on with it.
			last.kind = part > 0 ? Result::Unfinished : Result::Refused;
			last.refusal = o.refusal;
			return last;
		}
		Runner runner(io, notes);
		last = runner.run(o.plan);
		if (last.kind != Result::Done || !o.plan.more) return last;
	}
	return last;
}

inline Recovery recover(Io &io, Notes &notes, const std::string &device) {
	return recover(io, notes, device, [](const Plan &) {
		Outcome o;
		o.refusal = refuse(Why::Nothing);
		return o;
	});
}

} // namespace NavFileOps
