// The words of an .argv file: a program's name and what it is started with. '#' ends a line.
// Pure (no libnds): main.cpp, iconTitle.cpp, perGameSettings.cpp and tools/card-fuzz/argv_test.cpp run this.
#pragma once
#include <stdio.h>
#include <string>
#include <vector>

// No file, or none of it is a word: empty. At most `most` words, and of the file no more than anyone would write in one:
// a film with this ending would else be taken into memory whole.
inline std::vector<std::string> argvWords(const char *path, size_t most = 32) {
	constexpr size_t Whole = 16384, Longest = 768;
	std::vector<std::string> words;
	FILE *const file = fopen(path, "rb");
	if (!file) return words;
	char piece[256];
	std::string word;
	bool note = false, done = false;
	const auto ends = [&] {
		if (word.empty()) return;
		words.push_back(word);
		word.clear();
		done = words.size() >= most;
	};
	for (size_t read = 0, got; !done && read < Whole && (got = fread(piece, 1, sizeof piece, file)) > 0; read += got)
		for (size_t i = 0; i < got && !done; ++i) {
			const char c = piece[i];
			if (c == '\n' || c == '\r') { ends(); note = false; }
			else if (note) continue;
			else if (c == '#') { ends(); note = true; }
			else if (c == ' ' || c == '\t' || c == 0) ends();
			else if (word.size() < Longest) word += c;
			else { word.clear(); note = true; }   // no name of a file is that long
		}
	if (!done) ends();
	fclose(file);
	return words;
}
// The program it starts, or nothing.
inline std::string argvProgramOf(const char *path) {
	const auto words = argvWords(path, 1);
	return words.empty() ? std::string() : words[0];
}
