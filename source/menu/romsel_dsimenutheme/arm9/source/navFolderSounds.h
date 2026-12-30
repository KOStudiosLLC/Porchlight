#pragma once
// What the folder on the top screen sounds like: part of navFolderPop.cpp. Every sound belongs to a moment of the MOTION and is heard in the
// refresh in which that moment is SEEN: the main loop works a picture out before it is shown, and makes up for refreshes it missed in one go,
// so it writes down when each is due. The games' landings on their tiles come from the refresh interrupt, which knows them. No more than three
// games are heard, however many there are. A press ends the games' flight (navFolderFall.h): what has not landed is not heard landing.
namespace Heard {
using NavThings::Thing;
constexpr int Room = 12, Soon = 2;                                // Soon: refreshes until what is worked out now is on the screen (Fall::Late)
struct Due { u32 vb; s16 rate; s8 thing; u8 loud; };
Due due[Room]; int waiting = 0;                                   // both sides write it with interrupts off
int behind = 0;                                                   // the tick that runs now makes up for a refresh so many before this one
constexpr int Rate[3] = {NavThings::up(1), NavThings::up(0), NavThings::up(-1)};   // by game, always the same: they leave the third first, so it climbs

void at(u32 vb, Thing thing, int rate = NavThings::Same, int loud = 255) {
    const int irq = enterCriticalSection();
    if (waiting < Room) due[waiting++] = {vb, s16(rate), s8(thing), u8(loud)};
    leaveCriticalSection(irq);
}
void quiet() { const int irq = enterCriticalSection(); waiting = 0; leaveCriticalSection(irq); }
bool take(Due &one) {                                             // the next one whose refresh is here
    const int irq = enterCriticalSection(); bool found = false;
    for (int i = 0; i < waiting && !found; ++i) if (int32_t(vblankCount - due[i].vb) >= 0) { one = due[i]; due[i] = due[--waiting]; found = true; }
    leaveCriticalSection(irq); return found;
}
void serve() { for (Due d; take(d);) if (int32_t(vblankCount - d.vb) < 8) snd().playThing(d.thing, d.rate, d.loud); }   // (one the menu slept over is not made up for)

#ifdef HOME_GUEST_HW
void wake() {}                                                    // Home mixes for itself: a cue may start in the interrupt
void refresh() { if (waiting) serve(); }
#else
// A sound may not start from an interrupt here (navPlayStopSoundIfDue, graphics.cpp): a thread above the menu's wakes with every
// refresh, as long as something of the folder can still be heard.
Thread player; alignas(8) u8 playerStack[2048]; volatile bool plays = false; volatile u32 until = 0;
int play(void *) { do { threadWaitForVBlank(); serve(); } while (waiting || int32_t(until - vblankCount) > 0); plays = false; return 0; }
void wake() {
    until = vblankCount + 90; if (plays) return;
    plays = true; threadPrepare(&player, play, nullptr, playerStack + sizeof(playerStack), MAIN_THREAD_PRIO - 4); threadAttachLocalStorage(&player, nullptr); threadStart(&player);
}
void refresh() {}
#endif

// A game springs up: the porch lamp's small click, a refresh later (it is loudest at once), by its place among those that come up: the last one deepest and whole.
// One sound a game: where it settles is not heard.
void comesUp(u32 seen, int place) {
    static constexpr s16 Pitch[3] = {1024, 1054, 995}, Share[3] = {182, 202, 256};
    at(seen + 1, NavThings::FolderClick, Pitch[place], folderClickLoud * Share[place] >> 8);
}
void stepped() { const int irq = enterCriticalSection(); for (int i = waiting; i-- > 0;) if (due[i].thing == NavThings::FolderClick) due[i] = due[--waiting]; leaveCriticalSection(irq); }   // on to the next folder: what was just coming up is not seen any more
void noted(Noise what, int game, float force) {                  // from Folder::tick
    const u32 seen = vblankCount + Soon - behind; const int rate = Rate[game > 2 ? 2 : game];
    switch (what) {
    case Noise::Open: at(seen, NavThings::FolderMouth); break;
    case Noise::Up: comesUp(seen, int(force)); break;
    case Noise::Out: at(seen, NavThings::GamePops, rate); break;
    case Noise::Caught: case Noise::In: at(seen, NavThings::GameDrops, rate); break;
    case Noise::Shut: if (force > .12f) at(seen, NavThings::FolderKnock); break;
    }
    wake();
}
void landed(int game) { at(vblankCount, NavThings::GameLands, Rate[game > 2 ? 2 : game]); }   // the refresh interrupt: it is on its tile now
}
