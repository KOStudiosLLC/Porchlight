#pragma once
// "Theme" in the SELECT list: the names of the themes on the card, one after the other with left and right. Where the bar rests on
// another name than the one that is set, that theme is prepared; A changes to it, and going to another line or closing the list
// leaves everything as it was. The change itself is themeLive.h's. Main thread only.
#include <string>
#include <strings.h>
#include <algorithm>
#include <vector>

struct NavThemeNames {                          // pure: tools/host-tests/theme_line_test.py
	std::vector<std::string> names;             // as a person looks them up: A and a are the same letter
	int at = 0, set = 0;
	void take(std::vector<std::string> found, const std::string &now) {
		names = std::move(found);
		const auto same = [&now](const std::string &n) { return !strcasecmp(n.c_str(), now.c_str()); };   // as the card compares them
		if (!now.empty() && std::none_of(names.begin(), names.end(), same)) names.push_back(now);          // its folder is gone: the built-in one stands in for it
		std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { const int d = strcasecmp(a.c_str(), b.c_str()); return d ? d < 0 : a < b; });
		at = set = int(std::find_if(names.begin(), names.end(), same) - names.begin());
		if (set == int(names.size())) at = set = 0;
	}
	void turn(int by) { if (const int n = int(names.size())) at = ((at + by) % n + n) % n; }
	bool other() const { return at != set; }
};

enum class ThemeLine { Same, Comes, Ask, Restart };
bool themeLineThere();              // there is more than one, and this page can change it. The first call reads their folder
void themeLineAt(bool here);        // the bar stands on the line, or not: then the name that is set stands there again
void themeLineTurn(int by);
bool themeLineStep();               // each refresh of the open list: true when the page has something else to say about it
std::string themeLineSays();        // its value: the name between two arrows
std::string themeLineKeys();        // the page's last line while the bar stands on it, "" else
std::string themeLineName();
bool themeLineAnswers();            // A will do something there: not Restart, which has its own sound
ThemeLine themeLineTake();          // A. Comes: at the row's next calm moment, once the list has gone. Ask: it needs the restart, and the page did not know yet
