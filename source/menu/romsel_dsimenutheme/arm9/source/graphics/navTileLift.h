// A game's still icon comes up off its tile when the selection lands on it: once, two dots, with a flat shadow of its
// own outline where it lay. The art is never changed, moved apart or redrawn, so it works for every icon there is.
// Not for an icon with its own animation (that is its life), a folder, or a settings tile.
// Calm by rule: it rises once per landing and stands. Nothing else starts it again: not a dialog that closes, not
// Details, not a wait. It never starts while something else has the player's eye (`busy`: a preview, a scene, a page
// turning); if that lasts longer than Patience the picture simply stays down for this landing.
// No card read, ever: it uses the picture the tile already shows.
#pragma once
#include <cstdint>
// THE SWITCH. 0: every icon lies flat on its tile, as before.
#define NAV_STILL_ICON_LIFT 1
struct NavTileLift {
    static constexpr int Rest = 2, Patience = 30, Falling = 3;
    static int rise(int t) { static const uint8_t up[] = {0, 0, 1, 2, 3, 3, 3, 3, Rest}; return t < 0 ? 0 : t < 9 ? up[t] : Rest; }
    int page = -1, tile = -1, fallTile = -1;
    int16_t age = -1, waited = 0, fallAge = 0;       // age -1: down. 0..: ticks since it began to rise
    bool open = false;                               // this landing has not been answered yet
    int height(int slot) const { return slot < 0 ? 0 : slot == tile && age >= 0 ? rise(age) : slot == fallTile ? 1 : 0; }
    // Once a VBlank. slot, page: the selection. still: it is a game with a still icon. there: the row has come to
    // rest on it. busy: something else moves. away: the row is taken apart (an entry is carried): all flat at once.
    // True: a height changed, the row is to be drawn.
    bool tick(int nowPage, int slot, bool still, bool there, bool busy, bool away) {
        const int before = height(tile), beforeFall = fallTile;
        bool changed = false;
        if (nowPage != page || away) {
            changed = before != 0 || fallTile >= 0;
            page = nowPage; tile = away ? -1 : slot; fallTile = -1; age = -1; waited = 0; open = !away;
            return changed;
        }
        if (slot != tile) {
            if (before) { fallTile = tile; fallAge = 0; }
            if (fallTile == slot) fallTile = -1;
            tile = slot; age = -1; waited = 0; open = true;
            return before != 0 || beforeFall != fallTile;
        }
        if (fallTile >= 0 && ++fallAge >= Falling) { fallTile = -1; changed = true; }
        if (!still) { if (age >= 0) { age = -1; changed = true; } return changed; }
        if (age >= 0) { if (age < 9) { const int h = rise(age); ++age; changed |= rise(age) != h; } return changed; }
        if (!open || !there) return changed;
        if (busy) { if (++waited > Patience) open = false; return changed; }
        open = false; age = 0;
        return changed;
    }
};
