#include "navGames.h"
#ifndef HOME_GUEST
#include "navGroups.h"
#include "navViewIndex.h"
#include <unordered_map>
#endif
#include "navCatalogue.h"
#include "navDirWalk.h"
#include "navFirstFolder.h"
#include "navLibrary.h"
#include "navListing.h"
#include "navTrace.h"
#include "navUndo.h"
#include "common/firmFile.h"
#include "common/homeGuestFixed.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "myDSiMode.h"
#include "homeSwitch.h"
#include <new>
#include <cstdio>
#include <malloc.h>
#include <memory>
#include <nds.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef HOME_GUEST
extern "C" char *fake_heap_end;
#endif

namespace NavGames {
namespace {
constexpr int StepUs = 3000, FirstStepUs = 8000;   // the first: no row is kept yet, and what stands there will be another list
constexpr size_t Piece = 8192;       // written in one step
Kept kept;
int mode = 0;
bool known = false, isNew = false, due = true, hiddenToo = false;
std::string inMemory;                // the file's bytes where the card would not take them
int letterIs = -1;                   // only the row's own folder has letters
std::vector<std::string> since;      // written on the card and not yet in the row, without the device
size_t walked = 0;                   // how many of these the walk that has ended has seen

// A folder's path as the working directory has it may end with a slash, and be spelled as somebody typed it.
bool same(const std::string &a, const std::string &b) {
	const auto length = [](const std::string &s) { return s.size() > 1 && s.back() == '/' ? s.size() - 1 : s.size(); };
	return length(a) == length(b) && !strncasecmp(a.c_str(), b.c_str(), length(a));
}
bool inside(const std::string &folder, const std::string &of) {   // somewhere below it; not itself
	const size_t n = !of.empty() && of.back() == '/' ? of.size() - 1 : of.size();
	return n && folder.size() > n + 1 && folder[n] == '/' && !strncasecmp(folder.c_str(), of.c_str(), n);
}
const std::string &now() { return ms().romfolder[ms().secondaryDevice]; }
std::string file(const char *end = "") { static const char *const files[] = {"games.bin", "genres.bin", "letters.bin", "allgames.bin"};
 return device() + "/_nds/TWiLightMenu/cache/" + files[mode] + end; }

bool letterOfFile(int which, std::vector<Loose> &to);

#ifndef HOME_GUEST   // Home shows the kept row; the menu finds it, and only the menu writes
const std::vector<std::string_view> *listed = nullptr;
u32 memoryLeft() {   // the allocator's free blocks and what lies above its top. A DS has little, and one that runs out ends white
	const auto top = reinterpret_cast<uintptr_t>(sbrk(0)), end = reinterpret_cast<uintptr_t>(fake_heap_end);
	return mallinfo().fordblks + (end > top ? end - top : 0);
}
struct Sd : Card {
 ViewIndex view;
 struct Prior { u32 size, time; unsigned genre; };
 std::unordered_map<std::string, Prior> prior;
 size_t previous = 0;
 bool remember() {
    if (previous >= kept.pieces.size() || memoryLeft() < 1024 * 1024) return false;
    std::vector<Loose> some;
    const size_t i = previous++;
    if (letterOfFile(i, some)) for (auto &game : some)
        prior.emplace(std::move(game.path), Prior{game.size, game.time, unsigned(kept.row.letters[i].from - 'a')});
    return true;
 }
 NavGroups::Table table;                       // while a refresh asks for genres; 32 KB
 std::vector<char16_t> titles;
 bool asked = false;
 void takeTable() {
    asked = true;
    if (memoryLeft() < 1024 * 1024) return;
    if (FILE *f = fopen((device() + "/_nds/TWiLightMenu/gameinfo/groups.bin").c_str(), "rb")) {
        std::string bytes;
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        if (size > 0 && size <= 24 + 5 * 3 * (long)NavGroups::MostKeys) {
            bytes.resize(size);
            fseek(f, 0, SEEK_SET);
            if (fread(bytes.data(), 1, size, f) == (size_t)size) table.take(std::move(bytes));
        }
        fclose(f);
    }
    titles.resize(NavGroups::Titles * NavGroups::TitleBytes / 2);
 }
 unsigned classify(const Loose &item, bool ds) {
    const std::string path = device() + item.path, name = item.path.substr(item.path.rfind('/') + 1);
    const int manual = navLibraryGenre(path);
    if (manual >= 0) return manual;
    if (!table.sum()) return NavGroups::Other;
    if (!ds) return NavGroups::of(table, "", nullptr, name);
    if (manual == -2) {
        const auto old = prior.find(item.path);
        if (old != prior.end() && old->second.size == item.size && old->second.time == item.time)
            return old->second.genre;
    }
    char id[5] = {};
    bool told = false;                         // the titles of the game's banner
    if (FILE *f = fopen(path.c_str(), "rb")) {
        unsigned char header[0x70];
        if (fread(header, 1, sizeof header, f) == sizeof header) {
            memcpy(id, header + 12, 4);
            const u32 banner = header[0x68] | header[0x69] << 8 | header[0x6A] << 16 | (u32)header[0x6B] << 24;
            told = banner && banner <= item.size && item.size - banner >= NavGroups::BannerTitles + NavGroups::Titles * NavGroups::TitleBytes && !titles.empty() && table.code(id) < 0 && fseek(f, banner + NavGroups::BannerTitles, SEEK_SET) == 0
                && fread(titles.data(), 2, titles.size(), f) == titles.size();
        }
        fclose(f);
    }
    return NavGroups::of(table, id, told ? titles.data() : nullptr, name);
 }
 void found(const std::string &in, const Item &item, Is kind) override {
  if (mode) view.add(in, item, kind == Is::Ds, memoryLeft());
 }
	DIR *dir = nullptr;
	std::unique_ptr<NavDirWalk> walk;
	std::string folder;
	bool open(const std::string &of) override {
		folder = device() + of;
		if (!(dir = opendir(folder.c_str()))) return false;
		if (folder.back() != '/') folder += '/';
		walk.reset(new NavDirWalk(dir, false, folder));
		return true;
	}
	Got next(Item &to) override {
		for (;;) {
			errno = 0;
			NavDirWalk::Extra said;
			const dirent *const e = walk->next(said);
			if (!e) return errno ? Got::Refused : Got::End;
			if (e->d_name[0] == '.') continue;   // "." and "..", a Mac's own
			to.name = e->d_name; to.folder = e->d_type == DT_DIR; to.size = said.size; to.time = said.time;
			to.hidden = NavListing::hiddenFromRow(e->d_name, ms().showHidden || said.known ? said.attrs : FAT_getAttr((folder + e->d_name).c_str()), ms().showHidden);
			return Got::Item;
		}
	}
	void close() override { walk.reset(); if (dir) closedir(dir); dir = nullptr; }
	Is game(const std::string &in, const std::string &name) override {
		if (!NavListing::nameEndsWith(name, *listed) || NavListing::startsTheCard((device() + in).c_str(), name.c_str(), false, false)) return Is::None;
		if (NavListing::nameEndsWith(name, {".nds", ".dsi", ".ids", ".srl", ".app"})) return Is::Ds;
		if (!NavListing::isMegaDriveName(name.c_str())) return NavFirstFolder::game(name.c_str()) ? Is::Other : Is::None;
		const char *const system = systemOf(in.substr(in.rfind('/') + 1).c_str());   // a read-me anywhere else
		return system && !strcmp(system, "Mega Drive") ? Is::Other : Is::None;
	}
	bool before(const std::string &in, std::vector<Loose> &to) override {
		if (!known) return false;
		std::vector<Loose> some = kept.row.loose;
		for (size_t i = 0;; ++i) {
			for (Loose &l : some) if (same(l.path.substr(0, std::max<size_t>(1, l.path.rfind('/'))), in)) to.push_back(std::move(l));
			if (i == kept.row.letters.size()) return true;
			if (!letterOfFile(i, some)) return false;
		}
	}
};

// FAT permits removing empty directories. Only remove a regular cache
// file. Keep name checks and removals on separate steps of a refresh.
enum class CacheName { Absent, File, Leave };
CacheName cacheName(const std::string &path) {
	struct stat st;
	errno = 0;
	if (stat(path.c_str(), &st) != 0) return errno == ENOENT ? CacheName::Absent : CacheName::Leave;
	return S_ISREG(st.st_mode) ? CacheName::File : CacheName::Leave;
}

// Behind a start, and after a change: walk, names, letters, the file; a step at a time.
struct Search {
	enum Stage : u8 { Rests, Walks, Reads, Packs, Writes } stage = Rests;
	Sd card;
	Walk walk;
	Names names;
	Row row;
	Writer writer;
	size_t written = 0;
	u8 part = 0, worstIn = 0;   // of the writing; the longest step's stage and part
	bool good = false;
	FILE *out = nullptr;
	u32 cardUs = 0, began = 0, worst = 0;
	int folders = 0;
	void stop() {
		walk.stop(card); names.stop(card);
		if (out) { fclose(out); remove(file(".tmp").c_str()); out = nullptr; }
		card.view = ViewIndex(); card.prior.clear(); card.previous = 0; card.table.clear(); std::vector<char16_t>().swap(card.titles); card.asked = false; stage = Rests; walked = 0; walk.places = {}; anew(names); anew(row); anew(writer);
	}
	// In its own place: a new one made beside it and moved over took 1 KB of the main stack, and heard() comes from deep below.
	template <class T> static void anew(T &old) { old.~T(); new (&old) T(); }
	void note(const char *what) {
		if (!navTrace()) return;
		char line[200];
		snprintf(line, sizeof line, "games: %s names=%d folders=%d row=%d loose=%d letters=%d refused=%d cut=%d card=%luus longest=%luus in %d.%d after=%lums", what, walk.names, folders,
		         (int)row.folders.size(), (int)row.loose.size(), (int)row.letters.size(), !walk.unread.empty() || names.refused, walk.cut, (unsigned long)cardUs, (unsigned long)worst, worstIn >> 4, worstIn & 15, (unsigned long)(navTicksToUs(navTicks() - began) / 1000));
		navLogNote(line);
	}
	void seen() { since.erase(since.begin(), since.begin() + walked); walked = 0; }
	void take() {   // what was found is the row from now on
		Kept now;
		if (!read(writer.file(), writer.file().size(), now)) { note("not to be read back"); return stop(); }
		const std::string stood = letterIs >= 0 ? pathOf(letterIs) : std::string();
		letterIs = -1;
		kept = std::move(now); known = isNew = true; seen();
		if (!stood.empty()) goKey(stood);
		stop();
	}
	// The walk is through: which row it is. A row that would lack games is none: with everything shown as ever, nobody misses one.
	void found() {
		folders = walk.places.size();
		if (walk.cut && walk.most < MostFolders && walk.names < MostNames) { note("too little memory for the folders"); return stop(); }   // of this moment: what is kept stands
		if (walk.cut) {
			note("more than can be looked into");
			if (!sys().cardsAreReadOnly() && cacheName(file()) == CacheName::File) remove(file().c_str());
			isNew = known; known = false; kept = Kept(); letterIs = -1; since.clear();
			return stop();
		}
		if (!walk.unread.empty() && known && !asBefore(walk, card, kept.row)) { note("kept as it was"); return stop(); }
		if (mode) {
   if (!walk.unread.empty() || card.view.refused) { note("group index incomplete"); return stop(); }
   row.base = rowOf(walk).base;
   walk.places = {};
   stage = Reads;
   return;
  }
  row = rowOf(walk);
		walk.places = {};
		if (memoryLeft() < 256 * 1024 + row.expected * 400u) { note("too little memory"); return stop(); }
		stage = Reads;
	}
	void finish() {
		if (names.lost && known) { note("kept as it was"); return stop(); }
		writer.begin(row, mode == 1 ? card.table.sum() : 0);
		stage = Packs;
	}
	void packed() {
		In in{writer.file().data() + 8, 8}; const u32 size = in.u32(), is = in.u32();
		walked = since.size();
		if (known && size == kept.size && is == kept.is) { seen(); note("the same"); return stop(); }
		note("found");
		written = 0; part = 0; good = walk.unread.empty() && !names.refused && !sys().cardsAreReadOnly();   // a card that does not read well is not written to
		stage = Writes;
	}
	// One thing a step: every one of them goes through the whole folder of the cache, which on a card in use holds hundreds of files.
	void writes() {
		if (good) switch (part) {
		case 0: mkdir((device() + "/_nds/TWiLightMenu/cache").c_str(), 0777); ++part; return;
		case 1: case 7: {
			const CacheName name = cacheName(file(part == 1 ? ".tmp" : ""));
			good = name != CacheName::Leave;
			part += name == CacheName::Absent ? 2 : 1;
			return;
		}
		case 2: good = remove(file(".tmp").c_str()) == 0; ++part; return;
		case 3: good = (out = fopen(file(".tmp").c_str(), "wb")); if (good) ++part; return;
		case 4: {
			const std::string &bytes = writer.file();
			const size_t n = std::min(Piece, bytes.size() - written);
			good = fwrite(bytes.data() + written, 1, n, out) == n;
			if ((written += n) == bytes.size()) ++part;
			return;
		}
		case 5: firmFile(out, file(".tmp").c_str()); ++part; return;   // before its size is on the card (common/firmFile.h)
		case 6: good = fflush(out) == 0 && fsync(fileno(out)) == 0; good = fclose(out) == 0 && good; out = nullptr; ++part; return;
		case 8: good = remove(file().c_str()) == 0; ++part; return;
		case 9: good = rename(file(".tmp").c_str(), file().c_str()) == 0; ++part; if (!good) return;
		}
		if (!good) { if (out) fclose(out); out = nullptr; if (part > 3) remove(file(".tmp").c_str()); }
		inMemory = good ? std::string() : writer.file();
		take();
	}
	void step() {
		const u32 started = navTicks(); const u8 in = stage << 4 | (stage == Writes ? part : 0);
		do {
			switch (stage) {
			case Rests: due = false; hiddenToo = ms().showHidden; began = started; cardUs = worst = 0; names = Names(); row = Row();
				walk.most = std::min<u32>(MostFolders, 200 + memoryLeft() / 200); walk.begin(card); stage = Walks; break;
			case Walks: if (!walk.step(card)) found(); break;
			case Reads:
    if (mode) {
     if (mode == 1) {
        // Load before consulting the old row. A changed table can put a
        // previously unknown game in a group even when the file is identical.
        if (!card.asked) { card.takeTable(); break; }
        if (known && kept.matches(card.table.sum()) && card.remember()) break;
     }
     if (!card.view.step(mode, row, [this](const Loose &file, bool ds) {
        return card.classify(file, ds);
     })) finish();
    } else if (!names.step(card, row)) finish();
    break;
			case Packs: if (!writer.step(row)) packed(); break;
			case Writes: writes(); break;
			}
		} while (stage != Rests && stage != Writes && navTicksToUs(navTicks() - started) < u32(known ? StepUs : FirstStepUs));
		const u32 us = navTicksToUs(navTicks() - started);
		cardUs += us; if (us > worst) { worst = us; worstIn = in; }
	}
} search;
#endif
} // namespace

std::string device() { return sys().isRunFromSD() ? "sd:" : "fat:"; }
int grouping() { return on() ? mode : 0; }
bool wanted() {
	return navLibraryEnabled() && navLibraryBrowseGames() && !ms().kioskMode
	    && ms().romfolder[ms().secondaryDevice].compare(0, device().size(), device()) == 0;
}
bool on() { return known && wanted() && !homeSwitchLaunchPending(); }   // a Switch looks for its game in the folder itself
bool none() { return on() && kept.row.empty(); }
std::string home() { return device() + kept.row.base; }
At at() {
	if (on() && mode) return letterIs >= 0 && mode != 3 ? At::Letter : At::Row;
 if (!on() || (kept.row.empty() ? NavUndo::at(now()) : !same(now(), home()))) return At::Folder;
	return letterIs >= 0 ? At::Letter : At::Row;
}
int letter() { return at() == At::Letter ? letterIs : -1; }
int letterMark() { return letterIs; }
void goLetter(int which) { letterIs = which < (int)kept.row.letters.size() ? which : -1; }
constexpr const char *Top = "games:/";
std::string pathOf(int which) { return Top + lettersName(kept.row.letters[which]); }
std::string key() { return at() == At::Letter ? pathOf(letterIs) : grouped() ? std::string("games:/view") + char(48+mode) : now(); }
int letterByPath(const std::string &path) {
	if (path.compare(0, strlen(Top), Top) != 0) return -1;
	for (size_t i = 0; i < kept.row.letters.size(); ++i) if (path == pathOf(i)) return i;
	return -1;
}
bool goKey(const std::string &of) { const int which = letterByPath(of); if (which >= 0) letterIs = which; return which >= 0; }
std::string mark() { return at() == At::Letter ? std::string(1, kept.row.letters[letterIs].from) : ".."; }
void goMark(const std::string &mark) {
	letterIs = -1;
	if (mark.size() == 1) for (size_t i = 0; i < kept.row.letters.size(); ++i) if (const Letters &l = kept.row.letters[i]; mark[0] >= l.from && mark[0] <= l.to) letterIs = i;
}
void goGame(const std::string &path) {
	letterIs = -1;
	if (mode) {
  if (mode == 3) return;
  const std::string file = Names::file(path);
  if (mode == 2) { goMark(std::string(1, viewLetter(file))); return; }
  const auto real = path.substr(path.find('/') == path.npos ? 0 : path.find('/'));
  std::vector<Loose> some;
  for (size_t i = 0; i < kept.pieces.size(); ++i)
   if (letterOfFile(i, some)) for (const auto &l : some)
    if (same(l.path, real)) { letterIs = i; return; }
  return;
 }
 const std::string in = path.substr(0, path.rfind('/') + 1);
	bool loose = false;
	for (const std::string &o : kept.row.opened) loose |= same(in, device() + o);
	if (!loose) return;
	const char is = letterOf(Names::file(path));
	for (size_t i = 0; i < kept.row.letters.size(); ++i) if (const Letters &l = kept.row.letters[i]; is >= l.from && is <= l.to) letterIs = i;
}
bool settle() {
	struct stat st;
	if (mode || !on() || none() || same(now(), home()) || (!folderInRow(now()).empty() && stat(now().c_str(), &st) == 0) || chdir(home().c_str()) != 0) return false;
	ms().romfolder[ms().secondaryDevice] = home(); letterIs = -1;
	return true;
}
const Row &row() { return kept.row; }
#ifndef HOME_GUEST
// What the card has of a path that was written to since. False: nothing, or no game.
static bool lies(const std::string &path, Loose &to) {
	struct stat st;
	const size_t cut = path.rfind('/');
	if (stat((device() + path).c_str(), &st) != 0 || S_ISDIR(st.st_mode) || (listed && search.card.game(path.substr(0, cut), path.substr(cut + 1)) == Card::Is::None)) return false;
	to = {path, (u32)st.st_size, (u32)st.st_mtime};
	return true;
}
bool gone(const std::string &path) {
	struct stat st;
	return std::any_of(since.begin(), since.end(), [&](const std::string &s) { return same(s, path); }) && stat((device() + path).c_str(), &st) != 0;
}
#else
bool gone(const std::string &) { return false; }
#endif
// One record suffices for a folder face, including a group of thousands, and three for the games that stand in it.
std::vector<std::string> firstGames(int which, int most) {
    if (which < 0 || which >= (int)kept.pieces.size()) return {};
    const auto p = kept.pieces[which];
    const size_t n = std::min<size_t>(p.bytes, most * (10 + 256));
    std::string bytes(n, 0);
    if (!inMemory.empty()) bytes = inMemory.substr(p.place, n);
    else {
        FILE *f = fopen(file().c_str(), "rb");
        const bool ok = f && !fseek(f, p.place, SEEK_SET) && n && fread(&bytes[0], 1, n, f) == n;
        if (f) fclose(f);
        if (!ok) return {};
    }
    In in{bytes.data(), bytes.size()};
    std::vector<Loose> to;
    while ((int)to.size() < most && getLoose(in, kept.row.opened, to)) {}
#ifndef HOME_GUEST
    if (!since.empty() && (!mode || std::any_of(to.begin(), to.end(), [](const Loose &l) { return gone(l.path); })) && !letterGames(which, to)) return {};
#endif
    std::vector<std::string> paths;
    for (const Loose &l : to) if ((int)paths.size() < most) paths.push_back(device() + l.path);
    return paths;
}
std::string firstGame(int which) { const auto first = firstGames(which, 1); return first.empty() ? std::string() : first.front(); }
bool letterGames(int which, std::vector<Loose> &to) {
	if (!letterOfFile(which, to)) return false;
#ifndef HOME_GUEST
	if (!mode) for (const std::string &path : since) { Loose now; const bool is = lies(path, now); mend(to, kept.row, which, path, is ? &now : nullptr); }
    else if (!since.empty()) dropGone(to, gone);
#endif
	return true;
}
namespace {
bool letterOfFile(int which, std::vector<Loose> &to) {
	to.clear();
	if (which < 0 || which >= (int)kept.pieces.size()) return false;
	const Kept::Piece p = kept.pieces[which];
	if (!inMemory.empty()) return readLetter(kept, which, inMemory.substr(p.place, p.bytes), to);
	std::string piece(p.bytes, 0);
	FILE *const f = fopen(file().c_str(), "rb");
	const bool good = f && fseek(f, p.place, SEEK_SET) == 0 && fread(&piece[0], 1, p.bytes, f) == p.bytes;
	if (f) fclose(f);
	if (good && readLetter(kept, which, piece, to)) return true;
	due = true; kept.size = 0;   // the file is not the one that was read: found again, and written though the row is the same
	return false;
}
}

std::string label(const std::string &path) {
	const std::string name = path.substr(path.rfind('/') + 1);
	for (const Entry &e : kept.row.folders) if (e.system && same(path, device() + e.path)) return systemOf(name.c_str());
	return name;
}
std::string shownInRow(const std::string &name) {
	if (at() == At::Row) for (const Entry &e : kept.row.folders) if (e.system && Names::file(e.path) == name) return systemOf(name.c_str());
	return name;   // "Deleted" too: a folder of that name stands on the card
}
std::string folderInRow(const std::string &folder) {
	if (NavUndo::at(folder)) return NavFileOps::deletedFolder(device());
	for (const Entry &e : kept.row.folders) if (const std::string p = device() + e.path; same(folder, p) || !strncasecmp(folder.c_str(), (p + "/").c_str(), p.size() + 1)) return p;
	return {};
}
static std::string outside;   // a listing that is not of the row ("Game systems") and that a folder was entered from: B leads back to it from there
void entered(const std::string &listing) {
	if (on() && at() == At::Folder && folderInRow(listing).empty() && !inside(listing, outside)) outside = listing;
}
bool folderEndsInRow(const std::string &folder) {
	const std::string in = folderInRow(folder);
	return in.empty() ? same(folder, home()) || !inside(folder, outside) : same(in, folder);
}
Under under() {
	const At is = at();
	if (is == At::Letter) return {lettersName(kept.row.letters[letterIs]), kept.row.letters[letterIs].count};
	if (is == At::Folder && on())
		for (const Entry &e : kept.row.folders) if (e.system && same(now(), device() + e.path)) return {label(device() + e.path), e.games};
	return {};
}

static void readRow() {
#ifndef HOME_GUEST
 search.stop();
#endif
 inMemory.clear();
 isNew = false;
 mode = navLibraryGrouping();
 const u32 started = navTicks();
	known = false; kept = Kept(); letterIs = -1; due = true; since.clear(); walked = 0;
	if (!navLibraryBrowseGames()) return;
	FILE *const f = fopen(file().c_str(), "rb");
	if (!f) return;
	struct stat st;
	std::string head(4096, 0);
	head.resize(fread(&head[0], 1, head.size(), f));
	const u32 size = fstat(fileno(f), &st) == 0 ? st.st_size : 0;
	if (const u32 first = wants(head, size); first > head.size()) {
		const size_t had = head.size(); head.resize(first);
		head.resize(had + fread(&head[had], 1, first - had, f));
	}
	known = read(head, size, kept);
	fclose(f);
	if (navTrace()) { char line[120]; snprintf(line, sizeof line, "games: kept row known=%d folders=%d letters=%d bytes=%lu time=%luus", known, (int)kept.row.folders.size(), (int)kept.row.letters.size(), (unsigned long)kept.size, (unsigned long)navTicksToUs(navTicks() - started)); navLogNote(line); }
}
#ifndef HOME_GUEST
namespace {
// The picker covers the row, but its old paths still belong to the
// renderer until B. Swap only on the main thread, for a single card step.
struct Pending {
    int choice = -1;
    bool ready = false, changed = false, again = true;
    Kept index;
    std::string bytes;
    std::vector<std::string> edits;
    size_t seen = 0;
    int letter = -1;
    void exchange() {
        std::swap(mode, choice); std::swap(known, ready); std::swap(isNew, changed);
        std::swap(due, again); std::swap(kept, index); std::swap(letterIs, letter);
        inMemory.swap(bytes); since.swap(edits); std::swap(walked, seen);
    }
};
std::unique_ptr<Pending> pending;
}
void dropPending() {
    if (!pending) return;
    pending->exchange(); search.stop(); pending->exchange();
    pending.reset();
    due = true;
}
void prepare(const std::vector<std::string_view> &extensions) {
    const int choice = navLibraryGrouping();
    if (pending && pending->choice != choice) dropPending();
    if (!choice || !navLibraryBrowseNew() || choice == mode || !wanted()) return;
    if (!pending) {
        search.stop();
        pending.reset(new (std::nothrow) Pending);
        if (!pending) return;
        pending->exchange(); readRow(); pending->exchange();
    }
    if (pending->ready) return;
    pending->exchange();
    service(extensions);
    pending->exchange();
}
#endif
void init() {
#ifndef HOME_GUEST
    if (pending && pending->choice == navLibraryGrouping()) {
        pending->exchange(); pending.reset(); return;
    }
    dropPending();
#endif
    readRow();
}
#ifndef HOME_GUEST
bool service(const std::vector<std::string_view> &extensions) {
	if (hiddenToo != (bool)ms().showHidden) due = true;
	if (search.stage == Search::Rests && (!due || !wanted())) return false;
	listed = &extensions;
	search.step();
	return true;
}
void heard(const char *path) {
	if (path && (strstr(path, "/_nds/") || strstr(path, "/saves/"))) return;
	due = true;
	if (known && path && !strncasecmp(path, device().c_str(), device().size()) && since.size() < 64) {
		const std::string p = path + device().size();
		if (std::none_of(since.begin() + walked, since.end(), [&](const std::string &s) { return same(s, p); })) since.push_back(p);   // the walk that is being written has not seen it
	}
	if (search.stage != Search::Rests && search.stage != Search::Writes) search.stop();
}
#endif
bool renewed() { const bool was = isNew; isNew = false; return was; }
void look() { due = true; }

} // namespace NavGames
