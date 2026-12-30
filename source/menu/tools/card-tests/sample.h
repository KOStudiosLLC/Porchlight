#pragma once
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

static_assert(CHAR_MIN == 0 && CHAR_BIT == 8 && sizeof(int) == 4, "DS byte and int widths");
inline void require(bool ok, const std::string &step) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", step.c_str());
        std::exit(1);
    }
}

// Deterministic sequences of supported inputs, never derived from a player's card.
template <typename Sample>
int samples(int argc, char **argv, const char *name, Sample sample) {
    require(argc == 3, "run via tools/card-tests/check.py");
    using Clock = std::chrono::steady_clock;
    const auto seconds = std::chrono::seconds(std::atoi(argv[1]));
    const uint32_t seed = std::strtoul(argv[2], nullptr, 10);
    std::mt19937 rng(seed);
    const auto start = Clock::now();
    unsigned n = 0;
    do {
        sample(rng, n++);
    } while (n < 8 || Clock::now() - start < seconds);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
    std::printf("PASS %s — %u cases, seed %u, %lld ms\n", name, n, seed, (long long)elapsed.count());
    return 0;
}
