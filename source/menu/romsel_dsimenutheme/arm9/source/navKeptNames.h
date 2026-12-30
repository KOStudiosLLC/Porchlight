// The names in the menu's own folders of one file a game (details, cases, covers), kept in memory: what is certainly not there is
// not looked for on the card. A name that is missing cost the whole folder, two to four refreshes, and each reader asked twice.
// It may say "perhaps" of a name that is not there; it never says "no" of one that is. navFsHooks.cpp asks it for every open
// and every "is it there", and tells it of every write.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

class NavNameSet {
public:
	static constexpr size_t Most = 4096;   // 16 KB; with more of them nothing is claimed
	void begin() { sums.clear(); state = Reads; }
	void forget() { std::vector<uint32_t>().swap(sums); state = Unknown; }
	void refuse() { forget(); state = Refused; }          // not to be had: not asked for again before something is written there
	void finish() { if (state != Reads) return; std::sort(sums.begin(), sums.end()); state = Known; }
	bool wanted() const { return state == Unknown; }
	bool reading() const { return state == Reads; }
	bool known() const { return state == Known; }
	size_t count() const { return sums.size(); }
	void add(std::string_view file) {
		if (state != Reads && state != Known) return;
		if (sums.size() >= Most) return refuse();
		const uint32_t s = sum(file);
		if (state == Reads) sums.push_back(s);
		else if (const auto at = std::lower_bound(sums.begin(), sums.end(), s); at == sums.end() || *at != s) sums.insert(at, s);
	}
	// Certainly not there. Only for plain names: the card's own idea of capitals beyond A-Z, of short names (~), of \ for / and of dots and
	// spaces at the end is not repeated here.
	bool absent(std::string_view file) const {
		return state == Known && !file.empty() && file.back() != '.' && file.back() != ' ' && std::all_of(file.begin(), file.end(), [](char c) { return (unsigned char)c >= 0x20 && (unsigned char)c < 0x7F && c != '~' && c != '\\'; })
		       && !std::binary_search(sums.begin(), sums.end(), sum(file));
	}
private:
	enum { Unknown, Reads, Known, Refused } state = Unknown;
	std::vector<uint32_t> sums;   // sorted once Known
	static uint32_t sum(std::string_view t) {
		uint32_t h = 2166136261u;
		for (char c : t) h = (h ^ (unsigned char)(c >= 'A' && c <= 'Z' ? c + 32 : c)) * 16777619u;   // the card ignores capitals
		return h;
	}
};

namespace NavKeptNames {
bool readPiece(uint32_t us = 2500, int first = -1);     // a piece of a folder that is not known yet, for a pass of the resting row; `first`: this one before the others. True: the card was used
bool readDetails();                          // the same as long as the details' folder is not known: whoever asks for many of its files waits for it
bool absent(const char *path);          // certainly not there: no need to ask the card
int says(const char *path);             // 0: that; 1: the list has it; -1: not known (yet)
void noteChange(const char *path);      // written, made, renamed, deleted: whole and in small letters; null: nobody knows what
}
