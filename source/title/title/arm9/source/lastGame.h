// The game started last, as settings.ini names it. Its save files are named after it, with its ending exchanged: a name without one
// (a line of settings.ini lost, or a folder's name in it) is no game, and nothing is started, moved or written for it.
#pragma once
#include <stdio.h>
#include <string>
#include <sys/stat.h>

static inline bool namesGame(const std::string &path) {
	const size_t dot = path.rfind('.');
	return dot != std::string::npos && path.find('/', dot) == std::string::npos && path.find('\0') == std::string::npos;	// the card's functions would end at that one, before the ending
}

// A file the card gives, not a folder
static inline bool gameThere(const std::string &path) {
	struct stat st;
	if (!namesGame(path) || stat(path.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) return false;
	FILE *file = fopen(path.c_str(), "rb");
	if (file) fclose(file);
	return file;
}
