#pragma once
// navPowerReply.h - "huh?": the menu's reply to a POWER tap when nothing is
// paused (the owner's pick, 2026-09-22: "it adds charm, personality, and it
// makes it more fun and quirky"). HUD spec step 7; the reply is a P1 notice.
//
// A tap never leaves the menu. The object on the top screen looks toward the
// POWER button (navObjectLook.h) and a "?" pops beside its head; every further
// tap re-arms the hold, hops the "?" and twitches the head - never a restart.
// The very first tap ever shows a thought cloud with Home's window in
// miniature instead (where a paused game would be), then never again. When
// the object cannot act (arriving, leaving, opening, launching, no object),
// the "?" goes alone. POWER hold is never seen here: it powers off, untouched.
//
// This header is the whole behaviour, pure and host-tested
// (tools/host-tests/power_reply_test.py): the timeline, the sounds and their
// 8-frame rule, where the sprites sit, their OAM words, the palette rule and
// the glint. navPowerReply.cpp is only the platform glue (the mailbox, the
// object calls, sprite memory, sound, the first-press flag).
//
// Every number in the timeline is the owner-approved option clip's
// (ds/agent-coordination-20260916/hud-system/nothing-paused/src/opt_huh.py);
// the power_reply_test replays its four scenes tick for tick.
#include <cstdint>
#include <algorithm>
#include "navPowerReplyArt.h"
#include "common/powerTapReply.h"   // MENU_POWER_TAP_REPLY: OFF until measurement M4 passes on the test DSi

// THE SWITCH. 1: little marks round the "?", as before: three dashes over it when it pops, ( and ) beside it on a further
// tap. 0: the "?" alone. It pops, hops on every further tap, plays its "hm" and twitches the head.
#ifndef POWER_REPLY_MARKS
#define POWER_REPLY_MARKS 0
#endif

namespace PowerReply {

// ---------------------------------------------------------------- timeline
// One tick = one VBlank. t = 0 is the tick the tap is taken (the object's
// look starts moving on it; the first moved pixel is the next frame).
constexpr int PopAt = 2;             // the "?" pops (its small frame), and "hm?" plays
constexpr int HoldTicks = 30;        // shown this long after the last tap (== NavObject::Look::HoldTicks)
constexpr int FirstHoldTicks = 70;   // ...while the first-ever thought is up (== Look::FirstHoldTicks)
constexpr int CloudAt = 20;          // the thought replaces the "?" (its small frame one tick before)
constexpr int CloudLeaveBefore = 4;  // ...and pops away this long before the hold ends
constexpr int GlintAt = 8;           // the glint starts across the tiny glass after the thought lands
constexpr int TickFrames = 4;        // the pop ticks, and the shake arcs of a further tap
constexpr int SoundGap = 8;          // no two reply sounds within 8 frames (HUD spec 4.7)
// The pop: the small frame, then the rest frame 2 px up, 1 px up, home.
constexpr int8_t PopRise[5] = {0, -2, -2, -1, -1};
// A further tap hops the "?" (and the thought) by whole pixels.
constexpr int8_t Hop[6] = {-2, -2, -1, -1, 0, 0};
// A further tap's "hm" climbs and dips a little so hammering never drones
// (maxmod rate, 1024 = as recorded; the clip's pitch list).
constexpr int16_t HmRate[8] = {1024, 1085, 993, 1116, 1044, 973, 1075, 1024};

// A tap the menu could not answer at once - it was busy in a loop that does
// not run bgOperations() (a listing, a file operation) - is answered when the
// menu is back, but only up to a second late: later than that a "?" reads as
// a glitch, not a reply, so it is dropped (and logged with navTrace on).
constexpr uint32_t MaxTapAge = 60;
inline uint32_t tapsToAnswer(uint32_t taps, uint32_t ageFrames) { return ageFrames > MaxTapAge ? 0 : taps; }

enum class Sound : uint8_t { None, Question, Hm, Plip };
// Sample slots in the reply bank (nitro:/sound/replyfx.bin, tools/power-reply/build_sounds.py).
constexpr int BankQuestion = 0, BankHm = 1, BankPlip = 2, BankSamples = 3;

// Where the reply sits, from the object's box on screen (shadow included):
// the "?" beside its head, right of the top corner; the thought above it with
// the tail's tip reaching back to the head. Never over the status bar (rows
// 0-19), never off the right edge.
struct Anchor { int qx = 0, qy = 0, cx = 0, cy = 0; };
constexpr int BarBottom = 20;
inline Anchor anchorFor(int x1, int y0) {
    Anchor a;
    a.qx = std::clamp(x1 - 3, 4, 256 - 20);
    a.qy = std::max(BarBottom + 7, y0 - 12);        // the pop ticks sit 5 px above: row 22 at the highest
    a.cx = std::clamp(x1 - 11, 0, 256 - NavReplyArt::Cloud.w);
    a.cy = std::max(BarBottom + 3, y0 - 17);        // the thought lands 1 px up: row 22 at the highest
    return a;
}
// The closed case turns on its turntable, so its box at the tap is one moment
// of a turn (edge-on it is 21 px wide, and a "?" put by it would sit on the
// cover once the case turns to face us). The reply goes by the box of the
// whole turn instead - the same for every case, one model: 67 px either side
// of the turn's axis, the top at row 25, at rest size (measured over a full
// turn with tools/power-reply/replyscene.cpp), larger in proportion when the
// player zooms in Details. `x0`, `x1`: the case's box on screen at the tap.
constexpr int CaseTurnHalfW = 67, CaseTurnTop = 25, CaseTurnMidY = 98;
inline void caseTurnBox(int x0, int x1, int sizeQ12, int &outX1, int &outY0) {
    outX1 = (x0 + x1) / 2 + CaseTurnHalfW * sizeQ12 / 4096;
    outY0 = CaseTurnMidY - (CaseTurnMidY - CaseTurnTop) * sizeQ12 / 4096;
}
// No object on the stage (a flat cover or a preview owns it): where a resting
// folder's box is (the pastel theme's folder of the approved clip: arena
// (49,22)-(147,114), screen x1 179, y0 42).
constexpr int DefaultX1 = 179, DefaultY0 = 42;

// What is on screen this tick. `main` is the "?" or the thought (never both);
// `marks` the pop ticks or the shake arcs.
struct View {
    const NavReplyArt::Frame *main = nullptr; int mainX = 0, mainY = 0;
    const NavReplyArt::Frame *marks = nullptr; int marksX = 0, marksY = 0;
    int glint = -1;                  // the thought's glint step, or -1
    bool operator==(const View &o) const {
        return main == o.main && mainX == o.mainX && mainY == o.mainY && marks == o.marks
            && marksX == o.marksX && marksY == o.marksY && glint == o.glint;
    }
    bool operator!=(const View &o) const { return !(*this == o); }
};

struct Reply {
    // episode
    bool active = false;
    bool first = false;       // the first-ever thought belongs to this episode
    bool cloudGone = false;   // ...and has popped away
    int t = 0;                // ticks since the episode's first tap
    int last = 0;             // tick of the latest tap
    int hop = -100;           // tick of the latest further tap
    int qFrom = 0;            // tick the "?" (re)popped from: PopAt, or a tap after the thought
    int endHold = 0;
    Anchor at;
    // sound: a clock that runs across episodes, for the 8-frame rule
    uint32_t clock = 0, lastSound = 0; bool anySound = false;
    Sound pending = Sound::None; int pendingRate = 1024; int hmCount = 0;

    // The hold a tap arriving now gets, for the object's look (navObjectLook /
    // gameCaseLook) - ask BEFORE tap(). `firstEver` is the saved flag.
    int holdFor(bool firstEver) const {
        if (active) return first && !cloudGone ? FirstHoldTicks : HoldTicks;
        return firstEver ? FirstHoldTicks : HoldTicks;
    }
    bool thoughtUp() const { return first && !cloudGone; }

    // A POWER tap was taken this tick. `objectLooked`: the object took the
    // look (false: busy or none - the "?" goes alone). `anchor`: from the
    // object's box when this tap starts an episode. Returns true when this tap
    // shows the first-ever thought, so the caller marks the flag seen.
    bool tap(bool firstEver, bool objectLooked, const Anchor &anchor) {
        if (!active) {
            active = true; t = 0; last = 0; hop = -100; qFrom = PopAt; cloudGone = false; hmCount = 0;
            first = firstEver && objectLooked;    // the thought only with the object looking at POWER
            at = anchor;
            endHold = first ? FirstHoldTicks : HoldTicks;
            return first;
        }
        last = t;
        endHold = std::max(endHold, t + (thoughtUp() ? FirstHoldTicks : HoldTicks));
        if (t < PopAt) return false;              // before the pop: "hm?" is about to play; just re-arm
        if (first && cloudGone && qFrom == PopAt) qFrom = t;   // the thought has gone: the "?" comes back
        hop = t;
        ++hmCount;                                // counts every further tap, heard or not (the clip's pitch walk)
        sound(Sound::Hm, HmRate[hmCount & 7]);
        return false;
    }
    // One VBlank.
    void tick() {
        ++clock;
        if (!active) return;
        ++t;
        if (first && !cloudGone && t > cloudLeave()) cloudGone = true;
        if (t > endHold) { active = false; first = false; return; }
        if (t == PopAt) sound(Sound::Question);
        if (first && !cloudGone && t == CloudAt) sound(Sound::Plip);
    }
    // The sound this tick's events asked for (at most one), then forget it.
    Sound takeSound(int &rate) { const Sound s = pending; rate = pendingRate; pending = Sound::None; return s; }
    bool idle() const { return !active; }
    // Cut short at once, silently (the lid shut, a launch committed): nothing
    // more is shown.
    void cancel() { active = false; first = false; pending = Sound::None; }
    // The top screen changed owner under the reply (a preview, Details, the
    // reader, quick launch): it leaves the way it always does - the "?" pops
    // away on its small frame, a thought on its own - but now. A reply that has
    // not popped yet still pops first (never silent), then leaves.
    void leave() {
        if (!active) return;
        if (thoughtUp() && t >= CloudAt - 1) {
            endHold = std::min(endHold, t + 1 + CloudLeaveBefore);   // the thought's small frame next tick
            return;
        }
        if (thoughtUp()) first = false;                            // before the thought: leave as a "?"
        endHold = std::min(endHold, std::max(t + 1, PopAt + 2));
    }

    View view() const {
        View v;
        if (!active) return v;
        using namespace NavReplyArt;
        const int hopDy = (t - hop >= 0 && t - hop < 6) ? Hop[t - hop] : 0;
        if (first && !cloudGone && t >= CloudAt - 1) {
            const int kc = t - CloudAt, leave = cloudLeave();
            if (t == CloudAt - 1 || t == leave) {
                v.main = &CloudSmall; v.mainX = at.cx + 2; v.mainY = at.cy + 12 + std::min(0, hopDy);
            } else {
                v.main = &Cloud; v.mainX = at.cx; v.mainY = at.cy + ((kc >= 1 && kc <= 2) ? -1 : 0) + std::min(0, hopDy);
                const int g = kc - GlintAt;
                if (g >= 0 && g < GlintSteps) v.glint = g;
            }
            return v;
        }
        if (first && cloudGone && qFrom == PopAt) return v;    // after the thought: nothing, unless tapped again
        if (t < qFrom) return v;
        const int k = t - qFrom;
        const Frame *q = &QRest;
        int dy = k < 5 ? PopRise[k] : 0;
        if (k == 0 || t == endHold) q = &QSmall;
        dy = std::min(dy, hopDy);
        v.main = q;
        v.mainX = at.qx + (QRest.w - q->w) / 2;
        v.mainY = at.qy + (QRest.h - q->h) + dy;
        if (!POWER_REPLY_MARKS) return v;
        if (qFrom == PopAt && k < TickFrames) {                 // the pop's ticks (only the first pop)
            v.marks = &TicksPop; v.marksX = at.qx - 4; v.marksY = at.qy - 5;
        } else if (t - hop >= 0 && t - hop < TickFrames && q == &QRest) {
            v.marks = &TicksShake; v.marksX = v.mainX - 4; v.marksY = v.mainY + 3;
        }
        return v;
    }

private:
    int cloudLeave() const { return endHold - CloudLeaveBefore; }
    void sound(Sound s, int rate = 1024) {
        if (anySound && clock - lastSound < uint32_t(SoundGap)) return;   // the 8-frame rule: the later one is dropped
        pending = s; pendingRate = rate; lastSound = clock; anySound = true;
    }
};

// ---------------------------------------------------------------- palette
// One 16-colour OBJ palette per theme, in the one FX style: a dark ink and a
// cool shade, both tinted by the theme's own stage; white; and Home's window
// in its own colours (its rim, empty glass, and the pause tab's key by Home's
// own rule, home_card.inc:103). On the pastel theme this gives exactly the palette
// of the approved clip: ink (7,8,12), shade (22,24,30).
struct Tone { uint16_t r = 31 * 16, g = 31 * 16, b = 31 * 16; };   // RGB555 lanes in 1/16 steps
struct Theme {
    Tone stage;                       // stageTone() of the object stage
    uint16_t homeBackdrop = 0x7FFF;   // the theme's bottom background, top-left pixel (Home's `flat`)
};
inline uint16_t rgb(int r, int g, int b) {
    return uint16_t(std::clamp(r, 0, 31) | std::clamp(g, 0, 31) << 5 | std::clamp(b, 0, 31) << 10);
}
inline uint16_t homeKey(uint16_t flat) {
    return ((flat & 31) > 20 && ((flat >> 5) & 31) < 12) ? 0x801F : 0xE59F;
}
inline void palette(const Theme &th, uint16_t out[16]) {
    for (int i = 0; i < 16; ++i) out[i] = 0;
    const int s[3] = {th.stage.r, th.stage.g, th.stage.b};
    static constexpr int Ink[3] = {1, 1, 6}, ShadeDepth[3] = {6, 6, 1};
    const int hi = std::max({s[0], s[1], s[2]});
    int ink[3], shade[3];
    for (int i = 0; i < 3; ++i) {
        ink[i] = (3 * 16 * Ink[i] + s[i] + 32) >> 6;                    // a quarter of the way to the stage
        const int hue16 = hi ? s[i] * 31 * 16 / hi : 31 * 16;            // the stage's hue at full brightness
        shade[i] = (hue16 - ShadeDepth[i] * 16 + 8) >> 4;                // ...a little into shadow, cooler
    }
    using namespace NavReplyArt;
    out[Outline] = rgb(ink[0], ink[1], ink[2]);
    out[Fill] = rgb(31, 31, 31);
    out[Shade] = rgb(shade[0], shade[1], shade[2]);
    out[Key] = uint16_t(homeKey(th.homeBackdrop) & 0x7FFF);
    out[Rim] = rgb(28, 28, 28);       // Home's window rim (0xF39C)
    out[Glass] = rgb(5, 6, 9);        // its empty glass
    out[Glint] = rgb(31, 31, 31);
}
// The object stage's mean colour, in 1/16 steps: the theme's top background
// as the objects see it (ThemeTextures::objectTopBorder()), over the object
// arena, every other pixel of every other row (7296 reads, once per theme).
constexpr int ArenaX = 32, ArenaY = 20, ArenaW = 192, ArenaH = 152;
inline Tone stageTone(const uint16_t *topBackground256x192) {
    uint32_t sum[3] = {0, 0, 0}, n = 0;
    for (int y = ArenaY; y < ArenaY + ArenaH; y += 2)
        for (int x = ArenaX; x < ArenaX + ArenaW; x += 2) {
            const uint16_t c = topBackground256x192[y * 256 + x];
            sum[0] += c & 31; sum[1] += (c >> 5) & 31; sum[2] += (c >> 10) & 31; ++n;
        }
    Tone t; t.r = uint16_t(sum[0] * 16 / n); t.g = uint16_t(sum[1] * 16 / n); t.b = uint16_t(sum[2] * 16 / n);
    return t;
}

// ---------------------------------------------------------------- tiles
// Set one pixel of a frame's block of tiles (4bpp, 1D, the frame's pieces).
inline void setPixel(const NavReplyArt::Frame &f, uint32_t *block, int x, int y, int colour) {
    for (int p = 0; p < f.pieceCount; ++p) {
        const NavReplyArt::Piece &pc = f.pieces[p];
        const int lx = x - pc.x, ly = y - pc.y;
        if (lx < 0 || ly < 0 || lx >= pc.w || ly >= pc.h) continue;
        const int tile = pc.tile + (ly >> 3) * (pc.w >> 3) + (lx >> 3);
        const int word = tile * 8 + (ly & 7), shift = (lx & 7) * 4;
        block[word] = (block[word] & ~(0xFu << shift)) | (uint32_t(colour) << shift);
        return;
    }
}
// The thought's tiles with its glint at `step` (-1: none), into `block`
// (Cloud.tileCount * 8 words). Only rows GlassTop..GlassTop+GlassRows-1 of the
// first piece change: tiles GlintTileFirst..GlintTileLast.
constexpr int GlintTileFirst = 4, GlintTileLast = 11;
inline void cloudTiles(int step, uint32_t *block) {
    using namespace NavReplyArt;
    const uint32_t *src = Tiles + Cloud.firstTile * 8;
    for (int i = 0; i < Cloud.tileCount * 8; ++i) block[i] = src[i];
    if (step < 0) return;
    for (int r = 0; r < GlassRows; ++r) {
        const int y = GlassTop + r, x = GlintX0 + step - r;
        if (x >= GlassSpan[r][0] && x <= GlassSpan[r][1]) setPixel(Cloud, block, x, y, Glint);
    }
}

// ---------------------------------------------------------------- OAM
// The reply's sprite memory: one 1 KB window of the top screen's OBJ memory,
// in 128-byte units from its start (SpriteMapping_Bmp_1D_128). The main frame
// (the "?" or the thought, at most 896 bytes) uses units 0-6, the marks unit 7.
constexpr int WindowUnits = 8, MainUnit = 0, MarksUnit = 7;
constexpr int OamCount = 5;           // the thought's four pieces, or the "?" and its marks
struct Oam { uint16_t attr0, attr1, attr2; };
constexpr uint16_t Hidden = 0x0200;   // attr0: OBJ disabled
inline Oam oamFor(const NavReplyArt::Piece &pc, int x, int y, int unitBase, int priority, int paletteSlot) {
    Oam o;
    o.attr0 = uint16_t((y & 255) | (pc.shape << 14));                  // normal, 16-colour, not mosaic
    o.attr1 = uint16_t((x & 511) | (pc.size << 14));
    o.attr2 = uint16_t(((unitBase + pc.tile / 4) & 1023) | (priority << 10) | (paletteSlot << 12));
    return o;
}
// The OAM words for a view. `windowUnit`: where the window starts, in
// 128-byte units of OBJ memory. Unused entries are Hidden.
inline void oamFor(const View &v, int windowUnit, int priority, int paletteSlot, Oam out[OamCount]) {
    for (int i = 0; i < OamCount; ++i) out[i] = Oam{Hidden, 0, 0};
    int n = 0;
    if (v.marks) out[n++] = oamFor(v.marks->pieces[0], v.marksX + v.marks->pieces[0].x, v.marksY + v.marks->pieces[0].y, windowUnit + MarksUnit, priority, paletteSlot);
    if (v.main)
        for (int p = 0; p < v.main->pieceCount && n < OamCount; ++p)
            out[n++] = oamFor(v.main->pieces[p], v.mainX + v.main->pieces[p].x, v.mainY + v.main->pieces[p].y, windowUnit + MainUnit, priority, paletteSlot);
}

}  // namespace PowerReply

// ---------------------------------------------------------------- the menu's side
// navPowerReply.cpp, MENU_POWER_TAP_REPLY builds only (the call sites are
// behind the same flag).
void powerReplyService();   // every bgOperations() pass: taps, timeline, sound, compose
void powerReplyVBlank();    // the VBlank ISR, after the volume HUD: tiles, palette, OAM
void powerReplyCancel();    // lid closing, the top screen taken: hide at once, silently
bool powerReplyActive();    // something of the reply is on screen or about to be
void powerReplyLeaving();   // a way out of the menu has begun (settings, system menu, ...): no more replies
#ifdef HOME_GUEST
void powerReplyTapped();     // Home after a Close: a tap its own key sample saw (no ARM7 of the menu counts there)
#endif
void powerReplyDeadEnd();   // call in a loop the menu never leaves: a tap resets, as it always did
