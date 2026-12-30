#pragma once
// What a homebrew program's banner says. A game's banner ends with its maker (navGameTitle.h); homebrew writes its name first
// and then version, a line about itself, its author or an address, in any order.
#include "navGameTitle.h"
#include <vector>

namespace NavHomebrewTitle {
struct Said { std::string title, author, words; };
// "GameYob v0.5.2" and "ColecoDS 11.2" without their last word; "Sonic 2" stays.
inline std::string withoutVersion(const std::string &title) {
	const size_t at = title.find_last_of(' ');
	if (at == title.npos || at + 1 == title.size()) return title;
	const auto digit = [&](size_t i) { return i < title.size() && title[i] >= '0' && title[i] <= '9'; };
	const bool v = title[at + 1] == 'v' || title[at + 1] == 'V';
	return digit(at + 1 + v) && (v || title.find('.', at) != title.npos) ? title.substr(0, at) : title;
}
// The name the facts file keeps it under: a program called like a game is not that game.
inline std::string factsName(const std::string &title) { return title.empty() ? title : "homebrew " + withoutVersion(title); }
__attribute__((cold)) inline Said read(const char16_t *banner) {   // once a game: for size
	std::vector<std::string> lines;
	const std::u16string text = NavGameTitle::words(banner);
	for (size_t from = 0; from <= text.size();) {
		const size_t end = std::min(text.find(u'\n', from), text.size());
		std::u16string line = text.substr(from, end - from);
		from = end + 1;
		const size_t a = line.find_first_not_of(u" \t\r"), b = line.find_last_not_of(u" \t\r");
		if (a != line.npos) lines.push_back(NavGameTitle::utf8(line.substr(a, b - a + 1)));
	}
	Said said;
	if (lines.empty()) return said;
	said.title = lines[0];
	std::string owner;   // of an address; the line that repeats it says nothing new
	std::vector<std::string> rest;
	bool named = false, lastIsRest = false;
	for (size_t i = 1; i < lines.size(); ++i) {
		std::string low = lines[i];
		for (char &c : low) if (c >= 'A' && c <= 'Z') c += 32;
		const auto starts = [&](std::string_view with) { return low.compare(0, with.size(), with) == 0; };
		lastIsRest = false;
		size_t skip = 0;
		for (const char *by : {"author:", "made by ", "created by ", "by ", "(c)", "\u00A9", "copyright "}) if (starts(by)) { skip = std::string_view(by).size(); break; }
		if (skip) {
			size_t at = low.find_first_not_of(' ', skip);
			const size_t year = at == low.npos ? at : low.find_first_not_of("0123456789-", at);
			if (year != low.npos && year >= at + 4 && low[year] == ' ') at = year + 1;
			if (at != low.npos) { said.author = lines[i].substr(at); named = true; }
			continue;
		}
		const size_t host = std::min(low.find("github.com/"), low.find("gitlab.com/"));
		if (host != low.npos) { owner = lines[i].substr(host + 11); owner = owner.substr(0, owner.find('/')); continue; }
		const bool digit = low[0] >= '0' && low[0] <= '9';
		if (starts("http") || starts("www.") || starts("ver") || low[0] == '(' || (low[0] == 'v' && low.size() > 1 && low[1] >= '0' && low[1] <= '9') || (digit && low.find('.') != low.npos)) continue;
		rest.push_back(lines[i]); lastIsRest = i + 1 == lines.size();
	}
	if (!named && !owner.empty()) { said.author = owner; named = true; }
	if (!named && lastIsRest && std::string_view("!?.").find(rest.back().back()) == std::string_view::npos) { said.author = rest.back(); rest.pop_back(); }
	for (const auto &r : rest) if (r != said.author) { if (!said.words.empty()) said.words += ' '; said.words += r; }
	return said;
}
}
