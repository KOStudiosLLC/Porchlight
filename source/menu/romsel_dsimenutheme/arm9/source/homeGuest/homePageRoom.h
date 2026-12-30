#pragma once
#include <cstdint>

// A page can use only Home's existing heap. Above the allocator's high
// address hgHeapPlanFits models the real non-contiguous regions without
// asking the supervisor for any game bytes. Reusable blocks below it are a
// credit on repeat visits. All large allocations still have a failure path.
namespace HomePageRoom {
constexpr unsigned KiB = 1024, Keep = 64 * KiB, Surface = 96 * KiB;
constexpr unsigned Book = (32 + 48 + 16 + 128 + 16) * KiB;
constexpr unsigned Settings = (4 * 48 + 192 + 12 + 20) * KiB;   // the last: the volume and brightness pill

// Check a card full of themes, fonts or filters as it is read. Account for
// vector growth, the original name, and the selected list's label and value.
// Settings can use as many names as the actual loan permits.
struct Names {
    unsigned used = 0, reserved = 0;
    template<class Permit>
    bool add(unsigned length, Permit permit) {
        if (length > 255) return false;
        // ARM9 strings are 24 bytes, a value is 8. A growing vector can
        // briefly have three slots per entry. Include two string payloads
        // with allocation headers, even when they fit in a short string.
        const unsigned cost = 4 * 24 + 8 + 2 * (length + 16);
        if (used > UINT32_MAX - cost - 4095) return false;
        if (used + cost > reserved) {
            const unsigned n = (used + cost + 4095) & ~4095u;
            if (!permit(n)) return false;
            reserved = n;
        }
        used += cost;
        return true;
    }
};

template<class Plan>
bool fits(unsigned work, bool borrowed, unsigned recycled, Plan plan) {
    // A save needs a fresh read of the entire journal while the choices
    // are still live. The same floor also leaves room for titles and sound.
    const uint32_t requests[] = {borrowed ? 0u : Surface, work, Keep};
    uint32_t need[3], count = 0;
    for (const auto bytes : requests) {
        if (!bytes) continue;
        const auto credit = recycled < bytes ? recycled : bytes;
        recycled -= credit;
        if (credit != bytes) need[count++] = bytes - credit;
    }
    return plan(need, count);
}
}
