// What stands in a place of the row when it is not simply a tile with its picture on it. One set for everything that takes a
// tile or its picture away for a moment and brings it back:
//   Blank  the tile stays, its picture is on its way (a folder's games landing on their tiles)
//   Gone   the tile itself is away, its empty place shows (a game that starts)
// The row still knows its game in every state: A, the arrows and the stylus work at once, and nothing here holds a key back.
// Any new press puts every missing picture on its tile in the same refresh.
// All of it is called from the refresh interrupt, where the row is drawn. No game, folder or theme is known here.
#pragma once
#include <cstdint>
struct NavRowTiles {
    enum State : uint8_t { Whole, Blank, Gone };
    static constexpr int Slots = 40, Low = 2;       // a picture lands two dots low, as still pictures come up two dots off their tile
    static constexpr int Longest = 90;              // refreshes a picture may stay away: a landing that never comes must not leave a hole
    State state[Slots] = {};
    uint8_t low[Slots] = {}, age[Slots] = {};
    int16_t midX[Slots] = {}, midY[Slots] = {};
    bool seen[Slots] = {};
    uint32_t keys = ~0u;                            // held at the last refresh
    bool busy = false;                              // something has changed since the last drawing

    static bool on(int slot) { return slot >= 0 && slot < Slots; }
    void blank(int slot) { if (on(slot)) { state[slot] = Blank; low[slot] = age[slot] = 0; busy = true; } }
    void landed(int slot) { if (on(slot) && state[slot] == Blank) { state[slot] = Whole; low[slot] = Low + 1; busy = true; } }
    void gone(int slot, bool away) { if (on(slot) && (state[slot] == Gone) != away) { state[slot] = away ? Gone : Whole; low[slot] = age[slot] = 0; busy = true; } }
    void fill() { for (int i = 0; i < Slots; ++i) if (state[i] == Blank) { state[i] = Whole; low[i] = 0; busy = true; } }
    void clear() { for (int i = 0; i < Slots; ++i) { state[i] = Whole; low[i] = age[i] = 0; seen[i] = false; } busy = true; }   // another list is on the row

    // At the start of the row's drawing. held: the keys and the stylus as they are now. True: something of it moves.
    bool begin(uint32_t held) {
        if (held & ~keys) fill();
        keys = held;
        bool moves = false;
        for (int i = 0; i < Slots; ++i) {
            seen[i] = false;
            if (low[i]) { --low[i]; moves = true; }
            if (state[i] == Blank && ++age[i] >= Longest) { state[i] = Whole; moves = true; }
        }
        moves |= busy;
        busy = false;
        return moves;
    }
    bool tile(int slot) const { return !on(slot) || state[slot] != Gone; }
    bool picture(int slot) const { return !on(slot) || state[slot] == Whole; }
    int sink(int slot) const { return !on(slot) ? 0 : low[slot] < Low ? low[slot] : Low * (low[slot] > 0); }     // how low the picture sits
    void at(int slot, int x, int y) { if (on(slot)) { midX[slot] = int16_t(x); midY[slot] = int16_t(y); seen[slot] = true; } }
    // The middle of the tile in the picture being drawn; false: not on the screen.
    bool middle(int slot, int &x, int &y) const {
        if (!on(slot) || !seen[slot] || midX[slot] < -28 || midX[slot] > 256 + 28) return false;
        x = midX[slot]; y = midY[slot]; return true;
    }
};
extern NavRowTiles navRowTiles;
static inline void navRowTileBlank(int slot) { navRowTiles.blank(slot); }
static inline void navRowTileLanded(int slot) { navRowTiles.landed(slot); }
static inline void navRowTileGone(int slot, bool away) { navRowTiles.gone(slot, away); }
