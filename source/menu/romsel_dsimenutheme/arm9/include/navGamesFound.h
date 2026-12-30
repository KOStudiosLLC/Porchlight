#pragma once
// Which folders hold the games of a card, wherever a person put them, and what stands in the row of folders for it.
//
// Three steps, each on its own:
//   Walk   reads the names in the card's folders, a few at a time; no game is opened. A folder the card would not read is said
//          to be so (refused): what the row had there is taken as it was (asBefore).
//   Row    what stands there: the person's folders, the other systems' folders behind them, the games in no folder; more than
//          a page of those (Page) in letters.
//   Kept   the row as one small file on the card, so that a start reads that and walks later, while nothing else is going on.
// Every step is a small one, sorting and packing too: they run while the menu is up.
// The rules are lanes' "Browse opens on the games": a folder that is only on the way to others never stands there; a folder in
// a folder stays inside it; games at the top of the card count only when there are none anywhere else.
//
// Host-compilable: the card is reached through Card (tools/host-tests/nav_games_found_test.py).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "navGenres.h"
#include <string>
#include <strings.h>
#include <vector>

#include "navDeletedFolder.h"
#include "navGameIdentity.h"

namespace NavGames {

constexpr int Page = 40;           // so many games stand in the row itself; more go into letters, and a letter is filled up to it
constexpr int Deepest = 8;         // folders below each other
constexpr int MostFolders = 6000;  // looked into, in all. Past this or the next one the row would lack games: there is none then (Walk::cut)
constexpr int MostNames = 60000;   // read, in all: a card of a hundred thousand files must end too

struct Item { std::string name; bool folder = false, hidden = false; uint32_t size = 0, time = 0; };
struct Loose { std::string path; uint32_t size, time; };
struct Card {
	enum class Got { Item, End, Refused };
	enum class Is { None, Ds, Other };   // a file: nothing the row lists as a game, a DS game or program, another system's
	virtual ~Card() = default;
 virtual void found(const std::string &, const Item &, Is) {}
	virtual bool open(const std::string &folder) = 0;   // "/roms/nds", without the device; "/" is the top
	virtual Got next(Item &to) = 0;
	virtual void close() = 0;
	virtual Is game(const std::string &folder, const std::string &name) = 0;
	// The games the kept row has in that folder itself, for one that is not read now. False: nobody can say.
	virtual bool before(const std::string &, std::vector<Loose> &) { return false; }
};

// Folders of the console's and the menu's own, and those no game lies in for a person. `top`: at the top of the card.
inline bool passedBy(const char *name, bool top) {
	if (name[0] == '.' || name[0] == '_') return true;
	for (const char *no : {"saves", "ramdisks", "System Volume Information", "$RECYCLE.BIN"}) if (!strcasecmp(name, no)) return true;
	if (top) for (const char *no : {"title", "hiya", "sys", "ticket", "shared1", "shared2", "import", "progress", "tmp", "private", "DCIM", "luma", "Nintendo 3DS", NavFileOps::DeletedFolder}) if (!strcasecmp(name, no)) return true;
	return false;
}
// The folder of another system, by the names in use for it: what it is called in the row. Null: a folder like any other. It is
// one only with no DS game in it (Row): somebody's folder may well be called "Mini".
inline const char *systemOf(const char *name) {
	struct Known { const char *says; const char *names[5]; };
	static const Known known[] = {
		{"Game Boy Advance", {"gba", "agb"}}, {"Game Boy", {"gb", "dmg"}}, {"Game Boy Color", {"gbc", "cgb"}}, {"NES", {"nes", "fc", "famicom"}},
		{"Super Nintendo", {"snes", "sfc", "smc"}}, {"Mega Drive", {"gen", "genesis", "megadrive", "md", "mega drive"}}, {"Master System", {"sms", "mastersystem"}},
		{"Game Gear", {"gg", "gamegear"}}, {"SG-1000", {"sg", "sg1000"}}, {"PC Engine", {"pce", "tg16", "pcengine"}}, {"WonderSwan", {"ws", "wsc", "wonderswan"}},
		{"Neo Geo Pocket", {"ngp", "ngc", "ngpc"}}, {"Atari 2600", {"a26", "atari2600"}}, {"Atari 5200", {"a52", "atari5200"}}, {"Atari 7800", {"a78", "atari7800"}},
		{"Atari XEGS", {"xegs", "a800"}}, {"ColecoVision", {"col", "coleco"}}, {"Intellivision", {"int", "intv"}}, {"MSX", {"msx"}}, {"Sord M5", {"m5"}},
		{"Amstrad CPC", {"cpc"}}, {"Pokémon mini", {"min", "mini"}}, {"DSi", {"dsi"}},
	};
	for (const Known &k : known) for (const char *n : k.names) if (n && !strcasecmp(n, name)) return k.says;
	return nullptr;
}
inline bool passage(const char *name, bool top) { return !strcasecmp(name, "nds") || (top && !strcasecmp(name, "roms")); }

// ---- the walk
class Walk {
public:
	struct Place { std::string name; int parent, depth; int games = 0, ds = 0, below = 0, belowDs = 0; bool filled = false; };   // ds: of its games; below: with its own (sum)
	std::vector<Place> places;
	std::vector<int> unread;             // the card would not read these, or not to their end
	bool cut = false;                    // the walk ended at one of the limits
	int names = 0, most = MostFolders;   // most: fewer where memory is short
	bool done() const { return !places.empty() && at >= (int)places.size() && !reading; }

	void begin(Card &card) { stop(card); places.assign(1, {"", -1, 0}); unread.clear(); cut = false; names = at = 0; }
	void stop(Card &card) { if (reading) card.close(); reading = false; }
	std::string path(int of) const {
		std::string p;
		for (int i = of; i > 0; i = places[i].parent) p = "/" + places[i].name + p;
		return p.empty() ? "/" : p;
	}
	// One folder opened, or one name read. False: there is no more.
	bool step(Card &card) {
		if (done() || places.empty()) return false;
		if (!reading) {
			folder = path(at);
			if (!(reading = card.open(folder))) { unread.push_back(at); ++at; if (done()) sum(); }
			return true;
		}
		Item i;
		const Card::Got got = card.next(i);
		if (got != Card::Got::Item || names >= MostNames) {
			if (got == Card::Got::Refused) unread.push_back(at);
			cut |= names >= MostNames && got == Card::Got::Item;
			stop(card); ++at;
			if (names >= MostNames) at = places.size();
			if (done()) sum();
			return true;
		}
		++names;
		places[at].filled = true;
		if (i.hidden) return true;
		if (!i.folder) { const Card::Is is = card.game(folder, i.name); if (is != Card::Is::None) card.found(folder, i, is); places[at].games += is != Card::Is::None; places[at].ds += is == Card::Is::Ds; return true; }
		if (passedBy(i.name.c_str(), !at)) return true;
		const int depth = places[at].depth + 1;
		if (depth > Deepest) return true;
		if ((int)places.size() >= most) { cut = true; return true; }
		places.push_back({i.name, at, depth});
		return true;
	}
	void sum() {   // a folder stands behind the one it lies in
		for (Place &p : places) { p.below = p.games; p.belowDs = p.ds; }
		for (int i = places.size() - 1; i > 0; --i) { places[places[i].parent].below += places[i].below; places[places[i].parent].belowDs += places[i].belowDs; }
	}
	int place(const std::string &path) {   // of this path, made where the walk did not come to it
		int is = 0;
		for (size_t from = 1; from < path.size();) {
			const size_t to = std::min(path.find('/', from), path.size()); const std::string name = path.substr(from, to - from); from = to + 1;
			int in = is + 1; while (in < (int)places.size() && (places[in].parent != is || strcasecmp(places[in].name.c_str(), name.c_str()))) ++in;
			if (in == (int)places.size()) { places.push_back({name, is, places[is].depth + 1}); places[in].filled = true; at = places.size(); }
			is = in;
		}
		return is;
	}
private:
	int at = 0;
	bool reading = false;
	std::string folder;
};

// ---- letters. By the file's name, not the title: a title lies in the game, and a heap would have to be opened game by game.
inline std::string plainName(const std::string &file, bool view = false) {   // without the ending, a number in front, "The" and "A"
	std::string s = file.substr(0, file.rfind('.') == std::string::npos || !file.rfind('.') ? file.size() : file.rfind('.'));
    if (view) std::replace(s.begin(), s.end(), '_', ' ');
	size_t d = 0;
	while (d < s.size() && isdigit((unsigned char)s[d])) ++d;
	if (d >= 3 && d <= 4 && s.compare(d, 3, " - ") == 0 && s.size() > d + 3) s.erase(0, d + 3);
    // Bare numbers are ambiguous. Keep real numeric titles and years.
    else if (view && d == 4 && s.size() > 5 && s[4] == ' ' && isalpha((unsigned char)s[5])
             && s.compare(0, 4, "1001") && s.compare(0, 2, "19") && s.compare(0, 2, "20")) s.erase(0, 5);
	size_t from = 0;
	while (from < s.size() && !((unsigned char)s[from] >= 0x80) && !isalnum((unsigned char)s[from])) ++from;
	if (from < s.size()) s.erase(0, from);
	for (const char *no : {"The ", "A ", "An "}) if (const size_t n = strlen(no); s.size() > n && !strncasecmp(s.c_str(), no, n)) { s.erase(0, n); break; }
	return s;
}
constexpr char Other = '~';   // a name in another script; behind Z
inline char initial(const std::string &s) {
	if (s.empty()) return 'A';
	const unsigned char c = s[0];
	if (c < 0x80) return isalpha(c) ? toupper(c) : 'A';   // digits stand with A
	const auto words = NavGameIdentity::words(s.substr(0, 2));   // an accent taken off
	if ((c == 0xC3) && !words.empty() && isalpha((unsigned char)words[0][0])) return toupper((unsigned char)words[0][0]);
	return Other;
}
inline char letterOf(const std::string &file) { return initial(plainName(file)); }
inline char viewLetter(const std::string &file) {
 const std::string plain = plainName(file, true);
 if (plain.empty() || isdigit((unsigned char)plain[0])) return '0';
 const char c = initial(plain);
 return c == Other ? '0' : c;
}
struct Letters { char from, to; int first, count; };   // games [first, first + count) of the loose ones
inline std::string lettersName(const Letters &l) {
 if (l.from >= 'a' && l.from <= 'p') return NavGenres::name(l.from - 'a');
 if (l.from == '0') return "0-9";
 if (l.from == '*') return "All games";
 return l.from == Other ? "Other" : l.from == l.to ? std::string(1, l.from) : std::string(1, l.from) + " - " + l.to; }

// ---- the row
struct Entry { std::string path; bool system; int games; };          // a folder, without the device
struct Row {
	std::string base = "/";            // the opened folder the row is: what is done in the row is done there. The rest stands behind its own
	std::vector<std::string> not_here; // folders of that one which do not stand in the row: something in them, but no game; opened themselves. One with nothing in it does: somebody has just made it
	std::vector<Entry> folders;        // base's own in the order they were found, the person's elsewhere, then the systems'
	std::vector<std::string> opened;   // the folders whose own games are the loose ones, whose folders these are
	std::vector<Loose> loose;          // up to Page: as found; more: by letter, then by name
	std::vector<Letters> letters;
	int expected = 0;                  // loose games, by the walk's count
	bool empty() const { return folders.empty() && loose.empty() && letters.empty(); }
};

// Which folders stand in the row, once the walk is through. The loose games' names come after it (Names).
inline Row rowOf(const Walk &w) {
	Row r;
	if (w.places.empty() || !w.places[0].below) return r;
	const auto nothing = [&](int of) { for (size_t i = of + 1; i < w.places.size(); ++i) if (w.places[i].parent == of && w.places[i].filled) r.not_here.push_back(w.places[i].name); };
	const auto ways = [&](int of) { std::vector<int> v; for (size_t i = of + 1; i < w.places.size(); ++i) if (w.places[i].parent == of && w.places[i].below) v.push_back(i); return v; };
	const auto open = [&](int of) { if (w.places[of].games) { r.opened.push_back(w.path(of)); r.expected += w.places[of].games; } };
	int at = 0;
	if (w.places[0].below == w.places[0].games) { open(0); nothing(0); return r; }   // nothing but games at the top
	for (auto v = ways(at); v.size() == 1 && (!at || !w.places[at].games); v = ways(at)) at = v[0];
	std::vector<Entry> systems;
	std::vector<bool> opened(w.places.size());
	int base = at;
	const auto spread = [&](const auto &self, int of) -> void {
		if (of) open(of);
		opened[of] = true;
		// The row is the "nds" with the most games, else the "roms"; with neither, the folder the ways part in.
		const auto weight = [&](int i) { return !i || !passage(w.places[i].name.c_str(), !w.places[i].parent) ? 0 : w.places[i].below + (strcasecmp(w.places[i].name.c_str(), "nds") ? 0 : MostNames); };
		if (weight(of) > weight(base)) base = of;
		for (const int c : ways(of)) {
			const Walk::Place &p = w.places[c];
			if (passage(p.name.c_str(), !of)) { self(self, c); continue; }
			const bool system = systemOf(p.name.c_str()) && !p.belowDs;
			(system ? systems : r.folders).push_back({w.path(c), system, p.below});
		}
	};
	spread(spread, at);
	r.base = w.path(base);
	const std::string own = base ? r.base + "/" : "/";
	std::stable_partition(r.folders.begin(), r.folders.end(), [&](const Entry &e) { return e.path.compare(0, own.size(), own) == 0 && e.path.find('/', own.size()) == e.path.npos; });
	r.folders.insert(r.folders.end(), systems.begin(), systems.end());
	for (size_t i = base + 1; i < w.places.size(); ++i)
		if (const Walk::Place &p = w.places[i]; p.parent == base && (opened[i] || (!p.below && (p.filled || passage(p.name.c_str(), !base) || systemOf(p.name.c_str()))))) r.not_here.push_back(p.name);
	return r;
}

// Before the row is made: folders the card did not read are given what the kept row has in them, so that nothing leaves it for
// that, and everything else is as it was found. False: not even the top was read, or nobody can say what was there.
inline bool asBefore(Walk &w, Card &card, const Row &was) {
	const auto in = [](const std::string &path, const std::string &folder) { const size_t n = folder.size(); return !strncasecmp(path.c_str(), folder.c_str(), n) && (path.size() == n || path[n] == '/'); };
	const std::vector<int> unread = w.unread;
	for (const int of : unread) {
		if (!of) return false;
		const std::string folder = w.path(of);
		for (const std::string &o : was.opened) if (in(o, folder)) {
			std::vector<Loose> games; if (!card.before(o, games)) return false;
			const int n = games.size(), is = w.place(o); const bool system = systemOf(w.places[is].name.c_str());
			if (w.places[is].games < n) { w.places[is].games = n; w.places[is].ds = system ? 0 : n; }
		}
		w.sum();
		for (const Entry &e : was.folders) if (in(e.path, folder) || in(folder, e.path)) {   // one of the row's, or somewhere inside one
			const int is = w.place(e.path), lacks = e.games - w.places[is].below;
			if (lacks <= 0) continue;
			Walk::Place &p = w.places[in(e.path, folder) ? is : of];
			p.games += lacks; if (!e.system) p.ds += lacks;
			w.sum();
		}
	}
	return true;
}

// The names of the loose games, read once the row knows where they lie. Then sorted into letters if they are many.
class Names {
public:
	bool refused = false, lost = false;   // a folder was not read: its games are as before; lost: nobody could say which
	void stop(Card &card) { if (reading) card.close(); reading = false; }
	bool step(Card &card, Row &r) {       // a name, or a game's place among the others. False: there is no more
		switch (doing) {
		case Reads: read(card, r); return true;
		case Keys: {
			const std::string f = file(r.loose[keys.size()].path);
			keys.push_back({letterOf(f), plainName(f), (int)keys.size()}); ++many[(unsigned char)keys.back().letter];
			std::push_heap(keys.begin(), keys.end(), behind);
			if (keys.size() == r.loose.size()) { sorted.reserve(keys.size()); doing = Sorts; }
			return true;
		}
		case Sorts: {
			std::pop_heap(keys.begin(), keys.end(), behind);
			const char is = keys.back().letter; const int n = many[(unsigned char)is];
			if (n) {   // the first of a new one
				if (!r.letters.empty() && is != Other && r.letters.back().count + n <= Page) { r.letters.back().to = is; r.letters.back().count += n; }
				else r.letters.push_back({is, is, (int)sorted.size(), n});
				many[(unsigned char)is] = 0;
			}
			sorted.push_back(std::move(r.loose[keys.back().at])); keys.pop_back();
			if (keys.empty()) { r.loose = std::move(sorted); keys = {}; doing = Done; }
			return true;
		}
		default: return false;
		}
	}
	static std::string file(const std::string &path) { return path.substr(path.rfind('/') + 1); }
private:
	struct Key { char letter; std::string name; int at; };
	static bool behind(const Key &a, const Key &b) {
		if (a.letter != b.letter) return a.letter > b.letter;
		const int c = strcasecmp(a.name.c_str(), b.name.c_str()); return c ? c > 0 : a.at > b.at;
	}
	void read(Card &card, Row &r) {
		if (at >= r.opened.size()) {
			r.letters.clear();
			if (r.loose.size() <= (size_t)Page) { doing = Done; return; }
			keys.reserve(r.loose.size()); doing = Keys;
			return;
		}
		const std::string &folder = r.opened[at];
		Item i;
		Card::Got got = Card::Got::Refused;
		if (!reading) { from = r.loose.size(); if ((reading = card.open(folder))) return; }
		else got = card.next(i);
		if (got == Card::Got::Item) {
			if (!i.folder && !i.hidden && card.game(folder, i.name) != Card::Is::None && r.loose.size() < 0xFFFF) r.loose.push_back({(folder == "/" ? "" : folder) + "/" + i.name, i.size, i.time});
			return;
		}
		stop(card); ++at;
		if (got == Card::Got::End) return;
		refused = true; r.loose.resize(from);
		std::vector<Loose> was; lost |= !card.before(folder, was);
		r.loose.insert(r.loose.end(), was.begin(), was.end());
	}
	enum : unsigned char { Reads, Keys, Sorts, Done } doing = Reads;
	size_t at = 0, from = 0;
	bool reading = false;
	std::vector<Key> keys;
	int many[256] = {};
	std::vector<Loose> sorted;
};

// ---- the row as a file. First what the row itself shows, then the loose games of the letters, each piece found by its place:
// a start reads the first part, a letter its own games.
//   0   "TWGAMES1", or "TWGENRE1" with the groups.bin checksum as the last u32 of the first part
//   8   u32 size of the file, u32 sum over everything from 16 on, u32 size of the first part, u32 sum over the first part from 24 on
//   24  u16 folders, u16 opened, u16 letters, u16 loose games in the first part (all of them, or none where there are letters)
//       base, with a zero; u16 how many do not stand there, their names
//       folders: u16 games, u8 system, name with a zero; opened: name; letters: u8 from, u8 to, u16 count, u32 place, u32 bytes
//       loose games: u32 size, u32 time, u16 which opened folder, name with a zero
constexpr uint32_t Head = 24, MostFile = 4u << 20, MostFirst = 256u << 10;
inline uint32_t sum(const char *p, size_t n, uint32_t h = 2166136261u) { while (n--) h = (h ^ (unsigned char)*p++) * 16777619u; return h; }

struct Out {
	std::string s;
	void u8(uint32_t v) { s += char(v); }
	void u16(uint32_t v) { u8(v); u8(v >> 8); }
	void u32(uint32_t v) { u16(v); u16(v >> 16); }
	void text(const std::string &t) { s.append(t.c_str(), t.size() + 1); }
};
struct In {   // never past the end; `bad` stays set
	const char *p; size_t n; bool bad = false;
	uint32_t u8() { if (!n) { bad = true; return 0; } --n; return (unsigned char)*p++; }
	uint32_t u16() { const uint32_t a = u8(); return a | u8() << 8; }
	uint32_t u32() { const uint32_t a = u16(); return a | u16() << 16; }
	std::string text() { const void *z = n ? memchr(p, 0, n) : nullptr; if (!z) { bad = true; return {}; } std::string t(p); n -= t.size() + 1; p += t.size() + 1; return t; }
};
inline void putLoose(Out &o, const Row &r, size_t i) {
	const std::string &p = r.loose[i].path; const std::string in = p.rfind('/') ? p.substr(0, p.rfind('/')) : "/";
	o.u32(r.loose[i].size); o.u32(r.loose[i].time); o.u16(std::find(r.opened.begin(), r.opened.end(), in) - r.opened.begin()); o.text(Names::file(p));
}
inline bool getLoose(In &in, const std::vector<std::string> &opened, std::vector<Loose> &to) {
	const uint32_t size = in.u32(), time = in.u32(), where = in.u16(); const std::string name = in.text();
	if (in.bad || where >= opened.size() || name.empty() || name.find('/') != name.npos) return false;
	to.push_back({(opened[where] == "/" ? "" : opened[where]) + "/" + name, size, time}); return true;
}
class Writer {
public:
	void begin(const Row &r, uint32_t groups = 0) {
		const bool many = !r.letters.empty();
		size_t bytes = 4096; for (const Loose &l : r.loose) bytes += l.path.size() - l.path.rfind('/') + 10;
		o = {}; o.s.reserve(bytes); o.s = groups ? "TWGENRE1" : "TWGAMES1"; o.s.resize(Head);
		o.u16(r.folders.size()); o.u16(r.opened.size()); o.u16(r.letters.size()); o.u16(many ? 0 : r.loose.size());
		o.text(r.base); o.u16(r.not_here.size()); for (const std::string &n : r.not_here) o.text(n);
		for (const Entry &e : r.folders) { o.u16(std::min(e.games, 0xFFFF)); o.u8(e.system); o.text(e.path); }
		for (const std::string &p : r.opened) o.text(p);
		table = o.s.size(); o.s.resize(table + r.letters.size() * 12);
		if (!many) for (size_t i = 0; i < r.loose.size(); ++i) putLoose(o, r, i);
		if (groups) o.u32(groups);
		first = o.s.size(); letter = 0; summed = 0; h = sum("", 0);
	}
	bool step(const Row &r) {   // the games of a letter, or a piece of the sum. False: `file` is done
		if (letter < r.letters.size()) {
			const Letters &l = r.letters[letter]; const uint32_t place = o.s.size();
			for (int i = 0; i < l.count; ++i) putLoose(o, r, l.first + i);
			Out e; e.u8(l.from); e.u8(l.to); e.u16(l.count); e.u32(place); e.u32(o.s.size() - place);
			o.s.replace(table + letter++ * 12, 12, e.s);
			return true;
		}
		if (!summed) { Out e; e.u32(first); e.u32(sum(o.s.data() + Head, first - Head)); o.s.replace(16, 8, e.s); summed = 16; return true; }
		if (summed < o.s.size()) { const size_t n = std::min<size_t>(1024, o.s.size() - summed); h = sum(o.s.data() + summed, n, h); summed += n; return true; }
		Out e; e.u32(o.s.size()); e.u32(h); o.s.replace(8, 8, e.s);
		return false;
	}
	std::string &file() { return o.s; }
private:
	Out o;
	size_t table = 0, first = 0, letter = 0, summed = 0;
	uint32_t h = 0;
};
// What a start has read. The games of a letter are asked for one letter at a time (`pieces`, by the letter's number).
struct Kept {
	Row row;
	struct Piece { uint32_t place, bytes; };
	std::vector<Piece> pieces;
    uint32_t groups = 0;
    bool matches(uint32_t current) const { return current && current == groups; }
	uint32_t size = 0, is = 0;   // the file's own size and sum: the same row again needs no writing
};
// `head`: the file's first bytes, as many as there are or more than its first part. How many that is: wants(). It is asked for
// before a sum was looked at, so it is believed only as far as the file really goes.
inline uint32_t wants(const std::string &head, uint32_t fileSize) {
	if (head.size() < Head || (head.compare(0, 8, "TWGAMES1") && head.compare(0, 8, "TWGENRE1"))) return 0;
	In in{head.data() + 8, Head - 8}; const uint32_t size = in.u32(); in.u32(); const uint32_t first = in.u32();
	return first >= Head + 8 && first <= size && size == fileSize && size <= MostFile && first <= MostFirst ? first : 0;
}
inline bool read(const std::string &head, uint32_t fileSize, Kept &to) {
	const uint32_t first = wants(head, fileSize); to = Kept();
	if (!first || head.size() < first) return false;
	In h{head.data() + 8, 16}; to.size = h.u32(); to.is = h.u32(); h.u32();
	if (h.u32() != sum(head.data() + Head, first - Head)) return false;
	In in{head.data() + Head, first - Head};
	const int folders = in.u16(), opened = in.u16(), letters = in.u16(), loose = in.u16(); int games = 0;
	to.row.base = in.text(); for (int i = in.u16(); i > 0 && !in.bad; --i) to.row.not_here.push_back(in.text());
	for (int i = 0; i < folders && !in.bad; ++i) { const int n = in.u16(); const bool system = in.u8(); to.row.folders.push_back({in.text(), system, n}); }
	for (int i = 0; i < opened && !in.bad; ++i) to.row.opened.push_back(in.text());
	for (int i = 0; i < letters && !in.bad; ++i) {
		Letters l; l.from = in.u8(); l.to = in.u8(); l.count = in.u16(); l.first = games; games += l.count;
		const uint32_t place = in.u32(), bytes = in.u32();
		if (place < first || place > to.size || bytes > to.size - place) in.bad = true;
		to.row.letters.push_back(l); to.pieces.push_back({place, bytes});
	}
	for (int i = 0; i < loose && !in.bad; ++i) if (!getLoose(in, to.row.opened, to.row.loose)) in.bad = true;
	in.bad |= to.row.base.empty() || to.row.base[0] != '/';
	for (const Entry &e : to.row.folders) in.bad |= e.path.empty() || e.path[0] != '/';
	for (const std::string &p : to.row.opened) in.bad |= p.empty() || p[0] != '/';
    if (!head.compare(0, 8, "TWGENRE1")) {
        to.groups = in.u32();
        if (!to.groups) in.bad = true;
    }
	if (in.bad || in.n) { to = Kept(); return false; }
	return true;
}
// The games of letter `which`, out of its piece of the file.
inline bool readLetter(const Kept &k, int which, const std::string &piece, std::vector<Loose> &to) {
	to.clear();
	if (which < 0 || which >= (int)k.pieces.size() || piece.size() != k.pieces[which].bytes) return false;
	In in{piece.data(), piece.size()};
	for (int i = 0; i < k.row.letters[which].count; ++i) if (!getLoose(in, k.row.opened, to)) { to.clear(); return false; }
	return !in.n;
}
// Until the next walk lands, never show a removed entry again.
template<class Missing> inline void dropGone(std::vector<Loose> &items, Missing missing) {
    items.erase(std::remove_if(items.begin(), items.end(), [&](const Loose &game) { return missing(game.path); }), items.end());
}
// Written after the row was found: `path` is no more what the file says. `now`: what lies there, null for nothing.
inline void mend(std::vector<Loose> &in, const Row &r, int which, const std::string &path, const Loose *now) {
	in.erase(std::remove_if(in.begin(), in.end(), [&](const Loose &l) { return !strcasecmp(l.path.c_str(), path.c_str()); }), in.end());
	const std::string name = Names::file(path), folder = path.substr(0, std::max<size_t>(1, path.size() - name.size() - 1));
	const char is = letterOf(name);
	bool loose = false;
	for (const std::string &o : r.opened) loose |= !strcasecmp(o.c_str(), folder.c_str());
	if (!now || !loose || is < r.letters[which].from || is > r.letters[which].to) return;
	const auto after = [](const std::string &p) { return std::make_pair(letterOf(Names::file(p)), plainName(Names::file(p))); };
	const auto mine = after(path);
	in.insert(std::find_if(in.begin(), in.end(), [&](const Loose &l) { const auto t = after(l.path); return t.first != mine.first ? t.first > mine.first : strcasecmp(t.second.c_str(), mine.second.c_str()) > 0; }), *now);
}

} // namespace NavGames
