#pragma once
namespace NavGenres {
inline const char *name(unsigned id) {
 static const char *const names[] = {
  "Action & Shooters",
  "Action RPGs",
  "Arcade & Racing",
  "Brain & Puzzle",
  "Cozy & Life",
  "Dungeon Crawlers",
  "Kids & Movies",
  "Long RPGs",
  "Mario & Kirby",
  "Monsters & Cards",
  "Music & Art",
  "Mystery & Stories",
  "Pokemon",
  "Tactics & Strategy",
  "Zelda & Adventure",
  "Other games",
 };
 return names[id < 15 ? id : 15];
}
}
