// A game's cheats on the lower screen (pageCheats.h).
#ifdef WIDE_TILES
#include "pageCheats.h"
#include "pageWords.h"
#include "tileAsk.h"
#include "../cheat.h"
#include "../cheatListFile.h"
#include "../language.h"
#include "../plainCheats.h"
#include <climits>
#include <cstdlib>
#include <new>
#include <optional>
#include <unistd.h>
namespace {
constexpr size_t Most = 36 * 1024, Keep = 5 * 1024, Piece = 4096;       // what an open page may hold: 1,822 names in one group, the most in the lists of 4,274 games, take 33.8 KB. What is kept of the first page: 4.9 KB at most in those lists, 3 in all but one. What is read at a time

std::u16string clean(const char *t) { std::u16string s = pageWords(t); for (char16_t &c : s) if (c < 32) c = u' '; return s; }
// A note, whole: it often says which button the cheat waits for. Without the brackets around all of it
std::u16string noteAt(CheatListPieces &list, uint32_t at) {
	std::string t;
	for (int b; t.size() < 1000 && (b = list.byte(at + t.size())) > 0;) t += char(b);
	if (t.size() > 2 && t.front() == '(' && t.find_first_of("()", 1) == t.size() - 1 && t.back() == ')') t = t.substr(1, t.size() - 2);
	return clean(t.c_str());
}

// The lines of one page in one piece of memory: they grow from its beginning, their names from its end
struct Lines {
	enum : uint32_t { On = 1, Note = 2, Place = ~3u };
	struct __attribute__((packed)) Line { uint32_t place; u16 word, many, deep, some; };      // place and flags; its name's place, from the end; and with `groups` only, of a group: its cheats, the bytes of their names, how many are on
	char *block = nullptr; size_t size = 0, used = 0; int count = 0; bool groups = false;
	~Lines() { free(block); }
	void drop() { free(block); block = nullptr; size = used = 0; count = 0; }
	static constexpr size_t wide(bool groups) { return groups ? 12 : 6; }
	bool make(size_t bytes, bool g) { drop(); groups = g; block = (char *)malloc(bytes); if (block) size = bytes; return block; }
	Line &operator[](int i) { return *(Line *)(block + i * wide(groups)); }
	char *name(int i) { return block + size - (*this)[i].word; }
	bool isGroup(int i) { return groups && (*this)[i].many; }
	bool more(size_t length) {
		if (size < used + length + (count + 1) * wide(groups)) return false;
		Line &l = (*this)[count++]; l.word = used += length;
		if (groups) l.many = l.deep = l.some = 0;
		return true;
	}
	void less(size_t length) { --count; used -= length; }
	void fit() {                                       // gives back what is not needed
		const size_t lines = count * wide(groups), need = lines + used;
		if (char *b = need < size ? (char *)malloc(need) : nullptr) { memcpy(b, block, lines); memcpy(b + lines, block + size - used, used); free(block); block = b; size = need; }
	}
	int find(uint32_t at) { int i = count; while (i-- > 0 && ((*this)[i].place & Place) > at) {} return i; }     // the line of this cheat, or of its group
	void mark(int i, bool on) { Line &l = (*this)[i]; l.place = (l.place & ~On) | (on ? On : 0); }
	void clear() { for (int i = 0; i < count; ++i) { mark(i, false); if (groups) (*this)[i].some = 0; } }
	void sees(uint32_t at) { const int i = find(at); if (i < 0) return; if (isGroup(i)) ++(*this)[i].some; else mark(i, true); }
	void changed(uint32_t at, bool one, bool to) {     // one: of its group only this one can be on now
		const int i = find(at); if (i < 0) return;
		if (isGroup(i)) { Line &l = (*this)[i]; l.some = one ? to : l.some + (to ? 1 : -1); return; }
		if (one) for (int k = 0; k < count; ++k) mark(k, false);
		mark(i, to);
	}
};
struct Head { std::string title; std::u16string note; bool one = false; };                    // of a group: only one of it can be on

// Writes a page's lines down while a walk goes over the whole list, or over one group
struct Fill {
	Lines &to; Head *const head;                       // head: of the group; none: the whole list
	bool waits = false, full = false; size_t last = 0; // waits: a group's line stands there, and none of its cheats has come yet
	void line(CheatListPieces &list, const CheatListWalk &w, bool on) {
		last = w.note - w.at - 4;
		if (!to.more(last)) { full = true; return; }
		const int i = to.count - 1;
		list.text(w.at + 4, to.name(i), last);
		to[i].place = w.at | (on ? Lines::On : 0) | (list.byte(w.note) > 0 ? Lines::Note : 0);
	}
	void take(CheatListPieces &list, const CheatListWalk &w, CheatListWalk::Met met) {
		if (full) return;
		if (head) {
			if (met == CheatListWalk::Cheat) line(list, w, w.on);
			else if (met == CheatListWalk::Group) { char t[256]; list.text(w.at + 4, t, sizeof t); head->title = t; head->note = noteAt(list, w.note); head->one = w.one; }
			return;
		}
		if (waits && (met != CheatListWalk::Cheat || !w.group)) to.less(last);      // there is nothing to turn on in it
		if (met == CheatListWalk::Group) { line(list, w, false); waits = true; return; }
		waits = false;
		if (met != CheatListWalk::Cheat) return;
		if (!w.group) { line(list, w, w.on); return; }
		const auto add = [](unsigned v, unsigned by) { return u16(std::min(65535u, v + by)); };
		Lines::Line &l = to[to.count - 1]; l.many = add(l.many, 1); l.deep = add(l.deep, w.note - w.at - 4); l.some = add(l.some, w.on);
	}
};

// What is known of one game's cheats. Gone over once, and kept up with every switch: all pages of the game show this
struct Known {
	enum Stage : u8 { Game, File, Index, Count, Only, Table, Rows, Words, All } stage = Game;
	enum Turned : u8 { Done, NoRoom, Failed };
	std::string path, here;                            // here: the folder one stood in, for a path without one
	long start = 0; size_t size = 0;                   // its list
	bool damaged = false, poor = false;                // damaged: a start takes nothing of it. poor: there was no memory to look
	unsigned cheats = 0, on = 0, words = 0;            // words: of the code that is on
	unsigned lines = 0, groups = 0; size_t names = 0, deep = 0;    // the list's own page, and how many of its lines are groups; bytes of its names, and of all those inside groups
	uint32_t group = 0;                                // the first group
	Lines first; Head head;                            // the page that opens first: the list's own, or its only group. Empty: too much to keep, it reads for itself
	std::unique_ptr<PlainCheats> plain;                // none: the game has no plain ones

	struct Card {                                      // the list, open for a moment
		FILE *file; uint8_t *piece; CheatListPieces list;
		Card(long start, size_t size, const char *how) : file(cheatFile(how)), piece((uint8_t *)malloc(Piece)), list(file, start, size, piece, Piece) { if (file) setvbuf(file, nullptr, _IONBF, 0); }     // the pieces are the buffer
		~Card() { if (file) fclose(file); free(piece); }
		Card(const Card &) = delete;
		explicit operator bool() const { return file && piece; }
		bool close() { const bool good = !fclose(file); file = nullptr; return good; }
	};
	struct Search {                                    // until all of it is known
		u32 code = 0, header = 0; size_t at = 0, itsName = 0; uint32_t open = 0;
		std::optional<Card> card; std::optional<CheatListWalk> walk; std::optional<Fill> fill; FILE *language = nullptr;
		~Search() { if (language) fclose(language); }
	};
	std::unique_ptr<Search> search{new (std::nothrow) Search};
	Known(const std::string &p, const char *h) : path(p), here(h) { if (!search) { poor = true; stage = All; } }

	bool only() const { return lines == 1 && groups == 1; }        // no page with a single group on it
	bool step() {
		if (stage == All) return true;
		Search &s = *search; CheatListPieces *const list = s.card ? &s.card->list : nullptr;
		const unsigned was = list ? list->reads : 0; const Stage now = stage;
		switch (stage) {
		case Game: stage = CheatCodelist().romData(path, s.code, s.header) ? File : All; break;
		case File:
			s.card.emplace(0, 0, "rb"); poor = !s.card->piece;
			if (!*s.card || fseek(s.card->file, 0, SEEK_END)) { stage = All; break; }
			s.card->list.part(0, ftell(s.card->file)); stage = Index;
			break;
		case Index:
			do switch (cheatListFind(*list, s.code, s.header, s.at, start, size)) {
			case CheatListSought::Found: stage = Count; break;
			case CheatListSought::None: stage = All; break;
			case CheatListSought::Further: break;
			} while (stage == now && list->reads == was);
			break;
		case Count: case Only:
			if (!s.walk) {
				s.fill.emplace(Fill{first, stage == Only ? &head : nullptr});
				s.fill->full = !first.make(stage == Only ? cheats * Lines::wide(false) + deep : Keep, stage == Count);
				if (stage == Only) s.walk.emplace(*list, group); else s.walk.emplace(*list);
			} else do met(s, s.walk->next()); while (stage == now && s.walk && list->reads == was);
			break;
		case Table:
			plain.reset(new (std::nothrow) PlainCheats);
			stage = plain && plain->begin(s.code, s.header) ? Rows : All;
			break;
		case Rows:
			do if (plain->check(*list)) stage = plain->count() ? Words : All; while (stage == now && list->reads == was);
			if (stage == Words) s.card.reset();
			break;
		case Words:
			if (!s.language) { if (!(s.language = PlainCheats::language())) stage = All; }
			else if (plain->says(s.language)) stage = All;
			break;
		case All: break;
		}
		if (stage != All) return false;
		if (plain && !plain->count()) plain.reset();
		search.reset();
		return true;
	}
	void met(Search &s, CheatListWalk::Met m) {        // one entry further
		const CheatListWalk &w = *s.walk;
		s.fill->take(s.card->list, w, m);
		if (m == CheatListWalk::Damaged) { damaged = true; first.drop(); stage = All; return; }
		if (m == CheatListWalk::End) {
			s.walk.reset();
			if (stage == Count && only()) { first.drop(); stage = cheats * Lines::wide(false) + deep <= Keep ? Only : Table; return; }     // the group's page opens first
			if (s.fill->full || !lines) first.drop(); else first.fit();
			stage = lines ? Table : All;
			return;
		}
		if (stage == Only) return;
		if (m == CheatListWalk::Group) { s.itsName = w.note - w.at - 4; return; }
		++cheats; if (w.on) { ++on; words += w.length; }
		if (!w.group) { ++lines; names += w.note - w.at - 4; return; }
		deep += w.note - w.at - 4;
		if (w.group != s.open) { s.open = w.group; ++lines; names += s.itsName; if (!groups++) group = w.group; }      // one with nothing to turn on gets no line
	}

	// one: the group `at` stands in, when only one of it may be on; then the others go off, before this one goes on: never two, whenever the power goes
	Turned turn(uint32_t at, uint32_t one, bool to) {
		Card card(start, size, "r+b");
		uint32_t length, before = 0; bool had = false, others = false;       // what is on there until now, and its words of code
		if (!card) return Failed;
		CheatListPieces &list = card.list;
		const size_t codes = list.pastNames(at);
		if (!codes || !list.word(codes, length)) return Failed;
		const bool was = list.byte(at + 3) > 0;
		const auto each = [&](auto what) {             // the others with a mark
			for (CheatListWalk w(list, one);;) switch (w.next()) {
			case CheatListWalk::Damaged: return false;
			case CheatListWalk::End: return true;
			case CheatListWalk::Cheat: if (w.at != at && (w.on || w.spare) && !what(w)) return false; break;
			default: break;
			}
		};
		if (one && !each([&](CheatListWalk &w) { others = true; if (w.on) { had = true; before = w.length; } return true; })) return Failed;
		if (!had && was) { had = true; before = length; }
		if (to && (uint64_t(words) - before + length + 1) * 4 > cheatRoomHere()) return NoRoom;     // with it the loader would take none at all
		bool good = !others || each([&](CheatListWalk &w) { return list.mark(w.at, false); });
		good = good && list.mark(at, to) && list.byte(at + 3) == to;
		good = card.close() && good;
		if (!good) { again(); return Failed; }
		words += (to ? length : 0) - before; on += int(to) - int(had);
		first.changed(at, one, to);
		if (plain) plain->changed(at, one, to);
		return Done;
	}
	void again() {                                     // a write came to nothing: what is on now is what the card says
		Card card(start, size, "rb");
		if (!card) return;
		on = words = 0; first.clear();
		marks(CheatListWalk(card.list), [&](const CheatListWalk &w) { ++on; words += w.length; first.sees(w.at); });
		if (plain) for (unsigned i = 0; i < plain->count(); ++i) plain->changed(plain->row(i).at, 0, card.list.byte(plain->row(i).at + 3) > 0);
	}
	template <class F> static void marks(CheatListWalk w, F what) {
		for (;;) switch (w.next()) {
		case CheatListWalk::Cheat: if (w.on) what(w); break;
		case CheatListWalk::Group: break;
		default: return;
		}
	}
};
std::shared_ptr<Known> kept;

std::shared_ptr<Known> known(const std::string &path) {
	char here[PATH_MAX]; here[0] = 0;
	if (path.find(':') == path.npos && !getcwd(here, sizeof here)) here[0] = 0;
	if (!kept || kept->poor || kept->path != path || kept->here != here) kept.reset(new (std::nothrow) Known(path, here));
	return kept;
}

struct Sheet : TileSheet {
	std::shared_ptr<Known> own; Known &of;
	std::u16string why; int whyAt = -1; bool gone = false;     // what came to nothing, on the line it was tried on, until the list goes on
	Sheet(const std::shared_ptr<Known> &k, std::u16string game) : own(k), of(*k) { back = pageWords(STR_BACK); name = std::move(game); }
	static void onOff(TileLine &to, bool on) { if (on) to.value = pageWords(STR_ON); to.on = on; to.does = pageWords(on ? STR_TP_TURN_OFF : STR_TP_TURN_ON); }
	void tried(int i, Known::Turned what) { whyAt = -1; if (what != Known::Done) { why = pageWords(what == Known::NoRoom ? STR_CH_NO_ROOM : STR_CH_NOT_SAVED); whyAt = i; } }
	void rests(int i) override { if (whyAt >= 0 && i != whyAt) { whyAt = -1; gone = true; } }
	bool pass() override { const bool was = gone; gone = false; return was; }
};

// The list's own page (group 0: its groups, and the cheats that stand in none) or one of its groups
struct List final : Sheet {
	const uint32_t group; const int count; const size_t bytes;     // so many lines it has to have, with so many bytes of names
	const std::u16string game = name;
	Lines mine; Head myHead; const bool first;         // first: its lines are those that are kept
	Lines &l = first ? of.first : mine; Head &head = first ? of.head : myHead;
	bool came = false;
	std::u16string note; int noteOf = -1, rested = -1; // the note is read when the list has come to rest

	List(const std::shared_ptr<Known> &k, std::u16string gameName, std::u16string t, uint32_t gr, int n, size_t b) : Sheet(k, std::move(gameName)), group(gr), count(n), bytes(b), first(gr == (k->only() ? k->group : 0)) { title = std::move(t); }
	~List() { if (first && l.size > Keep) l.drop(); }

	void comes() override {
		if (came) return;
		came = true;
		if (const std::string *bad = of.damaged ? &STR_CH_DAMAGED : l.block ? nullptr : load()) { l.drop(); name = pageWords(*bad); return; }     // a message: the box alone
		if (!group) return;                            // the group's own name goes up into the title box. Beside it: its note, or that only one can be on, or the game
		const std::u16string n = pageWords(std::to_string(l.count));
		title = tileNamed(u"%s", clean(head.title.c_str()), l.count > 4 ? 180 - TileHost::wide(n + u" / " + n, true) : 188);
		name = !head.note.empty() ? head.note : head.one ? pageWords(STR_CH_ONE) : game;
	}
	const std::string *load() {
		const size_t need = count * Lines::wide(!group) + bytes;
		if (need > Most || !l.make(need, !group)) return &STR_CH_NO_MEMORY;
		Known::Card card(of.start, of.size, "rb");
		if (!card) return &STR_CH_NO_MEMORY;
		Fill fill{l, group ? &head : nullptr};
		for (CheatListWalk w = group ? CheatListWalk(card.list, group) : CheatListWalk(card.list);;) {
			const CheatListWalk::Met m = w.next();
			fill.take(card.list, w, m);
			if (m == CheatListWalk::Damaged || fill.full) return &STR_CH_DAMAGED;
			if (m == CheatListWalk::End) return l.count == count ? nullptr : &STR_CH_DAMAGED;
		}
	}
	int lines() override { return l.count; }
	void line(int i, TileLine &to) override {
		const Lines::Line &at = l[i];
		to.word = clean(l.name(i));
		if (l.isGroup(i)) {
			const unsigned some = at.some, many = at.many;
			char t[48]; snprintf(t, sizeof t, some ? STR_TP_NUMBER_ON.c_str() : "%d", some ? some : many);
			to.value = pageWords(t); to.on = some; to.does = pageWords(STR_TP_OPEN);
		} else onOff(to, at.place & Lines::On);
		if (i == whyAt) to.say = why;
		else if (at.place & Lines::Note) to.say = i == noteOf ? note : u" ";     // not the game's name first and the note a moment later
	}
	void rests(int i) override { Sheet::rests(i); rested = i; }
	bool pass() override {
		const bool was = Sheet::pass();
		if (rested < 0 || rested >= l.count || rested == noteOf || !(l[rested].place & Lines::Note)) return was;
		noteOf = rested; note.clear();
		Known::Card card(of.start, of.size, "rb");
		if (!card) return was;
		if (const size_t at = card.list.pastText((l[noteOf].place & Lines::Place) + 4)) note = noteAt(card.list, at);
		return true;
	}
	TileGo press(int i) override {
		if (!l.isGroup(i)) { turn(i, l[i].place & Lines::On ? -1 : 1); return {}; }
		return TileGo::open(std::unique_ptr<TileSheet>(new (std::nothrow) List(own, game, tileNamed(u"%s", clean(l.name(i))), l[i].place & Lines::Place, l[i].many, l[i].deep)));
	}
	bool turn(int i, int by) override {
		const bool to = by > 0; const uint32_t at = l[i].place & Lines::Place, one = head.one ? group : 0;
		if (l.isGroup(i) || to == bool(l[i].place & Lines::On)) return false;
		const Known::Turned what = of.turn(at, one, to);
		tried(i, what);
		if (first) return true;                        // these lines have been told
		if (what == Known::Done) l.changed(at, one, to);
		else if (what == Known::Failed) if (Known::Card card(of.start, of.size, "rb"); card) { l.clear(); Known::marks(CheatListWalk(card.list, group), [&](const CheatListWalk &w) { l.sees(w.at); }); }
		return true;
	}
};
std::unique_ptr<TileSheet> all(const std::shared_ptr<Known> &k, std::u16string game, const std::string &title) {
	return std::unique_ptr<TileSheet>(new (std::nothrow) List(k, std::move(game), pageWords(title), k->only() ? k->group : 0, k->only() ? k->cheats : k->lines, k->only() ? k->deep : k->names));
}

struct Plain final : Sheet {
	PlainCheats &plain = *of.plain;
	Plain(const std::shared_ptr<Known> &k, std::u16string game) : Sheet(k, std::move(game)) { title = pageWords(STR_CHEATS); }
	int all() const { return plain.count(); }          // the last line
	int lines() override { return plain.count() + 1; }
	void line(int i, TileLine &to) override {
		if (i == all()) { to.word = pageWords(STR_CH_ALL); to.value = pageWords(std::to_string(of.cheats)); to.does = pageWords(STR_TP_OPEN); return; }
		to.word = pageWords(plain.words(i)); onOff(to, plain.on(i));
		if (i == whyAt) to.say = why;
	}
	TileGo press(int i) override {
		if (i == all()) return TileGo::open(::all(own, name, STR_CH_ALL));
		turn(i, plain.on(i) ? -1 : 1); return {};
	}
	bool turn(int i, int by) override {
		if (i == all() || plain.on(i) == (by > 0)) return false;
		tried(i, of.turn(plain.row(i).at, plain.row(i).folder, by > 0));
		return true;
	}
};
} // namespace

bool CheatPages::ahead(const std::string &path) {
	if (kept && kept->poor && kept->path == path) return true;     // not again and again while there is no memory
	const std::shared_ptr<Known> k = known(path);
	return !k || k->step();
}
void CheatPages::forget() { kept.reset(); }
int CheatPages::on(const std::string &path) {
	const std::shared_ptr<Known> k = known(path);
	if (!k) return -1;
	while (k->stage <= Known::Count) k->step();
	return k->damaged ? 0 : k->lines ? int(k->on) : -1;        // damaged: the page says so
}
std::unique_ptr<TileSheet> CheatPages::page(const std::string &path, std::u16string game) {
	const std::shared_ptr<Known> k = known(path);
	if (!k) return nullptr;
	while (!k->step()) {}
	if (!k->lines && !k->damaged) return nullptr;
	if (k->plain) return std::unique_ptr<TileSheet>(new (std::nothrow) Plain(k, std::move(game)));
	return all(k, std::move(game), STR_CHEATS);
}
#endif
