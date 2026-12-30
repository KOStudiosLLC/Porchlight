#pragma once
#include "navGamesFound.h"

namespace NavGames {
// The menu alone walks the card. Home only reads complete groups using
// the regular row codec and never opens a game to decide where it belongs.
struct ViewIndex {
 struct Game { Loose file; std::string name; bool ds; char key; };
 std::vector<Game> items;
 size_t next = 0;
 bool refused = false;
 void add(const std::string &folder, const Item &entry, bool ds, uint32_t room) {
  if (refused || items.size() >= 4000 || room < 384*1024 + items.size()*240) { refused = true; return; }
  items.push_back({{(folder=="/" ? "" : folder) + "/" + entry.name, entry.size, entry.time},
                   plainName(entry.name, true), ds, 0});
 }
 template<class Lookup> bool step(int mode, Row &row, Lookup lookup) {
  if (next < items.size()) {
   Game &g = items[next++];
   g.key = mode == 3 ? '*' : mode == 2 ? viewLetter(Names::file(g.file.path)) :
           char('a' + lookup(g.file, g.ds));
   return true;
  }
  if (next == items.size()) {
   std::sort(items.begin(), items.end(), [](const Game &a,const Game &b) {
    if (a.key != b.key) return a.key < b.key;
    const int order = strcasecmp(a.name.c_str(), b.name.c_str());
    return order ? order < 0 : a.file.path < b.file.path;
   });
   row.loose.reserve(items.size());
   ++next;
   return true;
  }
  const size_t i = row.loose.size();
  if (i == items.size()) return false;
  Game &g = items[i];
  const std::string parent = g.file.path.substr(0, std::max<size_t>(1, g.file.path.rfind('/')));
  if (std::find(row.opened.begin(), row.opened.end(), parent) == row.opened.end()) row.opened.push_back(parent);
  if (row.letters.empty() || row.letters.back().from != g.key) row.letters.push_back({g.key,g.key,int(i),0});
  ++row.letters.back().count;
  row.loose.push_back(std::move(g.file));
  return true;
 }
};
}
