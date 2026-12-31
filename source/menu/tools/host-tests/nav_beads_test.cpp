// The drawn box as the menu makes it (source/gameCaseDrawn.cpp, the console's headers replaced by nav_beads_test.py): one job
// per line of `jobs`: <name> <title>. In: <name>.icon. Out: <name>.box (front, back, spine), <name>.card.
#include "gameCaseDrawn.h"
#include "ndsheaderbanner.h"
#include "graphics/FontGraphic.h"
#include "navBeads.h"
#include "navHomebrewTitle.h"
#include "navArtwork.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>
using namespace GameCaseDrawn;
sNDSBannerExt bnriconTile[41]; bool isDirectory[40], isValid[40], isHomebrew[41]; int bnrRomType[41]; u16 headerCRC[41];
static FontGraphic menuFont; FontGraphic *largeFont = &menuFont;
static std::string titles[40], file = "Folder/Some Tool.nds";
std::string navFileOpsTitle(int slot) { return titles[slot]; }
NavHomebrewTitle::Said navHomebrewSaid(int slot) { return {titles[slot], "Its author", ""}; }
std::string navSlotFile(int slot) { return isValid[slot] ? file : ""; }
static std::string paths[40], besides[40]; static bool unread[40];
std::string navSlotPath(int slot) { return paths[slot]; }
bool NavArtwork::original(int) { return false; }      // (which of two: nav_own_box_test)
std::string navSlotBeside(int slot, uint8_t) { return besides[slot]; }
bool navSlotBesideUnread(int slot) { return unread[slot]; }
static int notes; void navLogNote(const char *) { ++notes; }
bool navTrace() { return true; }
u32 navTicks() { static u32 t; return t++; }   // every look at the clock is a millisecond: draw(slot, n * 1000) makes n steps
static std::vector<uint8_t> slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static void put(const std::string &p, const void *d, size_t n) { std::ofstream(p, std::ios::binary).write((const char *)d, n); }
extern "C" int cardAccess(const char *p, int) { struct stat s; return *p ? stat(p, &s) : 0; }      // as on the console: an empty path is the folder one stands in, and there
static bool there(const std::string &p) { struct stat s; return stat(p.c_str(), &s) == 0; }
static std::string fileOf(const std::string &key, const char *end = ".bin") { return "sd:/_nds/TWiLightMenu/cache/boxes/" + key + end; }
static void setIcon(const uint16_t *px) {
	sNDSBannerExt &b = bnriconTile[0]; std::map<uint16_t, int> ink; memset(&b, 0, sizeof b);
	for (int i = 0; i < 1024; ++i) {
		if (!(px[i] & 0x8000)) continue;
		if (!ink.count(px[i])) { const int n = ink.size() + 1; assert(n < 16); ink[px[i]] = n; b.palette[n] = px[i] & 0x7FFF; }
		const int x = i & 31, y = i >> 5; b.icon[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] |= ink[px[i]] << (x & 1 ? 4 : 0);
	}
}
static int toShow, toEnd;   // calls until the box can be shown, and until its back is there too
static int drawn(int rows) {
	for (int n = 1; n < 2000; ++n) {
		const Draw d = draw(0, rows * 1000); if (d == Draw::No) return -1; if (d != Draw::There) continue;
		toShow = toEnd = n; const std::string key = keyFor(0); if (!frontAlone(key.c_str())) return n;
		// Shown with its front and spine; its back is one colour until it is drawn, and nothing of the front changes any more.
		const u16 *p = inHand(key.c_str()); const std::vector<u16> half(p, p + TexturePixels); assert(ready(0) && !brings(0));
		if (rows == 1) for (size_t i = FacePixels; i < 2 * FacePixels; ++i) assert(half[i] == half[FacePixels] && half[i] & 0x8000);
		while (frontAlone(key.c_str())) { goesOn(rows * 1000); assert(++toEnd < 2000); }
		p = inHand(key.c_str()); assert(p && !brings(0) && !memcmp(p, half.data(), FacePixels * 2) && !memcmp(p + 2 * FacePixels, half.data() + 2 * FacePixels, 16 * 128 * 2) && memcmp(p + FacePixels, half.data() + FacePixels, FacePixels * 2));
		return n;
	}
	assert(!"it never ends"); return 0;
}
static int looks[40]; static bool artAt[40];
static Look look(int slot, int n) { ++looks[slot]; assert(n < 2); return n == 0 ? artAt[slot] ? Look::Art : Look::Nothing : Look::NoMore; }
static int settle() { int used = 0; for (int quietPasses = 0; quietPasses < 200;) if (service(true, 5, look)) { assert(++used < 6000); quietPasses = 0; } else ++quietPasses; return used; }
int main() {
	isValid[0] = true;
	std::ifstream jobs("jobs"); std::string name, line, keys; int rows = 1;
	while (jobs >> name && std::getline(jobs, line)) {
		titles[0] = line.substr(1); const auto icon = slurp(name + ".icon"); assert(icon.size() == 2048); setIcon((const uint16_t *)icon.data());
		const std::string key = keyFor(0); assert(!ready(0) && !inHand(key.c_str()));
		const int steps = drawn(rows); assert(steps > 0 && ready(0)); const u16 *px = inHand(key.c_str()); assert(px);
		put(name + ".box", px, TexturePixels * 2);
		// Its case is opened: the card's face, in small steps or large ones; the same.
		std::vector<u16> card(FacePixels), alone(FacePixels); int calls = 0;
		assert(openCase(0)); while (!inside(card.data(), 16, Whose::Menu)) assert(++calls < 8); assert(calls == 7 && inside(nullptr, 1, Whose::Menu));
		calls = 0; assert(openCase(titles[0], bnriconTile[0].icon, bnriconTile[0].palette, {}, Whose::Question)); while (!inside(alone.data(), 32, Whose::Question)) assert(++calls < 4); assert(calls == 3 && alone == card);
		// Both at once, the menu's half done when the question's begins: each gets its own, and one that is let go takes nothing from the other.
		std::vector<u16> one(FacePixels), two(FacePixels); const std::string other = titles[0] + "!";
		assert(openCase(0) && !inside(one.data(), 32, Whose::Menu)); assert(openCase(other, bnriconTile[0].icon, bnriconTile[0].palette, {}, Whose::Question) && !inside(two.data(), 32, Whose::Question));
		while (!inside(one.data(), 32, Whose::Menu)) {} assert(one == card); shutCase(Whose::Menu); assert(!inside(two.data(), 32, Whose::Question)); shutCase(Whose::Question); assert(inside(nullptr, 1, Whose::Question));
		put(name + ".card", card.data(), FacePixels * 2);
		assert(keys.find(key) == keys.npos); keys += key; assert(toShow * 10 < toEnd * 7 + 20); printf("%s %s: shown after %d of %d calls of %d steps\n", name.c_str(), key.c_str(), toShow, toEnd, rows); rows = rows % 5 + 1;
	}
	// The key: title, icon and colours; no key for what is no program, or not read yet.
	const std::string key = keyFor(0); assert(key.size() == 9 && is(key.c_str())); sNDSBannerExt &b = bnriconTile[0];
	b.icon[7] ^= 1; assert(key != keyFor(0)); b.icon[7] ^= 1; b.palette[1] ^= 1; assert(key != keyFor(0)); b.palette[1] ^= 1; assert(key == keyFor(0));
	const std::string was = titles[0]; titles[0] = ""; const std::string plain = keyFor(0); assert(plain != key); titles[0] = "Some Tool"; assert(plain == keyFor(0)); titles[0] = was;
	isHomebrew[0] = true; assert(key == keyFor(0)); isHomebrew[0] = false;
	isDirectory[0] = true; assert(!*keyFor(0)); isDirectory[0] = false; bnrRomType[0] = 3; assert(!*keyFor(0)); bnrRomType[0] = 0; isValid[0] = false; assert(!*keyFor(0)); isValid[0] = true; assert(!*keyFor(1) && !*keyFor(-1) && !*keyFor(40));
	char at[96]; path(at, sizeof at, key.c_str()); assert(fileOf(key) == at); path(at, sizeof at, "ABCE"); assert(!strcmp(at, "sd:/_nds/TWiLightMenu/caseart/ABCE.bin"));
	// Kept: nothing before a quiet moment, whole under its name only at the end, as an artwork file.
	const std::vector<u16> want(inHand(key.c_str()), inHand(key.c_str()) + TexturePixels);
	assert(!service(false, 0, look) && !there(fileOf(key, ".new"))); int calls = 0; while (!there(fileOf(key))) { assert(service(true, 0, look)); assert(++calls < 40); }
	assert(!there(fileOf(key, ".new")) && !inHand(key.c_str()) && ready(0)); const auto got = slurp(fileOf(key));
	assert(got.size() == 32 + TexturePixels * 2 && !memcmp(got.data(), "TWCB\1\7", 6) && !memcmp(got.data() + 8, key.data(), 4) && got[12] == 128 && got[13] == 128 && got[14] == 16 && !memcmp(got.data() + 32, want.data(), TexturePixels * 2));
	// A file that cannot be read goes, and its box is drawn again.
	spoiled(key.c_str()); assert(!there(fileOf(key)) && !ready(0) && drawn(3) > 0);
	// The selected row comes before a box begun ahead; interrupted while it is written, a box is not taken for whole.
	for (int i = 0; i < 4; ++i) assert(service(true, 0, look)); assert(there(fileOf(key, ".new")) && !there(fileOf(key)));
	titles[0] = "Another"; const std::string other = keyFor(0); assert(drawn(3) > 0 && inHand(other.c_str()) && !inHand(key.c_str())); titles[0] = was; assert(!ready(0));
	// Ahead: every row without art of its own, each looked at once, none with art, the box of a row left meanwhile finished all the same.
	for (int i = 0; i < 12; ++i) { isValid[i] = i != 3; isDirectory[i] = i == 4; titles[i] = "Row " + std::to_string(i); artAt[i] = i == 7; bnriconTile[i] = bnriconTile[0]; }
	settle();
	for (int i = 0; i < 12; ++i) { const std::string k = keyFor(i); const bool box = i != 3 && i != 4 && i != 7; assert(ready(i) == box && (k.empty() || there(fileOf(k)) == box)); assert(looks[i] == (box ? 2 : i == 7 ? 1 : 0)); }
	assert(settle() == 0);
	titles[9] = "New here"; assert(!ready(9)); settle(); assert(ready(9) && looks[9] == 4);
	titles[9] = "Half drawn"; for (int had = looks[9], i = 0; looks[9] < had + 2;) { service(true, 5, look); assert(++i < 400); }
	for (int i = 0; i < 20; ++i) service(true, 5, look);   // the row is found, its box begun
	titles[0] = "Right now"; assert(drawn(3) > 0 && inHand(keyFor(0)) && !ready(9)); settle(); assert(ready(0) && ready(9));
	{   // a game in no row (Home's held one): the box its row would have; a row's own box waits meanwhile, until it is let go
		titles[0] = "In no row"; const std::string k = keyFor(0), title = titles[0]; const auto &b = bnriconTile[0]; char same[KeySize];
		keyOf(title, b.icon, b.palette, same, 0); assert(k == same && drawn(3) > 0); const std::vector<u16> row(inHand(same), inHand(same) + TexturePixels);
		titles[0] = "The row's own"; assert(drawn(3) > 0 && !inHand(same)); titles[0] = "Waiting";
		assert(drawFor(same, title, b.icon, b.palette, {}, 3000) == Draw::On); for (int i = 0; i < 2000; ++i) assert(draw(0, 3000) == Draw::On);
		Draw d; int n = 0; while ((d = drawFor(same, title, b.icon, b.palette, {}, 3000)) == Draw::On) assert(++n < 2000);
		assert(n > 9 && d == Draw::There && !memcmp(inHand(same), row.data(), TexturePixels * 2));
		assert(drawn(3) > 0); assert(drawFor(same, title, b.icon, b.palette, {}, 3000) == Draw::On); letGo(); titles[0] = "Let go"; assert(drawn(3) > 0); settle();
	}
	{   // Programs that bring a box of their own (ownBox.h): their pictures, and only what is missing is made. BGR: 5 bits each, all or nothing.
		constexpr u16 Red = 0x801F, Green = 0x83E0, Blue = 0xFC00, Gold = 0x83FF; const auto &b = bnriconTile[20];
		const auto own = [&](const char *path, const char *beside = "", bool ask = false) { isValid[20] = isHomebrew[20] = true; bnriconTile[20] = bnriconTile[0]; titles[20] = "Its own"; paths[20] = path; besides[20] = beside; unread[20] = ask; ++headerCRC[20]; };
		const auto box = [&](int slot = 20) { for (int n = 0; ; ++n) { assert(n < 3000); const Draw d = draw(slot, 3000); assert(d != Draw::No); if (d == Draw::There) break; } for (int n = 0; frontAlone(keyFor(slot)); ++n) { assert(n < 3000); goesOn(3000); } const u16 *p = inHand(keyFor(slot)); assert(p); return std::vector<u16>(p, p + TexturePixels); };
		const auto card = [&](int slot = 20) { std::vector<u16> c(FacePixels); assert(openCase(slot)); for (int n = 0; !inside(c.data(), 16, Whose::Menu); ++n) assert(n < 200); return c; };
		const auto all = [](const std::vector<u16> &v, size_t from, size_t n, u16 c) { for (size_t i = from; i < from + n; ++i) if (v[i] != c) return false; return true; };
		const auto same = [&](const std::vector<u16> &v) { return all(v, 0, FacePixels, Red) && all(v, FacePixels, FacePixels, Green) && all(v, 2 * FacePixels, 2048, Blue); };
		own("none.nds"); const auto drawnBox = box(), drawnCard = card(); isHomebrew[20] = false; assert(box() == drawnBox && card() == drawnCard);
		own("no-such.nds"); assert(box() == drawnBox && card() == drawnCard);
		own("none.nds"); box(); assert(!brings(20) && !pictures(20)); own("whole.nds"); const std::string first = keyFor(20); assert(!brings(20) && pictures(20) == 3 && !brings(20) && same(box()) && brings(20) == 3 && from(20).program == "whole.nds"); const auto label = card();
		int gold = 0; for (const u16 c : label) gold += c == Gold; assert(gold > 104 * 106 * 9 / 10 && gold < 104 * 106 && label[60 * 128 + 60] == Gold && label[0] == drawnCard[0] && label[127 * 128 + 127] == drawnCard[127 * 128 + 127]);
		own("whole.nds"); assert(first != keyFor(20));   // another build of it
		own("front.nds"); const auto front = box(); assert(all(front, 0, TexturePixels, Red) && card() == drawnCard && brings(20) == 1 && pictures(20) == 1);   // plain sides in the front's colour, and never a made-up label but the icon's
		own("label.nds"); assert(box() == drawnBox && card() == label);
		own("broken-front.nds"); assert(box() == drawnBox && card() == label);
		own("broken-back.nds"); const auto half = box(); assert(all(half, 0, 2 * FacePixels, Red) && all(half, 2 * FacePixels, 2048, Blue) && card() == drawnCard);
		own("tall.nds"); const auto tall = box(); assert(all(tall, 0, TexturePixels, Red));   // another shape: margins in its own colour
		// A cover beside it is the whole box; the program's own label stays. Another picture there, and the kept box is made again.
		own("whole.nds", "beside.png"); assert(all(box(), 0, TexturePixels, Blue) && card() == label); settle(); const std::string k = keyFor(20); assert(there(fileOf(k)) && ready(20) && brings(20) == 1);
		const auto again = [&] { isValid[21] = isHomebrew[21] = true; bnriconTile[21] = b; titles[21] = titles[20]; paths[21] = paths[20]; besides[21] = besides[20]; unread[21] = unread[20]; headerCRC[21] = headerCRC[20]; assert(k == keyFor(21)); { const auto was = titles[21]; titles[21] = "Something else"; ready(21); titles[21] = was; } return ready(21) && brings(21) == 1; };
		assert(again()); const auto old = slurp("beside.png"), changed = slurp("beside2.png"); put("beside.png", changed.data(), changed.size()); assert(!again() && all(box(21), 0, TexturePixels, Green)); put("beside.png", old.data(), old.size());
		// The same program without it, in another folder: another box. In a list nobody has read by name the card is asked whether there is one.
		besides[21] = ""; assert(k != keyFor(21)); unread[20] = true; assert(k == keyFor(20)); besides[21] = "not-there.png"; const std::string plain = keyFor(21); unread[21] = true; assert(plain != keyFor(21) && k != keyFor(21)); besides[21] = ""; const std::string without = keyFor(21); besides[21] = "not-there.png"; assert(without == keyFor(21));
		// A cover in the boxart folder under the program's file name, as TWiLight Menu++ has it: the same as one beside it, which goes first. Its label stays its own.
		{ const std::string was = file; mkdir("sd:/_nds/TWiLightMenu/boxart", 0755); const auto blue = slurp("beside.png"), green = slurp("beside2.png");
			file = "Covered.nds"; put("sd:/_nds/TWiLightMenu/boxart/Covered.nds.png", green.data(), green.size()); own("whole.nds"); assert(all(box(), 0, TexturePixels, Green) && card() == label && from(20).beside == "sd:/_nds/TWiLightMenu/boxart/Covered.nds.png");
			own("whole.nds", "beside.png"); assert(all(box(), 0, TexturePixels, Blue) && card() == label); own("whole.nds", "beside.png", true); assert(all(box(), 0, TexturePixels, Blue)); own("whole.nds", "not-there.png", true); assert(all(box(), 0, TexturePixels, Green));
			file = "Bare.nds"; own("whole.nds"); assert(same(box()) && from(20).beside.empty()); file = was; put("beside.png", blue.data(), blue.size()); }
		// Its front and spine are shown while its back is still being read, in the front's colour until then; never to the question before a start, which wants it whole.
		own("whole.nds"); settle(); { own("whole.nds"); const std::string k = keyFor(20); const auto now = [&] { const u16 *p = inHand(k.c_str()); assert(p); return std::vector<u16>(p, p + TexturePixels); };
			int before = 0, after = 0; while (draw(20, 1000) == Draw::On) assert(++before < 3000);
			assert(frontAlone(k.c_str()) && ready(20) && brings(20) == 1 && draw(20, 1000) == Draw::There); const auto half = now(); assert(all(half, 0, 2 * FacePixels, Red) && all(half, 2 * FacePixels, 2048, Blue));
			while (frontAlone(k.c_str())) { assert(++after < 3000); goesOn(1000); } assert(after > before / 4 && same(now()) && brings(20) == 3); settle(); const auto kept = slurp(fileOf(k)); assert(kept.size() == 32 + TexturePixels * 2 && kept[24] == 3 && kept[32 + FacePixels * 2] == (Green & 255) && kept[33 + FacePixels * 2] == Green >> 8);
			own("whole.nds"); const std::string q = keyFor(20); while (draw(20, 1000) == Draw::On) {} assert(frontAlone(q.c_str())); int n = 0;
			while (drawFor(q.c_str(), titles[20], b.icon, b.palette, {"whole.nds", ""}, 3000) == Draw::On) { assert(!frontAlone(q.c_str()) && !inHand(q.c_str()) && ++n < 3000); } assert(n && same({inHand(q.c_str()), inHand(q.c_str()) + TexturePixels})); letGo();
			own("whole.nds"); const std::string r = keyFor(20); n = 0; Draw d; while ((d = drawFor(r.c_str(), titles[20], b.icon, b.palette, {"whole.nds", ""}, 1000)) == Draw::On) assert(!frontAlone(r.c_str()) && ++n < 3000); assert(d == Draw::There); letGo();
			// A finished box beside the pictures is only read, and comes whole.
			own("made.nds"); const std::string m = keyFor(20); n = 0; while (draw(20, 1000) == Draw::On) assert(!frontAlone(m.c_str()) && ++n < before / 2); assert(!frontAlone(m.c_str()) && brings(20) == 3); const u16 *p = inHand(m.c_str()); const std::vector<u16> made(p, p + TexturePixels);
			assert(all(made, 0, FacePixels, Gold) && all(made, FacePixels, FacePixels, Blue) && all(made, 2 * FacePixels, 2048, Red)); own("made-for-others.nds"); assert(same(box())); }
		{   // With flat covers: its front as a flat picture, as soon as it is there, whole or from the card; none for a program whose box is drawn from its icon, and that is said before it is drawn.
			bool early = false; const auto flatOf = [&]() -> std::vector<u8> {
				int n = 0; Draw d; while ((d = flat(20, 1000, nullptr)) == Draw::On) assert(++n < 3000);
				if (d == Draw::No) return {};
				early = frontAlone(keyFor(20)); std::vector<u8> v(FlatWidth * FlatHeight * 4 + 1, 7); assert(flat(20, 0, v.data()) == Draw::There && v.back() == 7); v.pop_back(); return v; };
			const auto red = [](const std::vector<u8> &v) { for (size_t i = 0; i < v.size(); ++i) if (v[i] != (i % 4 == 0 || i % 4 == 3 ? 255 : 0)) return false; return !v.empty(); };
			own("whole.nds"); assert(red(flatOf()) && early); settle(); const std::string k = keyFor(20); assert(ready(20) && !inHand(k.c_str()) && red(flatOf()) && !early);
			auto kept = slurp(fileOf(k)); for (size_t i = 0; i < FacePixels; ++i) { const u16 c = 0x8000 | i / 128 / 4 << 5; memcpy(&kept[32 + i * 2], &c, 2); } put(fileOf(k), kept.data(), kept.size());
			const auto rows = flatOf(); assert(!rows.empty()); for (int y = 0; y < FlatHeight; ++y) { const double at = (y + .5) * 128 / 115 - .5; const int a = int(at); const double want = ((a / 4) * (a + 1 - at) + ((a + 1) / 4) * (at - a)) * 255 / 31; const u8 *dot = &rows[y * 128 * 4]; assert(!dot[0] && std::abs(dot[1] - want) < 1.2 && !dot[2] && dot[3] == 255 && !memcmp(dot, dot + 127 * 4, 4)); }
			own("front.nds"); assert(red(flatOf())); own("none.nds"); assert(flatOf().empty() && begun(keyFor(20)) && !ready(20)); box(); settle(); assert(ready(20) && flatOf().empty()); own("broken-front.nds"); assert(flatOf().empty());
			own("whole.nds"); isHomebrew[20] = false; assert(flatOf().empty());
			own("whole.nds"); const std::string mine = keyFor(20); assert(draw(20, 1000) == Draw::On && begun(mine.c_str())); assert(!begun("~other")); forget(mine.c_str()); assert(begun(mine.c_str())); forget("~other"); assert(!begun(mine.c_str())); box(); forget(mine.c_str()); assert(inHand(mine.c_str())); forget(); assert(!inHand(mine.c_str())); settle();
		}
		// A game with a code is never asked for its own.
		own("whole.nds"); isHomebrew[20] = false; assert(box() == drawnBox); own("whole.nds"); { char held[KeySize]; keyOf(titles[20], b.icon, b.palette, held, ownSum(headerCRC[20], "", false)); assert(!strcmp(held, keyFor(20))); const std::string mine = held;
		Draw d; int n = 0; while ((d = drawFor(mine.c_str(), titles[20], b.icon, b.palette, {"whole.nds", ""}, 3000)) == Draw::On) assert(++n < 3000); assert(d == Draw::There && same({inHand(mine.c_str()), inHand(mine.c_str()) + TexturePixels})); letGo(); }
		isValid[20] = isValid[21] = false; settle();
	}
	// A full or locked card: no file, no endless trying; the selected row still gets its box.
	rename("sd:/_nds/TWiLightMenu/cache", "cache.away"); put("sd:/_nds/TWiLightMenu/cache", "", 0); titles[0] = "Locked card"; settle(); assert(!ready(0) && drawn(3) > 0); settle(); remove("sd:/_nds/TWiLightMenu/cache"); rename("cache.away", "sd:/_nds/TWiLightMenu/cache");
	// Letters our own face lacks come from the menu's font; without our face the box still stands.
	titles[0] = "\xED\x95\x9C\xEA\xB8\x80 7"; assert(drawn(4) > 0 && menuFont.asked >= 2); put("menu-letters.box", inHand(keyFor(0)), TexturePixels * 2);
	rename("nitro:/graphics/beads/letters.bin", "letters.away"); titles[0] = "No face"; assert(drawn(4) > 0); rename("letters.away", "nitro:/graphics/beads/letters.bin");
	// No light map: every row is as it was before there were such boxes.
	rename("nitro:/graphics/beads/map.bin", "map.away"); titles[0] = "No map"; assert(drawn(4) < 0 && !*keyFor(0) && !ready(0) && !*keyFor(1));
	puts("PASS keys, kept file, drawn ahead, boxes programs bring themselves, locked card, menu letters, no map");
}
