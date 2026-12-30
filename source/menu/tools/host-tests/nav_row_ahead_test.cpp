// The glide of L and R turned by presses that wait (fileBrowse.cpp rowGoal, navInput.cpp navInputRowAhead): the tile they lead to is
// the tile the presses reach when they are answered one by one, and the row is never sent back on the way there.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
enum { KEY_RIGHT = 1 << 4, KEY_LEFT = 1 << 5, KEY_UP = 1 << 6, KEY_DOWN = 1 << 7, KEY_R = 1 << 8, KEY_L = 1 << 9 };
#include "../../romsel_dsimenutheme/arm9/source/navInput.h"
static bool active = true; static uint32_t vblankCount = 0;
static struct { int queued = 0; uint32_t slotAt[1] = {0}; } catcher;
static NavDpad dpad;
static int enterCriticalSection() { return 0; }
static void leaveCriticalSection(int) {}
static void sampleArrowsNow() {}
#include "row_ahead.inc"
static int bad = 0;
static void ok(bool c, const char *what, int n) { if (!c) { ++bad; std::printf("WRONG: %s (%d)\n", what, n); } }
static int unread = -1;
static bool may(int t) { return t != unread; }
int main() {
    const unsigned keys[] = {KEY_RIGHT, KEY_LEFT, KEY_R, KEY_L, KEY_UP};
    std::srand(1);
    for (int round = 0; round < 200000; ++round) {
        const int last = 1 + std::rand() % 39, glides = std::rand() % 4 * KEY_R, n = std::rand() % 6;
        unread = std::rand() % 3 ? -1 : std::rand() % 40;
        dpad.reset(0, 0); catcher.queued = std::rand() % 4 == 0; catcher.slotAt[0] = std::rand() % 6;
        int tile = std::rand() % (last + 1), at = tile, count = 0; bool open = true;
        for (int i = 0; i < n; ++i) {
            const unsigned k = keys[std::rand() % 5]; dpad.push(k, i);
            // answered one by one, as moveCursor and nextPage/previousPage do
            if (catcher.queued && int(catcher.slotAt[0]) < i) open = false;
            int next = at;
            if (k == KEY_RIGHT && at < last) next = at + 1; else if (k == KEY_LEFT && at > 0) next = at - 1;
            else if (k == KEY_R && (glides & KEY_R) && at < last) next = last; else if (k == KEY_L && (glides & KEY_L) && at > 0) next = 0;
            if (next == at || next == unread) open = false;
            if (open) { at = next; ++count; }
        }
        int presses = -1; const int got = navInputRowAhead(tile, last, glides, may, presses);
        ok(got == at && presses == count, "another tile than the presses reach", round);
        ok(int(dpad.count()) == n, "a press was taken", round);
    }
    active = false; int p = 5; ok(navInputRowAhead(7, 20, KEY_R, may, p) == 7 && p == 0, "not active", p);
    std::printf(bad ? "nav_row_ahead_test: %d wrong\n" : "nav_row_ahead_test: all right\n", bad);
    return bad != 0;
}
