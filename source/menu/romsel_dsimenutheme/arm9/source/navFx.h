#pragma once
// Pick P: dust for contact, emotes for outcomes. Integer, allocation-free,
// reusable on the bottom OBJ layer. All scripts end; no GL redraw is requested.
#include <cstdint>
#include "navFxArt.h"
#include "navFxScripts.h"
#include "navPowerReply.h" // the family's PopRise and palette rule

// THE SWITCH. 1: the little ( and ) beside the tile, as before: at a change of row, page or folder, at a step
// with a tile in the hand, and round the tile at a "no". 0: none of them anywhere; every sound stays.
#ifndef NAV_FX_BRACKETS
#define NAV_FX_BRACKETS 0
#endif

namespace NavFx {
constexpr bool bracket(int script) {
    using namespace NavFxScript;
    return script == StepRight || script == StepLeft || (script >= PageRight && script <= HomeLeft) || script == Arcs || script == DialogArcs;
}
constexpr int MaxEffects = 3, MaxOam = 5, SoundGap = 8;
// A fresh Browse edge must answer even when another tap was less than 18
// VBlanks ago. All ordinary wrong answers retain the existing cooldown.
inline bool answerFresh(bool hadAnswer, uint32_t now, uint32_t lastAnswer, bool force) {
    return force || !hadAnswer || now - lastAnswer >= 18;
}
enum class Beat : uint8_t { Lift, Step, Bump, Page, Land, Home, HomeLand, SilentLand, Saved, Refuse, BackRefuse, QuietMove, Depart, DialogRefuse };
enum Sound : int8_t { None = -1, Air, Contact, LiftSound, Whoosh, End, No, Tada, SoundCount };
struct Oam { uint16_t attr0 = 0x0200, attr1 = 0, attr2 = 0; };
struct Instance { uint32_t start = 0; int16_t x = 128, y = 148; uint8_t script = NavFxScript::Count; };
struct Cue { uint32_t at = 0; Sound sound = None; };

inline void palette(const uint16_t *background, uint16_t out[16]) {
    // Rows 0..171, every other pixel and row. RGB555 lanes in 1/16 steps.
    uint32_t sum[3] = {};
    constexpr unsigned samples = 128 * 86;
    if (background) for (int y = 0; y < 172; y += 2) for (int x = 0; x < 256; x += 2) {
        const uint16_t c = background[y * 256 + x];
        sum[0] += c & 31; sum[1] += (c >> 5) & 31; sum[2] += (c >> 10) & 31;
    }
    PowerReply::Theme theme;
    if (background) theme.stage = {uint16_t(sum[0] * 16 / samples),
                                  uint16_t(sum[1] * 16 / samples),
                                  uint16_t(sum[2] * 16 / samples)};
    PowerReply::palette(theme, out);
    for (int i = 4; i < 16; ++i) out[i] = 0; // only ink, white, shade
}

struct Scene {
    uint32_t clock = 0, soundAt = 0, lastSound = 0;
    bool hadSound = false;
    Sound pending = None;
    Instance live[MaxEffects];
    Cue cues[MaxEffects];

    void cancel() {
        for (auto &e : live) e.script = NavFxScript::Count;
        for (auto &s : cues) s.sound = None;
        pending = None;
        // Cancellation does not bypass the 8-frame rule.
    }
    void add(NavFxScript::Id script, int x, int y, unsigned delay) {
        if (!NAV_FX_BRACKETS && bracket(script)) return;
        int slot = 0;
        for (int i = 0; i < MaxEffects; ++i) {
            if (live[i].script == NavFxScript::Count) { slot = i; break; }
            if (int32_t(live[i].start - live[slot].start) < 0) slot = i;
        }
        // Under rapid input the oldest cosmetic mark gives way to the new beat.
        live[slot] = {clock + 1 + delay, int16_t(x), int16_t(y), uint8_t(script)};
    }
    void sound(Sound s, unsigned delay) {
        for (auto &cue : cues) if (cue.sound == None) { cue = {clock + 1 + delay, s}; return; }
        // A full queue drops the later sound, never replays a backlog.
    }
    // The beat's first visible frame is the next VBlank + delay. x/y anchor
    // the tile's centre / floor; defaults are the carry geometry from the model.
    void fire(Beat beat, int x = 128, int y = 148, int facing = 1, unsigned delay = 0) {
        using namespace NavFxScript;
        const bool right = facing >= 0;
        switch (beat) {
        case Beat::Lift: add(Lift,x,y,delay); sound(LiftSound,delay); break;
        case Beat::Step: add(right ? StepRight : StepLeft,x,y,delay); sound(Air,delay+3); break;
        case Beat::Depart: add(Sigh,x,y,delay); break;
        case Beat::QuietMove: add(right ? StepRight : StepLeft,x,y,delay); break;
        case Beat::Bump: add(right ? BumpRight : BumpLeft,x,y,delay); sound(End,delay); break;
        case Beat::Page: add(right ? PageRight : PageLeft,x,y,delay); sound(Whoosh,delay); break;
        case Beat::Home: add(right ? HomeRight : HomeLeft,x,y,delay); sound(Whoosh,delay); break;
        case Beat::Land: add(Land,x,y,delay+1); sound(Contact,delay); break;
        case Beat::HomeLand:
            add(SoftLand,x,y,delay+1); add(Sigh,x,y,delay+5); sound(Contact,delay); break;
        case Beat::SilentLand: add(SoftLand,x,y,delay+1); break;
        case Beat::Saved: add(Glint,x,y,delay+7); add(Note,x,y,delay+11); sound(Tada,delay+13); break;
        case Beat::DialogRefuse:
            add(DialogCross,x,y,delay); add(DialogArcs,x,y,delay+1); sound(No,delay); break;
        case Beat::Refuse: case Beat::BackRefuse:
            add(Cross,x,y,delay); add(Arcs,x,y,delay+1); sound(No,delay); break;
        }
    }
    void tick() {
        ++clock;
        for (auto &e : live) if (e.script != NavFxScript::Count &&
            int32_t(clock - e.start) >= NavFxScript::Scripts[e.script].frames) e.script = NavFxScript::Count;
        for (auto &cue : cues) if (cue.sound != None && int32_t(clock - cue.at) >= 0) {
            if (!hadSound || clock - lastSound >= SoundGap) {
                pending = cue.sound; soundAt = lastSound = clock; hadSound = true;
            }
            cue.sound = None;
        }
    }
    Sound takeSound() { const Sound s = pending; pending = None; return s; }
    int oam(Oam out[MaxOam], unsigned unit = 0, unsigned pal = 0) const {
        for (int i = 0; i < MaxOam; ++i) out[i] = Oam{};
        int n = 0;
        for (const auto &e : live) {
            if (e.script == NavFxScript::Count) continue;
            const int32_t age = int32_t(clock - e.start);
            const auto &script = NavFxScript::Scripts[e.script];
            if (age < 0 || age >= script.frames) continue;
            const auto &frame = NavFxScript::Frames[script.first + age];
            for (int j = 0; j < frame.count && n < MaxOam; ++j) {
                const auto &mark = NavFxScript::Marks[frame.first + j];
                const auto &piece = NavFxArt::Pieces[mark.piece];
                const bool flip = mark.flags & 1;
                // Flip the authored pixels, not the transparent OBJ padding.
                const int x = e.x + mark.dx - (flip ? piece.objWidth - piece.width : 0);
                const int y = e.y + mark.dy + ((e.script == NavFxScript::Cross || e.script == NavFxScript::DialogCross) && age < 5 ? PowerReply::PopRise[age] : 0);
                if (x <= -piece.objWidth || x >= 256 || y <= -piece.objHeight || y >= 192) continue;
                out[n++] = {uint16_t((y & 255) | piece.shape << 14),
                    uint16_t((x & 511) | (flip ? 1 << 12 : 0) | piece.size << 14),
                    uint16_t((unit + piece.unit) | ((mark.flags >> 1) & 3) << 10 | pal << 12)};
            }
        }
        return n;
    }
};
} // namespace NavFx

// Platform glue. The main thread owns fire/cancel/theme/sound calls; VBlank
// advances the scene and writes only the reserved OAM range.
void navFxInit();
void navFxTheme(const uint16_t *background);
void navFxFire(NavFx::Beat beat, int x = 128, int y = 148, int facing = 1, unsigned delay = 0);
void navFxVBlank();
void navFxService();
void navFxCancel();
void navFxSuspend();

// Schedule contact against the carry motion model (main thread, before the lower).
unsigned navFxCarryLanding(int height, NavFx::Beat contact, bool saved);
void navFxResume();

void navFxLiftReady(); // two VBlanks, sound service only, before blocking icon/background work

// FEATURE: NAV_FX_ROW_TURNS. Prepared row starts moving, never the loading wait.
void navFxRowTurn(bool vertical, int direction);

void navFxLaunchBegin();
void navFxLaunchEnd(bool returned);

// Verified outcome, after its new row is visible. Removal gets a quiet sigh.
void navFxPublished(bool removed);
void navFxQueuePublished(bool removed);
void navFxListingReady();

void navFxNo(bool forceFresh = false); // force only for a new Browse row-end press
