#pragma once
// Draw directly into the row's existing 192 x 152 arena, so a close takes
// precisely the print which was on the screen, including its caption.
#include "pausedPrint.h"
#include "graphics/fontHandler.h"
#include "graphics/topSprites.h"
#include "nearLine.h"
#include <ctime>
#if QUICK_SWAP
extern uint32_t navPrintStamp(const u16 *small);
#else
static uint32_t navPrintStamp(const u16 *) { return 0; }      // no other game waits
#endif
namespace {
PausedPrint::Slide printSlide;
bool verticalStep;
constexpr int CaptionTop = 97, CaptionRows = 18;         // of the white below the picture, from the picture's first row
struct PrintCaption {
    uint32_t id = 0;
    time_t minute = 0;
    u32 ink[CaptionRows][PausedPrint::Width / 16];       // two bits a dot, as wide as the picture: a card on its way is drawn anew at every refresh, its letters are not
    void prepare(uint32_t key) {
        const time_t now = time(nullptr);
        if (id == key && minute == now / 60) return;
        id = key; minute = now / 60; memset(ink, 0, sizeof ink);
        char text[32];
        if (key == HeldId) strcpy(text, "Current game");
        else { const u32 stamp = navPrintStamp(reinterpret_cast<const u16 *>(key)); homePausedSince(stamp ? time_t(stamp) + 946684800 : 0, text, sizeof text, false); }
        int pen = (PausedPrint::Width - int(compactFont->calcWidth(FontGraphic::utf8to16(text)))) / 2;
        const int base = 105 - compactFont->capCentreRow() - CaptionTop;
        FontGraphic::Letter scratch; FontGraphic::Glyph g;
        for (const char *p = text; *p; ++p) if (compactFont->glyph(*p, scratch, g)) {
            for (int j = 0; j < g.h; ++j) if (unsigned(base + j) < CaptionRows) for (int i = 0; i < g.w; ++i) {
                const int x = pen + i + g.left; if (unsigned(x) < PausedPrint::Width) ink[base + j][x >> 4] |= u32(g.level(i, j)) << (x & 15) * 2;
            }
            pen += g.advance;
        }
    }
} captions[4];                                          // two on their way, the one they come from and the one that is to come: none is written twice
volatile bool printRides = false;                       // the cards go by themselves (below), and what they show stays as it is
const PrintCaption *printCaption(u32 key, bool writes) {
    if (!compactFont) return nullptr;
    for (PrintCaption &c : captions) if (c.id == key) { if (writes && !printRides) c.prepare(key); return &c; }
    if (!writes) return nullptr;
    PrintCaption *is = captions; int most = -1;          // the place of the one that is farthest from the screen
    for (PrintCaption &c : captions) {
        int far = c.id ? 9999 : 10000; for (const auto &card : printSlide.card) if (card.id && card.id == c.id && printSlide.active()) far = std::max(std::abs(printSlide.left(card)), std::abs(printSlide.top(card)));
        if (far > most) most = far, is = &c;
    }
    is->prepare(key); return is;
}
const u16 *printSource(u32 key) {
#ifdef HOME_GUEST_HW
    if (key == HeldId) return topHeldPhoto();
#endif
    return key == HeldId ? nullptr : reinterpret_cast<const u16 *>(key);
}
// The cards of this refresh, where they lie on the upper screen.
struct Print {
    const u16 *picture; const PrintCaption *said; bool held; int x, y, extent;         // extent: so much white around the picture, five times that below
    int left() const { return x - extent; }
    int right() const { return x + PausedPrint::Width + extent; }
    int up() const { return y - extent; }
    int down() const { return y + PausedPrint::Height + 5 * extent; }
} prints[PausedPrint::Slide::Cards];
int printCount;
void printAdd(u32 key, int dx, int dy, int extent) {
    const u16 *const picture = printSource(key); if (!picture || std::abs(dx) >= 212 || std::abs(dy) >= 180) return;      // (beside the screen)
    const PrintCaption *const said = extent == PausedPrint::Rim ? printCaption(key, !printRides) : nullptr;
    prints[printCount++] = {picture, said, key == HeldId, PausedPrint::X + dx, PausedPrint::Y + dy, extent};
}
// A row of the line below the picture.
GAME_CASE_ARM void printInk(const Print &p, int v, u16 *row, int i0, int i1) {
    static constexpr u16 inks[] = {0xffff, 0xded6, 0xb56d, 0x9cc5}; const u32 *const ink = p.said->ink[v - CaptionTop];
    for (int i = i0 - p.x; i < i1 - p.x; ++i) { const u32 w = ink[i >> 4]; if (!w) { i |= 15; continue; } if (const int n = w >> (i & 15) * 2 & 3) row[p.x + i] = inks[n]; }
}
// One row of the upper screen, columns [from, to).
GAME_CASE_ARM void printRow(const Print &p, int y, u16 *row, u8 *mask, int from, int to) {
    const int up = p.up(), down = p.down(); if (y < up || y >= down + 8) return;
    // Soft contact shadow. It never becomes part of the photograph.
    const int left = p.left(), right = p.right(), a = std::max(from, left - 7), b = std::min(to, right + 2); if (a >= b) return;
    const int most = std::min({7, y - up, down + 7 - y});
    auto shade = [&](int i, int e) { for (; i < e; ++i) { row[i] = 0x8000; mask[i] = std::min({most, i - left + 7, right + 1 - i}); } };
    if (y >= down) { shade(a, b); return; }
    const int l = std::max(from, left), r = std::min(to, right);
    shade(a, std::min(l, b)); shade(std::max(r, a), b); if (l >= r) return;
    memset(mask + l, 31, r - l); memset(row + l, 255, (r - l) * 2);
    const int v = y - p.y, i0 = std::max(from, p.x), i1 = std::min(to, p.x + PausedPrint::Width); if (v < 0 || i0 >= i1) return;
    if (v < PausedPrint::Height) {
        if (!p.held) memcpy(row + i0, p.picture + v * PausedPrint::Width + i0 - p.x, (i1 - i0) * 2);
#ifdef HOME_GUEST_HW
        else if (topHeldPhotoFine()) for (int i = i0; i < i1; ++i) row[i] = p.picture[v * 512 + 2 * (i - p.x)] | 0x8000;
        else for (int i = i0; i < i1; ++i) row[i] = NavObject::halfDot(p.picture, i - p.x, v) | 0x8000;
#endif
        return;
    }
    if (p.said && unsigned(v - CaptionTop) < CaptionRows) printInk(p, v, row, i0, i1);
}
// So far beside its place while it makes room for a box, or comes for one that has gone. It leaves against the selection's step and comes from where that went; wanted
// again before it was out, it goes back the way it was leaving, whatever step that took.
int asideX, asideY;
void printAside() {
    static u32 whose; static bool went; static int side = 1; static bool vertical;
    const bool goes = state.wantedKind != NavObject::Kind::Held;
    if (goes ? !went : whose != state.current().generation) { side = goes ? -state.held.dir : state.held.dir; vertical = verticalStep; }
    went = goes; whose = state.current().generation;
    const int away = side * (NavObject::Max - std::min(NavObject::Max, state.presence)) * PausedPrint::Across / NavObject::Max;
    asideX = vertical ? 0 : away; asideY = vertical ? away : 0;
}
void printPlaces(u32 id, int extent) {
    printCount = 0;
    if (!printSlide.active()) printAdd(id, asideX, asideY, extent);
    else for (const auto &c : printSlide.card) if (c.id) printAdd(c.id, printSlide.left(c) + asideX, printSlide.top(c) + asideY, c.id == id ? extent : PausedPrint::Rim);
}
// Where they are at this refresh.
void printStep(int elapsed) {
    const u32 id = state.current().id; const int extent = (state.held.frame + 8) / 16; printAside();
    if (printSlide.now != id) printSlide = {};
    printSlide.advance(elapsed);
    printPlaces(id, extent);
}
bool printMoves() { return printSlide.active() || asideX || asideY; }
constexpr int ArenaX = 32, StageY = 20;                 // of the arena on the screen, of the stage's first row
// At rest: into the arena, from which a close takes it.
NavObject::Rect printPaint(u16 *pixels, u8 *alpha) {
    constexpr int W = NavObject::Width, H = NavObject::Height;
    NavObject::Rect r; groundReset(); memset(alpha, 0, W * H);
    for (int n = 0; n < printCount; ++n) {
        const Print &p = prints[n];
        const int x0 = std::max(0, p.left() - 7 - ArenaX), x1 = std::min(W, p.right() + 2 - ArenaX), y0 = std::max(0, p.up() - StageY), y1 = std::min(H, p.down() + 8 - StageY);
        if (x0 >= x1 || y0 >= y1) continue;
        for (int y = y0; y < y1; ++y) printRow(p, y + StageY, pixels + W * y - ArenaX, alpha + W * y - ArenaX, ArenaX, ArenaX + W);
        r.add(x0, y0); r.add(x1 - 1, y1 - 1);
    }
    return r;
}
// On its way a card goes from edge to edge of the screen, and the arena is no wider than a box: there it is laid straight onto the stage, like the boxes beside it. Up and
// down it goes under the line of the clock and behind the lower edge, softly.
bool printWide, printAway;                              // the stage has dots of a card beside the arena; the arena does not hold the card
NavObject::Rect printOn;                                // where on the stage, in columns of the screen
constexpr int printSoft(int y) { return std::min((y + 1) * 4 / 3, (NavObject::Height - y) * 2); }      // (a card in its place reaches into neither)
GAME_CASE_ARM void printLine(int y, u16 *dots, u8 *alpha) {
    for (int n = 0; n < printCount; ++n) printRow(prints[n], y + StageY, dots, alpha, 0, 256);
    const int soft = printSoft(y);
    if (soft < 16) for (int i = 0; i < 256; ++i) alpha[i] = alpha[i] * soft >> 4;
}
// The same rows for the straight way onto the stage: only what a card covers now or covered at the last picture. (With the coverage, and all between two cards, a picture of the two on their way
// took longer than a refresh has, and they moved at every second one.)
Print printWas[PausedPrint::Slide::Cards]; int printWere; NavObject::Rect printArena;       // what is on the stage: the cards, or what the arena held
GAME_CASE_ARM void printDots(u16 *to, const u16 *from, int n) {      // `to` lies near the processor; from an odd dot on two words make one
    using StageRuns::Word;
    if (n > 0 && uintptr_t(to) & 2) *to++ = *from++, --n;
    Word *d = reinterpret_cast<Word *>(to), *const z = d + n / 2;
    if (!(uintptr_t(from) & 2)) StageRuns::copy(d, reinterpret_cast<const Word *>(from), n / 2);
    else if (n > 1) { const Word *s = reinterpret_cast<const Word *>(from - 1); u32 w = *s++ >> 16; while (d < z) { const u32 next = *s++; *d++ = w | next << 16; w = next >> 16; } }
    if (n & 1) to[n - 1] = from[n - 1];
}
struct PrintBodies { int l[PausedPrint::Slide::Cards], r[PausedPrint::Slide::Cards], n; };      // where in a row cards lie
// The backdrop from a to e, but where a card lies now. By whole words: a dot beside has it already, or a card comes over it afterwards.
GAME_CASE_ARM void printBare(u16 *to, const u16 *back, const PrintBodies &on, int a, int e) {
    a = std::max(a, 0); e = std::min(e, 256);
    while (a < e) {
        int l = e, r = e; for (int i = 0; i < on.n; ++i) if (on.r[i] > a && on.l[i] < l) l = std::max(a, on.l[i]), r = on.r[i];
        if (l > a) { const int from = a & ~1; StageRuns::copy(reinterpret_cast<StageRuns::Word *>(to + from), reinterpret_cast<const StageRuns::Word *>(back + from), (l - from + 1) / 2); }
        a = r;
    }
}
GAME_CASE_ARM inline u16 printShade(u32 c, u32 a) { constexpr u32 M = 0x03E07C1F; c = (c | c << 16) & M; c = (c * (32 - a)) >> 5 & M; return u16(0x8000 | c | c >> 16); }
GAME_CASE_ARM inline void printWhite(u16 *dots, int x, int e) { if (x < e && x & 1) dots[x++] = 0xFFFF; if (x < e) StageRuns::set(reinterpret_cast<StageRuns::Word *>(dots + x), 0xFFFFFFFFu, (e - x + 1) / 2); }
// The cards of one row, over a backdrop that lies there already. Where `to` is not `dots` itself, what they cover is put together in `dots` first.
GAME_CASE_ARM inline __attribute__((always_inline)) void printCards(int at, u16 *const to, u16 *const dots, const u16 *const back) {
    for (int n = 0; n < printCount; ++n) {
        const Print &p = prints[n]; const int up = p.up(), down = p.down(); if (at < up || at >= down + 8) continue;
        const int left = p.left(), right = p.right(), most = std::min({7, at - up, down + 7 - at});
        const int a = std::max(0, left - 7), b = std::min(256, right + 2), l = at < down ? std::max(0, left) : b, r = at < down ? std::min(256, right) : b;
        for (int x = a, e = std::min(l, b); x < e; ++x) to[x] = printShade(back[x], std::min({most, x - left + 7, right + 1 - x}));
        for (int x = std::max(r, a); x < b; ++x) to[x] = printShade(back[x], std::min({most, x - left + 7, right + 1 - x}));
        if (l >= r || at >= down) continue;
        const int v = at - p.y, i0 = std::max(0, p.x), i1 = std::min(256, p.x + PausedPrint::Width); const bool pictured = v >= 0 && v < PausedPrint::Height && i0 < i1;
        if (!pictured) printWhite(dots, l, r); else { printWhite(dots, l, i0); printWhite(dots, i1, r); }
        if (pictured) {
            if (!p.held) printDots(dots + i0, p.picture + v * PausedPrint::Width + i0 - p.x, i1 - i0);
#ifdef HOME_GUEST_HW
            else if (topHeldPhotoFine()) { const u16 *s = p.picture + v * 512 + 2 * (i0 - p.x); for (int i = i0; i < i1; ++i, s += 2) dots[i] = *s | 0x8000; }
            else for (int i = i0; i < i1; ++i) dots[i] = NavObject::halfDot(p.picture, i - p.x, v) | 0x8000;
#endif
        } else if (p.said && unsigned(v - CaptionTop) < CaptionRows) printInk(p, v, dots, i0, i1);
        if (to == dots) continue;
        int x = l; if (x & 1) to[x] = dots[x], ++x;
        StageRuns::copy(reinterpret_cast<StageRuns::Word *>(to + x), reinterpret_cast<const StageRuns::Word *>(dots + x), (r - x) / 2);
        if ((r - x) & 1) to[r - 1] = dots[r - 1];
    }
}
GAME_CASE_ARM inline __attribute__((always_inline)) PrintBodies printOver(int at) {
    PrintBodies on; on.n = 0;
    for (int n = 0; n < printCount; ++n) { const Print &p = prints[n]; if (at >= p.up() && at < p.down()) if (const int l = std::max(0, p.left()), r = std::min(256, p.right()); l < r) on.l[on.n] = l, on.r[on.n++] = r; }
    return on;
}
GAME_CASE_ARM void printStraight(ThemeTextures::StageRow &is) {
    const int y = is.y; u16 *const to = is.row, *const dots = is.dots; const u16 *const back = is.back;
    if (printSoft(y) < 16) return;
    is.laid = true;
    const int at = y + StageY; const PrintBodies on = printOver(at);
    if (printAway) { for (int n = 0; n < printWere; ++n) if (const Print &p = printWas[n]; at >= p.up() && at < p.down() + 8) printBare(to, back, on, p.left() - 7, p.right() + 2); }
    else if (y >= printArena.y0 && y < printArena.y1) printBare(to, back, on, printArena.x0 + ArenaX, printArena.x1 + ArenaX);
    printCards(at, to, dots, back);
}
bool printAcross(const NavObject::Rect &arena) {
    NavObject::Rect now; printArena = arena;
    for (int n = 0; n < printCount; ++n) {
        const Print &p = prints[n]; const int x0 = std::max(0, p.left() - 7), x1 = std::min(256, p.right() + 2), y0 = std::max(0, p.up() - StageY), y1 = std::min(int(NavObject::Height), p.down() + 8 - StageY);
        if (x0 < x1 && y0 < y1) { now.add(x0, y0); now.add(x1 - 1, y1 - 1); }
    }
    NavObject::Rect all = now; if (printAway) all.unite(printOn); else if (!arena.empty()) { all.add(arena.x0 + ArenaX, arena.y0); all.add(arena.x1 - 1 + ArenaX, arena.y1 - 1); }
    if (!all.empty() && !tex().drawStageLines(all.x0, all.y0, all.x1, all.y1, printLine, reinterpret_cast<ThemeTextures::StageStraight *>(printStraight))) return false;
    std::copy(prints, prints + printCount, printWas); printWere = printCount;
    printOn = now; printAway = true; printWide = printMoves();
    return true;
}
// THE SLIDE GOES BY ITSELF. A round of the menu takes longer than a refresh, and the cards moved at every second one. A thread of its own wakes with the blank, puts them where they are now and draws
// them ahead of the line the screen is at: each row is made next to the processor and goes from there to the screen and into the picture that is kept of it. It never waits in the middle, so the
// menu, which goes on beside it, always finds everything here as if it had drawn them itself, and can take over at any time.
struct PrintSpans {                                     // the columns of a row that change
    int l[2 * PausedPrint::Slide::Cards], r[2 * PausedPrint::Slide::Cards], n = 0;
    GAME_CASE_ARM void add(int a, int e) {
        a = std::max(a, 0) & ~3; e = std::min((e + 3) & ~3, 256); if (a >= e) return;
        for (int i = 0; i < n; ++i) if (a <= r[i] && e >= l[i]) { a = std::min(a, l[i]); e = std::max(e, r[i]); --n; l[i] = l[n]; r[i] = r[n]; i = -1; }
        l[n] = a; r[n++] = e;
    }
};
volatile bool printLate = false;                         // the line has passed them already: this picture goes out whole with the next blank
GAME_CASE_ARM void printPut(int y, const u16 *dots, int l, int r) {
    if (printLate) return;
#ifdef HOME_GUEST_HW
    topRow(dots, y + StageY, l, r);
#else
    StageRuns::copy(reinterpret_cast<StageRuns::Word *>(BG_GFX_SUB + (y + StageY) * 256 + l), reinterpret_cast<const StageRuns::Word *>(dots), (r - l) / 2);
#endif
}
GAME_CASE_ARM void printNow(int y, u16 *row, const u16 *back, u16 *dots, u8 *cover) {
    const int at = y + StageY; PrintSpans s;
    if (printAway) { for (int n = 0; n < printWere; ++n) if (const Print &p = printWas[n]; at >= p.up() && at < p.down() + 8) s.add(p.left() - 7, p.right() + 2); }
    else if (y >= printArena.y0 && y < printArena.y1) s.add(printArena.x0 + ArenaX, printArena.x1 + ArenaX);
    for (int n = 0; n < printCount; ++n) if (const Print &p = prints[n]; at >= p.up() && at < p.down() + 8) s.add(p.left() - 7, p.right() + 2);
    if (!s.n) return;
    if (printSoft(y) < 16) {
        memset(cover, 0, 256); printLine(y, dots, cover);
        for (int i = 0; i < s.n; ++i) { StageCompose::composeRow(row, nullptr, back, nullptr, dots, cover, s.l[i], s.r[i], nullptr); printPut(y, row + s.l[i], s.l[i], s.r[i]); }
        return;
    }
    const PrintBodies on = printOver(at);
    for (int i = 0; i < s.n; ++i) printBare(dots, back, on, s.l[i], s.r[i]);
    printCards(at, dots, dots, back);
    for (int i = 0; i < s.n; ++i) {
        StageRuns::copy(reinterpret_cast<StageRuns::Word *>(row + s.l[i]), reinterpret_cast<const StageRuns::Word *>(dots + s.l[i]), (s.r[i] - s.l[i]) / 2);
        printPut(y, dots + s.l[i], s.l[i], s.r[i]);
    }
}
Thread printRider; alignas(8) u8 printRiderStack[3072]; volatile bool printRiderRuns = false; volatile u32 printRodeVb = 0;
bool printRideMay() {
    const bool goes = state.wantedKind != NavObject::Kind::Held;      // for a box or a folder, which waits until it has gone
    return state.current().kind == NavObject::Kind::Held && (state.presence > 0 || !goes) && state.held.frame == NavObject::HeldMotion::Whole
        && !state.leaving && !state.crouch && !state.hop && !state.charge && state.lastPaintValid && (printSlide.now == state.current().id || !printSlide.active())
#if NAV_FOLDER_POP
        && (goes || !NavFolderPop::wanted()) && !NavFolderPop::onStage()
#endif
        ;
}
// It makes room, or comes for one that has gone.
bool printAsideMoves() { return state.wantedKind != NavObject::Kind::Held ? state.presence > 0 : state.presence < NavObject::Max || state.presenceVel; }
int printRide(void *) {
    while (printRides) {
        threadWaitForVBlank();
        const int gone = int(vblankCount - printRodeVb); if (!printRides) break; if (gone <= 0) continue;
        u16 *rows; const u16 *back; if (!printRideMay() || !tex().stageRows(rows, back)) { printRides = false; break; }
        for (int i = std::min(gone, 3); i > 0; --i) if (printAsideMoves()) state.presenceStep(state.wantedKind == NavObject::Kind::Held ? NavObject::Max : 0);
        printAside(); printSlide.advance(std::min(gone, 3)); printRodeVb = vblankCount; printPlaces(state.current().id, PausedPrint::Rim);
        int y0 = NavObject::Height, y1 = 0;
        auto reach = [&](const Print &p) { y0 = std::min(y0, p.up() - StageY); y1 = std::max(y1, p.down() + 8 - StageY); };
        for (int n = 0; n < printCount; ++n) reach(prints[n]);
        if (printAway) for (int n = 0; n < printWere; ++n) reach(printWas[n]); else if (!printArena.empty()) y0 = std::min(y0, printArena.y0), y1 = std::max(y1, printArena.y1);
        y0 = std::max(y0, 0); y1 = std::min<int>(y1, NavObject::Height); const int line = REG_VCOUNT; printLate = line < 192 && line + 4 > y0 + StageY;
        alignas(4) u8 cover[256]; alignas(4) u16 kept[256]; u16 *const dots = FolderToss::nearLine(); memcpy(kept, dots, sizeof kept);      // the menu may be in the middle of a row there
        for (int y = y0; y < y1; ++y) printNow(y, rows + y * 256, back + y * 256, dots, cover);
        if (printLate && y0 < y1) ThemeTextures::queueBgSubCommitRect(y0 + StageY, y1 - y0, 0, 256, false);
        memcpy(dots, kept, sizeof kept);
        std::copy(prints, prints + printCount, printWas); printWere = printCount;
        printOn = NavObject::Rect{0, 0, 256, NavObject::Height}; printAway = true; printWide = printSlide.active() || printAsideMoves();
        if (!printWide) printRides = false;
    }
    printRiderRuns = false; return 0;
}
// From here on by themselves, if nothing else goes on above.
bool printRideBegins() {
    u16 *rows; const u16 *back;
    if (printRides) return true;
    if (!(printSlide.active() || printAsideMoves()) || !printRideMay() || lastShiftX || lastShiftY || !tex().stageRows(rows, back)) return false;
    if (!printSlide.active()) { const u32 id = state.current().id; if (!printSource(id)) return false; printSlide = {}; printSlide.now = id; printSlide.card[0].id = id; }
    for (const auto &c : printSlide.card) if (c.id && printSource(c.id)) {
#ifdef HOME_GUEST_HW
        if (c.id == HeldId && !topHeldPhotoFine() && !topHeldPhotoStep(192)) return false;      // from the whole photo, four dots for one, a card of it took longer than the line on the screen
#endif
        printCaption(c.id, true);
    }
    if (!printAway) { printArena = placedRect; printArena.unite(lastRect); }
    tex().stageTaken(); groundReset(); lastRect = placedRect = NavObject::Rect{0, 0, NavObject::Width, NavObject::Height}; lastVariant = 0; state.lastPaintKey = 1; topBoxUnready();
    printRodeVb = vblankCount; printRides = true; if (printRiderRuns) return true;
    printRiderRuns = true; threadPrepare(&printRider, printRide, nullptr, printRiderStack + sizeof(printRiderStack), MAIN_THREAD_PRIO - 2); threadAttachLocalStorage(&printRider, nullptr); threadStart(&printRider);
    return true;
}
void printsOff() { if (printAway) { printCount = 0; printAcross({}); printWide = printAway = false; printOn = NavObject::Rect{}; } }
}
