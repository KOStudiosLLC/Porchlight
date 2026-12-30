#pragma once
// The lower screen while a manual is read (gameCover.cpp): the page as it is read, which the pen or the keys move, and along the
// foot a bar with the place in the booklet, which is also the way to any other page. On the page above a frame shows which part
// that is. The words of the sheet that was there wait outside the screen and come back with it.
#include "manualPaper.h"
#include "graphics/ThemeTextures.h"
#include "graphics/draw2d.h"
#include "graphics/fontHandler.h"
#include "graphics/navSheetText.h"
#include "graphics/navFooter.h"
#include "navSelectSheetView.h"
#include <nds.h>
#include <cstdio>

extern bool showdialogbox, dboxStopped, dboxInFrame, displayGameIcons, showSTARTborder, showLshoulder, showRshoulder;
extern int currentBg, bottomBgState;
extern void bgOperations(bool);
extern float dbox_Ypos;
extern volatile u32 vblankCount;
extern FontGraphic *getFont(bool large);

namespace ManualLower {
constexpr int Rows = ManualPaper::Rows, BarRows = 192 - Rows, TagW = 48, TagH = 26;
constexpr int Still = 6;                                           // a pen that went no further than this has not moved
// What the vertical blank puts on the screen. The main loop fills it in and says `due` last.
struct Screen {
    volatile bool on = false, due = false, bar = false, tag = false;
    const ManualPaper *paper = nullptr; int x = 0, y = 0; u16 ground = 0;
    const u16 *barDots = nullptr, *tagDots = nullptr; int tagX = 0;
    int from = 0, to = 256;                                        // `due`: these columns, the others show it already
    volatile bool after = false;                                   // the picture above is another one as a whole: this one the refresh after, both do not go into one
    volatile u32 goes = 0;                                         // that picture, as ThemeTextures counts them: a blank in which it could not go (it was being drawn on) is not the one waited for
    // A leaf goes over it, the one that is turned above: `age` as the last picture up there has it, `then` how far it may go until the next.
    // The pen is on the bar: from here on the vertical blank moves the knob, the number and the tag. `still`: the page's cells are being used
    // for something else, so the tag stays where it is.
    volatile bool grab = false, still = false; volatile int page = 0;
    volatile bool leaf = false; const ManualPaper *under = nullptr; int underX = 0, underY = 0; volatile int age = 0, then = 0; int edge = 0, edgeWas = 0, split = 0;
    struct Hand { bool down = true, tap = false; u8 gone = 0, age = 0; s16 x = 0, y = 0; } hand;     // down: one that lies there already is no tap
    volatile int taps = 0; volatile bool slides = false;           // pages to turn; the page slides on by itself, a pen only stops it
} screen;
constexpr int Round = 11, Shade = 14, Near = 7;                     // half the roll, the shade it throws, and the one beside it
inline int edgeAt(int age) { return 256 + Round - (256 + 2 * Round) * ManualLeaf::course(age) / 255; }

// The rows [r0, r1) of the leaf that goes over the page, from the top down: what is drawn stays ahead of the line the screen is at.
__attribute__((target("arm"), optimize("O2"))) static void leafOver(u16 *blocks, int r0, int r1) {
    const int was = screen.edgeWas, now = screen.edge;
    const int from = std::clamp(std::min(was, now) - Round - Near, 0, 256), to = std::clamp(std::max(was, now) + Round + Shade, 0, 256);
    const int left = std::clamp(now - Round, 0, 256), right = std::clamp(now + Round, 0, 256); u8 before[Near], after[Shade]; u16 back[2 * Round];
    // Only so few columns lie in the shade. The rest goes as it is, many dots at a time: told dot by dot it took a line of the screen for
    // every row, and a leaf that jumps (a turn turned back) did not fit into one blank beside the picture above.
    const int near = std::clamp(now - Round - Near, from, left), clear = std::clamp(now + Round + Shade, right, to);
    for (int c = near; c < left; ++c) before[c - near] = u8(32 - Near + (now - Round - c));
    for (int c = right; c < clear; ++c) after[c - right] = u8(32 - Shade + (c - now - Round));
    for (int c = left; c < right; ++c) {                            // the paper's back, round: lightest where it is nearest
        const int d = c - now, l = 31 - (d < 0 ? d * d / 24 : d * d / 9); back[c - left] = u16(0x8000 | l * 0x421);
    }
    for (int r = r0, end; r < r1; r = end) {
        end = std::min(r + 8, r1);                                  // short: a strip's right end is drawn last, and the line is close behind where the lower part begins
        if (from < near) screen.paper->show(blocks, screen.x, screen.y, from, near, screen.ground, nullptr, r, end);
        if (near < left) screen.paper->show(blocks, screen.x, screen.y, near, left, screen.ground, before, r, end);
        for (int row = r; row < end; ++row) { u16 *const line = blocks + (row >> 6) * 4 * 4096 + (row & 63) * 64; for (int c = left; c < right; ++c) line[(c >> 6) * 4096 + (c & 63)] = back[c - left]; }
        if (right < clear) screen.under->show(blocks, screen.underX, screen.underY, right, clear, screen.ground, after, r, end);
        if (clear < to) screen.under->show(blocks, screen.underX, screen.underY, clear, to, screen.ground, nullptr, r, end);
    }
}
static int follow();                                               // the column where the tag was, if it is to go from there
__attribute__((target("arm"), optimize("O2"))) static void tagOver(u16 *blocks) {
    const u16 *q = screen.tagDots;
    for (int r = Rows - TagH - 5; r < Rows - 5; ++r) for (int c = 0; c < TagW; ++c, ++q) if (*q) blocks[((r >> 6) * 4 + ((screen.tagX + c) >> 6)) * 4096 + (r & 63) * 64 + ((screen.tagX + c) & 63)] = *q;
}
// A tap turns the page: the pen comes down on the page's left or right third and is lifted within half a second without having moved it.
// It is looked for here, in every refresh: the main loop is away for longer than a tap while it paints a page.
static void tapped() {
    constexpr int Long = 30, Third = 85; auto &h = screen.hand; touchPosition t{};
    if (!touchRead(&t)) {                                          // one refresh without it is not lifted yet
        if (h.down && ++h.gone == 2) { if (h.tap) screen.taps = screen.taps + (h.x < Third ? -1 : h.x >= 256 - Third); h.down = h.tap = false; }
        return;
    }
    if (!h.down) h = {true, t.py < Rows && !screen.slides, 0, 0, s16(t.px), s16(t.py)};
    else if (h.gone = 0; h.tap && (++h.age > Long || std::abs(t.px - h.x) > Still || std::abs(t.py - h.y) > Still)) h.tap = false;
}
// Twice in every blank. `first`: before the picture above is copied, which takes all of the blank in Home. A leaf goes beside that copy,
// strip by strip, and the few columns that are left when a leaf has landed go before it: neither screen is overtaken by the line it is at,
// also when the blank began late.
static void beside(int to) { if (u16 *const blocks = d2BaseRowsAt()) { to = std::min(to, Rows); if (screen.split < to) leafOver(blocks, screen.split, to); screen.split = std::max(screen.split, to); } }
#ifdef HOME_GUEST_HW
constexpr bool Apart = true;
#else
constexpr bool Apart = false;
#endif
__attribute__((target("arm"), optimize("O2"))) static void vblank(bool first) {
    if (!screen.on) return;
    if (!first) tapped();
    else if (!screen.leaf && !(screen.due && screen.to - screen.from < 256)) return;
    u16 *const blocks = d2BaseRowsAt(); if (!blocks) return;
    if (first) {
        if (screen.leaf) {
            screen.edgeWas = screen.edge; screen.edge = edgeAt(screen.age); if (screen.age != screen.then) screen.age = screen.age + (screen.then > screen.age ? 1 : -1);
            screen.split = 0;
        } else { screen.paper->show(blocks, screen.x, screen.y, screen.from, screen.to, screen.ground); if (screen.tag) tagOver(blocks); screen.due = false; }
        return;
    }
    const int was = screen.grab ? follow() : -1;
    if (screen.leaf) beside(Rows);
    else if (screen.due && screen.after) { if (int32_t(ThemeTextures::bgSubCommitSeqDone() - screen.goes) >= 0) screen.after = false; }
    else if (screen.due) {
        screen.paper->show(blocks, screen.x, screen.y, 0, 256, screen.ground);
        if (screen.tag) tagOver(blocks);
        screen.due = false;
    } else if (was >= 0) {
        if (was != screen.tagX) screen.paper->show(blocks, screen.x, screen.y, was, was + TagW, screen.ground);
        tagOver(blocks);
    }
    if (screen.bar) {
        for (int r = 0; r < BarRows; ++r) for (int bx = 0; bx < 4; ++bx) ManualPaper::run(blocks + (8 + bx) * 4096 + (Rows - 128 + r) * 64, screen.barDots + r * 256 + bx * 64, 64);
        screen.bar = false;
    }
}
}

struct ManualReading;
static ManualReading *manualReading;                               // whose bar it is
struct ManualReading {
    struct Digits { static constexpr int W = 16, H = 24; u8 dot[10][W * H], wide[10]; };      // as the font has them, by the colours of its palette
    static constexpr int Rows = ManualLower::Rows, BarRows = ManualLower::BarRows, TagW = ManualLower::TagW, TagH = ManualLower::TagH, One = 256;
    struct Memory { ManualPaper paper[2]; u16 tile[ManualTiles::TilePixels]; u16 bar[256 * BarRows]; u16 under[4 * (256 + 192)]; u16 tag[TagW * TagH]; Digits small, large; ManualPacked packed; ManualLeaf::Rows rows; };
    static constexpr u32 Bytes = (sizeof(Memory) + 63) & ~31u;
    Memory *m = nullptr; int front = 0, pages = 0;
    ManualPaper::Size size[5]; int sizes = 0, chosen = 0;
    int x = 0, y = 0, vx = 0, vy = 0;                              // the view's upper left corner on the paper, Q8; and how it moves by itself
    ManualPaper::Shown shown;                                      // the page above
    struct { int page = -1, x = 0, y = 0; bool laid = false; } next;    // what lies ready in the other paper
    struct { bool on = false; int fromX, fromY, toX, toY, age, life; } glide{};
    struct { bool down = false, bar = false; int x = 0, y = 0, fromX = 0, fromY = 0; bool sign = false; } pen;
    int still = 0, hold = 0, barPage = -1, barLeft = 0, barRight = 0; int grip = 0, signs = 0; bool latched = false, leafing = false, leafsOn = false, barDown = false; int numberEnd = 0, numberTop = 0, digitTop = 0, digitEnd = 0;
    bool sheet = true; int gives = 0, home = 0; void (*under)() = nullptr;
    struct { int left = 0, right = 0, top = 0, bottom = 0; bool on = false; } frame;
    struct { bool icons, border, l, r; int ground; } kept{};
    u16 accent = 0xFC1F, line = 0xFC1F, ink = 0x8000, faint = 0xC210, ground = 0x8000, paperColour = 0xFFFF;

    ManualPaper &paper() { return m->paper[front]; } ManualPaper &other() { return m->paper[1 - front]; }
    explicit operator bool() const { return m; }
    // Room for the page that is read, for the next one, and for a page's two coarser pictures, from which the one above is painted. Where
    // there is less, those go where the next page's cells will be, and where there is hardly any everything is in one place: then the page
    // below stands still while the next is read, and no leaf goes over it.
    ManualRoom topRoom; u16 *top[ManualTiles::LeastSlots]; bool two = false, three = false;
    static bool enough(const ManualRoom &r) { return r.many(64 * 64) >= ManualTiles::LeastSlots && r.many(48 * 48) >= 35; }
    void lend(void *memory, const ManualRoom &a, const ManualRoom &b, const ManualRoom &c) {
        m = new (memory) Memory(); two = enough(b); three = two && enough(c); topRoom = c;
        m->paper[0].room = a; m->paper[1].room = two ? b : a;
    }
    ManualPacked *packed() { return m ? &m->packed : nullptr; }
    u16 *const *tops() { const ManualRoom &r = three ? topRoom : other().room; for (int i = 0; i < ManualTiles::LeastSlots; ++i) top[i] = r.at(i, 64 * 64); return top; }

    static int most(int n, int see) { return std::max(0, n - see); }
    int mostX() { return most(paper().width, 256) * One; } int mostY() { return most(paper().height, Rows) * One; }
    int viewX() {                                                  // pulled over the edge the paper gives half as much; one narrower than the screen lies in its middle
        const int e = mostX(), at = paper().width < 256 ? -(256 - paper().width) / 2 * One : 0;
        return (at + (x < 0 ? x / 2 : x > e ? e + (x - e) / 2 : x)) >> 8;
    }
    int viewY() { return std::clamp(y, 0, mostY()) >> 8; }
    void bound() { x = std::clamp(x, 0, mostX()); y = std::clamp(y, 0, mostY()); }

    void begin(int count) {
        pages = count; ink = BG_PALETTE[4 * 8 + 3] | 0x8000; faint = BG_PALETTE[4 * 9 + 1] | 0x8000; paperColour = navSheetPaper() | 0x8000; accent = navThemeMark(paperColour) | 0x8000;
        line = NavSelectSheet::lineOn(accent & 0x7FFF, paperColour & 0x7FFF) | 0x8000;             // the bar lies on the sheet's paper, the frame above on the page's
        ground = ManualLeaf::dim(paperColour, 22); ManualLower::screen = {}; ManualLower::screen.ground = ground;
    }
    // A page is above (its picture: `s`, stored size w x h): it is the one that is read from here on.
    void open(int page, int w, int h, const ManualPaper::Shown &s, bool foot) {
        shown = s;
        const int before = sizes ? chosen : 0; sizes = ManualPaper::sizes(w, size); chosen = std::min(before, sizes - 1);
        glide.on = false; vx = vy = 0; still = 0; gives = 0;
        const bool laid = next.page == page && next.laid; if (!laid) other().open(w, h, size[chosen]);
        front = 1 - front; x = (laid ? next.x : ManualPaper::column(shown, paper().width)) * One; y = foot ? mostY() : 0; next = {};      // the page that goes stays whole in the other
        paper().lay(viewX(), viewY(), shown);
    }
    // The other paper takes a page before it is wanted.
    void ahead(int page, int w, int h, const ManualPaper::Shown &s) {
        ManualPaper::Size of[5]; const int n = ManualPaper::sizes(w, of);
        other().open(w, h, of[std::min(chosen, n - 1)]); next = {page, ManualPaper::column(s, other().width), 0, true}; other().lay(next.x, 0, s);
    }
    void resize(int by, int w, int h) {
        const int to = std::clamp(chosen + by, 0, sizes - 1); if (to == chosen) return;
        if (gives) { gives = 0; y = home; }
        bound(); const int wasX = mostX(), wasY = mostY(); ManualLower::screen.still = true; ManualLower::screen.due = false;
        chosen = to; paper().open(w, h, size[chosen]); next = {}; glide.on = false; vx = vy = 0;
        // As far across and down the page as it was: who reads from the beginning of the lines still does.
        x = wasX ? int(s64(x) * mostX() / wasX) : 0; y = wasY ? int(s64(y) * mostY() / wasY) : 0; still = 0;
    }

    // ---- the frame above
    void put(u16 *to, bool save, int &y0, int &y1) {
        u16 *keep = m->under; const auto at = [&](int px, int py, u16 colour) {
            if (px < 0 || px > 255 || py < 0 || py > 191) return;
            u16 &d = to[py * 256 + px]; if (save) { *keep++ = d; d = colour; } else d = *keep++;
        };
        for (int ring = 0; ring < 2; ++ring) {
            const int l = frame.left - 1 + ring, r = frame.right + 1 - ring, t = frame.top - 1 + ring, b = frame.bottom + 1 - ring; const u16 colour = ring ? accent : u16(0xFFFF);
            for (int px = l; px <= r; ++px) { at(px, t, colour); at(px, b, colour); }
            for (int py = t + 1; py < b; ++py) { at(l, py, colour); at(r, py, colour); }
        }
        y0 = std::min(y0, std::max(0, frame.top - 1)); y1 = std::max(y1, std::min(192, frame.bottom + 2));
    }
    void unframe(u16 *to) { int a, b; if (frame.on) put(to, false, a = 0, b = 0); frame.on = false; }
    // Both screens for this place of the page, shown in the same refresh.
    // `whole`: the page above is another one, this. `landed`: a leaf has come to lie, so all of the picture above is on its way as well.
    void show(const u16 *whole = nullptr, bool landed = false) {
        const int vX = viewX(), vY = viewY(); ManualPaper &p = paper();
        const u32 pending = ThemeTextures::beginCompose(); u16 *const to = tex().bgSubShadow(); int y0 = 192, y1 = 0, x0 = frame.on ? frame.left - 1 : 256, x1 = frame.on ? frame.right + 2 : 0;
        if (whole) { memcpy(to, whole, 256 * 192 * 2); frame.on = false; y0 = 0; y1 = 192; } else if (frame.on) put(to, false, y0, y1);
        shown.picture = to; p.lay(std::clamp(vX, 0, most(p.width, 256)), vY, shown);
        const auto across = [&](int n) { return shown.left + std::clamp(n, 0, p.width) * shown.width / p.width; }; const auto down = [&](int n) { return shown.top + std::clamp(n, 0, p.height) * shown.height / p.height; };
        frame.left = across(vX); frame.right = across(vX + 256) - 1; frame.top = down(vY); frame.bottom = down(vY + Rows) - 1; frame.on = true;
        put(to, true, y0, y1); x0 = whole ? 0 : std::min(x0, frame.left - 1); x1 = whole ? 256 : std::max(x1, frame.right + 2);      // above only the frame is new
        const int irq = enterCriticalSection();
        auto &s = ManualLower::screen; s.from = 0; s.to = 256;
        if (landed && s.leaf) {                                    // beside the leaf the page lies there already
            if (s.under == &p && s.underX == vX && s.underY == vY) s.to = std::clamp(s.edge + ManualLower::Round + ManualLower::Shade, 1, 255);
            else if (s.paper == &p && s.x == vX && s.y == vY) s.from = std::clamp(s.edge - ManualLower::Round - ManualLower::Near, 1, 255);
        }
        s.after = ManualLower::Apart && (whole || landed || (s.due && s.after)) && s.to - s.from == 256;      // moved in the same pass: the picture above is still to be copied, so it still waits
        s.paper = &p; s.x = vX; s.y = vY; s.leaf = false; s.still = false; s.due = true;
        ThemeTextures::endComposeRect(pending, y0, y1 - y0, x0, x1, false); s.goes = ThemeTextures::bgSubCommitSeqPending();
        leaveCriticalSection(irq);
    }

    // ---- the bar
    // The bar's words as every bar has them: in the system's letters where it has them, whatever a theme's look like. The tag's number is a title.
    static int wordWidth(const char *text) { return getFont(false)->calcWidth(text, true); }
    static void word(int x, int y, const char *text, Alignment align) { printSmall(false, x, y, text, align, static_cast<FontPalette>(8), true); }
    // The ten digits in both sizes. Out of the text page, which nobody is shown at this moment.
    void digits() {
        for (Digits *const set : {&m->small, &m->large}) {
            clearText(false); u8 *const text = FontGraphic::textBuf[false];
            for (int i = 0; i < 10; ++i) {
                const char n[2] = {char('0' + i), 0}; const bool small = set == &m->small; set->wide[i] = u8(std::min(int(Digits::W), small ? wordWidth(n) : calcLargeFontWidth(n)));
                if (small) word(8 + i * 24, 16, n, Alignment::left); else printLarge(false, 8 + i * 24, 16, n, Alignment::left, static_cast<FontPalette>(7));
            }
            updateText(false, false);
            for (int i = 0; i < 10; ++i) for (int r = 0; r < Digits::H; ++r) memcpy(set->dot[i] + r * Digits::W, text + (16 + r) * 256 + 8 + i * 24, Digits::W);
        }
        digitTop = Digits::H; digitEnd = 0;                        // the rows the large ones have: they stand in the middle of the tag
        for (const auto &d : m->large.dot) for (int r = 0; r < Digits::H; ++r) for (int c = 0; c < Digits::W; ++c) if (d[r * Digits::W + c]) digitTop = std::min(digitTop, r), digitEnd = std::max(digitEnd, r + 1);
        clearText(false);
    }
    static int wideOf(const Digits &d, int n) { int w = 0; do w += d.wide[n % 10]; while (n /= 10); return w; }
    static void number(u16 *to, int across, int down, const Digits &d, int n, int right, int top) {      // it ends at `right`
        do {
            const int k = n % 10; right -= d.wide[k];
            for (int r = 0; r < Digits::H; ++r) for (int c = 0; c < d.wide[k]; ++c) if (const u8 q = d.dot[k][r * Digits::W + c]; q && top + r >= 0 && top + r < down && right + c >= 0 && right + c < across) to[(top + r) * across + right + c] = u16(BG_PALETTE[q] | 0x8000);
        } while (n /= 10);
    }
    void box(int l, int r, int t, int b, u16 c, bool round) {
        for (int py = t; py <= b; ++py) for (int px = l; px <= r; ++px) if (!round || (px != l && px != r) || (py != t && py != b)) m->bar[py * 256 + px] = c;
    }
    // What is another for every page: the knob, the number, the tag. The main loop's, or the vertical blank's while the pen has the bar.
    void place(int page) {
        const int row = BarRows / 2 + 1, at = thumb(page), fat = barDown ? 1 : 0;
        box(barLeft - 3, barRight + 3, row - 9, row + 8, paperColour, false);
        box(barLeft, barRight, row - 1, row + 1, faint, true); box(barLeft, at, row - 1, row + 1, line, true);
        box(at - 5 - fat, at + 5 + fat, row - 8 - fat, row + 7 + fat, paperColour, true); box(at - 3 - fat, at + 3 + fat, row - 6 - fat, row + 5 + fat, line, true);
        box(numberEnd - 3 * m->small.wide[0], numberEnd - 1, 1, BarRows - 1, paperColour, false); number(m->bar, 256, BarRows, m->small, page + 1, numberEnd, numberTop);
        if (barDown) tag(page);
        ManualLower::screen.page = page; ManualLower::screen.bar = true;
    }
    void bar(int page) {
        auto &s = ManualLower::screen; s.grab = false; s.bar = false; if (!m->small.wide[0]) digits();
        char all[16]; snprintf(all, sizeof all, "/ %d", pages); numberEnd = 248 - wordWidth(all) - 3;
        // Written in the middle of the page: a letter whose cell reaches over the last line is not drawn at all, and a theme's may be tall.
        clearText(false); const int text = 80; numberTop = BarRows / 2 + 1 - smallFontCapCentre();
        const int first = 8 + wordWidth("\uE001 Back") + 12, last = numberEnd - wideOf(m->small, pages) - 12, key = wordWidth("\uE004");
        word(8, text, "\uE001 Back", Alignment::left); word(248, text, all, Alignment::right);
        word(first, text, "\uE004", Alignment::left); word(last, text, "\uE005", Alignment::right);      // the keys that turn, at the ends of the way
        updateText(false, false);
        signs = first; barLeft = first + key + 8; barRight = last - key - 8;
        u16 *d = m->bar; const u8 *q = FontGraphic::textBuf[false] + (text - numberTop) * 256;
        for (int i = 0; i < 256 * BarRows; ++i) d[i] = i < 256 ? line : q[i] ? u16(BG_PALETTE[q[i]] | 0x8000) : paperColour;
        FontGraphic::textTouched[false] = false;                  // these words are on the picture, not on the page of text
        s.barDots = m->bar; s.tagDots = m->tag; s.tagX = tagAt(page); s.tag = barDown; manualReading = this; place(page); barPage = page; s.grab = barDown;
    }
    bool barStale(int page) const { return barPage != page && !ManualLower::screen.grab; }     // while the pen has it, it is right by itself
    int thumb(int page) const { return barLeft + 4 + (barRight - barLeft - 8) * page / std::max(1, pages - 1); }
    int tagAt(int page) const { return std::clamp(thumb(page) - TagW / 2, 2, 254 - TagW); }
    int pageAt(int px) const { const int wide = std::max(1, barRight - barLeft - 8); return std::clamp(((px - barLeft - 4) * (pages - 1) * 2 + wide) / (2 * wide), 0, pages - 1); }
    void tag(int page) {
        for (int py = 0; py < TagH; ++py) for (int px = 0; px < TagW; ++px) {
            const int ex = std::min(px, TagW - 1 - px), ey = std::min(py, TagH - 1 - py);
            m->tag[py * TagW + px] = ex + ey < 2 ? 0 : ex == 0 || ey == 0 || ex + ey == 2 ? line : paperColour;
        }
        number(m->tag, TagW, TagH, m->large, page + 1, (TagW + wideOf(m->large, page + 1)) / 2, (TagH - digitTop - digitEnd) / 2);
    }

    // ---- the sheet goes and comes back
    // Under the sheet everything that is drawn there otherwise is put aside; the page's own ground comes back by itself (navBottomBgService).
    void uncover(int page) {
        if (!ManualLower::screen.on) {
            kept = {displayGameIcons, showSTARTborder, showLshoulder, showRshoulder, currentBg};
            displayGameIcons = showSTARTborder = showLshoulder = showRshoulder = false; currentBg = 0; navFooterAside(true); navSheetUnderAside(true);
            if (!showdialogbox && under) { clearText(false); updateText(false); }      // the row's words lie on a layer over the page: they go with their plate
            bgOperations(true); bgOperations(true);                // that ground is down before the page lies on it
        }
        home = y; y = std::min(mostY(), y + 22 * One); gives = 1;            // the sheet takes the page along a little as it goes: so one sees that it moves
        const int irq = enterCriticalSection(); ManualLower::screen.hand = {}; ManualLower::screen.taps = 0; leaveCriticalSection(irq);     // a pen that came down on the sheet is no tap on the page
        ManualLower::screen.on = true; show(); bgOperations(true);
        showdialogbox = false; sheet = false; bar(page);
    }
    bool give(int elapsed) {                                       // back to where it is to be read
        if (!gives) return false;
        if (dbox_Ypos < 40 && dbox_Ypos > -192) return true;       // it is still wholly under the sheet
        gives += elapsed; const int left = std::max(0, 26 - gives); y = home + (std::min(mostY(), home + 22 * One) - home) * (left * left) / 676; if (!left) { gives = 0; y = home; }
        return true;
    }
    void cover() {
        if (sheet) return;
        sheet = true; const int irq = enterCriticalSection(); if (navSheetTextAgain()) showdialogbox = true; leaveCriticalSection(irq);      // a blank between the two would take its words away again
    }
    void end() {
        if (ManualLower::screen.on) {
            while (showdialogbox && !dboxStopped) bgOperations(true);
            ManualLower::screen.on = false;
            // The page and its counter are still in the base picture. Replace them
            // before any of the row's sprites or footer can be shown over them.
            extern void bottomBgLoad(int, bool);
            bottomBgState = 0; bottomBgLoad(kept.ground, false);
            if (!showdialogbox && under) { currentBg = kept.ground; under(); }      // no sheet comes over it: the row's words are there with its ground (which has to be the one that counts by then: a refresh in between laid the bare one again)
            currentBg = kept.ground; // only now can the pointer follow the panel
            bgOperations(true);
            displayGameIcons = kept.icons; showSTARTborder = kept.border; showLshoulder = kept.l; showRshoulder = kept.r;
            navFooterAside(false); bgOperations(true); navSheetUnderAside(false);
        }
    }

    // ---- the hand
    enum Wish { Nothing, On, Back, Leave };
    void to(int px, int py, int life) { glide = {true, x, y, std::clamp(px, 0, mostX()), std::clamp(py, 0, mostY()), 0, life}; vx = vy = 0; gives = 0; }
    // What the keys and the pen want; `asked`: the page they ask for, `foot`: and that one from its foot.
    bool leave(unsigned down, unsigned held, int elapsed, bool turning, int &asked, bool &foot, int &by) {
        by = 0; if (down & KEY_B) return true;
        const auto turn = [&](int way, bool low) { if (asked + way >= 0 && asked + way < pages) { asked += way; foot = low; latched = true; hold = 0; return true; } return false; };
        const int endY = glide.on ? glide.toY : std::clamp(y, 0, mostY()), step = (Rows - 24) * One;
        if (down & KEY_A) { if (turning || endY >= mostY()) turn(1, false); else to(x, endY + step + (mostY() - endY - step < 24 * One ? 24 * One : 0), 14); }
        if (down & KEY_Y) { if (turning || endY <= 0) turn(-1, !turning); else to(x, endY - step - (endY - step < 24 * One ? 24 * One : 0), 14); }
        // The shoulders are the pages, whatever part of one is seen and however large: the next, the one before, and kept down they leaf on.
        if (const int way = bool(down & KEY_R) - bool(down & KEY_L)) { turn(way, false); grip = 0; leafsOn = false; }
        else if (const int way = bool(held & KEY_R) - bool(held & KEY_L)) { if ((grip += elapsed) > (leafsOn ? 0 : 28) && !turning) leafsOn = turn(way, false); }
        else { grip = 0; leafsOn = false; }
        if (!turning && (down & KEY_X)) by = chosen + 1 < sizes ? 1 : -chosen;
        // The cross: it moves the page; pressed again at its edge it turns it, and kept down there it leafs on.
        const unsigned across = held | down; const int dx = bool(across & KEY_RIGHT) - bool(across & KEY_LEFT), dy = bool(across & KEY_DOWN) - bool(across & KEY_UP);
        if (const unsigned d = down & (KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN)) {
            latched = false; hold = 0;
            if (turning) { if (d & KEY_RIGHT) turn(1, false); else if (d & KEY_LEFT) turn(-1, false); }
            else if ((d & KEY_RIGHT) && x >= mostX()) turn(1, false); else if ((d & KEY_LEFT) && x <= 0) turn(-1, false);
            else if ((d & KEY_DOWN) && y >= mostY()) turn(1, false); else if ((d & KEY_UP) && y <= 0) turn(-1, true);
        }
        if (dx || dy) {
            hold += elapsed;
            const bool edge = dx > 0 ? x >= mostX() : dx < 0 && x <= 0;
            if (dx && (latched || edge)) { if (!turning && hold > (leafing ? 0 : 28)) leafing = turn(dx, false); }
            else hold = 0;
            if (!latched && !turning) { glide.on = false; gives = 0; vx = vy = 0; still += elapsed; const int v = std::min(8 * One, 2 * One + still * 56) * elapsed; x += dx * v; y += dy * v; bound(); }
        } else { still = 0; hold = 0; latched = leafing = false; }
        const int irq = enterCriticalSection(); int taps = ManualLower::screen.taps; ManualLower::screen.taps = 0; leaveCriticalSection(irq);
        if (!sheet) for (; taps; taps -= taps > 0 ? 1 : -1) { turn(taps > 0 ? 1 : -1, false); latched = false; }
        // The pen: it takes the paper along, and lets it slide on a little. Over an edge the paper gives; far enough, it is turned.
        touchPosition t{}; bool on = !sheet && (held & KEY_TOUCH);
        if (on && !touchRead(&t)) { on = pen.down; t.px = pen.x; t.py = pen.y; }     // lifted since the keys were read: it is still where it was. In Home no place ever comes
        if (on && !pen.down) {
            pen = {true, t.py >= Rows, t.px, t.py, t.px, t.py};
            if (pen.bar && t.px < signs - 6) return true;
            glide.on = false; gives = 0; vx = vy = 0;
            pen.sign = pen.bar && (t.px < barLeft - 6 || (t.px > barRight + 6 && t.px < numberEnd - wideOf(m->small, pages) - 6));     // one of the two keys at its ends
            if (pen.sign) { turn(t.px < barLeft ? -1 : 1, false); latched = false; }
            barDown = pen.bar && !pen.sign; if (barDown) barPage = -1;
        } else if (on && !pen.bar && !turning) {
            const int mx = (pen.x - t.px) * One, my = (pen.y - t.py) * One; pen.x = t.px; pen.y = t.py;
            x = std::clamp(x + mx, -96 * One, mostX() + 96 * One); y = std::clamp(y + my, 0, mostY()); vx = (vx + mx) / 2; vy = (vy + my) / 2;
        } else if (!on && pen.down) {
            pen.down = false; barDown = false; if (pen.bar && !pen.sign) { asked = ManualLower::screen.grab ? int(ManualLower::screen.page) : asked; ManualLower::screen.grab = false; barPage = -1; }
            const int over = x < 0 ? x : x > mostX() ? x - mostX() : 0;
            // A page that was pulled up or down is not turned by a slanting hand, nor one that a tap stops on its way back: that one turns it already.
            const int wide = std::abs(pen.x - pen.fromX); const bool across = wide > ManualLower::Still && wide > std::abs(pen.y - pen.fromY);
            if (over) { vx = vy = 0; if (!(across && std::abs(over) > 36 * One && turn(over > 0 ? 1 : -1, false))) to(x, y, 10); latched = false; }
        }
        ManualLower::screen.slides = vx || vy;
        if (on && pen.bar && !pen.sign) pen.x = t.px, asked = ManualLower::screen.grab ? int(ManualLower::screen.page) : pageAt(t.px);     // the page the bar says
        return false;
    }
    bool busy(unsigned held) const { return pen.down || glide.on || gives || vx || vy || (held & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN)); }
    ManualSource source(const ManualTiles &t) { return {&m->packed, t.page, t.width, t.height, t.in}; }
    int read(const ManualTiles &t, bool viewOnly, int bite = ManualTiles::TilePixels) { const auto s = source(t); return paper().step(t.file, t.begins, m->tile, std::clamp(viewX(), 0, most(paper().width, 256)), viewY(), viewOnly, gives != 0, bite, t.packs ? &s : nullptr); }
    int readNext(const ManualTiles &t) { const auto s = source(t); return other().step(t.file, t.begins, m->tile, next.x, next.y, true, false, ManualTiles::TilePixels, t.packs ? &s : nullptr); }
    bool jumps() const { return pen.down && pen.bar && !pen.sign; }
    // One step of what moves by itself. False: nothing does.
    bool move(int elapsed) {
        if (glide.on) {
            glide.age += elapsed; const int left = std::max(0, glide.life - glide.age), n = left * left * left, all = glide.life * glide.life * glide.life;
            x = glide.toX + int(s64(glide.fromX - glide.toX) * n / all); y = glide.toY + int(s64(glide.fromY - glide.toY) * n / all); if (!left) glide.on = false; return true;
        }
        if (!pen.down && (vx | vy)) {
            for (int i = 0; i < elapsed; ++i) { x += vx; y += vy; vx = vx * 15 / 16; vy = vy * 15 / 16; }
            if (std::abs(vx) < 40) vx = 0; if (std::abs(vy) < 40) vy = 0;
            const int a = x, b = y; bound(); if (a != x) vx = 0; if (b != y) vy = 0; return true;
        }
        return false;
    }
    // The page above got clear: what stands below out of it for the moment is made again. Nothing is drawn in between: it would be bare ground.
    void again() { ManualLower::screen.still = true; ManualLower::screen.due = false; ManualPaper &p = paper(); for (int i = 0; i < p.slots; ++i) if (auto &c = p.cells[i]; c.at >= 0 && c.state == ManualPaper::Soft) { p.slotOf[c.at] = -1; c = {}; } }
    // Its cells' room is wanted for something else: what is on the screen stands there, but nothing more can be had from it.
    void freeze() { ManualLower::screen.still = true; ManualLower::screen.due = false; paper().open(1, 1, size[chosen]); next = {}; }
    // The leaf that is turned above goes over the page below as well. `coming`: the page that comes lies in paper(), the one that goes in other().
    void leafAt(int age, int way) { auto &s = ManualLower::screen; s.age = age; s.then = std::clamp(age + way, 0, int(ManualLeaf::Life)); }      // with the picture above, in the same critical section
    void leafBegin(int way, int goneX, int goneY) {
        auto &s = ManualLower::screen; const int irq = enterCriticalSection();
        const ManualPaper *const comes = &paper(), *const goes = &other();
        s.paper = way > 0 ? goes : comes; s.x = way > 0 ? goneX : viewX(); s.y = way > 0 ? goneY : viewY(); s.under = way > 0 ? comes : goes; s.underX = way > 0 ? viewX() : goneX; s.underY = way > 0 ? viewY() : goneY;
        s.age = s.then = way > 0 ? 0 : ManualLeaf::Life; s.edge = ManualLower::edgeAt(s.age); s.due = false; s.leaf = true;
        leaveCriticalSection(irq);
    }
};
static int ManualLower::follow() {
    touchPosition t; if (!touchRead(&t)) return -1;
    const int page = manualReading->pageAt(t.px), was = screen.tagX; if (page == screen.page) return -1;
    if (!screen.still) screen.tagX = manualReading->tagAt(page);
    manualReading->place(page); return was;
}
