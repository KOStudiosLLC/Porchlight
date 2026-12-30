#pragma once

namespace GameCaseAutoMotion {
constexpr int Period = 540;
// Two speed troughs per revolution, at the front/back presentations. The
// 1800-unit modulation keeps velocity positive: roughly 19..103 units/tick.
// Supply the platform's Q12 sine so this pure curve remains host-testable.
inline int waveAngle(int phase) { return phase * 65536 / Period; }
inline int targetYaw(int phase, int sine) {
    return -2000 + phase * 32768 / Period - sine * 1800 / 4096;
}

// ---- The carried case comes round to its front (gameCase.cpp, the carry's
// hold; navObjectCarry.h). The cover is what says which game is in the hand,
// so while its entry is carried the case turns to its front and is held there.
// It never turns back against its own spin: only inside the slow zone just past
// the front (SquareUp phases, about 7 degrees, where its idle barely moves) does
// it square up the short way; from anywhere else it spins ON, the way it was
// going, round to the front. It turns the way the box turns in the player's
// hands (gameCaseHandling.h, the owner's reference feel): from the case's own
// idle speed it speeds up at the box's ramp to the box's full speed, 384 a
// frame, and brakes along the curve it can still stop on, so it never
// overshoots the front and never stops dead - about a second for half a turn.
// It starts from where the case is drawn and the case is drawn at it (no
// easing filter trailing it), so it is at the front the tick it arrives: the
// filter's long sub-degree tail was a full re-render a tick for nothing, and
// on the rig a step pressed in it was answered a frame late.
// Its clock (the case's motionAge) follows the turn - never behind it - so a
// set-down mid-way goes on from where the case is, the way it was going.
constexpr int SquareUp = 30;
// Which way it comes round - an open question to the owner (2026-09-25), kept a
// one-line change: true, it spins ON round to its front from anywhere past the
// slow zone, so a lift just past the front shows its back for about half a
// second on the way round; false, it turns the short way (back against its spin
// from anywhere up to half a turn past the front), never showing its back.
constexpr bool ComeRoundOnward = true;
constexpr int ShortWayZone = ComeRoundOnward ? SquareUp : Period / 2;   // phases past the front it turns back from
constexpr int TurnTop = 384, TurnAccel = TurnTop / 16, TurnBrake = TurnTop / 16;   // GameCaseHandling::BoxTurnTop and its ramp
struct ComeRound {
    bool on = false;
    int dir = 0;     // +1 on round the way it spins, -1 squaring up
    int pos = 0;     // where the case is drawn: the curve's own angle units, this revolution (about curve(0)..curve(Period))
    int speed = 0;   // angle units a tick
};
template <class Sine> inline int curve(int phase, Sine sine) { return targetYaw(phase, sine(waveAngle(phase))); }
inline int turnRoot(unsigned n) {   // floor(sqrt(n)), bit by bit
    unsigned r = 0, bit = 1u << 30;
    while (bit > n) bit >>= 2;
    while (bit) { if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return int(r);
}
// One tick of the come-round from `age` (the case's motionAge); `drawn` is the
// yaw the case is drawn at (it trails the curve a little). Returns the new age;
// while c.on the case is drawn at c.pos.
template <class Sine> inline unsigned comeRoundTick(ComeRound &c, unsigned age, int drawn, Sine sine) {
    const int p = int(age % Period);
    const unsigned base = age - unsigned(p);
    if (!c.on) {
        c.on = true;
        c.dir = p <= ShortWayZone ? -1 : 1;   // (at the front itself, -1: nothing left to turn)
        // From where it is drawn: on round at its own idle speed, so it goes on
        // as it was going; squaring up from rest - or, turning the short way from
        // further round (ComeRoundOnward false), braking its idle spin first at
        // the box's ramp, so it never jolts round.
        c.pos = curve(p, sine);
        const int idle = curve(p + 1, sine) - c.pos;
        c.speed = c.dir > 0 ? idle : ComeRoundOnward ? 0 : -idle;
        c.pos += ((drawn - c.pos + 16384) & 32767) - 16384;
    }
    const int goal = curve(c.dir > 0 ? Period : 0, sine);
    const int left = (goal - c.pos) * c.dir;
    if (left <= 0) { c.pos = goal; c.speed = 0; return c.dir > 0 && p != 0 ? base + Period : age; }
    // The speed it can still brake from over what is left (v^2 <= 2*brake*left).
    int want = TurnTop;
    const int stop = 2 * TurnBrake * left;
    if (stop < TurnTop * TurnTop) want = turnRoot(unsigned(stop));
    const int dv = want - c.speed;
    c.speed += dv > TurnAccel ? TurnAccel : dv < -2 * TurnBrake ? -2 * TurnBrake : dv;
    if (c.speed > -1 && c.speed < 1) c.speed = 1;   // (negative only while it brakes the short way)
    c.pos += c.dir * (c.speed < left ? c.speed : left);
    // The clock: the first phase at or beyond the turn, the way it goes.
    int q = p;
    if (c.dir > 0) while (q < Period && curve(q, sine) < c.pos) ++q;
    else while (q > 0 && curve(q, sine) > c.pos) --q;
    return base + unsigned(q);
}
}
