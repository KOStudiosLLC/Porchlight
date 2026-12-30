#pragma once

void homeAims();
// WHAT STANDS AND WHAT MOVES (inside quickSwapPage.cpp; the painting thread's). Every game is one card and is in one place: above, in its place below, or on its way. Who is
// to be where the rules say (settle); how it gets there is here. A is a swap: the chosen one flies up while the one from above takes the place it left. A key in the
// middle turns them round where they are.
enum Way : u8 { Up, Down, Row, Off, Retreat, Slotted };           // above; its place below; the picture on Home's card; away to the side; into the slot between the screens
struct Air {
    int k = -1; Way way = Up; s8 side = 1; bool rests = false, near_ = false, under = false, passed = false; s8 title = -1; u8 ink = 0; int16_t open = 0;      // near_: hardly any swing. under: it lay behind the card above when it set out, and stays behind. passed: the one that came up over it stands above by now, and stays over it there
    Fx p[7], v[7], soft[7], to[7];                      // the middle of its picture (of both screens as one, the lower one from row 192), its size, the white around it, the white below it, how much of the picture that has slid over
} air[3];
int above = -1;                                         // who stands there; New: the one that waits to start
int topInk; volatile int titleOf[2] = {-1, -1}, titleHeld = -1; volatile unsigned titleSays[2]; Ring ring; int wallLevel = 16, wallWas = 16;      // titleHeld: this one still leaves with its card
struct Layer { Placed p; bool on = false; } upNow[4], upWas[4], lowNow[Most + 3], lowWas[Most + 3]; u8 upOrder[4], lowOrder[Most + 3]; int ups, lows; Frame frameNow, frameWas;
int noteInk[2], noteWas[2]; bool noteLight;                                // "No paused games", "No other paused games", of 32: both below, on the calm ground, and never both at once
volatile bool wordsOff[Most];                           // nothing of this one's words is on the screen: they may be written anew
volatile int kindIs = 1;                                // how much room the words have: one card, two, more
bool alone;                                             // one card above, all of it, and nothing else that moves there; and no second one on its way below (its rows would have to wait for these)
int slotFrom(bool below); extern int slotWas[2];
int homeWas;                                            // where Home's page stands in this refresh
bool wholeUp; int wholeLow;                             // all of the screen above is due; so many rows of the one below
bool posed, rests; int restT;                           // the cards below stand; everything does, and since so many refreshes
Hand hand;
constexpr int NoteY = 78;
constexpr Fx RowCard[] = {128, 88, PausedPrint::Width, PausedPrint::Height, PausedPrint::Rim, PausedPrint::Foot, 0};   // the picture on Home's card, which is the photo's as well

Air *airOf(int k) { for (Air &a : air) if (a.k == k) return &a; return nullptr; }
bool stays(int k) { return all->rules.s.has(k) && k != frees; }
bool flying() { return air[0].k >= 0 || air[1].k >= 0 || air[2].k >= 0; }
QS_STAYS int wantsTop(const State &s) { return homeward ? -1 : s.mode == Go ? s.sel : goesBack ? 0 : s.extra ? New : s.top; }
int seatOf(const State &s, int k) { const int w = wantsTop(s); return !s.extra && k == s.top && w >= 0 && w != s.top ? s.at(w) : s.at(k); }
int titleSlot(int k) { return titleOf[0] == k ? 0 : titleOf[1] == k ? 1 : -1; }
QS_STAYS int largeOf(int id) { for (int i = 0; i < 3; ++i) if (all->large[i].id == id && all->large[i].ready) return i; return -1; }

// Its dots for this size: the sharp print for above, the held game's own photo, or the small one.
void dotsOf(int k, Placed &c) {
    c.from = nullptr; if (const int i = largeOf(k); i >= 0 && (c.w > SmallW || k == New)) { c.from = all->large[i].dots; c.fw = LargeW; c.fh = k == New ? NewH : LargeH; return; }
    if (k == New) return;
    const Game &g = all->games[k]; if (!g.has) return;
#if !QUICK_SWAP_MENU
    if (!k && c.w > SmallW && !g.none && !nobody() && hgHwPhotoVisit()) { c.from = g.lower ? reinterpret_cast<const u16 *>(hgLowerRows) : hgKeepRows; c.fw = 256; c.fh = 192; return; }
#endif
    c.from = g.small; c.fw = SmallW; c.fh = SmallH;
}
void topPose(int k, Fx *o) { const int h = k == New ? NewH : LargeH; const Fx at[] = {LargeX + LargeW / 2, LargeY + h / 2, LargeW, h, Rim, k == New ? NewFoot : Foot, 0}; std::copy(at, at + 7, o); }
Glide seat(const State &s, int k) { Glide g; g.aim(spot(std::max(1, s.lows), std::max(0, seatOf(s, k)))); return g; }
// Exchange places through the hinge. The arriving card starts in the
// empty space the row's print will occupy, or below the screen edge.
void hinge(Fx *p, int row) {
    if (row >= 0 && all->rules.s.at(row) >= 0) {
        const Glide g = seat(all->rules.s, row);
        std::copy(g.to, g.to + 4, p);
        p[1] += 192; p[4] = 3; p[5] = g.to[4]; p[6] = 0;
    } else {
        std::copy(RowCard, RowCard + 7, p);
        p[1] = 254;
    }
}
int rowOf;
void aimAir(Air &a, Way way) {
    static constexpr Fx Hole[] = {128, 196, 20, 15, 1, 3, 0}; const State &s = all->rules.s;
    a.way = way; a.rests = false;
    if (way == Up) topPose(a.k, a.to); else if (way == Row) std::copy(RowCard, RowCard + 7, a.to); else if (way == Slotted) std::copy(Hole, Hole + 7, a.to);
    else if (way == Retreat) hinge(a.to, rowOf);
    else if (way == Off) { std::copy(a.p, a.p + 7, a.to); a.to[0] = 128 + a.side * Away; }
    else { const Glide g = seat(s, a.k); std::copy(g.to, g.to + 4, a.to); a.to[1] += 192; a.to[4] = 3; a.to[5] = g.to[4]; a.to[6] = 0; }
    for (int i = 0; i < 7; ++i) a.soft[i] = abs(a.to[i] - a.p[i]) * Fx(.05) + Fx(.1);
}
Placed placedAir(const Air &a, bool below) {
    Placed c; const Fx most = a.near_ ? 8 : 34, fast = abs(a.v[1]) * Fx(a.near_ ? .2 : .9), out = fast < most ? fast : most, x = a.way == Off || (a.way == Row && a.near_) ? a.p[0] : a.p[0] + (a.side > 0 ? out : -out); const int cut = a.p[6].round();
    c.w = int16_t(std::max(4, a.p[2].round())); c.tall = int16_t(std::max(3, a.p[3].round())); c.x = int16_t((x - Fx(c.w) * Fx(.5)).round()); c.y = int16_t((a.p[1] - Fx(c.tall) * Fx(.5)).round() - (below ? 192 : 0));
    c.h = int16_t(std::max(1, c.tall - cut)); c.rim = int16_t(a.p[4].round()); c.foot = int16_t(std::max<int>(c.rim, a.p[5].round() + cut)); c.cast = c.rim > 0; c.ink = a.ink; c.open = a.open; c.flies = a.rests ? 0 : abs(a.v[0]) + abs(a.v[1]) > Fx(6) ? 2 : 1;
    if (a.title >= 0 && a.ink) { c.title = &all->title[a.title]; c.says = titleSays[a.title]; }
    else if (a.ink && a.k < Most) { c.words = all->games[a.k].words; c.says = all->games[a.k].said * 4 + all->games[a.k].kind; } dotsOf(a.k, c); return c;
}
Placed placedLow(int k) { Placed p = all->card[k].placed(); const Game &g = all->games[k]; dotsOf(k, p); if (p.ink) { p.words = g.words; p.says = g.said * 4 + g.kind; } return p; }
Placed placedTop() {
    Placed c; c.x = LargeX; c.y = LargeY; c.w = LargeW; c.h = c.tall = int16_t(above == New ? NewH : LargeH); c.rim = Rim; c.foot = int16_t(above == New ? NewFoot : Foot); c.ink = u8(topInk);
    if (const int i = titleSlot(above); i >= 0) { c.title = &all->title[i]; c.says = titleSays[i]; } dotsOf(above, c); return c;
}
Air *freeAir() {                                        // more than three are never on their way: the one that is nearest is put there
    Air *is = &air[0]; for (Air &a : air) if (a.k < 0) return &a; else if (abs(a.to[1] - a.p[1]) < abs(is->to[1] - is->p[1])) is = &a;
    std::copy(is->to, is->to + 7, is->p); is->rests = true; return nullptr;
}
bool leavesTop(Way way, int side) { Air *const a = freeAir(); if (!a) return false; *a = Air(); a->k = above; a->near_ = way == Row; a->side = s8(side); a->title = s8(titleSlot(above)); a->ink = u8(a->title >= 0 ? topInk : 0); titleHeld = a->title; topPose(above, a->p); aimAir(*a, way); above = -1; topInk = 0; return true; }
bool leavesPage(int k, Way way) {
    Air *const a = freeAir(); if (!a) return false; Card &c = all->card[k]; const Placed p = c.placed(); *a = Air(); a->k = k; a->ink = c.ink; a->open = p.open;
    a->p[0] = Fx(2 * p.x + p.w) * Fx(.5); a->p[1] = Fx(2 * p.y + p.tall) * Fx(.5) + Fx(192); a->p[2] = p.w; a->p[3] = p.tall; a->p[4] = p.rim; a->p[6] = p.tall - p.h; a->p[5] = Fx(p.foot) - a->p[6];
    a->side = a->p[0] < Fx(126) ? -1 : 1; c.on = false; aimAir(*a, way); return true;
}
bool comesFrom(int k, const Fx *from, Way way) { Air *const a = freeAir(); if (!a) return false; *a = Air(); a->k = k; a->near_ = true; std::copy(from, from + 7, a->p); aimAir(*a, way); return true; }
void lands(Air &a) {
    if (a.way == Up) { above = a.k; topInk = 0; for (Air &o : air) if (o.k >= 0 && (o.way == Down || o.way == Retreat)) o.passed = true; }      // (for one picture the other card came before this one)
    else if (a.way == Down) { Card &c = all->card[a.k]; c = Card(); c.on = true; c.at = seat(all->rules.s, a.k);
        if (seatOf(all->rules.s, a.k) < 0) { std::copy(a.to, a.to + 4, c.at.to); c.at.to[1] -= Fx(192); c.at.to[4] = a.to[5]; }      // closed on its way: it lies where it came down until it is pulled in, not where the fewer others will
        c.at.set(); }
    a.k = -1;
}
// Everybody to where the rules have them.
void settle() {
    static constexpr Fx Hole[] = {128, 192, 24, 18, 1, 4, 0}; const State &s = all->rules.s; const int w = wantsTop(s); if (homeward) return;
    if (above >= 0 && above != w && !leavesTop(above != New && seatOf(s, above) >= 0 ? Down : above == New || stays(above) ? Off : Slotted, 1)) return;
    for (Air &a : air) if (a.k >= 0 && a.way != Slotted) {
        const Way to = a.k == w ? Up : a.k != New && a.k != frees && seatOf(s, a.k) >= 0 ? Down : a.k == New || stays(a.k) ? Off : Slotted;
        if (to != a.way) aimAir(a, to); else if (to == Down) { const Glide g = seat(s, a.k); if (g.to[0].v != a.to[0].v || (g.to[1] + Fx(192)).v != a.to[1].v) aimAir(a, to); }
    }
    for (int k = 0; k < s.n; ++k) if (all->card[k].on && k != w && !stays(k) && !leavesPage(k, Slotted)) return;      // (closed while it was still moving: a short way instead of the pull)
    if (w >= 0 && above != w && !airOf(w)) {
        if (w != New && all->card[w].on) { const bool alone = above < 0 && !airOf(s.top); if (!leavesPage(w, Up)) return; Air *const a = airOf(w); a->near_ = alone; for (Air &o : air) if (o.k >= 0 && &o != a && o.way == Down) o.side = s8(-a->side); }
        else if (w == New) { Fx from[7]; topPose(New, from); from[0] = 128 - Away; if (!comesFrom(New, from, Up)) return; }
        else if (!comesFrom(w, Hole, Up)) return;
    }
    for (int i = 0; i < s.lows; ++i) if (const int k = s.low[i]; k != w && k != frees && !all->card[k].on && !airOf(k) && above != k && !comesFrom(k, Hole, Down)) return;
}
// A refresh on. wait: the page below is on its way itself.
void sceneMoves(bool wait) {
    const State &s = all->rules.s; const bool holds_ = waiting || (pullF >= 0 && pullF < NavEnding::P::Shuts), asks_ = (s.mode == Open || s.mode == Stand || goesBack) && !homeward && !rowDue && !holds_ && !wait; bool rest = true;
    const bool framed = !asks_ && ring.ink && !flying();      // first the frame goes, then its card (it stood in the empty place for some refreshes)
    if (framed) ; else if (homeward) homeAims(); else if (!holds_) { kindIs = s.extra ? 3 : std::max(1, std::min(3, s.lows)); settle(); }      // (nothing sets out while a picture is on its way into the slot)
    for (Air &a : air) {
        if (a.k < 0) continue;
        if (a.ink) { a.ink = u8(std::max(0, a.ink - 5)); if (!a.ink && a.title >= 0) a.title = -1, titleHeld = -1; }
        if (wait && (a.way == Down || (a.way == Up && (!a.near_ || (oldUp && wallLevel < 16))))) { rest = false; continue; }      // (a box of Home's leaves first: while it is mixed away the pictures come three refreshes apart, and the card behind it was up in two of them)
        if (!a.rests) {
            bool there = true; if (a.way == Slotted) for (Fx &f : a.soft) f += f * Fx(.1);
            for (int i = 0; i < 7; ++i) {
                const Fx d = a.to[i] - a.p[i]; if (abs(d) <= Fx(.7) && abs(a.v[i]) <= Fx(2.5)) { a.p[i] = a.to[i]; a.v[i] = 0; continue; }
                Fx f = d * Fx(.28); const Fx much = a.soft[i] + abs(a.v[i]) * Fx(.25); if (f > a.v[i] + much) f = a.v[i] + much; if (f < a.v[i] - much) f = a.v[i] - much;
                if (abs(f) < Fx(.35)) f = d > Fx(0) ? Fx(.35) : Fx(-.35);
                a.v[i] = f; a.p[i] += f; there = false;
            }
            a.rests = there; rest = false;
        }
        if (a.rests && a.way != Row && a.way != Retreat) lands(a);
    }
    posed = true;
    if (wait) rest = false;                             // the page is on its way or goes over into what stood there: its cards rest until it stands, or their rows and the fade together took two refreshes for one picture of the card above
    else if (!lifted) for (int k = 0; k < s.n; ++k) {
        Card &c = all->card[k]; if (!c.on) { wordsOff[k] = !airOf(k) || !airOf(k)->ink; continue; }
        if (pullF >= 0 && holds_ && k == pullOf) continue;              // it goes as it stood
        const Game &g = all->games[k]; const bool said_ = g.said == opening && g.kind == kindIs;
        if (!holds_ && seatOf(s, k) >= 0) { const Glide g = seat(s, k); for (int i = 0; i < Glide::N; ++i) if (g.to[i].v != c.at.to[i].v) c.at.to[i] = g.to[i], c.at.rests = false; }
        if (!c.at.rests) c.at.step();
        if (said_ && !c.ink) c.more = g.words->more();
        c.goal = k == s.sel && asks_ ? 1 : 0; c.opens(); c.ink = u8(said_ ? std::min(16, c.ink + 4) : std::max(0, c.ink - 5)); wordsOff[k] = !c.ink && !said_;
        posed &= c.rests(); rest &= c.ink == 16;
    }
    rest &= posed;
    if (above >= 0) { topInk = titleSlot(above) >= 0 ? std::min(16, topInk + 4) : 0; rest &= topInk == 16; }
    // the frame: on the card the keys are about, wherever that stands
    const bool on = above == s.sel && s.open(), shows = asks_ && (on || (s.has(s.sel) && all->card[s.sel].on)); ++ring.beat;
    if (shows) {
        Fx to[4]; if (on) Ring::around(placedTop(), 0, to); else Ring::around(all->card[s.sel].placed(), 192, to);
        ring.on(on ? Most : s.sel, to); if (!ring.ink) ring.set(to); ring.step(to); ring.ink = std::min(32, ring.ink + 8); rest &= ring.rests && ring.ink == 32;
    } else ring.ink = std::max(0, ring.ink - 16), ring.whose = -1;
    // what is said where nothing lies any more
    const bool still = !flying() && !homeward && !s.extra && pullF < 0 && (above < 0) == (s.top < 0), none[2] = {still && !s.open(), still && !s.lows && s.top >= 0};
    for (int i = 0; i < 2; ++i) noteInk[i] = none[i] && noted && !noteInk[1 - i] ? std::min(28, noteInk[i] + 2) : std::max(0, noteInk[i] - 5);
    rests = rest && !flying(); restT = rests ? restT + 1 : 0;
}
// What each screen has in this refresh, and which stretches of its rows that changes.
void sceneTakes() {
    ups = lows = 0; for (Layer &l : upNow) l.on = false; for (Layer &l : lowNow) l.on = false;
    const State &s = all->rules.s; const auto up_ = [](int i, const Placed &p) { upNow[i] = {p, true}; upOrder[ups++] = u8(i); }; const auto low_ = [](int i, const Placed &p) { lowNow[i] = {p, true}; lowOrder[lows++] = u8(i); };
    const auto airs = [&](int i, bool high, bool deep) { const Air &a = air[i]; const Placed p = placedAir(a, false); if (high && p.top() < 192 && p.right() > 0 && p.left() - 11 < 256) up_(1 + i, p); if (deep && p.bottom() + 10 > 192 && p.right() > 0 && p.left() - 11 < 256) low_(Most + i, placedAir(a, true)); };
    for (int i = 0; i < 3; ++i) if (air[i].k >= 0 && (air[i].under || air[i].passed)) airs(i, true, air[i].under);
    if (above >= 0) { Placed p = placedTop(); p.y += finalDip; up_(0, p); }
    for (const bool last : {false, true}) for (int k = 0; k < s.n; ++k) if (all->card[k].on && (k == s.sel) == last) { Placed p = placedLow(k); p.y -= finalDip; low_(k, p); }
    for (const bool over : {false, true}) for (int i = 0; i < 3; ++i) if (const Air &a = air[i]; a.k >= 0 && !a.under && (a.way == Up || a.way == Row) == over) airs(i, !a.passed, true);
    frameNow = ring.frame(); if (!frameNow.ink) frameNow = Frame();
    Spans &u = all->upper, &d = all->lower; u.clear(); d.clear();
    const bool hides = upWas[0].on && upNow[0].on && upWas[0].p.stands(upNow[0].p) && upWas[0].p.h == upNow[0].p.h;      // what goes on behind the card above costs nothing
    for (int i = 0; i < 4; ++i) if (hides && i && air[i - 1].under) { for (const Layer *l : {&upWas[i], &upNow[i]}) if (l->on) u.behind(l->p, upNow[0].p); }
    else u.changed(upWas[i].on ? &upWas[i].p : nullptr, upNow[i].on ? &upNow[i].p : nullptr);
    for (int i = 0; i < Most + 3; ++i) d.changed(lowWas[i].on ? &lowWas[i].p : nullptr, lowNow[i].on ? &lowNow[i].p : nullptr);
    if (!(frameNow == frameWas)) for (const Frame *f : {&frameWas, &frameNow}) { u.rim(*f); d.rim(*f, 192); }
    for (int i = 0; i < 2; ++i) if (noteInk[i] != noteWas[i]) d.box(128 - NoteW / 2, NoteY, 128 + NoteW / 2, NoteY + 12);
    if (barDue) { barDue = false; d.all(Bar, 192); }
    const bool whole = wholeUp; if (wallWas != wallLevel) { wallWas = wallLevel; if (oldUp) u.box(differs.x0, differs.y0, differs.x1, differs.y1); else u.all(0); }      // (from Home the clock's line stands already)
    else if (wholeUp) u.all(20); if (wholeLow) d.all(0, std::min(192, wholeLow)); wholeUp = false; wholeLow = 0;
    // One card above and nothing else: its rows go straight onto the screen (refresh), and the picture on it that only gets its white frame stays as it lies
    int one = -1, was = 0; for (int i = 0; i < 4; ++i) { if (upNow[i].on) one = i; was += upWas[i].on; }
    const auto parts = [](const Frame &f) { return f.ink && f.t < 192 && f.b > 192; };
    alone = ups == 1 && was == 1 && (air[0].k >= 0) + (air[1].k >= 0) + (air[2].k >= 0) < 2 && upWas[one].on && !lifted && pullF < 0 && slotFrom(false) == 192 && slotWas[0] == 192 && std::max(upNow[one].p.bottom(), upWas[one].p.bottom()) + 10 <= 192 && !parts(frameNow) && !parts(frameWas);
    if (const Placed &a = upWas[std::max(one, 0)].p, &b = upNow[std::max(one, 0)].p; alone && !whole && !frameNow.ink && !frameWas.ink && a.from && a.from == b.from && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && a.tall == b.tall && a.flies == b.flies) u.spare(b);
    if (homeward == 2 && !crossBack) d.above(homeWas);      // Home's page lies over the rest already, and goes nowhere but up
    for (Plan &t : all->plan) t.till = 0;
    std::copy(upNow, upNow + 4, upWas); std::copy(lowNow, lowNow + Most + 3, lowWas); frameWas = frameNow; noteWas[0] = noteInk[0]; noteWas[1] = noteInk[1];
}

// ---- row by row
const u16 *oldRow(int y, int a, int e) {
#if !QUICK_SWAP_MENU
    static u16 row[256]; if (oldUp == all->shown) { topHeldRow(row, y, a, e); return row; }      // Home's own picture lies in the held copy, too: `shown` is free for the dots of a card that is pulled in
#endif
    return oldUp ? oldUp + y * 256 : nullptr;
}
QS_ARM void groundUp(int y, int a, int e) {             // the wallpaper; as the choice opens it comes up out of what stood here
    u16 *const line = FolderToss::nearLine(); const u16 *const f = wallRow(y); if (wallLevel >= 16 || (oldUp && y < 20)) { armCopyMem32(line + a, f + a, (e - a) * 2); return; }
    // Two dots in one word (as d2CrossDots does it); a and e are even. Dot by dot the white frame of the card above grew at every second or third refresh only.
    u32 A = 0xFC1F83E0u, B = 0xFC1F07E0u, C = 0xFDFFBFEFu, D = 0xFDFF7FEFu;               // turned over here, as the image check takes the masks for addresses
#ifdef ARM9
    asm("mvn %0, %0\n mvn %1, %1\n mvn %2, %2\n mvn %3, %3" : "+r"(A), "+r"(B), "+r"(C), "+r"(D));
#else
    A = ~A; B = ~B; C = ~C; D = ~D;
#endif
    typedef u32 __attribute__((may_alias)) Two;
    const u16 *const old = oldRow(y, a, e); const Two *n = reinterpret_cast<const Two *>(f + a), *o = old ? reinterpret_cast<const Two *>(old + a) : nullptr; Two *d = reinterpret_cast<Two *>(line + a), *const z = reinterpret_cast<Two *>(line + e);
    const u32 k = u32(wallLevel) * 2, plain = d2StrokePlain | u32(d2StrokePlain) << 16;
    for (u32 is = plain; d < z; ++n) { if (o) is = *o++; const u32 oa = is & A, ob = is >> 5 & B; *d++ = (((oa << 5) + ((*n & A) - oa) * k + C) >> 5 & A) | (((ob << 5) + ((*n >> 5 & B) - ob) * k + D) >> 5 & B) << 5 | 0x80008000u; }
}
static_assert(Plan::Lying >= Most + 3);
const Plan &planned(int y, int a, int e, bool up) {      // a row has two stretches at most (Spans), and so there are two for each screen
    static int turn[2]; for (const Plan &t : all->plan) if (t.holds(y, a, e, up)) return t;
    const Placed *on[Plan::Lying]; const Layer *const now = up ? upNow : lowNow; const u8 *const order = up ? upOrder : lowOrder; const int many = up ? ups : lows; for (int i = 0; i < many; ++i) on[i] = &now[order[i]].p;
    Plan &t = all->plan[up * 2 + (turn[up] ^= 1)]; t.make(on, many, y, a, e, up); return t;
}
QS_ARM void upRow(int y, int a, int e) {
    u16 *const line = FolderToss::nearLine(); const Plan &t = planned(y, a, e, true);
    for (const Plan::Piece *p = t.p, *const z = p + t.n; p < z; ++p) if (p->c) hand.card(line, y, p->a, p->e, *p->c); else groundUp(y, p->a, p->e);
    if (frameNow.ink) Hand::frame(line, y, a, e, frameNow);
}
QS_ARM void lowRow(int y, int a, int e) {
    u16 *const line = FolderToss::nearLine(); const Plan &t = planned(y, a, e, false); const Plan::Piece *p = t.p, *const z = p + t.n;
    for (; p < z && !p->c; ++p) armCopyMem32(line + p->a, all->ground + y * 256 + p->a, (p->e - p->a) * 2);
    if (y >= NoteY && y < NoteY + 12) for (int i = 0; i < 2; ++i) if (noteInk[i]) Hand::note(line, all->note[i] + (y - NoteY) * NoteW, NoteW, 128 - NoteW / 2, noteInk[i], noteLight);
    for (; p < z; ++p) hand.card(line, y, p->a, p->e, *p->c);
    if (frameNow.ink) { Frame f = frameNow; f.t -= 192; f.b -= 192; Hand::frame(line, y, a, e, f); }
}
// The slot between the screens lies at the lower edge of the one above or, the same drawing upside down, at the upper edge of the one below. From this row of its own screen on:
int slotFrom(bool below) { return (pullF >= 0 || mouth) && pullLow == below ? std::max(20, all->slot.first - all->slot.shineUp) : 192; }
int slotWas[2] = {192, 192};
QS_ARM void slotOver(int row) { u16 *const line = FolderToss::nearLine(); if (row < slotFrom(pullLow)) return; all->slot.shine(line, row); all->slot.lay<NavPull::Slot::Both>(line, row); }
// THE UPPER SCREEN'S ROWS go out from the next blank on, as the lower one's do, and are made as they go: each dot once, and next to the processor, they are well ahead of the beam. (While a
// card goes through the hinge they go out with the lower ones: bothOut.)
int upFrom = 192;                                       // the slot's rows begin here
u32 slowAt; bool slow;                                  // the beam overtook them: for a second a card alone does not go out in the very refresh it was made in
struct Pieces { int a[2], e[2]; };                      // of a row: dots a .. e of it; none: a is not below e
Pieces upPieces(int y) {
    const u8 *const s = all->upper.at[y]; if (y < upFrom) return {{s[0] * 8, s[2] * 8}, {s[1] * 8, s[3] * 8}};
    int a = 40, e = 216; for (int k = 0; k < 4; k += 2) if (s[k] < s[k + 1]) a = std::min(a, s[k] * 8), e = std::max(e, s[k + 1] * 8);
    return {{a, 0}, {e, 0}};
}
QS_ARM void upLine(int y, int a, int e) { upRow(y, a, e); if (y < upFrom) return; if (lifted) hand.card(FolderToss::nearLine(), y, a, e, pullPlaced); slotOver(y); }
void upSlots() { const int slots = slotFrom(false); upFrom = std::min(slots, slotWas[0]); slotWas[0] = slots; }
int upFirst() { return std::min(all->upper.y0, upFrom); }
int upLast() { return upFrom < 192 ? 192 : all->upper.y1; }
QS_ARM void upGoes(int y) { const Pieces p = upPieces(y); const MemoryFirst first; for (int k = 0; k < 2; ++k) if (const int a = p.a[k], e = p.e[k]; a < e) { upLine(y, a, e); put(y, a, e, FolderToss::nearLine() + a); } }
void upperOut() {
    upSlots();
    race(upFirst(), upLast(), upGoes);
    if (overtaken) slow = true, slowAt = lastVb;
}
// WHILE CARDS ARE ON THEIR WAY the lower rows go straight onto the screen, as the upper ones do: into the page's own picture and out of it again they took a quarter of the time, and cards that
// trade places came every second refresh only. The page's own is brought up to date with the first picture in which none flies: whoever goes on from here needs it then (the closing, Home's page).
struct { int x0 = 256, y0 = 192, x1 = 0, y1 = 0; } owes; bool straight;
QS_ARM void lowerMake(bool may) {                       // into the page's own picture
    Spans &d = all->lower;
    straight = may && flying() && pullF < 0 && !mouth && !pullBusy && !lifted && slotFrom(true) == 192 && slotWas[1] == 192
        && (homeward == 2 || (homeWas == 192 && shot.homeDy == 192 && d2LeafAt(0, 0) && d2LeafAt(0, 64) && d2LeafAt(0, 128)));      // (else its rows go out of the page's own picture in the next blank)
    int rows = d.y1 - d.y0; if (upDue) rows += all->upper.y1 - all->upper.y0;      // (bothOut)
    if (straight && int(beamLine() - sweep) + (rows * pace >> 8) > 263 + (upDue ? Top + 150 : 50)) straight = false, pace -= pace / 8;      // it would be over too late for the upper ones: half of a card stood a refresh ahead of the other. (One slow time does not count for ever.)
    if (straight) {
        for (int y = d.y0; y < d.y1; ++y) for (int k = 0; k < 4; k += 2) if (d.at[y][k] < d.at[y][k + 1]) owes.x0 = std::min(owes.x0, d.at[y][k] * 8), owes.x1 = std::max(owes.x1, d.at[y][k + 1] * 8);
        owes.y0 = std::min(owes.y0, d.y0); owes.y1 = std::max(owes.y1, d.y1); return;
    }
    if (owes.y0 < owes.y1) { d.box(owes.x0, owes.y0, owes.x1, owes.y1); owes = {}; }
    const Near near;
    for (int y = d.y0; y < d.y1; ++y) for (int k = 0; k < 4; k += 2) if (const int a = d.at[y][k] * 8, e = d.at[y][k + 1] * 8; a < e) { const MemoryFirst first; lowRow(y, a, e); armCopyMem32(all->page + y * 256 + a, FolderToss::nearLine() + a, (e - a) * 2); }
}
QS_ARM void lowPut(int y, int a, int e, const u16 *from) { for (int n; a < e; a += n, from += n) { n = std::min(64 - (a & 63), e - a); if (u16 *const d = d2LeafAt(a, y)) armCopyMem32(d, from, n * 2); } }
QS_ARM void lowGoes(int y) { const u8 *const s = all->lower.at[y]; const MemoryFirst first; for (int k = 0; k < 4; k += 2) if (const int a = s[k] * 8, e = s[k + 1] * 8; a < e) { lowRow(y, a, e); lowPut(y, a, e, FolderToss::nearLine() + a); } }
// BOTH SCREENS' ROWS TOGETHER while a card goes through the hinge: each behind the beam and seen from the next blank on, so that every row has a whole refresh, and both halves are seen at once.
// With the upper ones in that blank, ahead of the beam, the first pictures of a trade, which take more than a refresh, left them no time: one refresh was lost, and for it the halves did not meet.
void bothOut() {
    upSlots(); int low = all->lower.y0, up = upFirst(), busy = 0, rows = 0; const int lowEnd = all->lower.y1, upEnd = upLast();
    while (low < lowEnd || up < upEnd) {
        const int y = low < lowEnd && (up >= upEnd || low <= up) ? low : up; sleepTo(std::min(191, y + 24)); while (int(beamLine() - sweep) <= Top + y) {}
        const Near near; const u32 begun = beamLine();
        for (;;) {                                      // some rows of the one that is behind
            const bool below = low < lowEnd && (up >= upEnd || low <= up); int &at = below ? low : up; const int end = std::min(std::min(at + 8, below ? lowEnd : upEnd), int(beamLine() - sweep) - Top);
            if (at >= end) break; rows += end - at;
            for (; at < end; ++at) if (below) lowGoes(at); else upGoes(at);
        }
        busy += int(beamLine() - begun);
    }
    if (rows) pace = busy * 256 / rows;
}
void lowerOut() {                                       // and from there onto the screen
    const Spans &d = all->lower;
    if (straight) return follow(d.y0, d.y1, lowGoes);
    const int slots = 192 - slotFrom(true), upto = std::max(slots, 192 - slotWas[1]); slotWas[1] = 192 - slots;
    out(upto ? 0 : d.y0, std::max(d.y1, upto), flying() || (frameNow.ink && frameNow.t < 192 && frameNow.b > 192), [upto](int y) {
        const u8 *const s = all->lower.at[y]; const u16 *const row = all->page + y * 256;
        if (y >= upto) { for (int k = 0; k < 4; k += 2) if (const int a = s[k] * 8, e = s[k + 1] * 8; a < e) { const MemoryFirst first; lowPut(y, a, e, row + a); } return; }
        int a = 40, e = 216; for (int k = 0; k < 4; k += 2) if (s[k] < s[k + 1]) a = std::min(a, s[k] * 8), e = std::max(e, s[k + 1] * 8);
        const MemoryFirst first; u16 *const line = FolderToss::nearLine(); armCopyMem32(line + a, row + a, (e - a) * 2); if (lifted) hand.card(line, y, a, e, pullPlaced); slotOver(191 - y); lowPut(y, a, e, line + a);
    });
}
