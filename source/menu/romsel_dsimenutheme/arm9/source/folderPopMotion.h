#pragma once
// How the folder moves (the owner's choice of 24 December 2026, "Pop"): it stands shut with its games in it. Entered, it opens a little, like a
// mouth, and the games jump out one after another, turn over once and land on their own tiles on the lower screen; the
// folder follows as soon as the other list is there. Coming back it rises nearly shut, the games drop into it, it shuts.
//
// One tick is a sixtieth of a second. Nothing here is a played sequence: every part has a place and a speed, and an
// order that changes under way (B while the games are in the air, A while they come back) only changes where each of
// them is going. No drawing, no input, no memory of its own.
#include <algorithm>
#include <cmath>
#include <cstdint>
#pragma GCC push_options
#pragma GCC optimize ("Os")   // seldom run: small, not fast
namespace FolderPop {
namespace {                                                          // one file has it, and nobody else
constexpr int Most = 5;                                             // games it holds that can be seen
constexpr float HalfWide = 34, BackHigh = 58.5f, TabUp = 6, FrontHigh = 48, Thick = 2.6f, Spine = 7.5f;   // the boards, in the folder's own units
constexpr float CardHalf = 12.4f, CardHigh = 28.4f, CardThick = 2.4f;
constexpr float FootShut = 32, FootOpen = 24.5f, Hidden = 13;       // how high the games stand above the fold: shut, ajar, and out of sight between the boards
constexpr float Fall = .62f;                                        // what pulls a game down into its folder, a tick
constexpr float Dots = 1.5f, Pitch = 14, Far = 420;                 // dots a unit; the camera looks down by so many degrees, from so far
constexpr float CentreX = 96, CentreY = 80, Between = 32;           // the arena's dot the folder stands at; the dots between the two screens

#define POP_CALL __attribute__((noinline))                          // software arithmetic: a call is shorter than its insides, and hardly slower
struct V { float x, y, z; };
POP_CALL inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
POP_CALL inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
POP_CALL inline V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
POP_CALL inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
POP_CALL inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
POP_CALL inline V norm(V a) { return a * (1 / std::sqrt(std::max(1e-9f, dot(a, a)))); }
struct M { V o{0, 0, 0}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};       // where a body stands: x right, y down, z away
    POP_CALL V dir(V p) const { return x * p.x + y * p.y + z * p.z; }
    POP_CALL V at(V p) const { return o + dir(p); } };
inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
POP_CALL inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
inline int (*sine)(int) = nullptr;                                  // Q12 of a turn of 32768: set by whoever runs this
POP_CALL inline float sinD(float d) { return float(sine(int(d * 91.02222f) & 32767)) * (1 / 4096.f); }
POP_CALL inline float cosD(float d) { return sinD(d + 90); }
// A body turned on: the columns of `m` mixed, no full product (these run in software arithmetic).
POP_CALL inline void turnX(M &m, float d) { const float s = sinD(d), c = cosD(d); const V y = m.y, z = m.z; m.y = y * c + z * s; m.z = z * c - y * s; }   // m = m * (its top toward the viewer by d)
POP_CALL inline void turnY(M &m, float d) { const float s = sinD(d), c = cosD(d); const V x = m.x, z = m.z; m.x = x * c - z * s; m.z = x * s + z * c; }
POP_CALL inline void turnZ(M &m, float d) { const float s = sinD(d), c = cosD(d); const V x = m.x, y = m.y; m.x = x * c + y * s; m.y = y * c - x * s; }
POP_CALL inline void step(M &m, V by) { m.o = m.at(by); }
POP_CALL inline M times(const M &a, const M &b) { return {a.at(b.o), a.dir(b.x), a.dir(b.y), a.dir(b.z)}; }
POP_CALL inline M tidy(M m) { m.y = norm(m.y); m.x = norm(m.x - m.y * dot(m.x, m.y)); m.z = cross(m.x, m.y); return m; }

struct Spring { float x = 0, v = 0; POP_CALL void go(float to, float k, float d) { v = (v + (to - x) * k) * d; x += v; } void kick(float f) { v += f; } };
struct Flight { V p0{}, v0{}, to{}; M b; float T = 1, g = 1, s = 0, size = 1, rate = 1, bend = 0; V off{}; float turnOff = 0; };   // off: what is left of a jump that a new order would have made
enum class At : uint8_t { Pocket, Thrown, Air, Tile };
struct Card {
    float x0 = 0, z0 = 0, roll0 = 0, high = 0; int8_t depth = 0; At at = At::Pocket; uint8_t down = 0; bool there = true;   // depth: 0 stands in front; there: its tile shows it
    Spring x, up, roll, tip, turn; float floor = FootShut; bool in = false, bare = false, told = false; Flight f;   // in: still out of sight between the boards; bare: ... and its picture is not made yet; told: its fall is heard
};
// What can be heard of it: told in the tick it happens in, to whoever asked (Up: `force` is its place among those that come up, the last one 2). Its front opens; a game comes up in the folder that arrives, is thrown out of it, is
// caught by it, drops into it from above; it knocks shut. Not told: the small hops while it only stands there, and those at the row's end.
enum class Noise : uint8_t { Open, Up, Out, Caught, In, Shut };
inline void (*heard)(Noise what, int game, float force) = nullptr;
struct Tiles { virtual bool where(int game, float &x, float &y) = 0; };   // the middle of a game's tile on the lower screen, false: not known or not in sight

struct Folder {
    enum class Doing : uint8_t { Gone, Rests, Lets, Takes, Leaves };   // Lets: the games are going out; Takes: they are coming in; Leaves: it goes, shut
    Doing doing = Doing::Gone; int count = 0; Card card[Most]; Tiles *tiles = nullptr;
    int clock = 0, since = 0, last = 0, shutting = -1; bool listReady = false, carried = false, off = false, behind = false;   // behind: this tick makes up for a picture that stood too long: what flies goes on, the folder itself rises from where it was seen
    float pace = 1, due = 0; bool rowIn = false;                     // how fast its games fly, and how long they have been let: none is down before the row it belongs to comes (rowIn)
    int byKey = Most, pops = Up;   // pops: the clock its games come up by, from below nought; Up: they are up
    static constexpr int Up = 99; int wait = 0, stood = 0, crouch = 0, who = -1, latest = -1, echo = -1, echoIn = 0; float apex = 0, echoApex = 0; uint32_t rng = 1;   // the small hops while it only stands there
    struct { float x = 0, y = 0, size = 1, roll = 0; } fly;           // the end of its flight from the side, which it has left behind it as a finished picture (folderToss.h): in its own units, times its size, degrees
    float wall = 0; int wallFor = 0;                                // the row has no more that way: it is held
    int calm = 0; bool waits = false;                               // calm: ticks since anything of it was seen to move but its slow sway; waits: the clock its games come up by stands, for a picture
      // from this game on they come from the key in the middle
    Spring x, y, yaw, tilt, roll, size, squash, give, open; float openTo = 0, moveTo = 0, outV = 0, outY = 0, aside = 0;   // aside: it looks to one side, degrees
    struct Pose { float x, y, yaw, tilt, roll; } was{}, went{};
    // Its back stands there as a finished picture (folderPopDraw.h, StandingBack): it keeps the turn of that picture, moves by whole dots, and squashes only upright. home: where that picture is made.
    struct { bool on = false, home = false; float yaw = 0, tilt = 0, roll = 0; } kept;
    int movedX() const { return kept.home ? 0 : int(std::floor((x.x + fly.x) * Dots + .5f)); }
    int movedY() const { return kept.home ? 0 : int(std::floor((y.x + outY + fly.y) * (Dots * .9702957f) + .5f)); }   // (the camera looks down by Pitch)
    float roll01() { rng = rng * 1664525u + 1013904223u; return float(rng >> 8 & 0xFFFF) * (1 / 65536.f); }
    static constexpr float Below = 118, G = 1.62f, GBack = 2.35f; static constexpr int Press = 1;

    float big() const { return size.x * fly.size; }
    float angle() const { return clampf(10 + 28 * open.x + give.x, 3, 50); }       // between the boards, degrees
    float foot() const { return mix(FootShut, FootOpen, clampf(open.x, 0, 1)); }
    bool gone() const { return doing == Doing::Gone; }
    bool flying(const Card &k) const { return k.at == At::Air && k.f.s <= k.f.T; }
    bool busy() const { return doing == Doing::Lets || doing == Doing::Takes || doing == Doing::Leaves; }
    int every() const { return count > 3 ? 2 : 3; }

    // ---- orders
    void seat(int n) {                                               // n games, each in its place
        static constexpr float X3[3] = {-18.8f, 0, 18.8f}, High[3][3] = {{1.5f, 0, 0}, {2.6f, .6f, 0}, {3.4f, .8f, 1.6f}}; count = std::clamp(n, 0, Most);   // their tops make a skyline, no ruled line
        for (int i = 0; i < count; ++i) { Card &k = card[i]; k = Card{};
            k.depth = int8_t(i < 3 ? std::min(n, 3) - 1 - i : i); if (n <= 3) k.high = High[n - 1][i];   // the one that leaves first stands in front, and stays there all the way: no two of them ever change places in the picture
            if (n == 1) { k.z0 = .4f; }
            else if (n == 2) { k.x0 = i ? 14.f : -14.f; k.z0 = i ? 3.f : .4f; k.roll0 = i ? 2.2f : -2.2f; }
            else if (i < 3) { k.x0 = X3[i]; k.roll0 = (i - 1) * 3.6f; k.z0 = n > 3 ? 2.6f + 1.4f * i : .3f + 2.4f * i; }
            else { k.x0 = i == 3 ? -9.6f : 9.6f; k.roll0 = i == 3 ? -1.5f : 1.5f; k.z0 = .1f; k.high = 5.5f; }
            k.x.x = k.x0; k.roll.x = k.roll0; k.up.x = k.floor = foot() + k.high; } }
    void begin(int n, float fromBelow) { const bool c = carried; Tiles *const t = tiles; *this = Folder{fresh()}; carried = c; tiles = t; seat(n); tilt.x = -7; size.x = 1; outY = fromBelow; hold(); }
    void stand(int n) { begin(n, 0); yaw.x = -21; doing = Doing::Rests; hold(); }                       // there, at once
    void arrive(int n) { begin(n, Below * .71f); yaw.x = -36; doing = Doing::Rests; for (int i = 0; i < count; ++i) hide(card[i]); pops = -3; hold(); }   // up from below, shut; its games come up as it gets there
    // Its games are known only now (read from the card while it already stood there): they rise from between the boards.
    void games(int n, int last = 0, bool first = false) {            // last: so many at the end of the list stand in it already, and stay; first: those it has are the first ones, and stay
        if (doing == Doing::Lets || doing == Doing::Takes) return;
        Card old[Most]; const int had = count; std::copy(card, card + Most, old); seat(n);
        for (int i = first ? had : 0; i < count - last; ++i) hide(card[i]); pops = 1;
        if (first) for (int i = 0; i < std::min(had, count); ++i) { Card &k = card[i]; const Card &o = old[i]; k.x = o.x; k.up = o.up; k.roll = o.roll; k.tip = o.tip; k.turn = o.turn; k.in = o.in; k.floor = o.in ? o.floor : foot() + k.high; }
        for (int i = 0; i < count; ++i) { Card &k = card[i]; const int was = had - (count - i); if (count - i <= last && was >= 0) { const Card &o = old[was]; k.x = o.x; k.up = o.up; k.roll = o.roll; k.tip = o.tip; k.turn = o.turn; k.floor = o.floor; k.in = o.in; } } }
    // One clock: however early or late they are known, its games come up in the same way, at the same moments, each to its own height.
    static void hide(Card &k) { k.up.x = k.floor = Hidden; k.up.v = 0; k.in = true; }
    void hop(Card &k, float over, float spin) { const float to = FootShut + k.high + over - k.up.x; k.in = false; k.floor = foot() + k.high; if (to > 0) k.up.v = std::max(k.up.v, std::sqrt(2 * Fall * to) + Fall / 2); k.roll.kick(spin); }
    static void tell(Noise what, int game, float force) { if (heard) heard(what, game, force); }
    void popUp() {
        static constexpr int8_t Cue[3][3] = {{2, 0, 0}, {1, 7, 0}, {1, 7, 14}}; static constexpr float Over[3][3] = {{4.6f, 0, 0}, {3.9f, 5, 0}, {3.8f, 3.2f, 5.2f}};
        const int n = std::min(count, 3) - 1; bool more = false; waits = true;
        for (int i = 0; i < count; ++i) if (card[i].in && card[i].bare && pops == (i < 3 ? Cue[n][i] : 16 + 2 * (i - 3))) return;   // the clock waits for a picture, the order stays
        waits = false;
        for (int i = 0; i < count; ++i) { Card &k = card[i]; const int at = i < 3 ? Cue[n][i] : 16 + 2 * (i - 3); if (k.in && pops == at) hop(k, i < 3 ? Over[n][i] : 3, count == 1 ? 1.5f : (2 * i - n) * .95f), k.told = false, tell(Noise::Up, i, i < n ? i : 2); more |= pops < at; }
        pops = more || pops < 17 ? pops + 1 : Up; }
    // It only stands there: now and then one of them hops, never the same twice, sometimes a second one with it. Eager, not restless.
    void hops() {
        bool down = true; for (int i = 0; i < count; ++i) down &= card[i].at == At::Pocket && !card[i].in && card[i].up.x - card[i].floor < .05f;
        if (!count || pops != Up || carried || std::fabs(outY) > .3f || openTo != 0) { wait = -1; crouch = 0; who = echo = -1; stood = 0; return; }
        ++stood; auto starts = [&](int i, float high) { who = i; apex = high; crouch = 4; };
        if (echo >= 0 && !crouch && --echoIn <= 0) { starts(echo, echoApex); echo = -1; }
        if (down && !crouch && echo < 0) {
            if (wait < 0) wait = 60 + int(roll01() * 50);
            else if (wait > 0) --wait;
            else { int i = std::min(count - 1, int(roll01() * count)); if (count > 1 && i == latest) i = (i + 1) % count; latest = i;
                const float kind = roll01(), high = kind < .5f ? 1.3f + 1.2f * roll01() : kind < .86f ? 2.6f + 1.4f * roll01() : 4.2f + 1.4f * roll01(); starts(i, high);
                if (count > 1 && roll01() < .3f) { echo = (i + 1 + int(roll01() * (count - 1))) % count; echoApex = std::max(1.2f, high * .55f); echoIn = 5 + int(roll01() * 7); }
                wait = stood > 1500 ? 270 + int(roll01() * 270) : 140 + int(roll01() * 200); } }
        if (crouch > 0 && who >= 0) { Card &k = card[who]; k.roll.kick(crouch & 1 ? .25f : -.25f); if (--crouch == 0) { const float side = roll01() < .5f ? -1.f : 1.f; hop(k, apex, side * (1.2f + 1.5f * roll01())); k.x.kick(side * (.5f + .7f * roll01())); who = -1; } }
    }
    // The row below has come to its end that way: it goes with the push, is stopped, leans over, and what stands in it goes on for a moment.
    void held(float way) { if (doing != Doing::Rests) return; wall = way; wallFor = 12; x.kick(way * 3.f); }
    // Another folder is on its way to it: its games go down between the boards.
    void duck() { if (doing != Doing::Rests) return; for (int i = 0; i < count; ++i) if (Card &k = card[i]; k.at == At::Pocket) { k.in = true; k.up.v = std::min(k.up.v, -5.5f); } pops = Up; crouch = 0; who = echo = -1; }
    void lies(int n) { begin(n, 0); yaw.x = -21; doing = Doing::Rests; for (int i = 0; i < count; ++i) hide(card[i]); pops = -2; hold(); }   // it was tossed there, shut
    void enter() {
        if (doing == Doing::Gone || doing == Doing::Lets) return;
        doing = Doing::Lets; since = -1; last = 0; shutting = -1; listReady = off = rowIn = false; pace = 1; due = 0;
        for (int i = 0; i < count; ++i) if (card[i].at == At::Air && card[i].f.s > card[i].f.T) { card[i].at = At::Tile; card[i].there = true; }   // it had not left its tile
    }
    void ready() { listReady = true; }                               // the other list is there
    // The row inside begins with the way back, and stands on it: the folder does not go, it stays there open, its games on their tiles.
    void stays() {
        if (doing == Doing::Gone) return;
        if (doing != Doing::Lets) { doing = Doing::Lets; since = 60; last = 0; for (int i = 0; i < count; ++i) land(card[i]); }
        listReady = off = false; shutting = -1; openTo = 1; rowIn = true;
    }
    void opened() { begin(0, Below * .95f); yaw.x = -18; tilt.x = -5; y.x = 4; open.x = 1; doing = Doing::Rests; hold(); stays(); }   // it comes up like that
    void out(int n) { if (doing != Doing::Lets || anyInAir()) return; seat(n); for (int i = 0; i < count; ++i) land(card[i]); }   // so many are on the tiles
    void takeBack(int n) {                                           // out to the row above, whose tile it is
        if (doing == Doing::Lets && outY < Below) {                 // it has not gone yet: everything turns round where it is
            doing = Doing::Takes; since = 40; shutting = -1; openTo = 1; off = false;
            for (int i = 0, late = 0; i < count; ++i) { Card &k = card[i]; if (k.at == At::Tile) { aim(k, {0, -5.6f, 0}, GBack); k.f.s = k.f.T + 1 + 2 * late++; k.f.rate = -1; k.at = At::Air; } else if (k.at == At::Thrown) { k.at = At::Pocket; k.told = i < 3; } }   // (it had just come up, and was heard: it is heard falling back)
            return; }
        if (doing == Doing::Takes) return;
        begin(n, Below * .95f); yaw.x = -18; tilt.x = -5; y.x = 4; open.x = openTo = .22f; doing = Doing::Takes; since = 0; hold();
        for (int i = 0; i < count; ++i) { Card &k = card[i]; k.up.x = 41; k.tip.x = 4; k.at = At::Air; k.there = true; aim(k, {0, -5.6f, 0}, GBack); k.f.s = float(17 + 2 * i); k.f.rate = -1; }
    }
    // It rises open, its games standing in it, and the last k jump up from the key: they have just been put into it below.
    void receive(int n, int k) {
        begin(n, Below * .95f); yaw.x = -18; tilt.x = -5; y.x = 4; open.x = openTo = .22f; doing = Doing::Takes; since = 0; hold(); byKey = std::max(0, count - k);
        for (int i = byKey; i < count; ++i) { Card &c = card[i]; c.up.x = 41; c.tip.x = 4; c.at = At::Air; c.there = true; aim(c, {0, -5.6f, 0}, GBack); c.f.s = float(19 + 4 * (i - byKey)); c.f.rate = -1; }
    }
    void leaves() { if (doing == Doing::Gone || doing == Doing::Leaves) return; if (doing == Doing::Lets) { listReady = true; return; } doing = Doing::Leaves; openTo = 0; outV = std::max(outV, 1.6f); }
    void comes() { if (doing != Doing::Leaves) return; if (anyInAir()) { doing = Doing::Takes; since = 40; shutting = -1; openTo = 1; } else doing = Doing::Rests; }   // wanted again while it was leaving
    void vanish() { doing = Doing::Gone; }

    // ---- one tick
    void tick() {
        if (doing == Doing::Gone) return;
        ++clock; ++since; if (shutting >= 0) ++shutting;
        // home: whatever is in the air comes back into it, wherever it stands by then
        const bool lets = doing == Doing::Lets, takes = doing == Doing::Takes, away = doing == Doing::Leaves, up = lets || takes, home = !lets; const float sway = sinD(float(clock % 320) * 1.125f);
        if (takes && since == 5) openTo = 1;
        if (doing == Doing::Rests) { if (pops != Up) { popUp(); openTo = pops > -2 && pops < (count > 2 ? 14 : count > 1 ? 7 : 9) ? .2f : 0; } hops(); }
        if (lets) {
            if (since == 0) { squash.kick(.036f); y.kick(1.0f); }
            if (since < Press) openTo = -.10f;
            if (since == Press) { tell(Noise::Open, 0, 1); open.v = .36f; openTo = 1; y.kick(-2.6f); squash.kick(-.055f); }
            for (int i = 0; i < count; ++i) { Card &k = card[i]; const int turn = count - 1 - i; if (k.at == At::Pocket && since >= Press && due >= every() * turn) {   // the first game last: it lands on the key
                k.at = At::Thrown; const float own = 3.9f - .18f * turn - k.high * .12f; k.up.v = std::max(std::sqrt(2 * G * std::max(0.f, 41 - k.up.x) + own * own), G / 2 + std::sqrt(G * G / 4 + 2 * G * std::max(0.f, 39.6f - k.up.x)));   // (from however deep, it gets out)
                y.kick(1.3f); give.kick(2.4f); if (i < 3) tell(Noise::Out, i, 1); } }
            const bool quick = since > 26;
            if (shutting < 0 && listReady && rowIn && since >= Press && due >= every() * std::max(0, count - 1) + 3) { shutting = 0; openTo = .12f; outV = quick ? .8f : .9f; }
            if (since >= Press) {                                    // the row is late: the nearer the first of them comes to it the slower they all fly, and fall on when it comes. It slides in for seven refreshes
                float left = 99; if (!rowIn) for (int i = 0; i < count; ++i) if (const Card &k = card[i]; k.at == At::Air) left = std::min(left, k.f.T - k.f.s);
                pace += clampf(clampf((left - 9) * .33f, .05f, 1) - pace, -.25f, .25f); due += pace; }
            if (shutting >= 0) { outV += quick ? 2.75f : 1.75f; outY = std::min(outY + outV, Below + 40); }   // (out of sight it waits for its last game)
            else if (outY != 0) { outV = (outV - outY * .15f) * .62f; outY += outV; }   // it was still coming
        } else if (away) { outV += 2.6f; outY += outV; }
        else if (!behind) { outV = (outV - outY * (takes ? .135f : .15f)) * .62f; outY += outV; }
        x.go(moveTo, carried ? .035f : .07f, carried ? .80f : .74f);
        if (wallFor > 0) { --wallFor; const float past = x.x * wall - 3.6f; if (past > 0 && x.v * wall > 0) { const float hit = std::min(3.f, x.v * wall); x.x -= past * wall; x.v = -.35f * x.v; roll.kick(wall * hit * 1.8f); give.kick(hit * 1.3f); squash.kick(-.016f * hit); wallFor = 0;
            for (int i = 0; i < count; ++i) { Card &k = card[i]; if (k.at == At::Pocket && !k.in) { k.x.kick(wall * hit * .8f); hop(k, 1.6f + 1.9f * float(std::min(2, wall > 0 ? i : count - 1 - i)), wall * hit * .9f); } } } }
        if (lets && kept.on) yaw.v = tilt.v = roll.v = 0; else { roll.go(clampf(-x.v * 7, -11, 11), .085f, .80f);
        yaw.go((up ? -18 : -21) + sway * (up ? 1 : 2) + clampf(x.v * 9, -16, 16), .085f, .70f); tilt.go(up ? -5 : -7, .085f, .70f); }
        size.go(carried ? 1.06f : 1, .075f, .70f); squash.go(0, .20f, .66f);
        y.go(carried ? -7 : up ? 5 : 0, .15f, .68f); give.go(0, .22f, .66f);
        float jolt = 0;
        if (openTo <= 0 && !lets && shutting >= 0) { open.v -= .050f; open.x += open.v; if (open.x < 0) { open.x = 0; if (open.v < -.06f) { jolt = open.v; tell(Noise::Shut, 0, -jolt); tilt.kick(open.v * 9); squash.kick(.02f); open.v *= -.20f; } else { open.v = 0; if (!takes) shutting = -1; } } }   // thrown shut, it knocks (the limit lies beyond .05 / 1.2, where a knock would answer itself for ever)
        else { const bool press = lets && since < Press; open.v = (open.v + (openTo - open.x) * (press ? .34f : .14f)) * (press ? .62f : .74f); open.x = std::max(-.2f, open.x + open.v); }
        // ---- what the games feel of it
        const Pose b = now(), v{b.x - was.x, b.y - was.y, b.yaw - was.yaw, b.tilt - was.tilt, b.roll - was.roll}; auto lim = [](float q, float l) { return clampf(q, -l, l); };
        const float ax = lim(v.x - went.x, 3), ay = lim(v.y - went.y, 1.2f), aw = lim(v.yaw - went.yaw, 3), at = lim(v.tilt - went.tilt, 2), ar = lim(v.roll - went.roll, 3); was = b; went = v;
        const bool quiet = clock < 3; const float cs = cosD(roll.x), sn = sinD(roll.x), ajar = clampf(open.x, 0, 1);
        for (int i = 0; i < count; ++i) { Card &k = card[i]; const float own = i % 3 == 0 ? .84f : i % 3 == 1 ? 1 : 1.16f;
            if (k.at == At::Tile || k.at == At::Air) continue;
            if (!quiet && k.at == At::Pocket) { if (pops == Up) k.up.v += ay * .5f * cs; k.roll.v -= (ar * .95f + ax * .9f) * own; k.tip.v += (at * -1.1f + std::fabs(aw) * .10f) * own; k.turn.v -= aw * .30f * own; k.x.v -= ax * .45f; }
            if (k.at == At::Thrown) { k.up.v -= G * cs; k.up.x += k.up.v; }
            else {
                const float to = k.in ? Hidden : foot() + k.high - (i == who && crouch ? apex * .24f : 0); k.floor = to < k.floor ? to : std::min(to, k.floor + 1.3f); const float over = k.up.x - k.floor;
                if (over > .01f || k.up.v > .9f) { k.up.v -= Fall * std::max(.15f, cs); if (k.up.v < 0) k.up.v *= .93f; } else k.up.v = (k.up.v - over * .36f) * .60f;
                const float fell = k.up.v; k.up.x += k.up.v;
                if (k.up.x > 46) { k.up.x = 46; k.up.v = std::min(0.f, k.up.v); }   // shaken as hard as it may be, it stays its folder's
                if (k.up.x < k.floor && over > .01f && fell < -.7f) {   // it is caught: it sinks in and comes back once, the folder gives, its front opens a hair and shuts, the others rock
                    const float hit = std::min(-fell, 3.f); if (k.told) { k.told = false; tell(Noise::Caught, i, hit); } k.up.x = k.floor - hit * .45f; k.up.v = 0; k.tip.v += .8f; k.roll.v += hit * (i % 2 ? .55f : -.55f); y.kick(hit * .34f); give.kick(hit * .85f);
                    for (int j = 0; j < count; ++j) if (Card &o = card[j]; j != i && o.at == At::Pocket && !o.in) { o.roll.v += hit * ((i + j) % 2 ? -.2f : .2f); if (hit > 1.9f && std::fabs(o.up.x - o.floor) < .3f) o.up.v += .95f; } }
                else if (k.up.x < k.floor && over > .01f) { k.up.x = k.floor; k.up.v = 0; }   // it has landed, and lies still
            }
            k.x.go(k.x0 + clampf(sn * 14, -1.8f, 1.8f), .09f * own, .74f);
            { const float side = HalfWide - 1 - CardHalf * cosD(k.roll.x) - std::max(0.f, (k.x.x > 0 ? 1 : -1) * CardHigh * sinD(k.roll.x)); if (std::fabs(k.x.x) > side) { k.x.x = k.x.x > 0 ? side : -side; k.x.v *= -.3f; } }
            k.roll.go(k.roll0 + clampf(sn * 34, -6.5f, 6.5f), .10f * own, .80f); k.turn.go(0, .12f, .78f); k.turn.x = clampf(k.turn.x, -4, 4);
            const float lean = ajar * (3 + 2.2f * ((i * 5) % 3)); k.tip.v = (k.tip.v + (lean - k.tip.x) * .10f * own) * .84f; k.tip.x += k.tip.v; if (k.tip.x < 0) { k.tip.x = 0; k.tip.v *= -.3f; }
            const float most = mix(6, 16, ajar); if (k.tip.x > most) { k.tip.x = most; k.tip.v *= -.3f; } if (jolt != 0) k.tip.v += jolt * (jolt > 0 ? 6 : 10) * own;
            if (k.at == At::Thrown && k.up.x > 39) { k.at = At::Air; k.f = Flight{}; const V d = turned(world()).dir({0, -1, 0}); aim(k, {d.x * k.up.v, d.y * k.up.v, 0}, G); }
        }
        bool all = true;
        for (int i = 0; i < count; ++i) { Card &k = card[i];
            if (k.at == At::Tile && k.down < 255) ++k.down;
            if (k.at == At::Air) {
                if (home) { k.x.x = k.x0; k.x.v = 0; k.roll.x = k.roll0; k.up.x = 41; k.tip.x = 4; k.roll.v = k.turn.x = k.turn.v = 0; again(k, {0, -5.6f, 0}, GBack); }   // back to where the mouth is now
                glide(k); if (k.at == At::Tile) k.down = 0;
                if (home && k.f.s <= 0) { k.at = At::Pocket; if (i < 3) tell(Noise::In, i, 1); k.told = false; k.up.x = 41; k.up.v = -5.2f; k.tip.v = 1; k.floor = foot() + k.high; } }
            all &= k.at == At::Pocket; }
        if (takes) { if (shutting < 0 && all) { shutting = 0; openTo = 0; } if (shutting > 4) { doing = Doing::Rests; } }
        calm = lively() ? 0 : std::min(calm + 1, 99);
        if (lets ? shutting >= 0 && outY > Below && !anyInAir() : away && outY > Below) { off = true; doing = Doing::Gone; }
    }
    // Is anything of it seen to move, but for its slow sway? What waits for a picture does not move.
    bool lively() const {
        if (doing != Doing::Rests) return doing != Doing::Gone;
        if (carried || crouch > 0 || (pops != Up && !waits && count) || std::fabs(outY) > .3f || std::fabs(outV) > .1f || std::fabs(y.v) > .08f || std::fabs(x.v) > .08f || std::fabs(open.v) > .01f || std::fabs(yaw.v) > .25f || std::fabs(tilt.v) > .25f || std::fabs(roll.v) > .25f) return true;
        for (int i = 0; i < count; ++i) if (const Card &k = card[i]; k.at != At::Pocket || (!k.in && (std::fabs(k.up.v) > .1f || std::fabs(k.roll.v) > .2f || std::fabs(k.tip.v) > .2f))) return true;
        return false;
    }
    void glide(Card &k) const {                                      // one refresh of its way through the air
        if (k.at != At::Air) return;
        Flight &f = k.f; const bool lets = doing == Doing::Lets; f.rate += clampf((lets ? pace : -1) - f.rate, -.25f, .25f); f.s += f.rate; f.off = f.off * .80f; f.turnOff *= .80f;
        if (lets && f.s >= f.T) { k.at = At::Tile; k.there = true; } else if (f.s <= f.T) k.there = false; }
    static void land(Card &k) { k.at = At::Tile; k.there = true; k.down = 255; }
    bool anyInAir() const { for (int i = 0; i < count; ++i) if (card[i].at == At::Air || card[i].at == At::Thrown) return true; return false; }

    // ---- where things are
    M world() const { M m; const bool k = kept.on; if (!k) m.o = {x.x + fly.x, y.x + outY + fly.y, 0}; turnZ(m, k ? kept.roll : roll.x + fly.roll); step(m, {0, 29, 0}); if (!k) m.x = m.x * (1 + squash.x); m.y = m.y * (1 - squash.x); step(m, {0, -29, 0}); turnX(m, k ? kept.tilt : tilt.x); turnY(m, k ? kept.yaw : yaw.x + aside); step(m, {0, 29, 0}); return m; }
    M pocket(const M &w, const Card &k) const { M m = w; step(m, {k.x.x, -k.up.x, -k.z0}); turnX(m, clampf(k.tip.x, 0, 24)); turnY(m, k.turn.x); turnZ(m, k.roll.x); return m; }
    static M turned(M m) { const float s = sinD(Pitch), c = cosD(Pitch); for (V *q : {&m.o, &m.x, &m.y, &m.z}) *q = {q->x, q->y * c - q->z * s, q->y * s + q->z * c}; return m; }   // as the camera sees it
    V target(int n) const { if (n >= byKey) n = 0; float X = n == 0 ? 127.5f : n > 4 ? 400.f : 193 + 57.f * (n - 1), Y = n == 0 ? 111 : 113; if (tiles) tiles->where(n, X, Y); return {(X - 128) / Dots, (192 + Between + Y + 2.4f - 100) / Dots, 0}; }
    void aim(Card &k, V vel, float g) { Flight &f = k.f; const M w = turned(pocket(world(), k)); f.g = g; f.size = big(); f.p0 = w.at({0, -CardHigh / 2, -CardThick / 2}) * f.size; if (kept.on) { const float far = (Far + f.p0.z) / (Far * Dots); f.p0.x += float(movedX()) * far; f.p0.y += float(movedY()) * far; } f.v0 = vel; f.to = target(int(&k - card)); const float h = f.to.y - f.p0.y;
        f.T = (std::sqrt(std::max(0.f, vel.y * vel.y + 2 * g * h)) - vel.y) / g; f.b = tidy(w); f.b.o = {0, 0, 0}; f.bend = f.to.x - f.p0.x - vel.x * f.T; }
    void again(Card &k, V vel, float g) {                            // a new way from where it is: no jump now, the difference is lost on the way
        Flight &f = k.f; const bool seen = f.s < f.T && f.g != g; V p{}; float turn = 0; if (seen) { p = place(k, turn); }
        const float share = f.s / f.T; aim(k, vel, g); if (!seen) return;
        f.s = share * f.T; f.off = V{}; f.turnOff = 0; float turnNew; const V q = place(k, turnNew); f.off = p - q; f.turnOff = turn - turnNew; }
    V place(const Card &k, float &turn) const { const Flight &f = k.f; const float s = std::min(f.s, f.T), u = s / f.T, u2 = u * u; V p = f.p0 + f.v0 * s; p.y += .5f * f.g * s * s; const int n = int(&k - card);
        p.x += (target(n).x - f.p0.x - f.v0.x * f.T) * (n > 2 ? u2 * u2 * u : u2 * u * (1.28f - .28f * u)); p.z = mix(f.p0.z, 0, smooth(u * 1.3f)) - 40 * sinD(180 * std::min(1.f, u * 1.15f));
        const float w = 1 - std::min(1.f, u * 1.12f); turn = 360 * (1 - w * w * (1.55f - .55f * w)) + f.turnOff; return p + f.off; }
    M air(const Card &k) const {                                     // as the camera sees it, its middle turning over once
        float turn; const V p = place(k, turn); const Flight &f = k.f; const float u = std::min(1.f, f.s / f.T), t = smooth(u * 1.1f), big = mix(f.size, 1, u); M b, flat;
        b.x = f.b.x * (1 - t) + flat.x * t; b.y = f.b.y * (1 - t) + flat.y * t; b = tidy(b); b.o = {0, 0, 0}; M r; r.o = p; turnX(r, turn); r = times(r, b); r.x = r.x * big; r.y = r.y * big; r.z = r.z * big; step(r, {0, CardHigh / 2, CardThick / 2}); return r; }
private:
    static Folder fresh() { return Folder{}; }
    Pose now() const { return {x.x + fly.x, y.x + outY + fly.y, yaw.x, tilt.x, roll.x + fly.roll}; }
    void hold() { was = now(); went = {}; }
};
}
}
#pragma GCC pop_options
