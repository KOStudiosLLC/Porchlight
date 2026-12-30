// nav_row_order_test.cpp - the row in another order: slotOrder.h (the per-tile tables) and graphics/navRowDeal.h (the tiles' way).
#include "slotOrder.h"
#include "navRowDeal.h"
#include <algorithm>
#include <cstdio>
#include <numeric>
#include <random>
#include <vector>
static int failures = 0, checks = 0;
static void check(bool ok, const char *what) { ++checks; if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } }
struct Big { int id; char rest[500]; };

static void tables() {
    std::mt19937 rng(7);
    bool right = true, short_ = true, bounded = true;
    for (int round = 0; round < 20000; ++round) {
        int8_t from[40]; int pool[40];
        std::iota(pool, pool + 40, 0); std::shuffle(pool, pool + 40, rng);
        const int missing = round % 3 == 0 ? 0 : int(rng() % 41);
        for (int i = 0; i < 40; ++i) from[i] = int8_t(i < missing ? -1 : pool[i]);
        std::shuffle(from, from + 40, rng);
        if (round % 5 == 1) for (int i = 0; i < 40; ++i) from[i] = int8_t(i);
        const SlotOrder order(from);
        int small[41]; static Big big[41];
        for (int i = 0; i < 41; ++i) { small[i] = 100 + i; big[i].id = 100 + i; big[i].rest[499] = char(i); }
        order.apply(small); order.run(&big[0], &big[40]);
        for (int i = 0; i < 40; ++i) if (from[i] >= 0 && (small[i] != 100 + from[i] || big[i].id != 100 + from[i] || big[i].rest[499] != char(from[i]))) right = false;
        if (small[40] != 140) right = false;
        if (order.count > 60) bounded = false;
        if (round % 5 == 1 && order.count) short_ = false;
    }
    check(right, "TABLES: every slot has what belonged to its entry, whatever the order and whatever is missing; the raised tile's slot is only touched as the hand");
    check(short_, "TABLES: an order that is already there moves nothing");
    check(bounded, "TABLES: the list of moves never outgrows its room");
}

// One order after another over a row of `count`, a new one every `gap` pictures.
struct Row {
    NavRowDeal deal, last; std::vector<int> row; int chosen;       // last: the order before, its tiles still leaving
    std::vector<int> lastRow; int lastAt = 0, sent[7] = {-1, -1, -1, -1, -1, -1, -1};
    bool taking = false;                                             // the picture of the row that goes is being taken
    std::vector<int> x;     // of each entry as drawn in the last picture, 9999 out of sight
    void next(const std::vector<int> &order) {
        const int n = row.size(); std::vector<int> place(n);
        for (int i = 0; i < n; ++i) place[order[i]] = i;
        const int target = place[chosen];
        int8_t to[7], from[7];
        for (int k = -3; k <= 3; ++k) {
            to[k + 3] = chosen + k >= 0 && chosen + k < n ? int8_t(NavRowDeal::near(place[chosen + k] - target)) : NavRowDeal::Bare;
            from[k + 3] = target + k >= 0 && target + k < n ? int8_t(NavRowDeal::near(order[target + k] - chosen)) : NavRowDeal::Bare;
            if (std::abs(from[k + 3]) == 3 && deal.on) for (int j = 0; j < 7; ++j) if (sent[j] == order[target + k]) from[k + 3] = int8_t(NavRowDeal::Leaving + j - 3);
        }
        for (int k = -3; k <= 3; ++k) sent[k + 3] = std::abs(to[k + 3]) == 3 ? place[chosen + k] : -1;
        last.on = false;
        if (deal.on && deal.here) { last = deal; lastRow = going; lastAt = goingAt; }
        going = row; goingAt = chosen; taking = true;
        deal.begin(to); pending.assign(from, from + 7);
        std::vector<int> changed(n);
        for (int i = 0; i < n; ++i) changed[i] = row[order[i]];
        row = changed; chosen = target;
    }
    std::vector<int> going; int goingAt = 0; std::vector<int8_t> pending;
    void here() { int8_t from[7]; std::copy(pending.begin(), pending.end(), from); deal.deal(from, last); }
    void picture() {                                                 // navTransition.cpp's dealOn()
        const bool before = last.tick(), now = deal.tick();
        if (before && !now) deal.on = deal.here = true;
        if (taking) deal.taken();
        taking = false;
    }
    mutable bool twice = false;
    // Where every entry is in this picture.
    std::vector<int> look() const {
        std::vector<int> at(row.size(), 9999); const int n = row.size();
        if (last.on) for (int k = -3; k <= 3; ++k) {
            const int i = lastAt + k; if (i >= 0 && i < n && last.leaves(k)) at[lastRow[i]] = last.was[k + 3] + last.gone(k);
        }
        if (deal.on) for (int k = -3; k <= 3; ++k) {
            const int i = goingAt + k; if (i < 0 || i >= n) continue;
            if (std::abs(k) < 3 && (!deal.here || deal.leaves(k))) at[going[i]] = deal.was[k + 3] + deal.gone(k);
        }
        if (!deal.on || deal.here) for (int k = -3; k <= 3; ++k) {
            const int i = chosen + k; if (i < 0 || i >= n) continue;
            const int x = NavRowDeal::place(k) / 256 + deal.shift(k);
            if (std::abs(k) == 3 && std::abs(x) < 153) twice = true;  // its picture is not in the row's six
            if (std::abs(x) < 153 && deal.on && deal.here && at[row[i]] != 9999 && std::abs(at[row[i]]) < 153 && std::abs(at[row[i]] - x) > 1) twice = true;
            if (std::abs(k) < 3 || at[row[i]] == 9999) at[row[i]] = x;
        }
        return at;
    }
};
static void motion() {
    std::mt19937 rng(11);
    bool doubled = false, stands = true, smooth = true, arrives = true, seen = true; int longest = 0, most = 0, bend = 0, pops = 0, orders_ = 0;
    for (int round = 0; round < 4000; ++round) {
        Row r; const int n = 1 + rng() % 40; r.row.resize(n); std::iota(r.row.begin(), r.row.end(), 0); r.chosen = rng() % n;
        const int who = r.row[r.chosen];
        std::vector<int> before = r.look(), speed(n, 0);
        const int orders = 1 + rng() % 4, gap = 8 + rng() % 14, wait = 1 + rng() % 4;
        for (int o = 0; o < orders; ++o) {
            std::vector<int> order(n); std::iota(order.begin(), order.end(), 0); std::shuffle(order.begin(), order.end(), rng);
            r.next(order); ++orders_;
            int pictures = 0;
            for (int f = 0; f < (o + 1 < orders ? gap : 80); ++f) {
                if (f == wait) r.here();
                r.picture();
                const std::vector<int> now = r.look();
                if (now[who]) stands = false;
                for (int e = 0; e < n; ++e) {
                    // A tile's box is 64 wide, the screen's middle is 0: out of sight from 160 on.
                    const bool was = std::abs(before[e]) < 160, is = std::abs(now[e]) < 160;
                    // A jump is a sudden change of speed: glide() gives at most 6 dots a picture, the rounding of three places 2 more.
                    const int step = was && is ? now[e] - before[e] : 0;
                    if (was && is && speed[e] != 9999) { bend = std::max(bend, std::abs(step - speed[e])); if (std::abs(step - speed[e]) > 8) smooth = false; }
                    speed[e] = was && is ? step : 9999;
                    most = std::max(most, std::abs(step));
                    // It comes and goes at the edge.
                    if (was != is && std::abs(was ? before[e] : now[e]) < 160 - 30) { ++pops; seen = false; }
                }
                before = now;
                if (r.deal.on) pictures = f + 1;
            }
            if (o + 1 == orders) { if (r.deal.on) arrives = false; longest = std::max(longest, pictures - wait); }
        }
        doubled |= r.twice;
        for (int k = -2; k <= 2; ++k) { const int i = r.chosen + k; if (i >= 0 && i < n && before[r.row[i]] != NavRowDeal::place(k) / 256) arrives = false; }
    }
    check(stands, "WAY: the chosen tile never moves");
    check(smooth, "WAY: no tile jumps, not when the row that comes takes over and not when the next order comes on the way");
    check(!doubled, "WAY: no tile is drawn twice, none without its picture");
    check(seen, "WAY: a tile comes and goes only at the screen's edge");
    check(arrives, "WAY: every tile ends in its place");
    check(longest <= 30, "WAY: the row stands within half a second, turned round on the way or not");
    std::printf("INFO: at most %d dots a picture, changing by at most %d; standing %d pictures after the row that comes is ready; %d tiles taken away in sight in %d orders\n", most, bend, longest, pops, orders_);
}
int main() {
    tables(); motion();
    std::printf("%s: %d checks, %d failed\n", failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
