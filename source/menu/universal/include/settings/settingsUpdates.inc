// "Updates", the last page of Settings: of the program and of the page over a held game. What leaves Settings (check, putIn) is each side's own.
namespace Updates {
// What the menu writes once it has checked an update's signature: "state", the version that runs, the other one, and up to three
// sentences, a line each. state: ready (it goes in at the next start), found (nothing fetched yet), now (just changed over),
// back (the new one did not start), refused (a file on the card did not go in: then the lines are why, and how many MB more it needs), none.
constexpr const char *kNews = "/_nds/TWiLightMenu/update/news.txt";
struct News { std::string state = "none", runs, other; std::vector<std::string> lines; };
#define news (updatesNews())      // whose memory it is differs: the program's, or the page's that goes again
static News &updatesNews();

static void readNews(void) {
	news = News();
	FILE *f = fopen(kNews, "rb");
	if (!f) return;
	char text[256];
	for (int i = 0; i < 6 && fgets(text, sizeof text, f); i++) {
		text[strcspn(text, "\r\n")] = 0;
		if (i == 0) news.state = text; else if (i == 1) news.runs = text; else if (i == 2) news.other = text;
		else if (*text) news.lines.push_back(text);
	}
	fclose(f);
}

// Why a file did not go in: what it is, and the way out. A word this Settings does not know says the general thing.
struct Why { const char *word; const std::string &title, &line; };
static Why why(void) {
	const Why all[] = {{"copy", STR_(UPDATES_NOT_WHOLE), STR_(DESCRIPTION_UPDATES_NOT_WHOLE)}, {"unreal", STR_(UPDATES_NOT_REAL), STR_(DESCRIPTION_UPDATES_NOT_REAL)}, {"computer", STR_(UPDATES_COMPUTER), STR_(DESCRIPTION_UPDATES_COMPUTER)},
		{"changed", STR_(UPDATES_CHANGED), STR_(DESCRIPTION_UPDATES_CHANGED)}, {"room", STR_(UPDATES_ROOM), STR_(DESCRIPTION_UPDATES_ROOM)}, {"starts", STR_(UPDATES_STARTS), STR_(DESCRIPTION_UPDATES_STARTS)}, {"", STR_(UPDATES_NOT_IN), STR_(DESCRIPTION_UPDATES_NOT_IN)}};
	const Why *w = all; while (*w->word && news.lines[0] != w->word) w++;
	return *w;
}
static std::string way(void) {
	const bool starts = news.lines[0] == "starts" && (ms().showMainMenu || ms().autostartSlot1);           // that setting by its name
	std::string s = starts ? STR_(DESCRIPTION_UPDATES_FIRST) : why().line; const size_t at = s.find("%s");
	return at == std::string::npos ? s : s.replace(at, 2, starts ? (ms().showMainMenu ? STR_(DSCLASSICMENU) : STR_(AUTOSTARTSLOT1)) : news.lines.size() > 1 ? news.lines[1] : "");
}

// May the same file be tried once more? Not a damaged one, and none that is not ours.
static bool again(void) { return news.lines[0] != "copy" && news.lines[0] != "unreal"; }

static bool waiting(void) { return news.state == "ready" || news.state == "found"; }

// A sentence over as many lines as it needs. Where the next one begins.
static int sentence(const std::string &text, int x, int y, int width) {
	std::string line;
	size_t at = 0;
	auto put = [&]() { printSmall(false, x, y, line); y += 14; line.clear(); };
	while (at < text.size()) {
		size_t end = text.find(' ', at);
		if (end == std::string::npos) end = text.size();
		const std::string word = text.substr(at, end - at), longer = line.empty() ? word : line + " " + word;
		if (!line.empty() && calcSmallFontWidth(longer) > width) { put(); line = word; } else line = longer;
		at = end + 1;
	}
	if (!line.empty()) put();
	return y;
}

// One sheet of words until A or B.
static void sheet(const std::string &title, const std::vector<std::string> &lines) {
	pageLaunch();
	clearText(false);
	printLarge(false, 6, 1, title);
	int y = 32;
	for (const std::string &l : lines) y = sentence(l, 12, y, 232) + 6;
	printSmall(false, 0, 173, STR_(UPDATES_CLOSE), Alignment::center);
	updateText(false);
	constexpr unsigned Ends = KEY_A | KEY_B | KEY_TOUCH;
	unsigned held = keyFrame() & Ends, now;
	do { now = keyFrame() & Ends; const unsigned down = now & ~held; held = now; keyMusic(); if (down) break; } while (true);
	while (keyFrame() & Ends) keyMusic();       // the same press must not leave the settings too
	pageBack();
}

static void whatIsNew(void) {
	if (news.lines.empty()) { pageWrong(); return; }
	sheet(STR_(UPDATES_NEW_IN) + " " + (waiting() ? news.other : news.runs), news.lines);
}

static void check(void);
static void putIn(void);
static void addPage(SettingsGUI &gui) {
	readNews();
	SettingsPage page(STR_(UPDATES));
	page.option(STR_(UPDATES_LOOK), STR_(DESCRIPTION_UPDATES_LOOK), Option::Int(&ms().updates), {STR_(UPDATES_AUTOMATIC), STR_(UPDATES_TELL), STR_(OFF)}, {2, 1, 0});
#if PORCH_ONLINE                 // else no server is built into the updates program: updates come as files, and the menu finds those
	page.option(STR_(UPDATES_CHECK), STR_(DESCRIPTION_UPDATES_CHECK), Option::Nul(check), {STR_(PRESS_A)}, {0});
#endif
	if (waiting()) page.option(STR_(UPDATES_PUT_IN) + " " + news.other, news.state == "ready" ? STR_(DESCRIPTION_UPDATES_READY) : STR_(DESCRIPTION_UPDATES_FOUND), Option::Nul(news.state == "ready" ? putIn : check), {STR_(PRESS_A)}, {0});
	if (news.state == "refused" && !news.lines.empty()) page.option(STR_(UPDATES_FILE) + " " + news.other, way(), again() ? Option::Nul(check) : Option::Nul(), {why().title}, {0});
	else if (!news.lines.empty()) page.option(STR_(UPDATES_NEW_IN) + " " + (waiting() ? news.other : news.runs), STR_(DESCRIPTION_UPDATES_NEW_IN), Option::Nul(whatIsNew), {STR_(PRESS_A)}, {0});
	if (!news.runs.empty()) page.option(STR_(UPDATES_THIS), news.state == "back" ? STR_(DESCRIPTION_UPDATES_BACK) : STR_(DESCRIPTION_UPDATES_THIS), Option::Nul(), {news.runs}, {0});
	gui.addPage(page);
}
#undef news
}
