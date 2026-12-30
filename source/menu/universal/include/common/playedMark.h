// What was played (extras/recentlyplayed.ini, timesplayed.ini: the orders "Recently played" and "Most played") is written down
// while a game starts. A list that stops the menu there would stop it at every start. So one letter is on the card meanwhile:
//   0  nothing is being written
//   1  a start did not get to its end: the next one leaves the lists alone
//   2  it did: the one after tries once more, somebody may only have switched the console off
//   3  that did not get to its end either: the lists are left alone. TWLSettings::resetSettings() takes the file away
#pragma once
#include <stdio.h>
#include <sys/stat.h>
#include <string>
#include "common/firmFile.h"

static inline std::string playedMarkPath(bool sd) { return std::string(sd ? "sd" : "fat") + ":/_nds/TWiLightMenu/extras/played.now"; }

static inline void playedMarkSet(const std::string &path, char to) {
	FILE *f = fopen(path.c_str(), "r+b");
	const bool made = !f && (f = fopen(path.c_str(), "wb"));
	if (!f) return;   // a card that takes no file does not take the lists either
	fputc(to, f);
	if (made) firmFile(f, path.c_str());
	fclose(f);
}

// Right before the lists are read and written. False: leave them alone.
static inline bool playedMarkBegin(bool sd) {
	mkdir(sd ? "sd:/_nds/TWiLightMenu/extras" : "fat:/_nds/TWiLightMenu/extras", 0777);
	const std::string path = playedMarkPath(sd);
	int was = '0';
	if (FILE *f = fopen(path.c_str(), "rb")) { was = fgetc(f); fclose(f); }
	if (was == '3') return false;
	playedMarkSet(path, was == '1' ? '2' : was == '2' ? '3' : '1');
	return was != '1';
}
static inline void playedMarkEnd(bool sd) { playedMarkSet(playedMarkPath(sd), '0'); }
