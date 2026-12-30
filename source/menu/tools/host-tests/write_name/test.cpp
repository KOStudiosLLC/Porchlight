// Writing a name on the lower screen (romsel_dsimenutheme/arm9/source/pages/writeName.h), with today's keyboard and the card's own planner beside it.
#define WIDE_TILES
#include "pages/writeName.cpp"
#include "navRenameModel.h"
#include "navFileOpsCard.h"
#include "navFileOpsSession.h"
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <random>
#include <set>
#include <unistd.h>
using namespace WriteName;
static const char *test = "";
static int failed = 0;                                       // the first dozen are named
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s\n", test, __LINE__, #c); if (++failed == 12) exit(1); } } while (0)
struct Card : Source {
	std::vector<std::string> in, by; std::u16string lacks; int per = 5;
	int inside() override { return in.size(); }
	std::string_view insideName(int i) override { return in[i]; }
	int beside() override { return by.size(); }
	std::string_view besideName(int i) override { return by[i]; }
	bool drawn(char16_t c) override { return lacks.find(c) == lacks.npos; }
	int wide(std::u16string_view s) override { return int(s.size()) * per; }
};
static Start folder(const char *name) { Start s; s.name = name; s.usual = "Best Later Family Kids Farm Holiday"; return s; }
static Start game(const char *name) { Start s = folder(name); s.game = true; return s; }
static void rest(Writer &w, int n = 1) { while (n--) { w.keys(0, 0, 0); while (w.pass() != Did::Nothing) {} } }
static Did tap(Writer &w, unsigned k) { rest(w); w.keys(k, 0, 0); Did d = w.pass(); while (w.pass() != Did::Nothing) {} rest(w); return d; }
static Did pen(Writer &w, const Key &k) { rest(w); w.keys(KEY_TOUCH, k.x() + k.width() / 2, k.y() + k.height() / 2); Did d = w.pass(); w.keys(0, 0, 0); const Did e = w.pass(); rest(w); return d == Did::Nothing ? e : d; }
static bool find(const Writer &w, Kind kind, char16_t c, Key &to) { for (Key k = w.at(0, 0); k.wide; k = w.next(k)) if (k.kind == kind && (kind != Kind::Letter || k.letter == c)) { to = k; return true; } return false; }
static Key key(const Writer &w, Kind kind, char16_t c = 0) { Key k; if (!find(w, kind, c, k)) { printf("FAILED %s: no such key\n", test); exit(1); } return k; }
static void type(Writer &w, std::u16string_view s) {          // with the pen, as a person would: capitals and signs only asked for where the keys do not show them
	for (const char16_t c : s) {
		if (c == u' ') { CHECK(pen(w, key(w, Kind::Space)) == Did::Write); continue; }
		Key k;
		if (!find(w, Kind::Letter, c, k)) { const bool letter = isLetter(c); if (letter == w.signs()) pen(w, key(w, Kind::Signs)); if (!find(w, Kind::Letter, c, k)) pen(w, key(w, Kind::Capital)); k = key(w, Kind::Letter, c); }
		CHECK(pen(w, k) == Did::Write);
	}
}
static std::string got(Writer &w) { return tap(w, KEY_START) == Did::Done && w.state() == Writer::Finished ? w.name() : w.state() == Writer::Left ? "(left)" : "(no)"; }
static bool offered(const Writer &w, const char16_t *s) { for (int i = 0; i < w.words(); ++i) if (w.word(i) == s) return true; return false; }

static void keysStand(Card &c) {
	test = "today's letters, and none the card refuses";
	Writer w(c, folder("Old")); std::set<std::string> mine; type(w, u"a");
	for (int turn = 0; turn < 4; ++turn) { for (Key k = w.at(0, 0); k.wide; k = w.next(k)) if (k.kind == Kind::Letter) { CHECK(w.usable(k)); mine.insert(to8(std::u16string(1, k.letter))); CHECK(NavFileOps::checkNewName("a" + to8(std::u16string(1, k.letter)) + "b") == NavFileOps::NameProblem::None); } tap(w, turn == 1 ? KEY_L : KEY_X); }
	for (const bool caps : {false, true}) for (const bool signs : {false, true}) for (const auto &k : NavRename::keys(caps, signs, {"x"}, "", ""))
		if (k.kind == NavRename::Letter && NavFileOps::checkNewName("a" + k.label + "b") == NavFileOps::NameProblem::None) CHECK(mine.count(k.label));
	test = "every key is reached and the way back is the way there";
	Writer r(c, folder("Old")); std::set<std::pair<int, int>> been; std::deque<Writer> todo{r};
	while (!todo.empty()) {
		Writer at = todo.front(); todo.pop_front(); if (!been.insert({at.row(), at.col()}).second) continue;
		for (const auto &[go, back] : std::map<unsigned, unsigned>{{KEY_LEFT, KEY_RIGHT}, {KEY_RIGHT, KEY_LEFT}, {KEY_UP, KEY_DOWN}, {KEY_DOWN, KEY_UP}}) {
			Writer to = at; if (tap(to, go) == Did::Bump) continue;
			Writer home = to; tap(home, back); const Key a = at.at(at.row(), at.col()), b = home.at(home.row(), home.col()); CHECK(a.row == b.row && a.col == b.col);
			if (go == KEY_UP || go == KEY_DOWN) CHECK(home.col() == at.col());
			todo.push_back(to);
		}
	}
	std::set<std::pair<int, int>> all, keys; for (Key k = r.at(0, 0); k.wide; k = r.next(k)) all.insert({k.row, k.col});
	for (const auto &b : been) { const Key k = r.at(b.first, b.second); keys.insert({k.row, k.col}); } CHECK(all == keys && all.size() == size_t(26 + 6 + r.words()));
	test = "the pen: nothing between two keys, none smaller than 16";
	for (Key k = r.at(0, 0); k.wide; k = r.next(k)) { CHECK(k.width() >= 16 && k.height() >= 16 && k.x() >= 0 && k.x() + k.width() <= 256 && k.y() > 42 && k.y() + k.height() <= 168); }
	for (int y = KeysY; y < KeysY + RowStep * Rows - 3; ++y) for (int x = KeysX; x < KeysX + 238; ++x) { Writer p = r; rest(p, 14); p.keys(KEY_TOUCH, x, y); p.pass(); bool on = false; for (Key k = p.at(0, 0); k.wide; k = p.next(k)) on |= p.penOn(k); CHECK(on); if (x % 7) x += 3; }
}
static void penWays(Card &c) {
	test = "the pen writes what it is lifted from"; Writer w(c, folder("Old")); rest(w); const Key q = key(w, Kind::Letter, u'Q'), e = key(w, Kind::Letter, u'E');
	w.keys(KEY_TOUCH, q.x() + 4, q.y() + 4); CHECK(w.pass() == Did::Nothing && w.penOn(q) && w.text().empty()); w.keys(KEY_TOUCH, e.x() + 4, e.y() + 4); w.pass(); CHECK(w.penOn(e) && !w.penOn(q));
	w.keys(0, 0, 0); CHECK(w.pass() == Did::Write && w.text() == u"E" && w.at(w.row(), w.col()).col == e.col);
	w.keys(KEY_TOUCH, q.x() + 4, q.y() + 4); w.pass(); w.keys(KEY_TOUCH, q.x() + 4, 20); w.pass(); w.keys(0, 0, 0); CHECK(w.pass() == Did::Nothing && w.text() == u"E");       // drawn away: nothing
	w.keys(KEY_TOUCH, 128, 20); w.pass(); w.keys(KEY_TOUCH, q.x() + 4, q.y() + 4); w.pass(); w.keys(0, 0, 0); CHECK(w.pass() == Did::Nothing && w.text() == u"E");                // begun beside the keys: nothing
	test = "the pen held on [erase]"; type(w, u"very long word"); const Key del = key(w, Kind::Erase); size_t was = w.text().size(); w.keys(KEY_TOUCH, del.x() + 9, del.y() + 9); CHECK(w.pass() == Did::Erase && w.text().size() == was - 1);
	for (int i = 0; i < 17; ++i) { w.keys(KEY_TOUCH, del.x() + 9, del.y() + 9); CHECK(w.pass() == Did::Nothing); } for (int i = 0; i < 300; ++i) { w.keys(KEY_TOUCH, del.x() + 9, del.y() + 9); w.pass(); } CHECK(w.text().empty()); w.keys(0, 0, 0); w.pass(); CHECK(w.state() == Writer::Open && w.text().empty());
}
static void padWays(Card &c) {
	test = "a key held from before counts for nothing"; { Writer w(c, folder("Old")); for (int i = 0; i < 200; ++i) { w.keys(KEY_A | KEY_B | KEY_START | KEY_RIGHT, 0, 0); CHECK(w.pass() == Did::Nothing); } CHECK(w.state() == Writer::Open && w.text().empty()); rest(w); CHECK(tap(w, KEY_B) == Did::Back && w.state() == Writer::Left && w.name() == "Old"); }
	test = "a held direction"; { Writer w(c, folder("Old")); rest(w); int steps = 0, first = 0; const int from = w.col(); for (int i = 0; i < 120; ++i) { w.keys(KEY_RIGHT, 0, 0); if (w.pass() == Did::Step && ++steps == 2) first = i; } CHECK(first == 18 && w.col() == 10 && steps == 10 - from); w.keys(0, 0, 0); w.pass(); tap(w, KEY_RIGHT); CHECK(w.col() == 0); tap(w, KEY_LEFT); CHECK(w.at(w.row(), w.col()).kind == Kind::Done); }      // stops at the edge; a new press goes round
	test = "A and a direction in the same refresh"; { Writer w(c, folder("Old")); const Key k = w.at(w.row(), w.col()); w.keys(0, 0, 0); w.pass(); w.keys(KEY_A | KEY_LEFT, 0, 0); CHECK(w.pass() == Did::Write && w.text() == std::u16string(1, k.letter) && w.col() == k.col - 1); }
	test = "no press is lost while the menu stands still"; { Writer w(c, folder("Old")); rest(w); w.keys(KEY_A, 0, 0); for (int i = 0; i < 40; ++i) w.keys(0, 0, 0); w.keys(KEY_START, 0, 0); while (w.pass() != Did::Nothing) {} CHECK(w.state() == Writer::Finished && w.name().size() == 1); }
}
static void writing(Card &c) {
	test = "capitals by themselves";
	for (const auto &[s, asks] : std::map<std::u16string, int>{{u"Cozy Farm", 0}, {u"RPG", 1}, {u"Long RPGs", 2}, {u"Yu-Gi-Oh", 0}, {u"D.I.Y. Games", 0}, {u"Mario & Kirby", 0}, {u"Games for Two", 1}, {u"WarioWare", 1}}) {
		Writer w(c, folder("Old")); int asked = 0;
		for (const char16_t ch : s) { if (ch == u' ') { tap(w, KEY_R); continue; } if (isLetter(ch) == w.signs()) tap(w, KEY_L); if (isLetter(ch) && isCapital(ch) != w.capital()) { tap(w, KEY_X); ++asked; } CHECK(pen(w, key(w, Kind::Letter, ch)) == Did::Write); }
		if (asked != asks) printf("%s: asked %d\n", to8(s).c_str(), asked);
		CHECK(w.text() == s && asked == asks); CHECK(got(w) == to8(s));
	}
	test = "taking back"; { Writer w(c, folder("Cozy & Life")); CHECK(w.backLeaves()); type(w, u"Fa"); CHECK(!w.backLeaves()); tap(w, KEY_B); CHECK(w.text() == u"F"); tap(w, KEY_B); CHECK(w.text().empty() && w.backLeaves() && w.lines(190, 2, [](std::u16string_view s) { return int(s.size()) * 8; }).old && w.capital()); CHECK(tap(w, KEY_B) == Did::Back && w.state() == Writer::Left && w.name() == "Cozy & Life"); }
	{ Writer w(c, folder("Old")); type(w, u"A long one"); for (int i = 0; i < 600; ++i) { w.keys(KEY_B, 0, 0); while (w.pass() != Did::Nothing) {} } CHECK(w.state() == Writer::Open && w.text().empty()); rest(w); CHECK(tap(w, KEY_B) == Did::Back); }                                                 // held, it never leaves
	test = "going on behind the old name"; { Writer w(c, folder("Zelda")); CHECK(tap(w, KEY_R) == Did::Write && w.text() == u"Zelda "); tap(w, KEY_B); CHECK(w.text().empty()); tap(w, KEY_R); type(w, u"Two"); CHECK(got(w) == "Zelda Two"); }
	{ Writer w(c, folder("Zeldaa")); CHECK(pen(w, key(w, Kind::Erase)) == Did::Erase && w.text() == u"Zelda"); CHECK(got(w) == "Zelda"); }
	{ Writer w(c, folder("Cafe\xCC\x81")); pen(w, key(w, Kind::Erase)); CHECK(w.text() == u"Caf"); } { Writer w(c, folder("ab\xF0\x9F\x99\x82")); pen(w, key(w, Kind::Erase)); CHECK(w.text() == u"ab"); }                  // a letter with its accent, a sign of two halves: whole
	test = "signs go back to letters with the space"; { Writer w(c, folder("Old")); type(w, u"100 G"); CHECK(!w.signs() && w.text() == u"100 G"); }
	test = "a name does not begin with a dot, a space or _"; { Writer w(c, folder("")); CHECK(!w.usable(key(w, Kind::Space))); tap(w, KEY_L); CHECK(!w.usable(key(w, Kind::Letter, u'.')) && !w.usable(key(w, Kind::Letter, u'_')) && w.usable(key(w, Kind::Letter, u'-'))); CHECK(pen(w, key(w, Kind::Letter, u'.')) == Did::Bump && w.text().empty()); }
}
static void accents(Card &c) {
	test = "accents"; { Writer w(c, folder("Old")); CHECK(!w.usable(key(w, Kind::Form))); type(w, u"Poke"); CHECK(w.at(1, 9).letter == u'é' && tap(w, KEY_Y) == Did::Turn && w.text() == u"Poké"); type(w, u"mon"); CHECK(got(w) == "Pokémon"); }
	for (const auto &[l, s] : std::map<std::string, std::u16string>{{"de", u"aäoöuüsß"}, {"fr", u"eécç"}, {"pl", u"aąeęlł"}, {"tr", u"iıgğsş"}, {"es", u"nñ"}, {"pt-BR", u"aã"}, {"cs", u"eě"}, {"hu", u"oó"}, {"en", u"eé"}})
		for (size_t i = 0; i < s.size(); i += 2) { Start st = folder("Old"); st.language = l; Writer w(c, st); tap(w, KEY_X); type(w, std::u16string_view(s).substr(i, 1)); CHECK(w.at(1, 9).letter == s[i + 1]); }
	{ Writer w(c, folder("Old")); for (const char16_t b : std::u16string(u"aAeEiIoOuUcCnNsSzZyYdDgGkKlLrRtT")) { std::set<char16_t> seen; type(w, std::u16string_view(&b, 1)); while (seen.insert(w.text().back()).second) { CHECK(isCapital(w.text().back()) == isCapital(b)); CHECK(tap(w, KEY_Y) == Did::Turn); } CHECK(w.text().back() == b && seen.size() > 1); tap(w, KEY_B); } type(w, u"b"); CHECK(tap(w, KEY_Y) == Did::Bump); }      // round, and back to the letter
	test = "what the letters in use do not have is not there"; { Card few = c; few.lacks = u"éÉ&"; Writer w(few, folder("Old")); type(w, u"e"); CHECK(w.at(1, 9).letter == u'è'); tap(w, KEY_L); CHECK(!w.usable(key(w, Kind::Letter, u'&'))); }
}
static void offers(Card &c) {
	test = "the words offered";
	Card k = c; k.in = {"1234 - Mario Kart DS (USA).nds", "Mario Party DS (Europe) (En,Fr).nds", "New Super Mario Bros..nds"}; k.by = {"..", "Cozy & Life", "Mario & Luigi - Partners in Time.nds", "Nora and the Time Studio - The Witch of the Mist Forest.nds", "Pokémon Diamond.nds", "5486_-_Batman_The_Brave_and_the_Bold_USA_NDS-GROUP.nds"};
	{ Writer w(k, folder("Old")); CHECK(w.words() == 4 && w.word(0) == u"Mario" && !offered(w, u"1234") && !offered(w, u"USA")); rest(w, 20); for (int i = 0; i < 3 && w.row() != WordRow; ++i) tap(w, KEY_DOWN); while (w.at(WordRow, w.col()).col) tap(w, KEY_LEFT); CHECK(tap(w, KEY_A) == Did::Word && w.text() == u"Mario "); rest(w, 20); CHECK(offered(w, u"Kart") && offered(w, u"& Luigi") && !offered(w, u"Mario"));
	  tap(w, KEY_B); CHECK(w.text().empty()); }                 // one press takes the word back
	{ Writer w(k, folder("Old")); type(w, u"The Witch o"); rest(w, 20); CHECK(offered(w, u"of the Mist")); }
	{ Writer w(k, folder("Old")); type(w, u"pok"); rest(w, 20); CHECK(w.word(0) == u"Pokémon"); pen(w, w.at(WordRow, 0)); CHECK(w.text() == u"Pokémon "); type(w, u"."); CHECK(w.text() == u"Pokémon."); tap(w, KEY_R); type(w, u"!"); CHECK(w.text() == u"Pokémon. !"); }
	{ Writer w(k, folder("Old")); type(w, u"Pokemon"); rest(w, 20); CHECK(w.words() >= 1 && w.word(0) == u"Pokémon"); }          // written without its accent
	{ Writer w(k, folder("Old")); type(w, u"b"); rest(w, 20); CHECK(offered(w, u"Bros") && offered(w, u"Batman") && offered(w, u"Best")); }
	{ Writer w(k, folder("Old")); type(w, u"Mario"); tap(w, KEY_R); tap(w, KEY_R); CHECK(w.text() == u"Mario "); }
	{ Writer w(k, folder("Old")); type(w, u"M"); rest(w, 20); pen(w, w.at(WordRow, 0)); CHECK(w.text() == u"Mario "); CHECK(tap(w, KEY_R) == Did::Write && w.text() == u"Mario "); }      // the space it has given is not written twice
	test = "a press from before the words does not take one"; { Writer w(k, folder("Old")); type(w, u"M"); rest(w, 20); while (w.row() != WordRow) tap(w, KEY_DOWN); while (w.at(WordRow, w.col()).col) tap(w, KEY_LEFT); CHECK(tap(w, KEY_A) == Did::Word); const std::u16string one = w.text(); CHECK(tap(w, KEY_A) == Did::Nothing && w.text() == one); rest(w, 20); CHECK(tap(w, KEY_A) == Did::Word && w.text() != one); }
	test = "whole names, as today's keyboard offers them"; { Start s = folder("New folder"); s.whole = NavRename::suggestions("New folder", {"Mario Kart DS", "Mario Party DS"}, {".nds", ".nds"}); Writer w(k, s); CHECK(w.row() == WordRow && w.word(0) == u"Mario" && w.word(1) == u"Nintendo DS" && w.word(2) == u"Favorites" && !offered(w, u"New folder")); rest(w, 1); CHECK(tap(w, KEY_A) == Did::Word && w.at(w.row(), w.col()).kind == Kind::Done); CHECK(tap(w, KEY_A) == Did::Done && w.name() == "Mario"); }
	test = "a long one gets the room it needs"; { Start s = game("5486_-_Batman.nds"); s.whole = {nameFrom("Batman:\nThe Brave and the Bold\nWarner")}; Writer w(k, s); CHECK(w.word(0) == u"Batman - The Brave and the Bold" && w.words() == 1 && w.at(WordRow, 7).wide == 12); }
	for (int per : {5, 6, 8}) { Card v = k; v.per = per; Writer w(v, folder("Old")); for (const char16_t *s : {u"", u"M", u"B", u"P", u"N", u"S"}) { Writer x = w; type(x, s); rest(x, 20); for (int i = 0; i < x.words(); ++i) CHECK(int(x.word(i).size()) * per <= x.at(WordRow, i * Cols / x.words()).width() - 2 * WordPad || x.words() == 1); } }
}
static void comesOut(Card &c) {
	Card k = c; k.by = {"..", "Favourites", "Old", "Zelda.nds", "Tetris.nds", "B\xC3\xA4r"};
	test = "what comes out"; { Writer w(k, folder("Old")); type(w, u"New Super Mario Bros."); CHECK(got(w) == "New Super Mario Bros"); } { Writer w(k, game("Tetris.nds")); CHECK(to8(w.lines(200, 2, [](std::u16string_view s) { return int(s.size()); }).line[0]) == "Tetris"); type(w, u"New Super Mario Bros. "); CHECK(got(w) == "New Super Mario Bros..nds"); }
	{ Writer w(k, folder("Old")); CHECK(got(w) == "(left)"); } { Writer w(k, folder("Old")); type(w, u"Old"); CHECK(got(w) == "(left)"); } { Writer w(k, folder("Old")); type(w, u"OLD"); CHECK(got(w) == "OLD"); }
	{ Start s = folder("New folder"); s.fresh = true; Writer w(k, s); CHECK(got(w) == "New folder"); Writer b(k, s); rest(b); tap(b, KEY_B); CHECK(b.state() == Writer::Left); }
	test = "taken, or kept for others"; for (const auto &[n, why] : std::map<std::u16string, Why>{{u"favourites", Why::Taken}, {u"BÄR", Why::Taken}, {u"Saves", Why::Kept}, {u"Con", Why::Kept}, {u"Com1", Why::Kept}, {u"Zelda", Why::None}, {u"Favourite", Why::None}})
		{ Writer w(k, folder("Old")); for (const char16_t ch : n) { if (ch == u'Ä') { type(w, u"A"); while (w.text().back() != u'Ä') tap(w, KEY_Y); } else type(w, std::u16string_view(&ch, 1)); } CHECK(w.why() == why && w.usable(key(w, Kind::Done)) == (why == Why::None)); if (why != Why::None) { CHECK(tap(w, KEY_START) == Did::Bump && w.state() == Writer::Open); tap(w, KEY_B); CHECK(w.why() == Why::None || n == u"Com1"); } }
	{ Writer w(k, game("Tetris.nds")); type(w, u"Zelda"); CHECK(w.why() == Why::Taken); } { Card z = k; z.by.push_back("Mario.gba"); Writer w(z, game("Tetris.nds")); type(w, u"Mario"); CHECK(w.why() == Why::Taken); }       // two games of one name share their saves
	{ Writer w(k, folder("Old")); type(w, u"Other"); CHECK(got(w) == "Other"); w.refused(); CHECK(w.why() == Why::Refused && w.state() == Writer::Open && w.text() == u"Other"); type(w, u"s"); CHECK(w.why() == Why::None && got(w) == "Others"); }
	test = "a game's own title as a name"; for (const auto &[t, n] : std::map<std::string, std::string>{{"The Legend of Zelda:\nSpirit Tracks\nNintendo", "The Legend of Zelda - Spirit Tracks"}, {"Mario Kart DS\nNintendo", "Mario Kart DS"}, {"Tetris", "Tetris"}, {"WHO?\nA/B \"C\"\nX", "WHO A-B 'C'"}, {"Pok\xC3\xA9mon\xE2\x84\xA2\nPearl\nN", "Pok\xC3\xA9mon Pearl"}, {"...\nX", ""}, {"", ""}, {"_a:b\n", "a-b"}}) { if (nameFrom(t) != n) printf("[%s]\n", nameFrom(t).c_str()); CHECK(nameFrom(t) == n); }
}
static void longest(Card &c, NavFileOps::CardIo &io) {
	using namespace NavFileOps;
	test = "the longest name"; const std::string dir = "sd:/roms/nds/Zelda and Adventure"; for (const char *d : {"sd:", "sd:/roms", "sd:/roms/nds", dir.c_str()}) CHECK(io.makeDir(d) == Err::Ok);
	CHECK(io.makeDir(dir + "/Old") == Err::Ok && io.makeDir(dir + "/Old/Inner folder") == Err::Ok && io.makeDir(dir + "/saves") == Err::Ok);
	for (const char *f : {"/Game.nds", "/saves/Game.sav", "/saves/Game.sav9", "/Old/Inside.nds"}) CHECK(io.create(dir + f, "x") == Err::Ok);
	Context ctx; ctx.files = NoteFiles::on("sd:"); ctx.gameExtensions = {".nds"};
	for (const bool file : {false, true}) for (const char16_t *part : {u"a", u"é"}) {
		Start s = file ? game("Game.nds") : folder("Old"); s.room = roomFor(dir, file, file ? 0 : int(std::string("Inner folder").size())); Writer w(c, s);
		while (!w.full()) { type(w, part[0] == u'a' ? u"a" : u"e"); if (part[0] != u'a') tap(w, KEY_Y); }
		const std::u16string was = w.text(); for (Key k = w.at(0, 0); k.wide; k = w.next(k)) if (k.kind == Kind::Letter) CHECK(!w.usable(k)); CHECK(!w.usable(key(w, Kind::Space)) && pen(w, key(w, Kind::Letter, u'a')) == Did::Bump && w.text() == was);
		const std::string n = got(w); CHECK(int(n.size()) == s.room || (part[0] != u'a' && int(n.size()) == s.room - 1)); const auto out = Planner(io, ctx).rename(dir, s.name, n); if (out.refusal) printf("%s\n", say(out.refusal).c_str()); CHECK(!out.refusal);
	}
	{ Start s = folder("Old"); s.room = 1000; Writer w(c, s); while (!w.full()) type(w, u"a"); CHECK(w.text().size() == 255); }
	{ Start s = folder("Old"); s.room = roomFor(dir + dir + dir + dir + dir + dir + dir + dir, false); Writer w(c, s); CHECK(s.room < 1 && w.full() && w.words() == 0); }
}
static void inTheBox() {
	test = "the name in the title box"; const auto wide = [](std::u16string_view s) { int n = 0; for (const char16_t ch : s) n += ch == u'i' || ch == u'l' || ch == u'.' ? 3 : ch == u' ' ? 4 : ch == u'm' || ch == u'W' ? 11 : 8; return n; }; Card c; std::mt19937 r(7);
	for (int k = 0; k < 4000; ++k) {
		std::string s; const int n = 1 + r() % 70; for (int i = 0; i < n; ++i) s += (r() % 6 || s.empty() || s.back() == ' ') ? "abilmWoe"[r() % 8] : ' ';
		const int width = 60 + r() % 180, most = 1 + r() % 2;
		for (const bool old : {false, true}) {
			Writer w(c, folder(old ? s.c_str() : "Old")); if (!old) { Writer u(c, folder((s + "x").c_str())); while (u.text() != to16(s)) CHECK(pen(u, key(u, Kind::Erase)) == Did::Erase); w = u; }
			const Lines l = w.lines(width, most, wide); std::u16string all, want = to16(s); CHECK(l.old == old && l.count >= 1 && l.count <= most);
			for (int i = 0; i < l.count; ++i) { std::u16string x = l.line[i]; while (!x.empty() && x.back() == u' ') x.pop_back(); CHECK(wide(x) <= width); all += l.line[i]; }
			const auto dense = [](std::u16string x) { x.erase(std::remove(x.begin(), x.end(), u' '), x.end()); return x; }; all = dense(all); want = dense(want);
			if (!l.cut) CHECK(all == want); else if (old) CHECK(all.size() > 3 && all.substr(all.size() - 3) == u"..." && want.compare(0, all.size() - 3, all, 0, all.size() - 3) == 0); else CHECK(all.compare(0, 3, u"...") == 0 && want.size() >= all.size() - 3 && want.compare(want.size() - (all.size() - 3), std::u16string::npos, all, 3, std::u16string::npos) == 0);
		}
	}
}
static void anything(Card &c) {
	test = "200,000 refreshes of anything"; std::mt19937 r(20261225); const unsigned all[] = {KEY_A, KEY_B, KEY_START, KEY_X, KEY_Y, KEY_L, KEY_R, KEY_SELECT, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_TOUCH, KEY_A, KEY_LEFT, KEY_RIGHT, KEY_DOWN, KEY_TOUCH};
	Card k = c; k.in = {"Mario Kart DS.nds", "\xFF\xC3", "", "(USA).nds", "....", "1234 - "}; k.by = {"..", "Old", "The Legend of Zelda - Phantom Hourglass (USA) (En,Fr,Es).nds", "Pok\xC3\xA9mon.nds", "\xE3\x83\x9D\xE3\x82\xB1\xE3\x83\xA2\xE3\x83\xB3.nds", "a_b_c-d.e'f.nds"};
	int finished = 0;
	for (int g = 0; g < 200; ++g) {
		Start s = g % 2 ? game("Old.nds") : folder(g % 3 ? "Old" : "\xE3\x83\x9D\xE3\x82\xB1\xE3\x83\xA2\xE3\x83\xB3"); s.room = 5 + r() % 60; s.fresh = g % 5 == 0; s.language = g % 4 ? "de" : "tr"; if (g % 3 == 1) s.whole = {"Nintendo DS", "Old", "A/B", "saves", ""}; Writer w(k, s);
		unsigned pad = 0; int x = 0, y = 0;
		for (int i = 0; i < 1000 && w.state() == Writer::Open; ++i) {
			if (r() % 3 == 0) pad ^= all[r() % (sizeof all / sizeof *all)];
			if (r() % 4 == 0) pad = 0;
			if (r() % 20) pad &= ~KEY_START;
			if (r() % 5 == 0) { x = r() % 256; y = r() % 192; }
			w.keys(pad, x, y); if (r() % 5 == 0) continue; w.pass(1 + r() % 4);
			const Key at = w.at(w.row(), w.col()); CHECK(w.row() >= 0 && w.row() <= WordRow && w.col() >= 0 && w.col() < Cols && at.wide); int n = 0, cols = 0; for (Key q = w.at(0, 0); q.wide; q = w.next(q)) { ++n; cols += q.wide; w.usable(q); } CHECK(n == 32 + w.words() && cols == 12 * (3 + (w.words() > 0)));
			CHECK(w.text().empty() || (w.text()[0] != u' ' && w.text()[0] != u'.' && w.text()[0] != u'_')); w.lines(190, 2, [](std::u16string_view v) { return int(v.size()) * 7; });
		}
		if (w.state() == Writer::Finished) { ++finished; const std::string n = w.name(); CHECK(NavFileOps::checkNewName(n) == NavFileOps::NameProblem::None && (n == s.name || int(n.size()) <= s.room) && !sameName(n, "..")); if (s.game) CHECK(n.size() > 4 && n.substr(n.size() - 4) == ".nds"); } else CHECK(w.name() == s.name);
	}
	CHECK(finished > 20);
}
// ---- today's presses and these: the shortest way from key to key, words taken where that is shorter
static int walk(const std::vector<NavRename::Key> &k, int from, int to) { std::vector<int> d(k.size(), -1); std::deque<int> q{from}; d[from] = 0; while (!q.empty()) { const int a = q.front(); q.pop_front(); if (a == to) return d[a]; for (const auto &[x, y] : std::vector<std::pair<int, int>>{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) { const int b = NavRename::move(k, a, x, y); if (d[b] < 0) { d[b] = d[a] + 1; q.push_back(b); } } } return 999; }
static int today(const std::u16string &name) {
	NavRename::Editor e({"Old"}); int n = 0, at = 0; const auto keys = [&]() { return NavRename::keys(e.caps, e.symbols, e.names, "", ""); };
	const auto go = [&](int to) { n += walk(keys(), at, to) + 1; at = to; e.activate(keys()[to]); };
	const auto find = [&](NavRename::Kind kind, const std::string &l) { const auto k = keys(); for (size_t i = 0; i < k.size(); ++i) if (k[i].kind == kind && (l.empty() || k[i].label == l)) return int(i); return -1; };
	for (const char16_t c : name) { if (c == u' ') { go(find(NavRename::Space, "")); continue; } const std::string l = to8(std::u16string(1, c)); if (isLetter(c) == e.symbols) go(find(NavRename::Symbols, "")); if (find(NavRename::Letter, l) < 0) { e.caps = !e.caps; ++n; } const int to = find(NavRename::Letter, l); if (to < 0) return -1; go(to); }
	return n + 1;                                              // Y: Rename
}
static int steps(const Writer &w, int row, int col) { std::map<std::pair<int, int>, int> d; std::deque<Writer> q{w}; d[{w.row(), w.col()}] = 0; while (!q.empty()) { Writer a = q.front(); q.pop_front(); const int n = d[{a.row(), a.col()}]; const Key k = a.at(a.row(), a.col()); if (k.row == row && col >= k.col && col < k.col + k.wide) return n; for (const unsigned p : {KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN}) { Writer b = a; tap(b, p); if (d.insert({{b.row(), b.col()}, n + 1}).second) q.push_back(b); } } return 999; }
static void goTo(Writer &w, int row, int col) { while (true) { const Key k = w.at(w.row(), w.col()); if (k.row == row && col >= k.col && col < k.col + k.wide) return; const int n = steps(w, row, col); for (const unsigned p : {KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN}) { Writer b = w; tap(b, p); if (steps(b, row, col) < n) { w = b; break; } } } }
static int now(Card &c, const Start &s, const std::u16string &name, bool pen, std::string *how = nullptr) {
	struct At { Writer w; int n; std::string how; };
	std::vector<At> by; by.push_back({Writer(c, s), 0, ""}); std::map<size_t, At> best; best.emplace(0, by[0]); std::string done;
	while (!best.empty()) {
		At a = best.begin()->second; const size_t len = best.begin()->first; best.erase(best.begin()); rest(a.w, 14);
		const auto keep = [&](At b) { std::u16string t = b.w.text(); size_t l = t.size(); if (t.size() == name.size() + 1 && t.back() == u' ') l = name.size(); if (l <= len || name.compare(0, l, t, 0, l) || (l < t.size() && l < name.size())) return; const auto f = best.find(l); if (f == best.end()) best.emplace(l, b); else if (b.n < f->second.n) f->second = b; };
		if (len == name.size()) { if (how) *how = a.how; return a.n + 1; }                    // START
		for (int i = 0; i < a.w.words(); ++i) { At b = a; const int col = i * Cols / a.w.words(); if (!pen) b.n += steps(b.w, WordRow, col); goTo(b.w, WordRow, col); ++b.n; if (tap(b.w, KEY_A) == Did::Word) { b.how += "[" + to8(a.w.word(i)) + "]"; keep(b); } }
		At b = a; const char16_t want = name[len];
		if (want == u' ') { tap(b.w, KEY_R); ++b.n; b.how += "_"; keep(b); continue; }
		if (isLetter(want) == b.w.signs()) { tap(b.w, KEY_L); ++b.n; }
		Key k; bool turn = false; if (!::find(b.w, Kind::Letter, want, k)) { tap(b.w, KEY_X); ++b.n; if (!::find(b.w, Kind::Letter, want, k)) { tap(b.w, KEY_X); --b.n; const char16_t plain = isCapital(want) ? plainOf(want) : smallOf(plainOf(want)); if (!::find(b.w, Kind::Letter, plain, k)) return -1; turn = true; } }
		if (!pen) b.n += steps(b.w, k.row, k.col);
		goTo(b.w, k.row, k.col); tap(b.w, KEY_A); ++b.n; b.how += to8(std::u16string(1, k.letter)); for (int i = 0; turn && b.w.text().back() != want && i < 12; ++i) { tap(b.w, KEY_Y); ++b.n; } keep(b);
	}
	return -1;
}
int main(int argc, char **argv) {
	if (argc > 2 && !strcmp(argv[1], "--presses")) {            // lines of "inside|name" and beside names from a file: a line "=" ends the row
		Card c; c.per = 5; std::vector<std::pair<std::string, std::string>> ask; FILE *f = fopen(argv[2], "r"); char line[600]; bool row = true;
		while (f && fgets(line, sizeof line, f)) { std::string s = line; s.pop_back(); if (s == "=") { row = false; continue; } if (row) c.by.push_back(s); else ask.push_back({s.substr(0, s.find('|')), s.substr(s.find('|') + 1)}); }
		for (const auto &[old, name] : ask) { std::string how; Start s = folder(old.c_str()); s.usual = argc > 3 ? argv[3] : ""; Card k = c; k.in.clear(); for (const std::string &b : c.by) if (b.rfind(old + "/", 0) == 0) k.in.push_back(b.substr(old.size() + 1)); k.by.clear(); for (const std::string &b : c.by) if (b.find('/') == b.npos || b.rfind(old + "/", 0) != 0) k.by.push_back(b.substr(b.find('/') + 1)); const std::u16string n = to16(name); const int t = today(n), a = now(k, s, n, false, &how), b = now(k, s, n, true); printf("%-28s today %3d  pad %3d  pen %3d   %s\n", name.c_str(), t, a, b, how.c_str()); }
		return 0;
	}
	if (argc > 5 && !strcmp(argv[1], "--look")) {               // for a drawing: the widths of the letters (code, title, word), the old name, what is written ("|2" takes the second word), names in the row; "in:" before one: in the folder
		static std::map<int, std::pair<int, int>> w; { FILE *f = fopen(argv[2], "r"); int a, b, d; while (f && fscanf(f, "%d %d %d", &a, &b, &d) == 3) w[a] = {b, d}; }
		struct Drawn : Card { bool drawn(char16_t ch) override { return w.count(ch); } int wide(std::u16string_view s) override { int n = 0; for (const char16_t ch : s) n += w[ch].second; return n; } } c;
		Start s = folder(argv[3]); s.usual = "Favourites Best Games Classics Family Kids Later New Holiday Travel"; for (int i = 6; i < argc; ++i) if (!strncmp(argv[i], "whole:", 6)) s.whole.push_back(argv[i] + 6); else if (!strncmp(argv[i], "in:", 3)) c.in.push_back(argv[i] + 3); else c.by.push_back(argv[i]);
		const int room = atoi(argv[5]); Writer x(c, s); const std::u16string t = to16(argv[4]);
		for (size_t i = 0; i < t.size(); ++i) if (t[i] == u'|') { rest(x, 20); goTo(x, WordRow, (t[++i] - u'1') * Cols / x.words()); tap(x, KEY_A); } else if (t[i] == u'>') { ++i; tap(x, t[i] == u'x' ? KEY_X : t[i] == u'y' ? KEY_Y : t[i] == u'l' ? KEY_L : t[i] == u'<' ? KEY_LEFT : t[i] == u'v' ? KEY_DOWN : KEY_UP); } else type(x, std::u16string_view(t).substr(i, 1));
		rest(x, 20); const Lines l = x.lines(room, 2, [](std::u16string_view v) { int n = 0; for (const char16_t ch : v) n += w[ch].first; return n; });
		for (int i = 0; i < l.count; ++i) printf("line %d %s\n", l.old, to8(l.line[i]).c_str());
		printf("why %d back %d name %s\n", int(x.why()), x.backLeaves(), to8(x.text()).c_str());
		for (Key k = x.at(0, 0); k.wide; k = x.next(k)) printf("key %d %d %d %d %d %d %d %s\n", int(k.kind), k.x(), k.y(), k.width(), k.height(), x.usable(k), k.row == x.row() && x.col() >= k.col && x.col() < k.col + k.wide, k.kind == Kind::Word ? to8(x.word(k.col / k.wide)).c_str() : k.letter ? to8(std::u16string(1, k.letter)).c_str() : "");
		return 0;
	}
	if (argc < 2 || chdir(argv[1])) return 2;
	Card c; NavFileOps::CardIo io;
	keysStand(c); penWays(c); padWays(c); writing(c); accents(c); offers(c); comesOut(c); longest(c, io); inTheBox(); anything(c);
	if (failed) return 1;
	puts("ok");
}
