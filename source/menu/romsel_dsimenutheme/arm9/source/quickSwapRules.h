// QUICK SWAP, the presses in the choice (lanes/SWAP/choice/TABLE.md section 3, and point 6 of lanes/SEAM/ONE-SLOT.md). No drawing and no card in here: one
// call a refresh, and what the loader has done comes in from outside. Works at the desk: tools/host-tests/quick_swap_rules_test.cpp.
//
// Above stands the game one is in (with nobody held: the one played last); below lie the others, the one played last first. A FRAME stands on one of them all, and every
// key is about that one. It moves the way one sees the cards:
//   LEFT RIGHT  the card before or after it below; from the end of the upper row into the lower one
//   UP DOWN     the other row; UP from the upper one onto the card above, DOWN from there back to where it came from
//   the pen on a card: the frame goes there; on the card that has it: in. It never closes
//   A  in, B  back, POWER  back as well
//   X  closes at once, and the next key counts at once. NOTHING is given up until one leaves: it is off the page, no more. The frame goes to the card that takes its place.
//      Keep X down to close again after the next one has stood still, one after another: from the card with the frame through all that lie on its screen, and then on the
//      other one. Begun above, nobody comes up for the one that went (due) until X is let go of; then the first one from below does
//   Y  undo: the one closed last is back where it was; and the one before it, and so on
//   A on another game: B takes it back. For Ours refreshes that is all; from then on the loader has it, and is asked (quickSwapPage.cpp recall), as long as Home stands
// ONE MORE THAN THERE IS ROOM FOR (extra): above stands the game that waits to start, below lie all the open ones, and X says which of them goes for it and leaves; there is
//   no Undo, B takes it back. A still goes into the game that has the frame, but only once A was left alone for Calm: hammering A on a tile never ends in another game.
// None left: the page stays, for Y and B. The held one closed: B leads to Home's row.
#pragma once
#include <stdint.h>
#include <algorithm>

namespace QuickSwap {

#if QUICK_SWAP_MENU
constexpr int Most = 7;                    // open games: six, and the held one's room, which is empty in the menu
#else
constexpr int Most = 6;                    // open games
#endif
constexpr int Line = 48;                   // two taps that belong together
constexpr int Ready = 4;                   // from this refresh of the opening on every key counts
constexpr int Opens = 16;                  // it stands
constexpr int Calm = 24;                   // extra: A was not pressed for so long
constexpr int Ours = 8;                    // A can be taken back so long

enum Mode : uint8_t { Shut, Open, Stand, Go, Back };
enum Key : uint16_t { Tap = 1, A = 2, B = 4, X = 8, Left = 16, Right = 32, Up = 64, Down = 128, Pen = 256, Y = 512 };
enum Said : uint8_t { Nothing, Stepped, Stopped, Goes, Returns, Stays, Closes, Undoes, Frees };      // what this refresh has brought, for sound and drawing

struct State {
    Mode mode = Shut;
    int t = 0;                             // refreshes in this mode
    int n = 0, sel = 0, was = 0;           // how many, the one with the frame, the one that had it before. With none open sel is the one closed last
    int top = -1;                          // who stands above; -1: nobody (extra: the one that waits to start)
    uint8_t low[Most] = {}; int lows = 0;  // the others: who lies in which place below
    int home = 0;                          // the place below that DOWN leads back to
    Said said = Nothing;
    bool may = false;                      // the held one can be closed (this loader lets Home stay without it)
    uint8_t shut = 0;                      // closed in here, a bit each
    bool extra = false;                    // a game waits to start, and one of these has to go for it
    int undo = 0;                          // so many of them can still come back
    bool due = false;                      // the place above is empty as long as X is held
    bool has(int k) const { return k >= 0 && k < n && !(shut >> k & 1); }
    int at(int k) const { for (int i = 0; i < lows; ++i) if (low[i] == k) return i; return -1; }      // its place below; -1: it has none
    int open() const { return lows + (top >= 0); }
};

class Rules {
public:
    State s;
    static constexpr int ReadFrames = 40;    // two thirds of a second to read the next settled selection and let go
    bool holding = false, repeat = false;
    uint8_t readFrames = 0;
    int pen = 0;                           // with Pen: the print it came down on
    void open(int n, int sel, bool may, bool nobody = false, bool extra = false) {      // nobody: none is held, 0 is empty for good. sel -1: where the frame stands by itself, on the one played before this one
        holding = repeat = false; readFrames = 0; s = State(); s.extra = extra; calm = 0; s.mode = Open; s.n = n; s.may = may; s.shut = nobody; early = 0;
        for (int k = 0; k < n; ++k) if (!s.has(k)) continue; else if (s.top < 0 && !extra) s.top = k; else s.low[s.lows++] = uint8_t(k);
        if (!s.has(sel)) sel = extra ? s.low[s.lows - 1] : nobody || !s.lows ? s.top : s.low[0];
        s.sel = s.was = sel; s.home = std::max(0, s.at(sel));
    }
    void shut() { s.mode = Shut; }
    void no() { if (s.mode == Go) to(Stand); }                             // the loader has refused: the page stands again
    void home() { to(Back); }                                              // one leaves for the row
    void given() { s.undo = 0; }                                           // one leaves: what was closed is given up
    // may: A can still be taken back (the loader has not been asked, or not answered)
    const State &tick(unsigned keys, bool may = true, bool xAlone = false, bool settled = false, bool advance = true) {
        // A hold starts with a successful press, never a key carried in from another page.
        // No queued repeats. A release on the last refresh wins over the next close.
        repeat = false;
        if (!xAlone || keys || s.mode != Stand || s.extra) holding = false;
        if (!holding || !settled) readFrames = 0;
        else if (advance && ++readFrames == ReadFrames) { keys = X; repeat = true; }
        s.said = Nothing; ++s.t; ++calm;
        if (s.due && !holding) rises();
        if (s.mode == Open && s.t >= Opens) { s.mode = Stand; }
        if (s.mode == Open || s.mode == Stand) { early |= keys; if (s.mode == Stand || s.t >= Ready) { const unsigned k = early; early = 0; press(k); } }      // pressed while it comes up: done as soon as it is there
        else if (s.mode == Go && (keys & (B | Tap)) && s.sel && s.t <= Ours && may) { to(Stand); s.said = Stays; }
        if (keys & X) {
            holding = keys == X && xAlone && s.said == Closes && s.open() && (s.sel || s.may);
            readFrames = 0;
        }
        return s;
    }
    static constexpr int up(int n) { return n < 3 ? n : (n + 1) / 2; }     // so many lie in the upper row
private:
    int calm = 0; unsigned early = 0;
    struct Gone { uint8_t k, place; } gone[Most] = {};                      // place Most: it stood above, or would have, had X been let go of
    void to(Mode m) { s.mode = m; s.t = 0; }
    void frame(int k) { s.was = s.sel; s.sel = k; s.said = Stepped; if (const int i = s.at(k); i >= 0) s.home = i; }
    void put(int i, int k) { for (int j = s.lows++; j > i; --j) s.low[j] = s.low[j - 1]; s.low[i] = uint8_t(k); }
    void take(int i) { --s.lows; for (int j = i; j < s.lows; ++j) s.low[j] = s.low[j + 1]; }
    void rises() { s.due = false; if (s.top < 0 && s.lows) { s.top = s.low[0]; take(0); s.home = std::max(0, s.at(s.sel)); } }
    void close() {
        const int k = s.sel, i = s.at(k); gone[s.undo++] = {uint8_t(k), uint8_t(i < 0 || s.top < 0 ? Most : i)}; s.shut |= 1 << k; s.was = k;
        if (i >= 0) { take(i); s.home = std::max(0, std::min(i, s.lows - 1)); if (s.lows) s.sel = s.low[s.home]; else if (s.top >= 0) s.sel = s.top; }
        else { s.top = -1; s.home = 0; if (s.lows) s.sel = s.low[0]; }
        s.due = s.top < 0 && s.lows; s.said = Closes;
    }
    void back() {
        const Gone g = gone[--s.undo]; s.shut &= ~(1 << g.k); s.was = s.sel;
        if (g.place < Most) { put(g.place, g.k); s.home = g.place; } else { if (s.top >= 0) put(0, s.top); s.top = g.k; }
        s.sel = g.k; s.said = Undoes;
    }
    void press(unsigned k) {
        if (k & (B | Tap)) { to(Back); s.said = Returns; return; }          // B before all
        if (k & A && s.extra) { const bool counts = calm > Calm; calm = 0; if (!counts) return; }
        if ((k & (A | X)) == (A | X)) return;
        if (k & Y) { if (s.undo) back(); return; }
        if (!s.open()) return;
        if (k & A) { to(s.sel ? Go : Back); s.said = Goes; return; }
        if (k & X) {
            if (s.mode != Stand) return;
            if (s.extra) { to(Back); s.said = Frees; } else if (s.sel || s.may) close();
            return;
        }
        if (k & Pen) {
            if (!s.has(pen)) return;
            if (pen != s.sel) frame(pen); else if (!s.extra) { to(s.sel ? Go : Back); s.said = Goes; }
            return;
        }
        const unsigned h = k & (Left | Right), v = k & (Up | Down);
        if (!(h == Left || h == Right || (!h && (v == Up || v == Down)))) return;
        const int i = s.at(s.sel), row = up(s.lows); int is = -1;            // the place it goes to; Most: above
        if (i < 0) is = v == Down && s.lows ? std::min(s.home, s.lows - 1) : -1;
        else if (h) is = h == Right ? (i + 1 < s.lows ? i + 1 : -1) : i - 1;
        else if (v == Up) is = i >= row ? std::min(i - row, row - 1) : s.top >= 0 ? Most : -1;
        else is = i < row && row < s.lows ? std::min(row + i, s.lows - 1) : -1;
        if (is < 0) s.said = Stopped; else frame(is == Most ? s.top : s.low[is]);
    }
};

}
