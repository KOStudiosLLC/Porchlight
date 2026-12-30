// What was played since the menu, in its order: the places on the card (common/homePlaces.h), Home's own starts (common/startedByHome.h) and the notes of closed games
// (common/homeNotes.h). The hop and the loader are three lines each here, as hop7.c use() and homePlace.c homePlaceTake() count.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include <unistd.h>
#include "common/homePlaces.h"
unsigned homePlaceSector(const char *) { return 0; }
using HomeStarted::Visit;
typedef std::vector<StartedByHome> Games;

static HopHead head[HOP_SPOTS]; static std::string name[HOP_SPOTS];
static std::string whole(const char *g) { return std::string("sd:/roms/") + g + ".nds"; }
static void put(unsigned k) {
    char place[] = HOP_SPOT_PATH; place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
    HopPaths p = {}; snprintf(p.game, sizeof p.game, "%s", name[k].c_str());
    FILE *f = fopen(place, "wb"); assert(f); fwrite(&head[k], 1, 512, f); fseek(f, HOP_AT_PATHS * 512, SEEK_SET); fwrite(&p, 1, 512, f); fclose(f);
}
static void get() {
    char place[] = HOP_SPOT_PATH;
    for (unsigned k = 0; k < HOP_SPOTS; ++k) { place[sizeof place - 1 - HOP_DIGIT] = '1' + k; FILE *f = fopen(place, "rb"); assert(f); assert(fread(&head[k], 1, 512, f) == 512); fclose(f); }
}
static unsigned top() { unsigned t = 0; for (auto &h : head) if (h.state && h.turn > t) t = h.turn; return t; }
static int of(const std::string &g) { for (unsigned k = 0; k < HOP_SPOTS; ++k) if (head[k].state && name[k] == g) return int(k); return -1; }
static int runs() { for (unsigned k = 0; k < HOP_SPOTS; ++k) if (head[k].state == HOP_RUNS) return int(k); return -1; }
static void loaderStarts(const char *g, bool keeps) {      // the loader: a place for this game, the count goes on
    get(); const std::string path = whole(g); const unsigned turn = top() + 1; const int r = runs();
    if (r >= 0) { if (keeps) head[r].state = HOP_WAITS, head[r].left = 9; else head[r] = {}; put(r); }
    int k = of(path); for (unsigned i = 0; k < 0 && i < HOP_SPOTS; ++i) if (!head[i].state) k = int(i);
    assert(k >= 0); head[k] = {}; head[k].magic = HOP_HEAD_MAGIC; head[k].state = HOP_RUNS; head[k].turn = turn; name[k] = path; put(k);
}
static uint32_t menuStarts(const char *g) { const uint32_t before = homePlaceStarts(whole(g)); loaderStarts(g, false); return before; }
static void hop(const char *g) { get(); const int r = runs(), k = of(whole(g)); assert(r >= 0 && k >= 0 && r != k); head[k].turn = head[r].turn + 1; head[k].state = HOP_RUNS; head[r].state = HOP_WAITS; put(r); put(k); }
static Visit shut(const char *g) { get(); const int k = of(whole(g)); assert(k >= 0); const Visit v{head[k].turn, name[k]}; head[k] = {}; put(k); return v; }
static std::string order(uint32_t before, const Games &started, std::vector<Visit> closed = {}) {
    std::vector<Visit> played; const uint32_t now = homePlacesSince(before, played); get(); assert(now == top());
    for (auto &c : closed) played.push_back(c);
    std::string all; for (auto &g : HomeStarted::withVisits(started, played)) all += std::string(all.empty() ? "" : " ") + g.path.substr(9, g.path.size() - 13);
    return all;
}
static StartedByHome by(const char *g, int times = 1) { return {whole(g), times}; }

int main() {
    char temp[] = "/tmp/played-order-XXXXXX"; assert(mkdtemp(temp) && !chdir(temp));
    std::filesystem::create_directories("sd:/_nds/nds-bootstrap/home"); std::filesystem::create_directories("sd:/roms");
    for (const char *g : {"A", "B", "C", "D", "E"}) { FILE *f = fopen(whole(g).c_str(), "wb"); assert(f); fclose(f); }
    for (unsigned k = 0; k < HOP_SPOTS; ++k) put(k);
    { std::vector<Visit> v; assert(homePlacesSince(0, v) == 0 && v.empty()); }

    // The ring: A, from there B and C are started by Home, then back to A, on to B. Off.
    uint32_t before = menuStarts("A"); assert(before == 0);
    loaderStarts("B", true); loaderStarts("C", true); hop("A"); hop("B");
    assert(order(before, {by("C"), by("B")}) == "B A C");
    { std::vector<Visit> v; before = homePlacesSince(before, v); assert(before == 5 && order(before, {}) == ""); }      // noted: from here on nothing is new

    // The menu starts E: B ran and is over, A and C wait as before and were not played since. The count falls behind what was noted, and must begin there.
    before = menuStarts("E"); assert(before == 4 && order(before, {}) == "E");
    hop("C"); assert(order(before, {}) == "C E"); hop("A"); hop("C"); assert(order(before, {}) == "C A E");
    // Closed: only the note knows of A.
    { const Visit a = shut("A"); assert(order(before, {}) == "C E" && order(before, {}, {a}) == "C A E"); }
    // The same game again from the menu, while it runs in its place: the count goes on.
    { std::vector<Visit> v; homePlacesSince(before, v); } before = menuStarts("C"); assert(before == 8 && order(before, {}) == "C");

    // One that has no place (D) was started by Home: nobody hops out of it, so it lies right before the next start. And one whose place somebody else has by now.
    loaderStarts("A", true); hop("C"); loaderStarts("B", true); hop("A");
    assert(order(before, {by("B"), by("D"), by("A")}) == "A B D C");
    assert(order(before, {by("D"), by("B"), by("A")}) == "D A B C");
    // How often Home started it stays with it; a hop is no start.
    { std::vector<Visit> v; homePlacesSince(before, v); const auto g = HomeStarted::withVisits({by("A", 3)}, v); assert(g[0].path == whole("A") && g[0].times == 3 && g[1].times == 0); }
    // Written in other letters it is the same game.
    { const auto g = HomeStarted::withVisits({{"SD:/ROMS/a.NDS", 2}}, {{4, whole("A")}, {5, whole("B")}}); assert(g.size() == 2 && g[0].path == whole("B") && g[1].times == 2); }
    // It was to come and could not: not played, but it counts. A game that is no longer on the card: neither.
    { get(); const int k = of(whole("C")); head[k].turn = top() + 1; head[k].refused = 3; put(k); assert(order(before, {}) == "A B"); }
    remove(whole("B").c_str()); assert(order(before, {}) == "A");
    std::filesystem::current_path("/"); std::filesystem::remove_all(temp);
    puts("PASS played since the menu: ring, another start, closed, without a place, refused, gone");
}
