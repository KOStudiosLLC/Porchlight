// A power cut at every sector an .ini save writes, on the real FatFs (fatfs-r0.14b, the base of devkitPro's libfat) over a
// card in memory. The real inifile.cpp is included whole (INIFILE names it), its stdio led onto FatFs.
//
// One save is run and every sector it writes is recorded, with the flushes between them. Then a card is made for every
// moment the power can go: everything before the last flush is on it, and of the sectors written since any choice, in any
// order (the driver keeps sectors back and lets them go as it likes). Each such card is started: a fresh program reads the
// file. It must be the old one or the new one, byte for byte, with every other file on the card as it was; the second start
// finds the same and writes nothing. A start's own repair is cut at every sector too. What a program that knows nothing of
// the copy sees (an older title program) is counted: the file must be there.
#include "fat_cut.h"
#define private public
#define protected public
#include "common/inifile.h"
#undef private
#undef protected
#ifdef HOME_GUEST          // Home over a paused game: the same rules, once it may write (hgSdMayWrite)
static bool may = true;
extern "C" bool hgSdMayWrite(void) { return may; }
#endif
#include "fat_cut_on.h"
#include INIFILE
#include "fat_cut_off.h"

static const std::string Copy = "/_nds/TWiLightMenu/ini-save.jnl", Save = "/roms/saves/Mario Kart DS.sav";
static std::string text(const std::vector<std::string> &lines) { std::string s; for (auto &l : lines) s += l + "\r\n"; return s; }
static std::vector<std::string> settings(size_t bytes, char fill) {
	std::vector<std::string> l = {"[SRLOADER]", "ROM_FOLDER = sd:/roms/", "THEME = 0", "DSI_THEME = Frutiger Aero"};
	size_t n = 0; for (auto &x : l) n += x.size() + 2;
	for (int i = 0; n < bytes; ++i) { l.push_back("KEY_" + std::to_string(i) + " = " + std::string(8 + i * 7 % 40, fill)); n += l.back().size() + 2; }
	return l;
}
static void freshProgram() {
#ifdef HAS_COPY
	iniCopySeen[0] = iniCopySeen[1] = false;
#endif
	mount();
}
// What a start finds; a program reads three of the card's files.
static std::string start(const std::string &path) { freshProgram(); CIniFile a("sd:" + path), b("sd:/_nds/nds-bootstrap.ini"); return slurp(path); }

struct Case { std::string name, path; std::vector<std::string> was, will; bool copyThere, full; };
struct Sum { unsigned long cards = 0, neither = 0, others = 0, writesAgain = 0, away = 0, repairs = 0, repairBad = 0; std::string first; };

int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IOLBF, 0);
	const bool quick = argc > 1 && !strcmp(argv[1], "--quick");
	std::mt19937 rng(20261225);
	static BYTE work[FF_MAX_SS * 64];
	const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, 4096};
	if (f_mkfs("", &opt, work, sizeof work) != FR_OK) { printf("FAIL: mkfs\n"); return 1; }
	mount();
	for (const char *d : {"/_nds", "/_nds/TWiLightMenu", "/_nds/TWiLightMenu/extras", "/_nds/TWiLightMenu/gamesettings", "/roms", "/roms/saves", "/hiya"}) f_mkdir(d);
	std::string sav; for (int i = 0; i < 65536; ++i) sav += (char)(i * 37 >> 3);
	put(Save, sav); put("/_nds/nds-bootstrap.ini", text(settings(1052, 'b')));
	settle(); const Card empty = under;
	const std::string S = "/_nds/TWiLightMenu/settings.ini", T = "/_nds/TWiLightMenu/extras/timesplayed.ini", G = "/_nds/TWiLightMenu/gamesettings/Mario Kart DS.nds.ini";
	auto line = [](std::vector<std::string> l, size_t at, const std::string &x) { if (at < l.size()) l[at] = x; else l.push_back(x); return l; };
	const auto s = settings(2353, 's'), big = settings(4090, 't'), two = settings(9000, 'u');
	std::vector<Case> cases = {      // sizes: his card, 24 Dec 2026; two across a cluster's end
		{"settings, one letter other", S, s, line(s, 2, "THEME = 3"), true, false},
		{"settings, a longer name moves every line after it", S, s, line(s, 3, "DSI_THEME = A theme with a much longer name than before"), true, false},
		{"settings, shorter", S, s, line(s, 3, "DSI_THEME = X"), true, false},
		{"settings, the first save ever: no copy file yet", S, s, line(s, 3, "DSI_THEME = White"), false, false},
		{"settings on a full card", S, s, line(s, 3, "DSI_THEME = A longer name on a full card"), true, true},
		{"a game's options, small", G, settings(160, 'g'), settings(190, 'h'), true, false},
		{"times played, over a cluster's end", T, big, line(big, 5, "KEY_1 = " + std::string(120, 'x')), true, false},
		{"three clusters, all other", T, two, settings(8800, 'v'), true, false},
		{"three clusters down to a few lines", T, two, settings(120, 'w'), true, false},
	};
	Sum all;
	for (const Case &c : cases) {
		under = empty; card.clear(); freshProgram();
		put(c.path, text(c.was));
		// What stands on the card before: another save was made, so the copy file is there, struck out.
		if (c.copyThere) { CIniFile o("sd:/_nds/nds-bootstrap.ini"); o.SetString("NDS-BOOTSTRAP", "A", "1"); o.SaveIniFile("sd:/_nds/nds-bootstrap.ini"); if (c.path != G) put(Copy + ".x", std::string(9500, 0)); }
#ifdef HAS_COPY
		if (c.copyThere && c.path != G) { FF_FIL f; UINT n; f_open(&f, Copy.c_str(), FA_WRITE); std::string z(9500, 0); f_write(&f, z.data(), z.size(), &n); f_close(&f); }
#endif
		f_unlink((Copy + ".x").c_str());
		if (c.full) fill();
		freshProgram();
		std::map<std::string, std::string> before; tree("", before);
		settle(); const Card base;
		CIniFile ini("sd:" + c.path);
		ini.m_FileContainer = c.will; ini.IndexChanged();
		events.clear();
		if (!ini.SaveIniFile("sd:" + c.path)) { check(false, c.name + ": the save itself failed"); continue; }
		const std::vector<Event> ev = events;
		const std::string was = text(c.was), will = text(c.will);
		if (slurp(c.path) != will) { check(false, c.name + ": the save did not write what it should"); continue; }
		unsigned writes = 0, flushes = 0; for (const Event &e : ev) ++(e.flush ? flushes : writes);
		Sum m;
		cuts(base, ev, rng, quick ? 4 : 24, [&](const Card &cut, size_t at) {
			++m.cards;
			auto say = [&](const std::string &x) { if (m.first.empty()) m.first = "cut at " + std::to_string(at) + " of " + std::to_string(ev.size()) + ": " + x; };
			card = cut; mount();
			FF_FILINFO i; if (f_stat(c.path.c_str(), &i) != FR_OK || i.fsize == 0) ++m.away;
			events.clear();
			const std::string got = start(c.path);
			const std::vector<Event> repair = events;
			if (got != was && got != will) { ++m.neither; size_t d = 0; while (d < got.size() && d < will.size() && got[d] == will[d]) ++d; say("neither the old nor the new file (" + std::to_string(got.size()) + " bytes, other from byte " + std::to_string(d) + ")"); }
			std::map<std::string, std::string> after; tree("", after);
			for (auto &x : before) if (x.first != c.path && x.first != Copy && after[x.first] != x.second) { ++m.others; say(x.first + " changed"); break; }
			events.clear();
			if (start(c.path) != got || !events.empty()) { ++m.writesAgain; say("the second start still writes"); }
			if (!quick && !repair.empty()) cuts(cut, repair, rng, 2, [&](const Card &again, size_t) {
				++m.repairs; card = again; const std::string g = start(c.path);
				if (g != was && g != will) { ++m.repairBad; say("the repair was cut, and the next start did not finish it"); }
			});
		});
		check(!m.neither && !m.others && !m.writesAgain && !m.repairBad && !m.away,
		      c.name + ": " + std::to_string(m.cards) + " cards after a cut (" + std::to_string(writes) + " sectors, " + std::to_string(flushes) + " flushes), " + std::to_string(m.repairs) + " with the repair cut too: " +
		      std::to_string(m.neither) + " neither old nor new, " + std::to_string(m.others) + " with another file harmed, " + std::to_string(m.away) + " without the file for an older program" + (m.first.empty() ? "" : " - " + m.first));
		all.cards += m.cards; all.repairs += m.repairs; all.neither += m.neither;
	}
	printf("%lu cards, %lu more with the repair cut; %lu held neither the old nor the new file\n", all.cards, all.repairs, all.neither);
#ifdef HAS_COPY
	// What is not a power cut.
	auto fresh = [&](const std::vector<std::string> &l) { under = empty; card.clear(); freshProgram(); put(S, text(l)); freshProgram(); };
	auto save = [&](const std::string &theme) { CIniFile i("sd:" + S); i.SetString("SRLOADER", "DSI_THEME", theme); return i.SaveIniFile("sd:" + S); };
	fresh(s); save("White"); put(S, text(line(s, 3, "DSI_THEME = From a computer")));
	check(start(S) == text(line(s, 3, "DSI_THEME = From a computer")), "what someone else writes after a save stands");
	fresh(s); save("White"); f_unlink(S.c_str());
	check(start(S) == "(none)", "a reset takes settings.ini away: it does not come back from the copy");
	fresh(s); save("White"); { std::string c = slurp(Copy); memcpy(&c[0], "INIC", 4); put(Copy, c); }   // the cut was before it was struck out
	f_unlink(S.c_str());
	check(start(S) == "(none)" && start(S) == "(none)", "taken away on a computer after a cut: it stays away");
	fresh(s); save("White"); { std::string c = slurp(Copy); memcpy(&c[0], "INIC", 4); c[60] ^= 1; put(Copy, c); } put(S, text(line(s, 3, "DSI_THEME = Black")));
	check(start(S) == text(line(s, 3, "DSI_THEME = Black")), "a copy with one wrong bit is not used");
	fresh(s); f_unlink(Copy.c_str()); fill();
	check(save("Pink") && slurp(S) == text(line(s, 3, "DSI_THEME = Pink")), "a full card that never had the copy file: saved as it always was, or no game would start");
	check(save("Pin") && start(S) == text(line(s, 3, "DSI_THEME = Pin")), "and again, with the empty copy file it left");
	fresh(s); save("White"); fill();
	check(save("Pink") && slurp(S) == text(line(s, 3, "DSI_THEME = Pink")), "a full card with recovery space keeps working");
	check(save("Pin") && save("Rose") && start(S) == text(line(s, 3, "DSI_THEME = Rose")), "and again on that card");
	fresh(s); save("White"); { std::string c = slurp(Copy); memcpy(&c[0], "INIC", 4); put(Copy, c); } put(S, text(line(s, 3, "DSI_THEME = Wh")).substr(0, 900)); freshProgram();
	{ CIniFile i; i.SetString("SRLOADER", "DSI_THEME", "Only"); i.SaveIniFile("sd:/_nds/nds-bootstrap.ini"); }
	check(slurp(S) == text(line(s, 3, "DSI_THEME = White")) && start(S) == text(line(s, 3, "DSI_THEME = White")), "a program whose first act is a save finishes the cut one first");
	fresh(s); { CIniFile i("sd:" + S); i.SetString("SRLOADER", "DSI_THEME", "Red"); refuse = true; const bool ok = i.SaveIniFile("sd:" + S); refuse = false; const bool again = i.SaveIniFileModified("sd:" + S);
	check(!ok && again && start(S) == text(line(s, 3, "DSI_THEME = Red")), "a card that takes nothing: reported, still to be saved, and saved when it does again"); }
	fresh(s); { events.clear(); start(S); check(events.empty(), "a start with nothing to finish writes nothing"); }
#ifdef HOME_GUEST
	// Cut in the middle, and the next Home may not write at first: it touches nothing and forgets nothing, and finishes it when it may.
	fresh(s); save("White"); { std::string c = slurp(Copy); memcpy(&c[0], "INIC", 4); put(Copy, c); } put(S, text(line(s, 3, "DSI_THEME = Wh")).substr(0, 900)); freshProgram();
	may = false; events.clear(); { CIniFile a("sd:" + S); }
	check(events.empty() && slurp(S).size() == 900, "Home may not write: a cut save is left as it is");
	may = true; { CIniFile a("sd:/_nds/nds-bootstrap.ini"); }
	check(slurp(S) == text(line(s, 3, "DSI_THEME = White")), "and finished by the same Home once it may");
#endif
#endif
	if (failures) { printf("FAIL: %d\n", failures); return 1; }
	printf("PASS: a power cut anywhere in a save leaves the old settings or the new ones\n");
	return 0;
}
