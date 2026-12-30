#pragma once
// ONE IS CLOSED (inside quickSwapPage.cpp): its card, with all that is written on it, is sucked into the slot between the screens, new Close's own drawing (navPull.h) in its short
// form. The slot is where the screens meet and never goes elsewhere: a card from below is pulled up into it, the one above down. Upside down it is the same picture of the pull.
// Drawn ahead by a thread of its own below all others, into the two whole pictures of the game one might go into: until the pull is over nothing is read into those, and the page
// behind the card stays as it is, for it is copied from there. A key that wants something else cuts it.
// Who does what: the painting thread lifts the card off (lift), asks (pullAsk), takes the pictures out (pullShow) and says when it needs no more (pullOver); the first thread sets up and clears away.
struct Pull { NavPull::Net net; NavPull::Ahead ahead; NavEnding::Stage st; Thread thread; alignas(8) u8 stack[8192]; };
Pull *pull; NavTrig pullTrig;
volatile bool pullAsk, pullReady, pullOver, pullNot;    // to be set up; it is being painted; nobody reads it any more; it can not be had
int pullUp, pullRise, pullWaits; bool liftDue, pullOn;            // how far the slot has come up; since when; the card is to be lifted off; others are still there
#if QUICK_SWAP_MENU
std::unique_ptr<u16[]> pullDots, pullMore;
#define PULL_SOUND(cue) (16 + 7 + (cue) - NavEnding::PullIn)      // the page's own bank has the two behind its seven
#else
#define PULL_SOUND(cue) (64 + (cue))
bool pullIn;                                           // no piece was free that large (64 KB; with a large library Home has less left in a DS game): it lies in the second whole picture, and the ring is that much shorter
#endif
constexpr int PullEnds = NavPull::NothingEnds, PullLead = 4;      // so many pictures ahead of the clock when it starts
bool longPull;
int chainLength;
bool lastGulp;
int gulpT;                                             // its own clock: the longer X was held, the longer the last gulp takes
#include "quickSwapAir.h"
int pullPaints(void *) {
    pull->ahead.paint(pull->st, pullTrig, [] { threadWaitForVBlank(); });
    return 0;
}
void pullMake() {
    pullOver = false; if (!pullAsk) return;             // (cut before it began)
    pullAsk = false; coverStops();
    for (Whole *w : {&all->top, &all->low}) { w->file.close(); w->id = -1; w->have = 0; w->ready = w->none = false; } topMade = false;
    pullReady = false; pullBusy = true; pull = new (std::nothrow) Pull; u32 moreBytes = WholeDots * 2;
    Placed c = pullPlaced; const int left = c.left(), top = c.top(), W = c.right() - left, H = c.bottom() - top; c.cast = false; c.x = c.y = c.rim;
#if QUICK_SWAP_MENU
    pullDots.reset(new (std::nothrow) u16[W * H]); u16 *const dots = pullDots.get();      // (`shown` has the menu's own upper picture there)
    pullMore.reset(new (std::nothrow) u16[WholeDots]); u16 *const more = pullMore.get();      // (without it the ring is the one picture: enough, but the painter waits oftener)
    const bool ring_ = all->top.dots;
#else
    u16 *more = all->low.dots, *const dots = all->shown; const bool ring_ = all->top.dots && more;
    static_assert(sizeof(Pull) + NavPull::Ahead::Least < WholeDots * 4 && sizeof(Pull) % 4 == 0); pullIn = !pull && more;
    if (pullIn) { pull = new (more) Pull; more += sizeof(Pull) / 2; moreBytes -= sizeof(Pull); }
#endif
    if (!pull || !dots || !ring_ || W > 255 || H > 255) { pullNot = true; return; }
    { Hand own; alignas(4) u16 line[256];
      for (int y = 0; y < H; ++y) { own.card(line, y, 0, W, c); memcpy(dots + (pullLow ? H - 1 - y : y) * W, line, W * 2); } }
    NavEnding::Shot s; s.dots = dots; s.w = W; s.h = H; s.x0 = left - NavEnding::Stage::Left; s.y0 = (pullLow ? 192 - top - H : top) - NavEnding::Stage::Top; pull->net.breeze = __hg_vblank_count ^ (opening * 73u + pullOf); pull->net.take(s, pullLow);
    NavEnding::Stage &st = pull->st; st.screen = screen; st.back = stage; st.rest = border; st.begin(); st.fresh = false; st.flip = pullLow ? all->page : nullptr;
    for (int y = std::max(0, top); y < std::min(192, top + H + 10); ++y) st.bits[pullLow ? 191 - y : y] = {int16_t(std::max(0, (left - 12) & ~1)), int16_t(std::min(256, (left + W + 2) & ~1))};      // the card and its shadow stand there
    if (!pull->ahead.begin(all->top.dots, WholeDots * 2, pull->net, st, more, more ? moreBytes : 0)) { pullNot = true; return; }
    threadPrepare(&pull->thread, pullPaints, nullptr, pull->stack + sizeof(pull->stack), MAIN_THREAD_PRIO + 1); threadAttachLocalStorage(&pull->thread, nullptr); threadStart(&pull->thread);
    pullReady = true;
}
void pullEnd() {                                        // the first thread's, once pullOver
    if (!pullBusy) return;
    if (pullReady) { pull->ahead.stop = true; threadJoin(&pull->thread); }
    pullReady = false;
#if QUICK_SWAP_MENU
    delete pull; pullDots.reset(); pullMore.reset();
#else
    if (pullIn) pull->~Pull(); else delete pull;
#endif
    pull = nullptr; pullNot = pullOver = false; pullBusy = false;
}
void pullServes() { if (pullAsk) pullMake(); if (pullBusy && pullOver) pullEnd(); }      // the first thread's, a pass
// The words and the bar are written only once the painter is through with the pull (the first thread asks): in the middle of it, that cost five refreshes of the motion.
bool pullPaintsStill() { return pullF >= 0 && pullF < NavEnding::P::Shuts && !(pullReady && pull->ahead.idle); }
// Another one goes next as long as X is held: from the lower screen (1), from the one above (0). -1: none.
// One that is closed before it has landed: the slot comes out once it stands, and one that is out stays.
int goesOn() {
    const Rules &r = all->rules;
    if (waiting) return flying() ? mouth ? int(pullLow) : -1 : int(all->card[waits[0]].on);
    return !r.holding ? -1 : r.s.at(r.s.sel) >= 0;
}
// One game: a short one. After six in one pull the slot has as much to get down, and takes twice as long.
int gulpLong() { return PullEnds - NavEnding::P::Shuts + 3 * (chainLength - 1); }
// The slot as refresh f shows it: up in eight, shut on the picture at P::Shuts, one gulp, and down again.
void pullSlotAt(int f) {
    NavPull::SlotAt at = NavPull::Slot::at(std::min(f, int(NavPull::Nothing)));
    if (f > NavPull::Nothing) { const int left = std::max(0, PullEnds - f); at.up = uint8_t(8 * left); at.bulge = uint8_t(at.bulge * left / NavPull::Up); at.light = 0; }
    if (f > NavPull::Nothing && goesOn() == int(pullLow)) {      // the next one goes from here, too: the slot stays partly up
        at.up = 32 + at.up / 2;
        at.open = uint8_t(2 * (f - NavPull::Nothing));
        at.light = at.open / 2;
    }
    // Let the last print catch for two refreshes, travel the length
    // of the pipe and settle with a smaller, opposite after-pulse. Keep
    // the same clock as the sound; intermediate pulls flow straight on.
    if (lastGulp && f >= NavEnding::P::Shuts && f < PullEnds) {
        static constexpr u8 swell[] = {31,31,42,77,113,122,101,61,38,49,68,57,34,18,6};
        static constexpr s8 centre[] = {0,0,-43,-62,-45,-19,17,52,63,40,18,-4,-12,-5,0};
        static constexpr s8 squeeze[] = {40,37,23,6,-5,-8,0,9,11,7,-2,0,5,6,0};
        static constexpr u8 dip[] = {0,1,2,2,2,1,0,0,0,1,1,0,0,0,0};
        constexpr int n = PullEnds - NavEnding::P::Shuts;
        static_assert(n == sizeof swell && n == sizeof centre && n == sizeof squeeze && n == sizeof dip);
        // Between two of these poses when it takes longer than they are many: still a new one each refresh.
        const int at256 = std::min((n - 1) * 256, gulpT * n * 256 / gulpLong()), t = at256 >> 8, on = at256 & 255;
        const auto pose = [t, on](const auto &of) { return int(of[t]) + ((int(of[std::min(t + 1, n - 1)]) - int(of[t])) * on >> 8); };
        at.up = uint8_t(t < 9 ? 64 : (n - t) * 10 - on * 10 / 256);
        at.at = int8_t(pose(centre)); at.flat = int8_t(pose(squeeze)); at.open = 0;
        at.bulge = uint8_t(pose(swell) * (12 + 2 * chainLength) / 14);
        at.light = uint8_t(at.bulge / 5);
        finalDip = dip[t] + (dip[t] == 2 && chainLength > 2);
    }
    at.up = uint8_t(std::min<int>(at.up, pullUp)); at.give = 0; all->slot.set(at);
}
// This one is closed. true: it stands in its place, and goes this way.
bool pullBegins(int k) {
    const bool low = all->card[k].on;
    if (pullF >= 0 || pullBusy || pullAsk || flying() || zoomT || full || crossT < D2CrossSteps || wallLevel < 16 || (low ? !all->card[k].at.rests : above != k)) return false;
    if (mouth && pullLow != low) mouth = 0;
    longPull = all->rules.repeat;
    chainLength = longPull ? std::min(6, chainLength + 1) : 1;
    lastGulp = false; finalDip = 0; pullF = pullWaits = 0; pullUp = mouth ? mouth + 16 : 0; pullRise = mouth ? 2 : 7; mouth = 0; pullOf = k; pullLow = low; lifted = liftDue = false; pullOn = all->rules.s.open(); pullSlotAt(0); return true;
}
// The rows the pull has written to are laid anew: nothing of its last picture stays.
void pullWipes() { if (pullLow) wholeLow = std::max(wholeLow, pullPlaced.bottom() + 12); else wholeUp = true; }
void pullCut() {
    if (pullF < 0) return;
    pullAsk = false; if (pullF < NavEnding::P::Shuts) { pullOver = true; if (lifted) { if (!pullF) { if (pullLow) all->card[pullOf].on = true; else above = pullOf; } pullWipes(); } }      // (not yet under way: it goes the short way, settle)
    mouth = std::min(32, all->slot.a.up & ~7); pullF = -1; lifted = liftDue = false;      // the slot goes down by itself
}
void pullMoves() {                                      // a refresh on
    // The slot stays partway up between pictures. Its glow rises gently before the next intake.
    const Rules &rules = all->rules;
    finalDip = 0;
    pipePose(pullF, rules.readFrames, rules.holding, longPull);
    if (pullF < 0) {
        const int on = goesOn(); if (on < 0 && !mouth) return;
        if (on >= 0 && !mouth) pullLow = on;            // all of this screen are gone: it goes down between the two, and comes up on the other one
        mouth = on == int(pullLow) ? std::min(32, mouth + 8) : std::max(0, mouth - 8);
        NavPull::SlotAt at{}; const int rise = mouth < 32 ? 0 : std::max(0, int(rules.readFrames) - (Rules::ReadFrames - 12));
        if (mouth) { at.up = uint8_t(mouth + 2 * rise); at.open = uint8_t(mouth / 2 + rise); at.light = uint8_t(mouth / 4 + rise); }
        all->slot.set(at); return;
    }
    if (!pullF) {
        pullUp = std::min<int>(NavPull::High, pullUp + pullRise);      // as long as the painter takes for its first pictures: in eight it was up, and stood
        if (pullNot || ++pullWaits > (pullReady ? 240 : 90)) { pullCut(); return; }      // (once its painter is at it, it comes)
        if (!lifted) liftDue = !frameWas.ink && posed;  // the frame has gone out, and the others stand: what lies behind it is settled
        if (pullUp == NavPull::High && lifted && pullReady && (pull->ahead.idle || pull->ahead.full || pull->ahead.drawn >= PullLead)) {      // (each of the large ones takes a refresh and a quarter, and from here on the clock goes: its sound does. With one ahead every fourth was left out, 28 Dec 2026)
            pullF = 1; soundAsk = PULL_SOUND(NavEnding::PullIn) + (longPull ? 128 : 0);
        }
    } else if (pullF < NavEnding::P::Shuts) {
        if (++pullF == NavEnding::P::Shuts) { lastGulp = !rules.holding && !waiting; gulpT = 0; pullOver = true; lifted = false; pullWipes(); soundAsk = PULL_SOUND(NavEnding::Swallow) + (rules.holding ? 128 : 0); }
    } else {
        // One gulp and a quick retraction. The next picture starts only once the slot has settled.
        if (lastGulp) { ++gulpT; pullF = NavEnding::P::Shuts + std::min(PullEnds - NavEnding::P::Shuts, gulpT * (PullEnds - NavEnding::P::Shuts) / gulpLong()); }
        else pullF += pullOn && pullF >= NavPull::Nothing ? 2 : 1;
        if (pullF >= PullEnds) { pullF = -1; if (goesOn() == int(pullLow)) { mouth = 32; pullSlotAt(PullEnds); } return; }
    }
    pullSlotAt(pullF);
}
bool pullPictures() { return pullF >= 1 && pullF < NavEnding::P::Shuts; }
void pullShow() {
    // Ahead of the beam, or, begun too late for that, behind it (as race does).
    int begun = 0; const auto inStep = [&begun](int y) {
        if (!begun) { while (int(beamLine() - sweep) >= 263) sweep += 263; begun = int(beamLine() - sweep) < Top + y - 4 ? 1 : 2; if (begun == 2) sleepTo(std::min(191, y + 64)); }
        if (begun == 2) while (int(beamLine() - sweep) <= Top + y) {}
        else if (int(beamLine() - sweep) > Top + y) overtaken = true;
    };
    if (pullLow) { slotWas[1] = 120; pull->ahead.show<true>(pullF, [&](const u16 *dots, int y, int lo, int hi) { inStep(191 - y); const MemoryFirst first; lowPut(191 - y, lo, hi, dots); }); }
    else { slotWas[0] = 120; pull->ahead.show(pullF, [&](const u16 *dots, int y, int lo, int hi) { inStep(y); const MemoryFirst first; put(y, lo, hi, dots); }); }
}
