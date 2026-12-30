// GameCaseRaster::divide() is C++'s own 64-bit division, for every input.
//
// The renderer divides through it thousands of times a frame instead of
// through libgcc (gameCaseRaster.h, "exact division"): the quotient must be
// the compiler's, rounded toward zero, bit for bit, or a vertex, an edge or a
// shadow moves. This checks it against / over
//   - every sign combination of hand-picked edges: 0, 1, powers of two and
//     their neighbours, 2^31 - 1, 2^32 - 1, 2^32, 2^63 - 1, INT64_MIN,
//     divisors 1..70 and near 2^31 / 2^32, numerators at every multiple
//     boundary k*d - 1, k*d, k*d + 1;
//   - 100 million random divisions whose numerator and divisor bit lengths
//     are themselves random (so every quotient size is covered), and the
//     shapes the renderer divides: projections (2^36..2^40 over 2^21..2^23),
//     slopes (2^8..2^24 over 1..2^16), areas;
// and counts how many took the fast path (a slow fallback is allowed, a wrong
// quotient is not). Exit 0 = every quotient equal.
//   exact_divide_test [<random-count>]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "gameCaseRaster.h"

static uint64_t state = 0x9E3779B97F4A7C15ull;
static uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }
static long failures = 0, total = 0, fast = 0;
static void check(int64_t n, int64_t d) {
    if (!d) return;
    if (n == INT64_MIN && d == -1) return;   // undefined in C++ itself
    ++total;
    const int64_t want = n / d, got = GameCaseRaster::divide(n, d);
    const uint64_t un = n < 0 ? 0 - uint64_t(n) : uint64_t(n), ud = d < 0 ? 0 - uint64_t(d) : uint64_t(d);
    uint32_t q; if (!(ud >> 32) && !(un >> 63) && GameCaseRaster::divideU32(un, uint32_t(ud), q)) ++fast;
    if (want != got && failures++ < 20)
        std::printf("FAIL %lld / %lld = %lld, divide() gives %lld\n", (long long)n, (long long)d, (long long)want, (long long)got);
}
static void signs(int64_t n, int64_t d) { check(n, d); check(-n, d); check(n, -d); check(-n, -d); }
// Divisor: one reciprocal, several numerators (surfacePoint's three, a triangle's planes).
static void shared(int64_t d, const int64_t *ns, int count) {
    if (!d) return;
    const GameCaseRaster::Divisor div(d);
    for (int i = 0; i < count; ++i) {
        if (ns[i] == INT64_MIN && d == -1) continue;
        ++total;
        const int64_t want = ns[i] / d, got = div(ns[i]);
        if (want != got && failures++ < 20)
            std::printf("FAIL Divisor(%lld)(%lld) = %lld, want %lld\n", (long long)d, (long long)ns[i], (long long)got, (long long)want);
    }
}
int main(int argc, char **argv) {
    const long randoms = argc > 1 ? atol(argv[1]) : 100000000L;
    // hand-picked edges
    int64_t specials[200]; int ns = 0;
    const int64_t base[] = {0, 1, 2, 3, 7, 8, 9, 255, 256, 257, 65535, 65536, 65537, (1ll << 31) - 1, 1ll << 31, (1ll << 31) + 1,
                            (1ll << 32) - 1, 1ll << 32, (1ll << 32) + 1, (1ll << 40) - 1, 1ll << 40, (1ll << 44), (1ll << 62) - 1, 1ll << 62, INT64_MAX};
    for (int64_t b : base) specials[ns++] = b;
    for (int i = 1; i <= 70; ++i) specials[ns++] = i;
    for (int i = -3; i <= 3; ++i) { specials[ns++] = (1ll << 31) + i; specials[ns++] = (1ll << 32) + i; specials[ns++] = (1ll << 23) + i; }
    for (int i = 0; i < ns; ++i) for (int j = 0; j < ns; ++j) signs(specials[i], specials[j]);
    check(INT64_MIN, 1); check(INT64_MIN, 3); check(INT64_MIN, -7); check(INT64_MIN, (1ll << 31) - 1);
    // quotient boundaries: k*d - 1, k*d, k*d + 1
    for (long i = 0; i < 2000000; ++i) {
        const int64_t d = int64_t(next() % ((1ull << (1 + next() % 32)) - 1)) + 1;
        const int64_t k = int64_t(next() % (1ull << (next() % 33)));
        if (k && uint64_t(d) > uint64_t(INT64_MAX - 1) / uint64_t(k)) continue;   // k*d + 1 must not overflow
        const int64_t m = k * d;
        signs(m, d); signs(m - 1, d); signs(m + 1, d);
    }
    // random bit lengths
    for (long i = 0; i < randoms; ++i) {
        const int nb = int(next() % 64), db = 1 + int(next() % 40);
        const int64_t n = int64_t(next() & ((nb == 63) ? ~0ull >> 1 : (1ull << nb) - 1));
        const int64_t d = int64_t(next() & ((1ull << db) - 1));
        const uint64_t r = next();
        check(r & 1 ? -n : n, r & 2 ? -d : d);
    }
    // shared divisors, every sign, every divisor size, powers of two among them
    for (long i = 0; i < 3000000; ++i) {
        const int db = 1 + int(next() % 40);
        int64_t d = int64_t(next() & ((1ull << db) - 1));
        if (i % 7 == 0) d = int64_t(1) << (next() % 40);
        if (next() & 1) d = -d;
        int64_t ns[6];
        for (int k = 0; k < 6; ++k) { const int nb = int(next() % 63); ns[k] = int64_t(next() & ((1ull << nb) - 1)); if (next() & 1) ns[k] = -ns[k]; }
        shared(d, ns, 6);
    }
    for (int64_t d : {int64_t(1), int64_t(2), int64_t(4), int64_t(1) << 31, (int64_t(1) << 32) - 1, int64_t(1) << 32, -(int64_t(1) << 31)}) {
        const int64_t top = d > 0 && d < (int64_t(1) << 31) ? (int64_t(1) << 32) * d - 1 : 12345;   // the largest n whose quotient fits 32 bits
        const int64_t ns[] = {0, 1, -1, d, d - 1, d + 1, INT64_MAX, INT64_MIN, int64_t(1) << 44, top};
        shared(d, ns, 10);
    }
    // the renderer's own shapes
    for (long i = 0; i < 5000000; ++i) {
        const int64_t cam = int64_t((1ull << 21) + next() % (3ull << 21));
        const int64_t num = int64_t(next() % (1ull << (36 + next() % 5)));
        signs(num, cam);
        const int64_t dy = int64_t(1 + next() % 65536), dx = int64_t(next() % (1ull << (8 + next() % 17)));
        signs(dx, dy);
        const int64_t area = int64_t(1 + next() % (1ull << 32)), a = int64_t(next() % (1ull << 50));
        signs(a, area);
    }
    std::printf("%s exact_divide_test: %ld divisions, %ld wrong, %.1f%% on the fast path\n",
                failures ? "FAIL" : "PASS", total, failures, 100.0 * fast / total);
    return failures ? 1 : 0;
}
