// What is read about a game and laid before the player: a manual's page (manualTiles.h, manualPaper.h), the facts file (navFacts.h),
// the list of changed copies and the names (navGameIdentity.h), a game's title out of its banner, an icon beside it or an .argv
// (navGameTitle.cpp, navHomebrewTitle.h), and the kept row of the card's folders (navGamesFound.h).
// The file: kind, second kind, two bytes for the view, then the bytes.
// sources: romsel_dsimenutheme/arm9/source/navGameTitle.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "card.h"
#include <memory>
#include "manualPaper.h"
#include "navFacts.h"
#include "navGameTitle.h"
#include "navHomebrewTitle.h"
#include "navGamesFound.h"
using Card::Bytes;
const unsigned headerBytes = 4 + 96;
constexpr int Tile = ManualTiles::TilePixels;
static std::string page(int w, int h) {
	Bytes b; b.text("TWMT").u8(1).u8(0).u8(0).u8(0).text("ABCD").u16(w).u16(h);
	uint32_t at = 32;
	for (int l = 0; l < 4; ++l) { b.u32(at); at += ((ManualTiles::dimension(w, l) + 63) / 64) * ((ManualTiles::dimension(h, l) + 63) / 64) * Tile * 2; }
	b.pattern(at - 32);
	return b;
}
static std::string facts() {
	Bytes records, ids, titles, b;
	struct Row { uint32_t key, at; }; std::vector<Row> byId, byTitle;
	for (int i = 0; i < 70; ++i) {
		const char id[5] = {'A', char('A' + i / 26), char('A' + i % 26), 'E', 0}; const std::string title = "Game " + std::to_string(i);
		const std::string text = title + '\0' + "Maker" + '\0' + "2006" + '\0' + "Puzzle" + '\0' + "A few words." + '\0' + "x";
		byId.push_back({NavFacts::idKey(id), (uint32_t)records.size()}); byTitle.push_back({NavFacts::titleKey(title), (uint32_t)records.size()});
		records.u16(text.size()).append(text);
	}
	const auto less = [](const Row &a, const Row &b) { return a.key < b.key; };
	std::sort(byId.begin(), byId.end(), less); std::sort(byTitle.begin(), byTitle.end(), less);
	const uint32_t table = 32 + 2 * 4 * 2, second = table + 70 * 8, at = second + 70 * 8;
	b.text("TWFACTS1").u32(70).u32(70).u32(table).u32(second).u32(at).u32(at + records.size());
	for (const auto *t : {&byId, &byTitle}) for (int i = 0; i < 70; i += 64) b.u32((*t)[i].key);
	for (const auto *t : {&byId, &byTitle}) for (const Row &r : *t) b.u32(r.key).u32(r.at);
	return b + records;
}
static std::string row(int loose) {
	NavGames::Row r; r.base = "/roms/nds"; r.not_here = {"none"}; r.folders = {{"/roms/nds/Mario", false, 3}, {"/roms/gba", true, 7}}; r.opened = {"/roms/nds", "/other"};
	for (int i = 0; i < loose; ++i) r.loose.push_back({(i & 1 ? "/roms/nds/" : "/other/") + std::string(1, 'A' + i % 26) + std::to_string(i) + ".nds", 100u + i, 5});
	if (loose > NavGames::Page) r.letters = {{'A', 'M', 0, loose / 2}, {'N', 'Z', loose / 2, loose - loose / 2}};
	NavGames::Writer w; w.begin(r); while (w.step(r)) {}
	return w.file();
}
static std::string banner(const std::u16string &title) { Bytes b; b.u16(3); b.resize(0x240); for (int l = 0; l < 8; ++l) { Bytes t; for (const char16_t c : title) t.u16(c); t.resize(256); b += t; } b.resize(0xA40); return b; }
static std::string game(const std::u16string &title) { Bytes b; b.resize(0x68); b.u32(0x200); b.resize(0x200); return b + banner(title); }
void seeds(const Add &add) {
	const auto file = [&](int kind, int second, int x, int y, const std::string &s) { add(std::string{char(kind), char(second), char(x), char(y)} + s); };
	file(0, 0, 0, 0, page(256, 360)); file(0, 1, 9, 200, page(256, 360)); file(0, 2, 40, 90, page(300, 200)); file(0, 3, 0, 0, page(20, 20));
	file(1, 0, 0, 0, facts()); file(1, 1, 30, 0, facts());
	file(2, 0, 0, 0, "A2DE 1a2B copy\nA2DE 0001 own 77af\r\nBBBB 00ff other\n# words\nMario & Luigi: Partners in Time (USA) [b1].nds\n\xC3\xA9t\xC3\xA9 \xE2\x84\xA2 \xE3\x82\xA2\n");
	file(3, 0, 0, 0, game(u"The Game\nMaker Inc.")); file(3, 1, 0, 0, banner(u"GameYob v0.5\n(c)2012 Drenn\ngithub.com/drenn1/gameyob")); file(3, 2, 0, 0, "# words\nsd:/a.nds\nnext"); file(3, 2, 0, 0, "game.argv\n");
	file(4, 0, 0, 0, row(6)); file(4, 1, 0, 0, row(60));
}
static void readPage(FILE *f, int how, int x, int y) {
	unsigned char h[32];
	if (fread(h, 1, 32, f) != 32) { fclose(f); return; }
	std::unique_ptr<uint8_t[]> store; std::vector<std::unique_ptr<uint16_t[]>> pieces; std::vector<uint16_t *> lent;
	const uint32_t rooms[] = {ManualTiles::MaxPageBytes, ManualTiles::CacheBytes, 0, 4 * Tile * 2};
	const uint32_t room = rooms[how & 3];
	if (room) store.reset(new uint8_t[room]);
	else for (int i = 0; i < ManualTiles::LeastSlots + y % 8; ++i) { pieces.emplace_back(new uint16_t[Tile]); lent.push_back(pieces.back().get()); }
	ManualTiles tiles;
	if ((how & 3) == 3) tiles.finest = 3;
	if (!tiles.open(f, h, "ABCD", 0, store.get(), room, lent.empty() ? nullptr : lent.data(), lent.size())) return;
	GameCover::View v; v.reset(tiles.width, tiles.height); if (how & 4) { v.scale = 40 + y * 3; v.x = x * 400; v.y = y * 400; v.clamp(); }
	tiles.prepare(v);
	for (int n = 0; tiles.step(); ++n) Card::must(n < 1000, "a manual's page that is never there");
	unsigned all = 0;
	for (int py = -3; py < tiles.height + 3; py += 7) for (int px = -3; px < tiles.width + 3; px += 5) all += tiles.sample(px, py) + tiles.texel(tiles.paintLevel(), px >> 1, py >> 1);
	Card::touch(&all, sizeof all);
	// The page as it is read, cell by cell.
	ManualPaper::Size sizes[5]; const int n = ManualPaper::sizes(tiles.width, sizes);
	std::vector<uint16_t> dots(24 * ManualRoom::Piece / 2), tile(Tile), picture(256 * 192, 0x8000), blocks(12 * 4096);
	uint16_t *piece[24]; for (int i = 0; i < 24; ++i) piece[i] = &dots[i * ManualRoom::Piece / 2];
	ManualPaper paper; paper.room.piece = piece; paper.room.pieces = 24; paper.room.bytes = ManualRoom::Piece;
	paper.open(tiles.width, tiles.height, sizes[x % n]);
	ManualPaper::Shown shown; shown.picture = picture.data(); shown.left = 60; shown.width = 136; shown.height = 192; shown.wide = shown.width * 256; shown.high = shown.height * 256;
	const int vx = std::max(0, std::min(x * 3, paper.width - 256)), vy = std::max(0, std::min(y * 3, paper.height - 168));
	paper.lay(vx, vy, shown);
	for (int i = 0; i < 400; ++i) if (paper.step(tiles.file, tiles.offsets, tile.data(), vx, vy, how & 8, false, how & 16 ? 1024 : Tile) <= 0) break;
	paper.show(blocks.data(), vx, vy, 0, 256, 0x8000);
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const int kind = data[0] % 5, how = data[1], x = data[2], y = data[3];
	const std::string bytes((const char *)data + 4, size - 4);
	Card::put("sd:/file", bytes);
	switch (kind) {
	case 0: if (FILE *f = fopen("sd:/file", "rb")) readPage(f, how, x, y); break;
	case 1: {
		FILE *f = fopen("sd:/file", "rb"); NavFacts::Record r;
		const auto read = [f](uint32_t at, uint8_t *to, uint32_t n) { return fseek(f, at, SEEK_SET) == 0 && fread(to, 1, n, f) == n; };
		const char id[5] = {'A', char('A' + x / 26 % 26), char('A' + x % 26), 'E', 0};
		NavFacts::find(read, bytes.size(), NavFacts::idKey(id), false, r); NavFacts::find(read, bytes.size(), NavFacts::titleKey("Game " + std::to_string(x)), true, r);
		for (const auto &t : r.field) Card::touch(t.data(), t.size());
		fclose(f); break; }
	case 2: {
		NavGameIdentity::List list; FILE *f = fopen("sd:/file", "rb"); char line[160]; std::string last;
		while (fgets(line, sizeof line, f)) {
			list.line(line); const std::string now = NavGameIdentity::plainName(line);
			NavGameIdentity::namesAnother("A2DE", last, now); NavGameIdentity::borrowed(last, now, how, x); NavFacts::titleKey(now); NavGames::letterOf(now); last = now;
		}
		Card::must(list.size() <= NavGameIdentity::List::Most, "a list without end"); fclose(f); break; }
	case 3: {
		const char *const names[] = {"sd:/a.nds", "sd:/icons/a.nds.bin", "sd:/a.argv"}; const char *const at = names[how % 3];
		Card::folder("sd:/icons"); rename("sd:/file", at);
		NavGameTitle::Options o; o.gameLanguage = x % 9 - 1; o.titleLanguage = y; o.icons = "sd:/icons"; o.custom = how % 3 == 1;
		NavGameTitle::read(how % 3 == 2 ? "sd:/a.argv" : "sd:/a.nds", o);
		char16_t title[129] = {}; memcpy(title, bytes.data(), std::min<size_t>(256, bytes.size()));
		NavHomebrewTitle::factsName(NavHomebrewTitle::read(title).title); NavGameTitle::maker(title); const auto first = NavGameTitle::firstLine(title); Card::touch(first.data(), first.size());
		unlink(at); break; }
	case 4: {
		NavGames::Kept kept; const uint32_t first = NavGames::wants(bytes.substr(0, 4096), bytes.size());
		std::string head = bytes.substr(0, std::max<size_t>(first, 4096));
		if (how & 1 && first && head.size() >= first) { const uint32_t s = NavGames::sum(head.data() + 24, first - 24); memcpy(&head[20], &s, 4); }      // its sum put right
		if (!NavGames::read(head, bytes.size(), kept)) break;
		std::vector<NavGames::Loose> to;
		for (size_t i = 0; i < kept.pieces.size(); ++i) if (NavGames::readLetter(kept, i, bytes.substr(kept.pieces[i].place, kept.pieces[i].bytes), to)) {
			NavGames::Loose now{"/roms/nds/New.nds", 1, 2}; NavGames::mend(to, kept.row, i, now.path, x & 1 ? &now : nullptr);
		}
		break; }
	}
	unlink("sd:/file");
}
