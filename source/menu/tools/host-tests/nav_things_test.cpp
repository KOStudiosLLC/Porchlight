// The rules of what the things on the screen say (navThings.h).
#include "navThings.h"
#include <cassert>
#include <cstdio>
using namespace NavThings;
int main() {
    // Volume: a note for the step the level is at, the top again at the top, nothing at 0, nothing across a sleep.
    VolumeWatch v; assert(v.step(20, 0, 99) == 0); assert(v.step(20, 0, 1) == 0); assert(v.step(24, 0, 1) == volumeStep(24));
    assert(v.step(31, 0, 1) == 7 && v.step(31, 1, 1) == 7 && v.step(31, 1, 1) == 0); assert(v.step(0, 1, 1) == 0 && v.step(0, 2, 1) == 0);
    assert(v.step(8, 2, 60) == 0 && v.step(-1, 2, 1) == 0 && v.step(9, 2, 1) == 0);
    int before = 0; for (int s = 1; s <= VolumeSteps; ++s) { Note n = volumeNote(s); int pitch = n.rate * (n.thing == NoteHigh ? 1498 : 1000); assert(n.thing == NoteLow || n.thing == NoteHigh); assert(pitch > before); before = pitch; }
    assert(volumeStep(1) == 1 && volumeStep(30) == 7 && volumeStep(0) == 0);
    // The hold: eight notes over the bar whatever a pass takes, each higher; let go and it starts over.
    for (int pass = 1; pass <= 2; ++pass) { HoldWatch h; int said = 0, last = 0; for (int f = 0; f < 60; f += pass) if (int r = h.step(f, 60)) { assert(r > last); last = r; ++said; } assert(said == 8); assert(!h.step(0, 60) && h.step(1, 60) == up(-7)); }
    // The case: only what happens while Details is up, each piece its own sound.
    CaseWatch c; assert(c.step(true, 0, 1, false, 1) == None); assert(c.step(true, 0, 1, true, 1) == None);
    int at = 0; for (int f = 1; f < 30; ++f) if (Thing t = c.step(true, 0, 1, true, 1); t != None) { assert(t == CaseStand && !at); at = f; } assert(at == CaseWatch::Stands);
    assert(c.step(true, 1, 1, true, 1) == CaseOpen && c.step(true, 1, 0, true, 1) == None && c.step(true, 2, 0, true, 1) == BookOut && c.step(true, 1, 0, true, 1) == BookIn);
    assert(c.step(true, 2, 1, true, 1) == CardOut && c.step(true, 1, 1, true, 1) == CardIn && c.step(true, 0, 1, true, 1) == CaseClose);
    assert(c.step(true, 1, 1, true, 1) == CaseOpen && c.step(false, 0, 1, true, 1) == None && c.step(true, 1, 1, true, 1) == None);
    // The lid's end. As before: at its own time, once. With weight: when it is seen down, whenever that is.
    LidWatch o; assert(o.step(-1, 1) == None); o.starts(CaseOpen); int down = 0;
    for (int f = 1; f < 30; ++f) if (Thing t = o.step(-1, 1); t != None) { assert(t == CaseLies && !down); down = f; } assert(down == LidWatch::Lies);
    o.starts(CaseClose); assert(o.step(-1, 4) == None && o.step(-1, 4) == CaseShuts && o.step(-1, 4) == None);
    LidWatch l; l.step(0, 1); l.starts(CaseOpen); for (int f = 0; f < 26; ++f) assert(l.step(0, 1) == None); assert(l.step(1, 1) == CaseLies && l.step(1, 1) == None);
    l.starts(CaseOpen); l.step(1, 5); l.starts(CardOut); assert(l.step(2, 6) == CaseLies);                          // a further key: the card out, the lid still lands
    l.starts(CaseOpen); l.step(2, 5); l.starts(CaseClose); assert(l.step(2, 9) == None && l.step(3, 6) == CaseShuts && l.step(3, 1) == None); // turned back: one end
    assert(l.step(4, 1) == None);                                                                                  // nobody asked
    // A sheet: once down, once up, however long it stands; one that turns back before it rests says nothing more.
    SheetWatch s; assert(s.step(false, true, -192) == None && s.step(true, false, -180) == SheetIn && s.step(true, false, -60) == None && s.step(true, true, 0) == None && s.step(true, true, 0) == None);
    assert(s.step(true, true, 6) == None && s.step(true, true, 0) == None && s.step(true, true, -22) == SheetOut && s.step(true, true, -44) == None && s.step(true, false, -90) == None && s.step(false, true, -192) == None && s.step(true, false, -180) == SheetIn && s.step(false, false, -192) == None);
    static_assert(HomeCount == Count && Count == 26); puts("nav things: ok");
}
