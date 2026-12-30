// The per-tile tables of a page in another order: what is known of an entry goes with it. from[i] is the slot whose entry belongs
// at i, -1 where nothing is at hand (what stands there stays, the caller fills it). No slot is named twice.
#pragma once
#include <cstdint>
#include <cstring>
struct SlotOrder {
    static constexpr int Slots = 40, Hand = Slots;
    struct Move { int8_t to, of; } moves[Slots + Slots / 2];     // one after the other; Hand: put aside, taken from there
    int count = 0;
    explicit SlotOrder(const int8_t (&from)[Slots]) {
        bool taken[Slots] = {}, done[Slots] = {};
        for (int8_t f : from) if (f >= 0) taken[f] = true;
        auto follow = [&](int i, int end) { for (; from[i] != end; i = from[i]) { put(i, from[i]); done[i] = true; } done[i] = true; return i; };
        for (int i = 0; i < Slots; ++i) if (!taken[i]) follow(i, -1);                       // a slot nobody needs any more begins a chain
        for (int i = 0; i < Slots; ++i) if (!done[i]) {                                     // the rest are rings
            if (from[i] == i) { done[i] = true; continue; }
            put(Hand, i);
            put(follow(i, i), Hand);
        }
    }
    template <class T, size_t N> void apply(T (&table)[N]) const {
        static_assert(N >= Slots);
        alignas(T) uint8_t hand[sizeof(T)];
        run(table, hand);
    }
    // For a large entry: `hand` is a slot of its own that nobody uses now.
    template <class T> void run(T *table, void *hand) const {
        for (int i = 0; i < count; ++i) {
            const Move m = moves[i];
            memcpy(m.to == Hand ? hand : (void *)&table[m.to], m.of == Hand ? hand : (const void *)&table[m.of], sizeof(T));
        }
    }
private:
    void put(int to, int of) { moves[count++] = {int8_t(to), int8_t(of)}; }
};
void bannerSlotsInOrder(const SlotOrder &order);                                                    // ndsheaderbanner.cpp
void titleSlotsInOrder(const SlotOrder &order, const int8_t (&from)[SlotOrder::Slots]);             // iconTitle.cpp
