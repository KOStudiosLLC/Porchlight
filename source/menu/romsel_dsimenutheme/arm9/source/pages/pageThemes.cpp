// The list of themes (yourDsi.h): as many as lie on the card, by name. The one the list rests on is prepared, A changes to it (themeLive.h).
#ifdef WIDE_TILES
#include "yourDsi.h"
#include "tileAsk.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "pageWords.h"
#include "../graphics/FontGraphic.h"
#include "../graphics/themeCircle.h"
#include "../language.h"
#include "../navThemeLine.h"
#include "../themeLive.h"
#include <dirent.h>
#include <sys/stat.h>
#include <new>

extern FontGraphic *smallFont, *compactFont;
namespace {
using namespace YourDsi;
std::u16string w(const std::string &s) { return pageWords(s); }
const char *folders() { return sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu/themes" : "fat:/_nds/TWiLightMenu/dsimenu/themes"; }

struct List final : TileSheet {
	NavThemeNames s;
	int stood = -1, still = 0, asked = -1, fits = -1;  // the line it rests on, and since when; the one that is prepared, and what is known of it (themeFits)
	int refused = -1;                                  // that one could not come in here after all
	bool taken = false;

	List() {
		title = w(STR_TH_THEME); back = w(STR_BACK);
		std::vector<std::string> found;
		if (DIR *const d = opendir(folders())) {
			while (const dirent *const e = readdir(d)) if (e->d_type == DT_DIR && e->d_name[0] != '.') found.emplace_back(e->d_name);
			closedir(d);
		}
		s.take(std::move(found), themeStands());
		filmStops();                                   // beside a film no theme would ever be ready
	}
	~List() { if (asked >= 0 && !taken) themeAhead(""); }

	bool restarts(int i) const { return !ThemeLives || i == refused || (i == asked && !fits); }
	int lines() override { return s.names.size(); }
	void line(int i, TileLine &to) override {
		to.word = themeName(s.names[i], i + 1);
		if (i == s.set) { to.value = w(STR_YD_IN_USE); to.on = true; return; }
		to.does = w(STR_TP_USE);
		if (restarts(i)) to.say = w(STR_YD_RESTARTS);
	}
	bool pass() override {
		themeLiveService(cardFree(), !keysHeld(), false);
		const int i = TilePage::line();
		if (!TilePage::stands() || i != stood) { stood = i; still = 0; return false; }       // on the way through the names nothing is prepared
		if (i == s.set || i < 0 || i >= int(s.names.size())) return false;
		if (asked != i) {
			if (++still < 20) return false;
			asked = i; fits = -1;
			themeAhead(s.names[i]);
		}
		const int now = themeFits(s.names[i]); const bool news = !now != !fits;
		fits = now;
		return news;
	}
	TileGo press(int i) override {
		const std::string &name = s.names[i];
		const auto again = [&] { Start to = Start::now(); to.theme = name; return to.go(); };
		if (restarts(i)) return again();               // the line has said so
		if (themeFitsNow(name)) {
			const bool circle = themeCircleCan();
			if (themeUseNow(name)) { taken = true; return TileGo::leave(Theme); }
			if (!circle) { themeUse(name); taken = true; return TileGo::leave(Theme); }      // at the row's next calm moment
		}
		refused = i;                                   // no room for it beside the row: now the line says so, and the next A does it
		return {};
	}
};
} // namespace

TileGo YourDsi::themes() {
	std::unique_ptr<List> p(new (std::nothrow) List);
	const int line = p ? p->s.set : 0;
	return TileGo::open(std::move(p), line);
}
// A card is set to "dark" from the first start on, and the official package has no folder of that name.
std::string YourDsi::themeStands() {
	const std::string &name = ms().dsi_theme; struct stat st;
	return !name.empty() && !stat((std::string(folders()) + "/" + name).c_str(), &st) ? name : "Default";
}
std::u16string YourDsi::themeName(const std::string &folder, int place) {
	std::u16string out;
	for (const char16_t c : w(folder + std::string(2, '\0'))) {          // (a name cut in the middle of a letter is not read past its end)
		if (c == u' ' ? out.empty() || out.back() == u' ' : c < u' ' || (!smallFont->covers({&c, 1}) && !compactFont->covers({&c, 1}))) continue;
		out += c;
	}
	while (!out.empty() && out.back() == u' ') out.pop_back();
	return !out.empty() || !place ? out : tileNamed(w(STR_YD_THEME_NUMBER), w(std::to_string(place)));
}
#endif
