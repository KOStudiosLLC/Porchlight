// A step of the running row: the name, the box and the icon in the frame are one game's at every moment, and change in one refresh.
// They are not equally quick. The box takes two refreshes to draw. The name is laid out on the page that is not shown, and waits for it. The
// icon and the counter are sprites, and what is drawn in one blank is seen from the next one on: they are told one blank ahead, when the box
// will be done by the next. That is judged from a place in the middle of the drawing: from there on it is the same work every time, but for
// the blanks that fall into it, whose handler takes a third of a refresh in Home. So the handler's time is counted apart.
// The menu writes begins(), half(), done() and dropped(); the VBlank handler, blank() and handled(). No game, theme or screen is known here.
#pragma once
#include <cstdint>
struct NavStepTogether {
    static constexpr int Refresh = 263;                       // lines
    enum State : uint8_t { Free, Draws, Done };
    volatile State state = Free;
    volatile bool told = false, halved = false;               // told: the icon is the new game's from the picture drawn last on
    volatile int slot = -1;                                   // whose tile the frame shows; -1: the row's own count
    volatile uint32_t away = 0; volatile int handler = 0;     // lines the handler took: all of them, the last one
    int next = -1, rest = 340; uint32_t halfAt = 0, toldAt = 0;   // rest: from the half to the end, without the handler
    void begins(int to) { state = Free; next = to; told = false; halved = false; state = Draws; }
    void half(uint32_t now) { if (state != Draws || halved) return; halfAt = now - away; halved = true; }
    void done(uint32_t now) {
        if (state != Draws) return;
        if (halved) { const int t = int(now - away - halfAt); if (t > 0 && t < 3 * Refresh) rest += (t - rest) / 4; }
        state = Done;
    }
    // No box came with this step: nothing waits for it.
    void dropped() { state = Free; told = false; slot = -1; }
    void handled(int lines) { handler = lines; away = away + lines; }
    // Once a blank, before anything goes out. True: box and name go now.
    bool blank(uint32_t now) {
        if (state == Free) return false;
        if (told) { if (state != Done) return false; state = Free; return true; }
        if (state == Done || (halved && int32_t(halfAt + rest - (now - away)) + handler <= Refresh)) { told = true; toldAt = now; slot = next; }
        return false;
    }
    // The box's rows stay where they are. Not before its own drawing: what waits then (the clock's) goes out, or the box could not begin.
    bool holds() const { return state == Done || (state == Draws && halved); }
    // Done up to `late` lines after its blank, and the icon was told one before that: it is there already.
    bool lateNow(uint32_t now, int late) const { return state == Done && told && int32_t(now - toldAt) >= Refresh && int(now % Refresh) < late; }
};
inline NavStepTogether navStepTogether;
void navStepHalf();            // graphics.cpp: the box's drawing has come to its middle
void navStepDrawn();           // graphics.cpp: the step's box is drawn, or none came with it
unsigned long navLinesNow();   // graphics.cpp: the screen's lines since the start, counted from the blank on (Home has no timer)
