#include <cassert>
#include <cstdio>
#include <set>
#include "../romsel_dsimenutheme/arm9/source/navRecent.h"

int main() {
    std::vector<std::string> history;
    auto path = [](int i) { return "sd:/roms/nds/folder/" + std::to_string(i) + ".nds"; };
    assert(NavRecent::visible(history, [](const auto &) { return true; }).empty());
    for (int i = 0; i < 5000; ++i) {
        history = NavRecent::launched(history, path(i));
        assert(history.size() == (size_t)std::min(i + 1, NavRecent::Limit));
        assert(history.front() == path(i));
        assert(std::set<std::string>(history.begin(), history.end()).size() == history.size());
    }
    assert(history.back() == path(4980));
    history = NavRecent::launched(history, path(4987));
    assert(history.front() == path(4987) && history[1] == path(4999) && history.back() == path(4980));
    for (int i = 0; i < 1000; ++i) history = NavRecent::launched(history, path(4987));
    assert(history.size() == NavRecent::Limit && history[1] == path(4999));
    // Same basename in a different folder/device remains a distinct game.
    history = NavRecent::launched(history, "sd:/roms/nds/other/4987.nds");
    history = NavRecent::launched(history, "fat:/roms/nds/folder/4987.nds");
    assert(history[2] == path(4987));
    const auto saved = history;
    auto visible = NavRecent::visible(history, [](const auto &p) { return p.compare(0, 5, "fat:/") != 0; });
    assert(visible.size() == 19 && visible.front() == history[1] && history == saved);
    assert(NavRecent::visible(history, [](const auto &) { return true; }) == saved);
    assert(NavRecent::visible(history, [](const auto &) { return false; }).empty());
    // Corrupt/stale entries never become launchable. An oversized input is bounded.
    for (auto p : {"", "sd:/", "other:/x.nds", "sd:/../x.nds", "sd:/x/..", "sd:/x\ny.nds", "sd:/x/./y.nds"})
        assert(!NavRecent::validPath(p));
    assert(!NavRecent::validPath(std::string("sd:/x\0y.nds", 11)));
    assert(!NavRecent::validPath("sd:/" + std::string(PATH_MAX, 'x')));
    history = {"", "sd:/../x", path(1), path(1), path(2)};
    visible = NavRecent::visible(history, [](const auto &) { return true; });
    assert((visible == std::vector<std::string>{path(1), path(2)}));
    history.clear(); for (int i = 0; i < 5000; ++i) history.push_back(path(i));
    int probes = 0;
    assert(NavRecent::visible(history, [&](const auto &) { ++probes; return true; }).size() == 20);
    assert(probes == 20 && NavRecent::launched(history, path(6000)).size() == 20);
    puts("PASS: 5000 launches, 1000 repeats, exact-path identity, eviction, missing-media restoration, invalid/oversized history");
}
