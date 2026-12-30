// boot.nds: when may it open the menu itself? romsel_dsimenutheme/arm9/include/start_direct.h, asked everything.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "start_direct.h"
static int checks, bad;
#define IS(got, want) do { ++checks; const int g_ = (got), w_ = (want); if (g_ != w_) { ++bad; printf("line %d: %s = %d (%s), not %d (%s)\n", __LINE__, #got, g_, startWhyText(g_), w_, startWhyText(w_)); } } while (0)

static std::map<std::string, std::string> ordinary() {
	return {{"THEME", "0"}, {"SHOW_MAIN_MENU", "0"}, {"AUTORUNSLOT1", "0"}, {"LIMITED_MODE", "0"}, {"LANGUAGE_SET", "1"}, {"REGION_SET", "1"}, {"AUTORUNGAME", "0"},
	        {"PREVIOUS_USED_DEVICE", "0"}, {"LAUNCH_TYPE", "1"}, {"DSIWARE_BOOTER", "1"}, {"SAVE_LOCATION", "0"}, {"INTERNET_BROWSER_LAUNCHED", "0"},
	        {"CONSOLE_MODEL", "0"}, {"SYS_REGION", "1"}, {"LAUNCHER_APP", "4"}, {"SLEEP_MODE", "1"}, {"DSI_SPLASH", "1"}};
}
static std::string text(const std::map<std::string, std::string> &m, const char *eol = "\r\n") {
	std::string s = std::string("[SRLOADER]") + eol + "ROM_FOLDER = sd:/THEME = 9" + eol;
	for (auto &k : m) s += k.first + " = " + k.second + eol;
	return s + eol + "[NDS-BOOTSTRAP]" + eol + "X = 1" + eol;
}
static uint8_t menu[0x200];
static const uint32_t MENU = 8729088;
static void crc() {
	uint32_t c = 0xFFFF;
	for (int i = 0; i < 0x15E; i++) { c ^= menu[i]; for (int b = 0; b < 8; b++) c = c >> 1 ^ (c & 1 ? 0xA001 : 0); }
	menu[0x15E] = c; menu[0x15F] = c >> 8;
}
static void word(int at, uint32_t v) { for (int i = 0; i < 4; i++) menu[at + i] = v >> 8 * i; }
static void makeMenu() {
	memset(menu, 0, sizeof menu); memcpy(menu, "TWLMENUPP", 9); memcpy(menu + 12, "SRLA", 4); menu[0x12] = 2; menu[0x1E] = 1;
	word(0x20, 0x4000); word(0x2C, 1935968); word(0x30, 0x1dcc00); word(0x3C, 0xdb14); word(0x1C0, 0x84c400); word(0x1CC, 12); word(0x1D0, 0x84c600); word(0x1DC, 0x6b24);
	crc();
}
static StartSeesFiles files(const std::string &s) { return {s.data(), (int32_t)s.size(), 0, 1, 1, 0, 0, 0, 0, menu, MENU}; }
static int ask(const std::string &s, int hiya = 0) { StartSeesFiles f = files(s); f.hiya = hiya; return startByFiles(&f); }
static int with(const char *k, const char *v, int hiya = 0) { auto m = ordinary(); m[k] = v; return ask(text(m), hiya); }

int main(int argc, char **argv) {
	makeMenu();
	if (argc == 4) {	// a real settings.ini, a real menu, "hiya" or "-": what the answer would be
		std::string s; int c; FILE *f = fopen(argv[1], "rb"); while (f && (c = fgetc(f)) != EOF) s += (char)c;
		FILE *g = fopen(argv[2], "rb"); if (!f || !g || fread(menu, 1, 0x200, g) != 0x200) return 2;
		fseek(g, 0, SEEK_END); StartSeesFiles x = files(s); x.menuBytes = ftell(g); x.hiya = argv[3][0] == 'h';
		puts(startWhyText(startByFiles(&x))); return 0;
	}
	// files: the ordinary card, then one thing wrong at a time
	IS(ask(text(ordinary())), START_WHY_DIRECT);
	IS(ask(text(ordinary(), "\n")), START_WHY_DIRECT);
	for (const char *t : {"0", "1", "4", "5"}) IS(with("THEME", t), START_WHY_DIRECT);
	for (const char *t : {"2", "3", "6", "7", "-1", "99"}) IS(with("THEME", t), START_WHY_OTHER);
	for (const char *k : {"SHOW_MAIN_MENU", "AUTORUNSLOT1", "LIMITED_MODE"}) for (const char *v : {"1", "2", "-1"}) {
		IS(with(k, v), k[0] == 'A' ? START_WHY_OTHER : START_WHY_DIRECT);	// Porchlight has no line for the other two: an older card's words do not count
		for (const char *t : {"1", "4", "5"}) { auto m = ordinary(); m[k] = v; m["THEME"] = t; IS(ask(text(m)), START_WHY_OTHER); }
	}
	for (const char *t : {"0", "4"}) for (int c = 0; c < 4; c++) {	// the colour of the DSi's own sign, the same
		auto m = ordinary(); m["THEME"] = t; m["NINTENDO_LOGO_COLOR"] = std::to_string(c); const std::string s = text(m);
		IS(startIntros(s.data(), s.size()).colour, *t == '0' ? 1 : c);
	}
	for (const char *k : {"LANGUAGE_SET", "REGION_SET"}) IS(with(k, "0"), START_WHY_OTHER);
	// the lid: the title program asks when the switch and the setting do not agree, and only then
	for (int sleep = 0; sleep < 2; sleep++) for (int closed = 0; closed < 2; closed++) {
		auto m = ordinary(); m["SLEEP_MODE"] = std::to_string(sleep); const std::string t = text(m); StartSeesFiles f = files(t); f.lidClosed = closed;
		IS(startByFiles(&f), (closed && sleep) || (!closed && !sleep) ? START_WHY_LID : START_WHY_DIRECT);
	}
	// a card in the slot: only with the setting that lets the title program look for a flashcard; without a card nobody asks for it
	for (const char *v : {"0", "1", "-", "", (const char *)nullptr}) for (int in = 0; in < 2; in++) {
		auto m = ordinary(); if (v) m["SECONDARY_ACCESS"] = v;
		const std::string t = text(m); StartSeesFiles f = files(t); f.cardIn = in;
		IS(startByFiles(&f), !in || (v && *v == '0') ? START_WHY_DIRECT : v && *v == '1' ? START_WHY_CARD : START_WHY_BAD_SETTINGS);
	}
	IS(with("AUTORUNGAME", "1"), START_WHY_LAST_GAME);
	IS(with("PREVIOUS_USED_DEVICE", "1"), START_WHY_FLASHCARD);
	IS(with("INTERNET_BROWSER_LAUNCHED", "1"), START_WHY_BROWSER);
	for (const char *v : {"1", "2", "3"}) IS(with("CONSOLE_MODEL", v), START_WHY_MODEL);
	for (const char *k : {"SYS_REGION", "LAUNCHER_APP"}) { IS(with(k, "-1"), START_WHY_REGION); IS(with(k, "-1", 1), START_WHY_DIRECT); }
	// DSiWare: every kind of last start, way of starting it and place of the saves, against the title program's own condition
	for (int l = 0; l < 28; l++) for (int b = 0; b < 2; b++) for (int p = 0; p < 3; p++) {
		auto m = ordinary(); m["LAUNCH_TYPE"] = std::to_string(l); m["DSIWARE_BOOTER"] = std::to_string(b); m["SAVE_LOCATION"] = std::to_string(p);
		IS(ask(text(m)), l == 3 && b == 0 && p != 1 ? START_WHY_SAVE_BACK : START_WHY_DIRECT);
	}
	// and a save that lies beside its program, whatever the general setting says: the game's own may have been another
	{
		static std::vector<std::string> card, asked; static int (*there)(const char *) = [](const char *p) -> int { asked.push_back(p); for (auto &c : card) if (c == p) return 1; return 0; };
		auto away = [&](std::map<std::string, std::string> m, const char *path, std::vector<std::string> on) {
			card = on; asked.clear(); if (path) m["ROM_PATH"] = path; const std::string t = text(m);
			char *exact = (char *)malloc(t.size()); memcpy(exact, t.data(), t.size()); const int r = startSaveAway(exact, (int32_t)t.size(), there); free(exact);
			StartSeesFiles f = files(t); f.saveAway = r; return startByFiles(&f);
		};
		auto ware = ordinary(); ware["LAUNCH_TYPE"] = "3";
		const char *game = "sd:/roms/dsiware/A.b (USA).dsi";
		IS(away(ware, game, {}), START_WHY_DIRECT); IS((int)asked.size(), 2);
		IS(asked[0] == "sd:/roms/dsiware/A.b (USA).pub" && asked[1] == "sd:/roms/dsiware/A.b (USA).prv", 1);
		IS(away(ware, game, {"sd:/roms/dsiware/A.b (USA).pub"}), START_WHY_SAVE_BACK); IS(away(ware, game, {"sd:/roms/dsiware/A.b (USA).prv"}), START_WHY_SAVE_BACK);
		IS(away(ware, game, {"sd:/roms/dsiware/saves/A.b (USA).pub", "sd:/roms/dsiware/A.pub"}), START_WHY_DIRECT);
		for (const char *p : {(const char *)nullptr, "", "x", "fat:/a.dsi", "sd:/a", "sd:/a.", "sd:/x.y/a", "sd:/x/.dsi", "sd:/x/a.dsi.dsi", "sd:/x/a.dsib.dsi"}) IS(away(ware, p, {}), START_WHY_SAVE_BACK);	// cannot be told: the title program looks
		for (const char *p : {"sd:/a.dsi", "sd:/x.dsi/a.dsi", "sd:/a.app", "sd:/x/a.d.dsi"}) IS(away(ware, p, {}), START_WHY_DIRECT);
		IS(away(ware, ("sd:/" + std::string(504, 'a') + ".dsi").c_str(), {}), START_WHY_DIRECT); IS(away(ware, ("sd:/" + std::string(505, 'a') + ".dsi").c_str(), {}), START_WHY_SAVE_BACK);
		auto beside = ware; beside["SAVE_LOCATION"] = "1"; IS(away(beside, game, {"sd:/roms/dsiware/A.b (USA).pub"}), START_WHY_DIRECT);	// there it belongs
		for (int l = 0; l < 28; l++) if (l != 3) { auto m = ware; m["LAUNCH_TYPE"] = std::to_string(l); IS(away(m, game, {"sd:/roms/dsiware/A.b (USA).pub"}), START_WHY_DIRECT); IS((int)asked.size(), 0); }
		IS(startSaveAway(nullptr, 5, there), 0); IS(startSaveAway("", -1, there), 0);
	}
	// may the porch go on through the title program? A new card as Setup makes it, and the lines Setup may leave out; everything that wants the screens there: no
	{
		const std::map<std::string, std::string> fresh = {{"LANGUAGE_SET", "1"}, {"REGION_SET", "1"}, {"DSI_SPLASH", "0"}, {"DSI_SPLASH_AUTO_SKIP", "1"}, {"SHOWLOGO", "0"}};
		auto may = [](const std::map<std::string, std::string> &m, void (*change)(StartSeesFiles &) = nullptr) { const std::string t = text(m); StartSeesFiles f = files(t); f.loaderIni = f.biosCopies = 0; if (change) change(f); return startPorchThrough(&f); };
		IS(may(fresh), 1);
		auto full = ordinary(); full["SHOWLOGO"] = "0"; IS(may(full), 1);	// DSI_SPLASH 1 and nobody has chosen: Porchlight alone
		for (const char *k : {"LANGUAGE_SET", "REGION_SET", "SHOWLOGO"}) { auto m = fresh; m.erase(k); IS(may(m), 0); m[k] = k[0] == 'S' ? "1" : "0"; IS(may(m), 0); }
		for (auto &l : std::vector<std::pair<const char *, const char *>>{{"THEME", "2"}, {"AUTORUNSLOT1", "1"}, {"SLEEP_MODE", "0"}, {"AUTORUNGAME", "1"}, {"PREVIOUS_USED_DEVICE", "1"}, {"PORCHLIGHT_SPLASH", "0"}, {"MACRO_MODE", "1"}, {"LAUNCH_TYPE", "3"}}) { auto m = fresh; m[l.first] = l.second; IS(may(m), 0); }
		{ auto m = fresh; m["PORCHLIGHT_SPLASH"] = "1"; IS(may(m), 1); m["DSI_SPLASH"] = "1"; IS(may(m), 0); }		// the DSi logo first
		{ auto m = fresh; m["LAUNCH_TYPE"] = "3"; m["SAVE_LOCATION"] = "1"; IS(may(m), 1); }
		{ auto m = fresh; m["SECONDARY_ACCESS"] = "1"; IS(may(m), 1); IS(may(m, [](StartSeesFiles &f) { f.cardIn = 1; }), 0); }
		IS(may(fresh, [](StartSeesFiles &f) { f.cardIn = 1; }), 1); IS(may(fresh, [](StartSeesFiles &f) { f.lidClosed = 1; }), 0); IS(may(fresh, [](StartSeesFiles &f) { f.gameAgain = 1; }), 0);
		IS(may(fresh, [](StartSeesFiles &f) { f.settingsBytes = -1; }), 0); IS(may(fresh, [](StartSeesFiles &f) { f.settingsBytes = 0; }), 0); IS(may(fresh, [](StartSeesFiles &f) { f.settings = nullptr; }), 0); IS(may(fresh, [](StartSeesFiles &f) { f.menuBytes = 0; }), 0);
	}
	// what a new kit asks of nds-bootstrap.ini besides
	for (auto &l : std::vector<std::pair<const char *, int>>{{"[NDS-BOOTSTRAP]\r\nDONORTWLONLY0_NDS_PATH = nand:/title/a.app\r\n", 0}, {"[NDS-BOOTSTRAP]\r\nDONORTWLONLY0_NDS_PATH = \r\n", 1}, {"[NDS-BOOTSTRAP]\r\nDONORTWLONLY0_NDS_PATH =\r\n", 1},
		{"[NDS-BOOTSTRAP]\r\nDONORTWLONLY_NDS_PATH = nand:/a\r\n", 1}, {"[NDS-BOOTSTRAP]\r\n", 1}, {"[OTHER]\r\nDONORTWLONLY0_NDS_PATH = nand:/a\r\n", 1}, {"", 1}}) IS(startDonorMissing(l.first, (int32_t)strlen(l.first)), l.second);
	IS(startDonorMissing("", -1), 1);
	// settings.ini: each asked line missing, twice, twice with the same value, in another part, empty, not a number, behind a comment sign
	for (auto &k : ordinary()) {
		auto m = ordinary(); m.erase(k.first);
		IS(ask(text(m)), START_WHY_BAD_SETTINGS);
		IS(ask(text(ordinary()) + k.first + " = " + k.second + "\r\n"), START_WHY_BAD_SETTINGS);
		IS(ask(text(m) + k.first + " = " + k.second + "\r\n"), START_WHY_BAD_SETTINGS);
		IS(ask("; " + k.first + " = " + k.second + "\r\n" + text(m)), START_WHY_BAD_SETTINGS);
		for (const char *v : {"", "-", "x", "1x", "0x1", "1 1", "1234567890"}) IS(with(k.first.c_str(), v), START_WHY_BAD_SETTINGS);
		IS(ask(k.first + "\r\n" + text(ordinary())), START_WHY_BAD_SETTINGS);
		IS(ask(k.first + "_2 = 5\r\n" + text(ordinary())), START_WHY_DIRECT);
		IS(ask("NOT_" + k.first + " = 5\r\n" + text(ordinary())), START_WHY_DIRECT);
	}
	// cut short at every byte: never directly before the last asked line stands there whole, never past the end
	{
		const std::string all = text(ordinary());
		const size_t whole = all.find('\r', all.find("THEME = 0")) + 1;		// the last of the names
		for (size_t n = 0; n <= all.size(); n++) {
			char *exact = (char *)malloc(n ? n : 1); memcpy(exact, all.data(), n);
			StartSeesFiles f = files(all); f.settings = exact; f.settingsBytes = (int32_t)n;
			IS(startByFiles(&f), n >= whole ? START_WHY_DIRECT : START_WHY_BAD_SETTINGS);
			free(exact);
		}
	}
	// rubbish instead of a file
	srand(1);
	for (int i = 0; i < 20000; i++) {
		std::string s = text(ordinary()); const int n = 1 + rand() % 4;
		for (int j = 0; j < n; j++) s[rand() % s.size()] = (char)rand();
		ask(s); checks++;
	}
	const std::string good = text(ordinary());
	StartSeesFiles f = files(good);
#define ONE(field, value, want) do { StartSeesFiles g = f; g.field = value; IS(startByFiles(&g), want); } while (0)
	ONE(settingsBytes, -1, START_WHY_NO_SETTINGS); ONE(settings, nullptr, START_WHY_NO_SETTINGS); ONE(settingsBytes, 0, START_WHY_BAD_SETTINGS);
	ONE(loaderIni, 0, START_WHY_NO_LOADER); ONE(biosCopies, 0, START_WHY_NO_BIOS); ONE(gameAgain, 1, START_WHY_GAME_AGAIN);
	ONE(menu, nullptr, START_WHY_NOT_MENU); ONE(menuBytes, 0, START_WHY_NOT_MENU); ONE(menuBytes, 0x84c600 + 0x6b24 - 1, START_WHY_NOT_MENU); ONE(menuBytes, 0x84c600 + 0x6b24, START_WHY_DIRECT);
	for (int i = 0; i < 0x160; i++) { menu[i] ^= 1; IS(startByFiles(&f), START_WHY_NOT_MENU); menu[i] ^= 1; }
	menu[0x1E] = 0; crc(); IS(startByFiles(&f), START_WHY_NOT_MENU);	// the official menu
	makeMenu(); IS(startByFiles(&f), START_WHY_DIRECT);

	// memory and registers
	uint8_t block[0x49] = {}; block[0] = 1; block[0x48] = 0x30;
	const StartSeesConsole c = {1, 0x93FFFB06, 0, block};
	IS(startByConsole(&c), START_WHY_DIRECT);
#define TWO(field, value, want) do { StartSeesConsole d = c; d.field = value; IS(startByConsole(&d), want); } while (0)
	TWO(dsiMode, 0, START_WHY_LOCKED); TWO(arm7Scfg, 0, START_WHY_LOCKED);
	for (int k = 0; k < 1 << 14; k++) TWO(buttons, (uint32_t)k, k & 6 ? START_WHY_HELD : START_WHY_DIRECT);	// B and SELECT, with whatever else
	for (int at : {0, 1, 2, 4, 0x48}) for (int v = 0; v < 256; v++) {
		uint8_t b[0x49]; memcpy(b, block, sizeof b); b[at] = v;
		TWO(console, b, (at == 0 || at == 0x48 ? v != 0 : v == 0) ? START_WHY_DIRECT : START_WHY_CONSOLE);
	}

	// the mark: whole or nothing
	uint8_t s[START_MARK_BYTES]; StartMark m = {START_ARRIVED, 0, 0}, r;
	startMarkPut(s, &m); IS(startMarkRead(s, &r) && startMarkSame(&m, &r), 1);
	for (int i = 0; i < 16; i++) for (int b = 0; b < 8; b++) { s[i] ^= 1 << b; IS(startMarkRead(s, &r), 0); s[i] ^= 1 << b; }
	memset(s, 0, sizeof s); IS(startMarkRead(s, &r), 0); memset(s, 0xFF, sizeof s); IS(startMarkRead(s, &r), 0);
	StartSeesMark none = {}; IS(startByMark(&none), START_WHY_NO_MARK);
	// a life of starts. h: held key, x: hangs before the menu takes keys, .: comes up. What each start answered.
	auto life = [&](const char *steps, bool ready = false) {		// ready: a card that has all the title program would make
		StartMark k = {START_FRESH, 0, 0}; std::string out;
		for (; *steps; steps++) {
			const bool once = startThroughOnce(&k) && *steps != 'h'; StartSeesMark see = {1, k}; const int why = startWhyBoth(startByMark(&see), *steps == 'h' ? START_WHY_HELD : k.state == START_FRESH && !ready ? START_WHY_REGION : START_WHY_DIRECT);
			k = startMarkAfter(k, why); out += why == 0 ? 'D' : why == START_WHY_FRESH ? once ? 'T' : 'F' : why == START_WHY_NOT_ARRIVED ? 'n' : why == START_WHY_SLOW ? 's' : why == START_WHY_GAVE_UP ? 'G' : 'h';
			if (*steps != 'x') startMarkArrive(&k);
		}
		return out;
	};
#define LIFE(steps, want) do { ++checks; const std::string o = life(steps); if (o != want) { ++bad; printf("line %d: %s gives %s, not %s\n", __LINE__, steps, o.c_str(), want); } } while (0)
	LIFE("....", "TDDD");		// T: once through the title program with the porch, then directly
	LIFE("..x..", "TDDnD");		// one hang: the next through the title program, the one after directly
	LIFE("..h.", "TDhD");
	LIFE("..xh.", "TDDnD");		// a key held at the start after a hang: counted all the same
	LIFE("..x.x.x....", "TDDnDnDnGGG");	// three in a row: no more
	LIFE("..x.x..x.x..", "TDDnDnDDnDnD");	// one that arrives between them: counted anew
	LIFE("..xxxx..", "TDDnsssD");	// the title program's way hangs too: stays with it, and not counted twice
	LIFE("xxx.", "TFFF");		// the porch through the title program is tried once; after that the way every kit has gone
	LIFE("x..", "TFD");
	LIFE("hx..", "FDnD");
	// a new kit on a card that has everything: directly from the first start on, and as careful as ever
#define READY(steps, want) do { ++checks; const std::string o = life(steps, true); if (o != want) { ++bad; printf("line %d: %s gives %s, not %s\n", __LINE__, steps, o.c_str(), want); } } while (0)
	READY("....", "DDDD");
	READY("x...", "DnDD");		// the new menu does not come up: the title program next
	READY("h..", "FDD");		// a key held: the title program, and the kit is still new
	READY("hh.", "FhD");		// that one arrived: not new any more
	for (int mark = 0; mark < START_WHY_COUNT; mark++) for (int rest = 0; rest < START_WHY_COUNT; rest++)
		IS(startWhyBoth(mark, rest), mark == START_WHY_FRESH ? (rest ? START_WHY_FRESH : START_WHY_DIRECT) : mark ? mark : rest);
	// the menu hands the first start back once, and only on a card that kept what boot.nds has written into the mark
	StartMark kit = {}; kit.state = START_FRESH; IS(startMarkHandsBack(&kit), 0);
	StartMark went = startMarkAfter(kit, START_WHY_FRESH); IS(startMarkHandsBack(&went), 1);
	went.state = START_ARRIVED; IS(startMarkHandsBack(&went), 0);
	StartSeesMark next = {1, went}; IS(startByMark(&next), START_WHY_DIRECT);
	for (int state = 0; state < 256; state++) for (int why = 0; why < 256; why++) {
		StartMark m = {}; m.state = state; m.why = why; IS(startMarkHandsBack(&m), state == START_FRESH && why == START_WHY_FRESH);
	}
	// the menu's ground in the mark: read back whole, and not known if one bit of it is wrong; a kit's own mark has none
	{
		uint8_t b[START_MARK_BYTES]; StartMark in = {START_ARRIVED, 0, 0}, out;
		startMarkPut(b, &in); IS(startMarkRead(b, &out), 1); IS(out.ground[0] | out.ground[1], 0);
		in.theme = 3; in.length = 77; in.ground[0] = 0xFFBE; in.ground[1] = 0x8123;
		startMarkPut(b, &in); IS(startMarkRead(b, &out), 1); IS(out.ground[0], 0xFFBE); IS(out.ground[1], 0x8123); IS(out.theme, 3); IS(out.length, 77);
		for (int i = 28; i < 36; i++) for (int k = 0; k < 8; k++) { b[i] ^= 1 << k; IS(startMarkRead(b, &out), 1); IS(out.ground[0] | out.ground[1], 0); IS(out.theme, 3); b[i] ^= 1 << k; }
	}
	// what the player wants to see at power-on
	{
		auto see = [](std::map<std::string, std::string> m) { const std::string t = text(m); return startIntros(t.data(), (int32_t)t.size()); };
		auto m = ordinary(); StartIntros i = see(m);
		IS(i.dsi, 0); IS(i.porch, 1);			// DSI_SPLASH = 1 is there, but nobody has chosen
		IS(i.eggs, 1); IS(i.autoSkip, 0); IS(i.opposite, 0); IS(i.colour, 1); IS(i.language, -1); IS(i.region, -1); IS(i.macro, 0); IS(i.music != 0, 1);
		m["DSI_MUSIC"] = "0"; IS(see(m).music, 0); m["DSI_MUSIC"] = "3"; IS(see(m).music, 3); m.erase("DSI_MUSIC"); IS(see(m).music, 1);
		for (int d = 0; d < 4; d++) for (int p = 0; p < 2; p++) { m["DSI_SPLASH"] = std::to_string(d); m["PORCHLIGHT_SPLASH"] = std::to_string(p); i = see(m); IS(i.dsi, d); IS(i.porch, p); }
		for (const char *v : {"", "-", "x", "1x", "0x0", "1 0", "0123456789", "2", "-1"}) { m["DSI_SPLASH"] = "2"; m["PORCHLIGHT_SPLASH"] = v; IS(see(m).porch, 1); IS(see(m).dsi, 0); }
		std::string t = text(ordinary()) + "LANGUAGE = 6\r\nREGION = 0\r\n"; i = startIntros(t.data(), (int32_t)t.size()); IS(i.language, 6); IS(i.region, 0);
	}
	// what the starts saw: eight of them, newest first, each with its complement, nothing beside them
	{
		uint8_t b[START_MARK_BYTES + 1]; memset(b, 0xA5, sizeof b);
		IS(sizeof(StartSeen), 24); IS(8 + START_SEEN_KEPT * START_SEEN_ONE <= START_MARK_BYTES, 1);
		for (int n = 1; n <= 300; n++) {
			StartSeen one = {}; one.word = n * 0x01010101u; one.why = n % 21; one.slot = 0x10; startSeenPut(b, one);
			for (int k = 0; k < START_SEEN_KEPT; k++) {
				StartSeen r; memcpy(&r, b + 8 + k * START_SEEN_ONE, sizeof r); bool whole = true;
				for (size_t i = 0; i < sizeof r; i++) whole = whole && (b[8 + k * START_SEEN_ONE + i] ^ b[8 + k * START_SEEN_ONE + sizeof r + i]) == 0xFF;
				IS(whole, k < n); if (k < n) { IS(r.number, (n - k) & 255); IS(r.word == (n - k) * 0x01010101u, 1); IS(r.why, (n - k) % 21); }
			}
			IS(b[START_MARK_BYTES], 0xA5); IS(b[START_MARK_BYTES - 1], 0);
		}
	}
	printf("%d checks, %d wrong\n", checks, bad);
	return bad != 0;
}
