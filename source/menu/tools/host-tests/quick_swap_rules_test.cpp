// The presses of quick swap (quickSwapRules.h) against a second, plain account of the page: who stands above, the list of those below, and a stack of whole pages for Undo.
#include "quickSwapRules.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <vector>
using namespace QuickSwap;
using List = std::vector<int>;
struct Page {
    int top = -1, sel = -1; List low;
    bool operator==(const Page &o) const { return top == o.top && sel == o.sel && low == o.low; }
    int open() const { return int(low.size()) + (top >= 0); }
    bool has(int k) const { return k >= 0 && (top == k || std::find(low.begin(), low.end(), k) != low.end()); }
    void rises() { if (top < 0 && !low.empty()) { top = low[0]; low.erase(low.begin()); } }
    // The one with the frame goes: the frame to the card that takes its place, at the end of the list to the one before it, and with none left below to the one above.
    void closes() {
        const auto i = std::find(low.begin(), low.end(), sel);
        if (i == low.end()) { top = -1; if (!low.empty()) sel = low[0]; return; }
        const size_t at = i - low.begin(); low.erase(i); if (!low.empty()) sel = low[std::min(at, low.size() - 1)]; else if (top >= 0) sel = top;
    }
};
static Page of(const State &s) { Page p; p.top = s.top; p.sel = s.sel; p.low.assign(s.low, s.low + s.lows); return p; }
static Rules stands(int games, int sel, bool may, bool extra = false) {
    Rules r; r.open(games + QUICK_SWAP_MENU, sel, may, QUICK_SWAP_MENU, extra); for (int t = 0; t < Opens + 60; ++t) assert(r.tick(0, true, true, true).said == Nothing); return r;
}

static void everyOrder() {      // tapped away in every order there is, and all of it undone
    int hands = 0;
    for (int n = 1; n <= 6; ++n) {
        List ids(n); std::iota(ids.begin(), ids.end(), QUICK_SWAP_MENU);
        do {
            Rules r = stands(n, -1, true); const Page first = of(r.s); std::vector<Page> was;
            for (int id : ids) {
                if (r.s.sel != id) { r.pen = id; r.tick(Pen); }
                r.tick(0); assert(r.s.sel == id && r.s.has(id) && r.s.top >= 0); was.push_back(of(r.s));
                assert(r.tick(X).said == Closes && !r.s.has(id));
            }
            assert(!r.s.open() && r.s.undo == n);
            for (auto key : {A, X, Left, Right, Up, Down, Pen}) assert(r.tick(key).mode == Stand && !r.s.open());
            for (int i = n - 1; i >= 0; --i) { assert(r.tick(Y).said == Undoes); assert(of(r.s) == was[i]); }
            Page end = of(r.s); end.sel = first.sel; assert(end == first && !r.s.undo && r.tick(B).said == Returns); ++hands;
        } while (std::next_permutation(ids.begin(), ids.end()));
    }
    assert(hands == 873); printf("%d close orders, empty page and full undo (menu=%d)\n", hands, QUICK_SWAP_MENU);
}

static void holdToClose() {     // from each card: the screen it lies on, then the other one; one at a time, each only after it was seen
    int holds = 0;
    for (int n = 1; n <= 6; ++n) for (int from = 0; from < n; ++from) {
        const int sel = from + QUICK_SWAP_MENU;
        Rules r = stands(n, sel, true); Page want = of(r.s); const Page first = want; List went;
        const auto next = [&](bool byHand) { went.push_back(want.sel); want.closes(); assert(r.s.shut >> went.back() & 1); assert(r.repeat == !byHand && of(r.s) == want && r.s.undo == int(went.size())); };
        assert(r.tick(X, true, true, true).said == Closes); next(true);
        for (int i = 1; i < n; ++i) {
            for (int j = 0; j < 200; ++j) assert(r.tick(0, true, true, false).said == Nothing);                       // a slow picture
            for (int j = 1; j < Rules::ReadFrames; ++j) assert(r.tick(0, true, true, true).said == Nothing);
            assert(r.tick(0, true, true, true).said == Closes); next(false);
        }
        // one screen first, then the other
        const bool above = first.top == sel; const int lows = int(first.low.size());
        if (above) { assert(went[0] == first.top); for (int i = 0; i < lows; ++i) assert(went[i + 1] == first.low[i]); }
        else assert(went.back() == first.top);
        for (int j = 0; j < 300; ++j) assert(r.tick(0, true, true, true).said == Nothing && !r.holding && !r.s.open());
        for (int i = n - 1; i >= 0; --i) assert(r.tick(Y, true, true, true).said == Undoes && r.s.sel == went[i] && !r.holding);
        assert(of(r.s) == first); ++holds;

        // let go of after the first one: nothing more goes, and the place above is not left empty
        r = stands(n, sel, true); r.tick(X, true, true, true); assert(r.s.due == (above && n > 1));
        for (int j = 1; j < Rules::ReadFrames; ++j) r.tick(0, true, true, true);
        for (int j = 0; j < 140; ++j) assert(r.tick(0, true, false, true).said == Nothing);
        assert(!r.s.due && r.s.open() == n - 1 && (n == 1 || r.s.top >= 0));

        for (unsigned key : {0u, unsigned(Y), unsigned(Right), unsigned(A), unsigned(B), unsigned(Tap), unsigned(Pen)}) {      // any other key ends the hold
            r = stands(n, sel, true); r.tick(X, true, true, true); for (int j = 1; j < Rules::ReadFrames; ++j) r.tick(0, true, true, true);
            for (int i = 0; i < 3; ++i) assert(r.tick(0, true, true, true, false).said == Nothing);
            r.pen = r.s.sel; assert(r.tick(key, true, key != 0, true).said != Closes && !r.holding);
            for (int j = 0; j < 140; ++j) assert(r.tick(0, true, true, true).said != Closes);
        }
        r = stands(n, sel, true); assert(!r.holding); r.tick(X, true, false, true); for (int j = 0; j < 140; ++j) assert(r.tick(0, true, true, true).said != Closes);      // X with another key
        r = stands(n, sel, true, true); const State s = r.tick(X, true, true, true); assert(s.said == Frees && s.sel == sel && s.shut == QUICK_SWAP_MENU && !r.holding);      // a place is asked for: one, and no more
        for (int j = 0; j < 140; ++j) assert(r.tick(0, true, true, true).shut == QUICK_SWAP_MENU);
    }
    Rules r; r.open(3, 1, false); for (int j = 0; j < Opens; ++j) r.tick(0);        // the held one can not be closed: the hold ends before it
    assert(r.tick(X, true, true, true).said == Closes && r.holding); for (int j = 0; j < Rules::ReadFrames; ++j) r.tick(0, true, true, true);
    assert(r.s.undo == 2 && r.s.sel == 0 && !r.holding); for (int j = 0; j < 140; ++j) assert(r.tick(0, true, true, true).said == Nothing && r.s.has(0));
    printf("%d holds: one screen, then the other, stopped at any time, undone (menu=%d)\n", holds, QUICK_SWAP_MENU);
}

int main() {
    holdToClose(); everyOrder();
    srand(11); long bad = 0, closes = 0, undoes = 0, steps = 0, none = 0, back = 0, in = 0;
    for (int hand = 0; hand < 200000; ++hand) {
        Rules r; const int n = 1 + rand() % 6; const bool nobody = n > 1 && rand() % 3 == 0, may = !nobody && (rand() & 1); r.open(n, rand() % 2 ? -1 : rand() % n, may, nobody);      // nobody: none is held, 0 is not there and never comes back
        Page p = of(r.s); std::vector<Page> was; if (p.open() != n - nobody || p.top != int(nobody) || !p.has(p.sel)) ++bad;
        for (int t = 0; t < 500; ++t) {
            const unsigned k = rand() % 4 ? 0 : 1u << (rand() % 10); r.pen = rand() % n; const bool stood = r.s.mode == Stand || r.s.t + 1 >= Opens; const State &s = r.tick(k);
            p.rises();
            if (s.said == Closes) { if (k != X || !stood || !p.open() || (!p.sel && !may)) ++bad; ++closes; was.push_back(p); p.closes(); }
            else if (s.said == Undoes) { if (was.empty()) { ++bad; break; } ++undoes; p = was.back(); was.pop_back(); }
            else if (s.said == Stepped) {
                const auto at = [&](int g) { return int(std::find(p.low.begin(), p.low.end(), g) - p.low.begin()); }; const int l = int(p.low.size()), row = Rules::up(l), a = at(p.sel), b = at(s.sel); const bool seen = t > Ready;      // (keys pressed before that count together)
                if (!p.has(s.sel) || s.sel == p.sel) ++bad;
                if (seen && k == Left && (a == l || b != a - 1)) ++bad;
                if (seen && k == Right && b != a + 1) ++bad;
                if (seen && k == Up && !(a < row ? s.sel == p.top : b == std::min(a - row, row - 1))) ++bad;
                if (seen && k == Down && !(a == l ? b < l : a < row && b == std::min(a + row, l - 1))) ++bad;
                p.sel = s.sel; ++steps;
            }
            else if (k == X && s.mode == Stand && t > Opens && p.open() && (p.sel || may)) ++bad;      // an X that did nothing
            if (!(of(s) == p) || s.open() != p.open() || s.undo != int(was.size()) || (s.due != (p.top < 0 && !p.low.empty()))) { ++bad; break; }
            for (int g = 0; g < n; ++g) if (s.has(g) != p.has(g)) ++bad;
            none += !p.open();
            if (s.mode == Go) { if (!s.sel || !s.has(s.sel)) ++bad; ++in; break; }
            if (s.mode == Back) { ++back; break; }
        }
    }
    // One game too many: only stepping, X frees the one with the frame, B leaves, A counts only after Calm without one, the pen never goes in; nothing is marked as closed in here.
    long frees = 0, calm = 0;
    for (int hand = 0; hand < 50000; ++hand) {
        Rules r; const int n = 2 + rand() % 5; r.open(n, n - 1, rand() & 1, false, true); if (r.s.top != -1 || r.s.lows != n) ++bad; int last = -1000;
        for (int t = 0; t < 300; ++t) {
            const unsigned k = rand() % 6 ? 0 : 1u << (rand() % 10); r.pen = rand() % n; const int sel = r.s.sel; const bool was = r.s.mode == Stand || r.s.t + 1 >= Opens; const State &s = r.tick(k);
            if (s.shut || s.undo || s.top != -1 || s.said == Closes || s.said == Undoes || !s.extra || (k == Pen && s.said == Goes)) ++bad;
            if (s.said == Frees) { if (k != X || !was || s.sel != sel || s.mode != Back) ++bad; ++frees; break; }
            if (k == X && was && s.mode == Stand) ++bad;
            if (k == A) { if (s.said == Goes && t - last <= Calm) ++bad; if (s.said != Goes) ++calm; last = t; }
            if (s.mode == Go || s.mode == Back) break;
        }
    }
    printf("one too many: chosen %ld, hasty A left alone %ld\n", frees, calm);
    printf("differences %ld; steps %ld, closed %ld, brought back %ld, refreshes with none left %ld, back %ld, in %ld\n", bad, steps, closes, undoes, none, back, in); return bad != 0;
}
