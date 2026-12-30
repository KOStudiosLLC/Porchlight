#pragma once
// How a game case moves in the hand: it stands and sways a little, turns slowly to its back and on round, answers the arrows like a
// thing with weight, comes nearer the eye when it is held closer, and gives when its lid lets go, falls open and shuts.
// One tick a refresh. No platform in it; the angles are degrees, 0 facing the eye.
#include "caseOpen.h"
#include "gameCaseHandling.h"
namespace CaseMove {
using CaseBody::Spring; using CaseBody::Deg; using CaseBody::smooth;
constexpr float Yaw = -15, Tilt = -4.6f, Lift = -8;           // at rest
constexpr int RestYaw = -1365;                                // Yaw, 32768 a turn
constexpr int TurnAfter = 260;                                // refreshes it shows a face before it goes round to the other
constexpr int Settle = 14;                                    // and before it begins to sway
inline int units(float degrees) { return int(floorf(degrees * (32768 / 360.f) + .5f)); }
struct Body {
    Spring lean, nod, hop, turn, zoom{1, 0}; float hand = 0, handV = 0, zoomV = 0, calm = 0, goal = 0; int t = 0, still = 0, holds = 0; bool round = false;
    void sway(float &y, float &r) const { const float T = float(t); y = 8.5f * CaseBody::sine(T / 59.f) + 2.5f * CaseBody::sine(T / 23.f + 1); r = 2.4f * CaseBody::sine(T / 41.f + .6f) + .7f * CaseBody::sine(T / 17.f); }
    // A press opens it: the hand takes hold of the box however it sways, and in a few refreshes it stands quite still in it. What it was
    // off by goes on as fast as it moved and eases to nothing, so nothing jumps; and from there every opening is the same (caseAhead.h).
    struct Hold { float x[5] = {}, v[5] = {}; int n = 0, of = 0;
        float at(int i) const { if (n >= of) return 0; const float u = float(n) / of; return x[i] * (u * u * (2 * u - 3) + 1) + v[i] * of * u * (u - 1) * (u - 1); } } held;
    static constexpr int Soon = 6; static constexpr float Far = 90;            // refreshes; degrees: the lid does not start before its front is seen (away), so it is never further off
    static float round180(float a) { return a - 360 * roundf(a / 360); }
    bool take(bool automatic, bool faces) {
        if (!automatic) return false;
        Body next = *this, still0; next.tick({}, automatic, false, faces, false); still0.t = t; const CaseBody::Pose a = pose({}), b = next.pose({}), c = still0.pose({});
        const float x[5] = {round180((a.yaw - c.yaw) / Deg), (a.tilt - c.tilt) / Deg, (a.roll - c.roll) / Deg, a.y - c.y, a.z - c.z}, v[5] = {round180((b.yaw - a.yaw) / Deg), (b.tilt - a.tilt) / Deg, (b.roll - a.roll) / Deg, b.y - a.y, b.z - a.z};
        if (fabsf(x[0]) > Far) return false;
        const int of = std::min(14, Soon + int(std::max(0.f, fabsf(x[0]) - 12) / 4)); *this = still0; for (int i = 0; i < 5; ++i) { held.x[i] = x[i]; held.v[i] = v[i]; } held.of = of; return true;
    }
    void grab() { float y, r; sway(y, r); hand += y * calm; nod.x += r * calm; calm = 0; }   // a hand takes hold of it just as it stands
    void rest() { still = 0; turn = {hand + turn.x, 0}; hand = 0; turn.x -= 360 * roundf(turn.x / 360); handV = 0; goal = 0; }   // let go for good: round to its front the short way
    // It is to stand: no sway, and the last few degrees of a turn, which take a second and a half by themselves, end soon.
    void stand() { still = 0; if (const float left = goal - turn.x; fabsf(left) < 4 && fabsf(turn.v) < .5f) { turn.x += left * .16f; turn.v *= .8f; if (fabsf(left) < .06f) turn = {goal, 0}; } if (fabsf(hand) < 4) hand = fabsf(hand) < .06f ? 0 : hand * .84f;
        for (Spring *s : {&nod, &lean, &hop}) if (fabsf(s->x) < .06f && fabsf(s->v) < .02f) *s = {}; }   // (of its landing nothing is left that one could see)
    bool away() const { return CaseBody::cosine(yaw() * Deg) < .3f; }         // its front cannot be seen well enough to open it
    // `hands`: the player's, none while the case is open; `open`: the lid is not shut; `faces`: it has a back worth showing; `front`: it is to come round to its front and wait there.
    void tick(const GameCaseHandling::Hands &hands, bool automatic, bool open, bool faces, bool front) {
        const int arrow = hands.turn, closer = hands.zoom; const bool pen = !arrow && (hands.pulls() || hands.pulled); ++t; ++still; if (held.n < held.of) ++held.n;
        if (front || (arrow && !holds) || pen) grab();   // just as it stands, before the sway fades
        const bool busy = arrow || pen || open || front; calm += ((busy || still < Settle ? 0.f : automatic ? 1.f : .35f) - calm) * (busy || still < Settle ? .10f : .022f); if (still < Settle && calm < .01f) calm = 0;   // (a tenth of a degree: nobody sees it go, and it stands)
        lean.to(0, .10f, .30f); nod.to(-zoomV * 330, .055f, .24f); hop.to(0, .060f, .26f);
        // the first answer and the top speed of the menu's hand (gameCaseHandling.h, the owner's); let go, it runs out
        if (arrow) { ++holds; still = 0; handV = arrow * GameCaseHandling::turnStep(GameCaseHandling::Box, holds) * (360 / 32768.f); }
        else if (pen) { holds = 0; still = 0; handV = hands.pulled * (GameCaseHandling::BoxDotTurn / 256.f) * (360 / 32768.f); }   // it runs out by itself (Hands::penFrame)
        else { holds = 0; handV *= .70f; if (fabsf(handV) < .02f) handV = 0; }
        hand -= handV;
        const float room = std::clamp((closer > 0 ? 1.5f - zoom.x : zoom.x - .75f) / .07f, .04f, 1.f); zoomV += (closer * .0084f * room - zoomV) * .28f;
        if (automatic) { zoomV = 0; zoom.to(1, .05f, .28f); } else zoom.x = std::clamp(zoom.x + zoomV, .75f, 1.5f);
        if (front) {
            // Picked up, it comes round to its front and never turns back against its spin: once it goes, or shows its back, it goes on round.
            if (goal != 0 || hand != 0) { const float left = goal - turn.x; float a = hand + turn.x; a -= 360 * roundf(a / 360); if (goal > 0 && a > 0 && (a > 12 || left > 3)) a -= 360; hand = 0; turn.x = a; goal = 0; }
            still = 0; if (fabsf(turn.x) < .3f && fabsf(turn.v) < .04f) turn = {0, 0};   // there it stands: no dot moves any more
        }
        else if (open) still = 0;
        if (open && away() && !round) { round = true; const float a = hand + turn.x; hand = handV = goal = 0; turn.x = a - 360 * roundf(a / 360); }   // opened from its back: it comes round first, the short way
        else if (automatic && faces && still && still % TurnAfter == 0) goal += 180;
        if (goal >= 360 && fabsf(goal - turn.x) < 1) { goal -= 360; turn.x -= 360; }
        if (round) { turn.to(0, .040f, .36f); round = fabsf(turn.x) > .5f || fabsf(turn.v) > .1f; } else turn.to(std::min(goal, turn.x + (front ? 130 : 180)), .0042f, .105f);   // (a longer way is not a faster one)
    }
    // The lid lets go, falls open, or shuts: the case in the hand feels it.
    void feel(const CaseBody::Lid &lid, bool pressed) {
        if (lid.press == 1) { nod.v += .25f; zoom.v -= .006f; }
        if (pressed && !lid.press) { nod.v -= .9f; lean.v -= .25f; }
        if (lid.knock > 0) { nod.v += lid.knock * .19f; hop.v += lid.knock * .13f; zoom.v -= lid.knock * .0006f; }
        if (lid.knock < 0) { nod.v += lid.knock * .20f; hop.v -= lid.knock * .13f; zoom.v += lid.knock * .0012f; }
    }
    float yaw() const { float y, r; sway(y, r); return Yaw + y * calm + turn.x + hand + held.at(0); }
    // Held closer it comes nearer the eye, it is not a picture blown up; and it hangs from the hand a little.
    // `looks`: what a look (POWER) or a carry adds, 32768 a turn, the lift in 1/256 dots.
    struct Looks { int yaw = 0, tilt = 0, lift = 0; };
    CaseBody::Pose pose(const Looks &looks) const {
        float y, r; sway(y, r); CaseBody::Pose p; const float z = zoom.x; p.z = CaseBody::Eye * (1 / z - 1); p.yaw = (Yaw + y * calm + turn.x + hand + held.at(0)) * Deg; p.tilt = (Tilt + r * calm + nod.x + held.at(1)) * Deg; p.z += held.at(4);
        p.yaw += (looks.yaw & 32767) * (2 * float(M_PI) / 32768); p.tilt += looks.tilt * (2 * float(M_PI) / 32768);
        p.roll = (.5f * calm * CaseBody::sine(t / 67.f) + lean.x + held.at(2)) * Deg; p.y = Lift + 6.5f * std::clamp((z - 1) * 2, 0.f, 1.f) + calm * 1.1f * CaseBody::sine(t / 37.f) + hop.x + held.at(3) - looks.lift / 256.f; return p;
    }
    // The open case's pose at this angle of the lid. `quiet`: 1, it stands quite still, and its picture is kept. Open it is shown at
    // its own size, however close it was held; shut again it is back in the hand as it was.
    CaseBody::OpenPose opened(CaseBody::Pose c, float angle, bool fast, bool automatic, float quiet) const {
        CaseBody::OpenPose o; o.a = angle; o.fast = fast; const float e = smooth(angle / 180 * 1.15f);
        if (!automatic) { const float z = 1 + (zoom.x - 1) * (1 - e); c.y += 6.5f * (std::clamp((z - 1) * 2, 0.f, 1.f) - std::clamp((zoom.x - 1) * 2, 0.f, 1.f)); c.z += CaseBody::Eye * (1 / z - 1 / zoom.x); }
        c.tilt += (Tilt * Deg - c.tilt) * quiet; c.roll -= c.roll * quiet; c.y += (Lift - c.y) * quiet; c.z -= c.z * quiet;
        CaseBody::openFrom(o, c); return o;
    }
};
}
