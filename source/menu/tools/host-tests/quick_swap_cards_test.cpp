// Rows of cards painted by a plan (each dot once, the plan kept from one edge of a card to the next) against the same cards painted whole, one over the other.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "quickSwapCards.h"
using namespace QuickSwap;
int main() {
    std::mt19937 dice(28122026); const auto any = [&](int a, int b) { return a + int(dice() % unsigned(b - a + 1)); };
    std::vector<uint16_t> dots(SmallDots), ground(256 * 192); for (auto &d : dots) d = uint16_t(dice()); for (auto &d : ground) d = uint16_t(dice() | 0x8000);
    Hand one, other; long rows = 0, made = 0, pieces = 0; int most = 0;
    for (int round = 0; round < 4000; ++round) {
        const int n = any(0, Plan::Lying); std::vector<Placed> cards(n); const Placed *on[Plan::Lying];
        for (int i = 0; i < n; ++i) {
            Placed &c = cards[i]; c.w = int16_t(any(40, 200)); c.h = c.tall = int16_t(c.w * 3 / 4); if (any(0, 3) == 0) c.h = int16_t(c.h - any(0, 12)); c.x = int16_t(any(-60, 250)); c.y = int16_t(any(-150, 190)); c.rim = int16_t(any(3, 4)); c.foot = int16_t(any(18, 46));
            c.flies = uint8_t(any(0, 2)); c.cast = any(0, 5) != 0; c.from = any(0, 5) ? dots.data() : nullptr; on[i] = &c;
        }
        Plan plan; const int a = any(0, 15) * 8, e = any(a / 8 + 1, 32) * 8;
        for (int y = 0; y < 192; ++y) {
            alignas(4) uint16_t want[256], is[256]; memcpy(want, &ground[y * 256], 512); for (auto &d : is) d = 0x1234; for (int x = 0; x < 256; ++x) if (x < a || x >= e) want[x] = 0x1234;
            for (const Placed &c : cards) other.card(want, y, a, e, c);
            if (!plan.holds(y, a, e, false)) plan.make(on, n, y, a, e, false), ++made;
            for (int i = 0; i < plan.n; ++i) if (const Plan::Piece &p = plan.p[i]; p.c) one.card(is, y, p.a, p.e, *p.c); else { if ((p.a | p.e) & 1) return printf("an odd stretch of ground\n"), 1; memcpy(is + p.a, &ground[y * 256 + p.a], size_t(p.e - p.a) * 2); }
            if (memcmp(want, is, 512)) return printf("round %d row %d is another\n", round, y), 1;
            ++rows; pieces += plan.n; most = std::max(most, plan.n);
        }
    }
    printf("PASS: %ld rows the same, %ld plans, %.1f pieces a row, %d at most of %d\n", rows, made, double(pieces) / rows, most, int(sizeof(Plan::p) / sizeof(Plan::Piece)));
}
