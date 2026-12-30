#include "navThemeLine.h"
#ifndef HOME_GUEST
#include <dirent.h>
#include <nds.h>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "language.h"
#include "cardRun.h"
#include "gamePreview.h"
#include "navCatalogue.h"
#include "navInput.h"
#include "navSelectSheetView.h"
#include "themeLive.h"

extern volatile u32 vblankCount;
#if NAV_SELECT_SHEET
static NavThemeNames s;
static bool s_here = false, s_asked = false;
static int s_fits = -1;            // what the page says of the name: 0 it needs the restart
static u32 s_turned = 0;
static bool s_taken = false;       // A: what is prepared is still wanted when the list has closed

bool themeLineThere() {
	if (!navSelectViewEnabled() || ms().kioskMode) return false;
	static bool read = false;
	if (!read) {
		read = true;
		std::vector<std::string> found;
		if (DIR *const d = opendir(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu/themes" : "fat:/_nds/TWiLightMenu/dsimenu/themes")) {   // the menu's own card, whichever the row lists
			while (const dirent *const e = readdir(d)) if (e->d_type == DT_DIR && e->d_name[0] != '.') found.emplace_back(e->d_name);
			closedir(d);
		}
		s.take(std::move(found), ms().dsi_theme);
	} else if (!s_here && !s.names.empty() && strcasecmp(s.names[s.set].c_str(), ms().dsi_theme.c_str())) s.take(std::move(s.names), ms().dsi_theme);
	return s.names.size() > 1;
}

static void starts() { s_asked = false; s_fits = -1; s_turned = vblankCount; }
void themeLineAt(bool here) {
	if (here == s_here) return;
	s_here = here;
	if (here) { themeLineThere(); return; }
	if (!s_taken) themeAhead("");       // also on the way back to the name that is set
	s_taken = false;
	s.at = s.set;
	starts();
}
void themeLineTurn(int by) { s.turn(by); starts(); }
std::string themeLineName() { return s.names.empty() ? ms().dsi_theme : s.names[s.at]; }

bool themeLineStep() {
	// (navCardBudgetTaken() is the row's: cleared at each of its passes, it stands here as the last one left it, taken by the film.)
	themeLiveService(!navInputPending() && !gamePreviewBusy() && !cardRunBusy(), !keysHeld(), false);   // also the sounds of a change that has just been
	if (!s_here || !s.other()) return false;
	if (!s_asked) {
		if (vblankCount - s_turned < 20) return false;      // on the way through the names nothing is prepared
		s_asked = true;
		themeAhead(themeLineName());
	}
	const int fits = themeFits(themeLineName());
	const bool news = (fits == 0) != (s_fits == 0);
	s_fits = fits;
	return news;
}

std::string themeLineSays() { return "‹ " + navSelectViewName(STR_TH_THEME, themeLineName()) + " ›"; }
std::string themeLineKeys() {
	if (!s_here) return "";
	return !s.other() ? "\uE001 " + STR_BACK + "   \uE07E " + STR_TH_OTHERS
	                  : "\uE001 " + STR_BACK + "   \uE000 " + (s_fits ? STR_TH_USE : STR_TH_RESTART);
}

bool themeLineAnswers() { return !s.other() || s_fits != 0; }
ThemeLine themeLineTake() {
	if (!s.other()) return ThemeLine::Same;
	const std::string name = themeLineName();
	const bool said = s_fits == 0;
	s_fits = themeFitsNow(name);
	if (!s_fits) return said ? ThemeLine::Restart : ThemeLine::Ask;
	s.set = s.at;                  // the name stands, and what is prepared stays
	s_taken = true;
	if (!themeUseNow(name)) themeUse(name);
	return ThemeLine::Comes;
}
#else
bool themeLineThere() { return false; }
#endif
#endif
