// What the row reads to list and order a folder (navListingInputs.h, navListing.h, navFolderOrder.h): Recent, the play counts, the
// hand-made order, dirInfo.twlm.ini. Whatever stands in them, every game is in the row once, and quickly.
// The file: how it is sorted, how many entries (every 3rd a folder), how they lie in the folder, which file is the strange one; its text.
// sources: universal/source/common/inifile.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "card.h"
#include <cstdarg>
#include <map>
#include "navListingInputs.h"
#include "navFolderOrder.h"
std::string formatString(const char *form, ...) { char s[64]; va_list a; va_start(a, form); vsnprintf(s, sizeof s, form, a); va_end(a); return s; }
const unsigned headerBytes = 4;
static std::string name(int i) { return (i % 3 ? "G" : "F") + std::to_string(i) + (i % 3 ? ".nds" : ""); }
void seeds(const Add &add) {
	for (int count : {3, 40, 200}) {
		std::string some, all, played, list;
		for (int i = 0; i < count; ++i) {
			all += name(i * 7 % count) + ":";
			if (i % 4 == 0) some += name(i) + ":";
			played += name(i) + " = " + std::to_string(i * 31 % 17) + "\r\n";
			list += std::to_string(i) + " = " + name(i) + "\r\n";
		}
		for (const std::string &s : {some, all}) for (int which : {0, 2}) for (int mix : {0, 1, 2}) add(std::string{char(which ? 4 : 1), char(count), char(mix), char(which)} + (which ? "[ORDER]\r\nsd:/a = " : "[RECENT]\r\nsd:/a = ") + s + "\r\n");
		add(std::string{2, char(count), 1, 1} + "[sd:/a]\r\n" + played);
		add(std::string{3, char(count), 2, 3} + "[INFO]\r\nGAMES = " + std::to_string(count) + "\r\n[LIST]\r\n" + list);
	}
	add(std::string{1, char(200), 1, 0} + "[RECENT]\r\nsd:/a = " + std::string(300000, ':') + "x\r\n");
	std::string names; for (int i = 0; i < 100000; ++i) names += "x:";
	add(std::string{1, char(200), 1, 0} + "[RECENT]\r\nsd:/a = " + names + "\r\n");
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const int sort = data[0] % 5, count = data[1], mix = data[2], which = data[3] % 4;
	static const std::string files[] = {"sd:/extras/recentlyplayed.ini", "sd:/extras/timesplayed.ini", "sd:/extras/gameorder.ini", "sd:/a/dirInfo.twlm.ini"};
	Card::put(files[which], data + 4, size - 4);
	std::vector<NavListing::Entry> row(count);
	for (int i = 0; i < count; ++i) { const int k = mix % 3 == 0 ? i : mix % 3 == 1 ? count - 1 - i : (i * 7 + mix) % count; row[i].name = name(k); row[i].isDirectory = k % 3 == 0; }
	std::map<std::string, int> before, after;
	for (const auto &e : row) ++before[e.name];
	NavListing::OrderFiles orders{&files[0], &files[1]};
	NavListing::applySortInputs(orders, "sd:/a", sort, row);
	std::vector<std::string> saved;
	if (which == 2) { CIniFile ini(files[2]); ini.GetStringVector("ORDER", "sd:/a", saved, ':'); }
	NavListing::orderRow(row, sort, &saved);
	for (const auto &e : row) ++after[e.name];
	Card::must(before == after, "a game is missing in the row, or there twice");
	if (sort < 2) for (size_t i = 1; saved.empty() && i < row.size(); ++i) for (size_t j = 0; j < i; ++j) Card::must(!NavListing::dirEntryBefore(row[i], row[j]), "an entry stands before one that comes first");
	int items = 0; std::string first;
	if (NavListing::dirInfoListing("sd:/a", &items, &first)) Card::must(items >= 0 && items <= 0xFFFF, "a number of games that no row has");
	unlink(files[which].c_str());
}
