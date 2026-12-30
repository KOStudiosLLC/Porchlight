#ifndef STARTED_BY_HOME_H
#define STARTED_BY_HOME_H
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <strings.h>
#include <vector>
#include "common/inifile.h"

// The games that Home started itself since the menu ran last. Home may not write the menu's notes (Recent, how often a game
// was played), so they travel in the loader's file: STARTED_BY_HOME says that NDS_PATH is one of them, STARTED_BEFORE_n are
// those before it, each with how often it was started. The menu notes them all at its next start and empties the list. The
// loader looks at none of it. Too many for the file (HOME_START_ROOM): that start goes through the menu, and so notes them.
struct StartedByHome { std::string path; int times; };

namespace HomeStarted {
constexpr const char *Section = "NDS-BOOTSTRAP";
constexpr int Most = 9999;               // times one game was started, and
constexpr size_t Games = 1000;           // games on the list: more is a damaged file
inline std::string item(size_t i) { return "STARTED_BEFORE_" + std::to_string(i); }

// The last one first, each once.
inline std::vector<StartedByHome> read(CIniFile &ini) {
	std::vector<StartedByHome> games;
	const auto add = [&](const std::string &path, int times) {
		if (path.empty() || times < 1) return;
		for (auto &g : games) if (g.path == path) { g.times = std::min(g.times + times, Most); return; }
		games.push_back({path, times});
	};
	if (!ini.GetInt(Section, "STARTED_BY_HOME", 0)) return games;
	add(ini.GetString(Section, "NDS_PATH", ""), 1);
	for (size_t i = 0; i < Games && ini.HasItem(Section, item(i)); ++i) {
		const std::string is = ini.GetString(Section, item(i), "");
		const size_t gap = is.find(' ');
		if (gap != is.npos) add(is.substr(gap + 1), std::min(atoi(is.c_str()), Most));
	}
	return games;
}

// games: what read() gave before NDS_PATH became the next game's; none: the menu has noted them.
inline void write(CIniFile &ini, const std::vector<StartedByHome> &games) {
	for (size_t i = 0; i < games.size() || ini.HasItem(Section, item(i)); ++i)
		ini.SetString(Section, item(i), i < games.size() ? std::to_string(games[i].times) + " " + games[i].path : "");
}

// From one open game to the other nobody starts anything: what was played then the places on the card know (homePlaces.h homePlacesSince), and of a closed one
// the note that Home left (homeNotes.h). turn: the later, the higher. All of it in the order it was played, the last one first, each game once. A game that was
// started and has no place could not be left for another one but by a start: it lies right before the one that was started after it.
struct Visit { uint32_t turn; std::string path; };
inline std::vector<StartedByHome> withVisits(const std::vector<StartedByHome> &started, std::vector<Visit> visits) {
	const auto by = [](const auto &a, const auto &b) { return a.at > b.at; };
	struct One { uint64_t at; StartedByHome game; };
	std::vector<One> all, played;
	for (const Visit &v : visits) played.push_back({uint64_t(v.turn) * 2, {v.path, 0}});
	std::stable_sort(played.begin(), played.end(), by);
	uint64_t later = uint64_t(1) << 33;
	for (const StartedByHome &s : started) {
		const auto its = std::find_if(played.begin(), played.end(), [&](const One &o) { return !strcasecmp(o.game.path.c_str(), s.path.c_str()); });
		if (its == played.end()) { all.push_back({later - 1, s}); continue; }
		later = std::min(later, its->at);
		its->game.times = s.times;
	}
	for (const One &o : played)
		if (std::none_of(all.begin(), all.end(), [&](const One &a) { return !strcasecmp(a.game.path.c_str(), o.game.path.c_str()); })) all.push_back(o);
	std::stable_sort(all.begin(), all.end(), by);
	std::vector<StartedByHome> games;
	for (One &o : all) games.push_back(std::move(o.game));
	return games;
}
}
#endif
