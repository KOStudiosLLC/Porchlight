#pragma once
// navSelectSheet.h - the SELECT menu's sheet (and its Preferences), redesigned
// (lane/select-sheet, 2026-09-26). Pure: integer, no libnds, no allocation, so
// the host tests (tools/host-tests/select_sheet_*_test.py) drive exactly this.
//
// WHAT IT REPLACES, measured on the footer-B menu (ds/lanes-20260926/select-sheet/
// AUDIT.md): every icon sat 13 px above its words (graphics.cpp kept its own copy
// of the list and never learned about "Leave"); the cursor was a ">" re-printed
// with the whole page, jumping 28 px at +3; the sheet came in on a deceleration
// that ended in a ten-frame 1 px crawl and left falling under gravity;
// Preferences had a grid, a title size and a cursor column of its own.
//
// ONE GRID. Every row has an axis: the pixel row its capitals are centred on.
// The words are printed from it (axis - the font's cap-centre row), the
// highlight is drawn around it, and an icon's own ink is centred on it. The
// text and the sprites read the same Layout; there is no second copy.
//
// ONE MOTION SYSTEM. Travel is the family's glide (NavCarryMotion::glide): from
// rest, at most `accel` faster a tick, braking along the curve it can still
// stop on - it never overshoots and never stops dead. Contact is the family's
// spring (NavObject::wobble), as the carry's landing is. No other law.
//
// 2D WHERE IT MUST ANSWER AT +1. The panel is 3D (it reaches the screen two
// frames after the VBlank that drew it); the highlight, the icons and the
// value chevrons are sprites, moved in the VBlank that read the pad, so a
// press shows on the next frame (ds/lanes-20260925/press-latency: nothing in
// 3D can answer before +2). Preferences values stay as complete text runs;
// the band's one-pixel depression acknowledges their accepted change.
//
// THE SWITCH. NAV_SELECT_SHEET 0 keeps the sheet exactly as it was (the
// default until the owner has seen the clips); 1 and 2 are the two directions
// (ds/lanes-20260926/select-sheet/STATUS.md):
//   1 GLIDE   the sheet drops in from the top and goes back up; a compact title;
//             text rows 24 px apart; a pale band in the family's selection
//             colour glides behind stable words in the sheet's own ink.
//   2 SPRING  the sheet rises out of the footer and sinks back into it; icon
//             rows 26 px apart; a ring in the selection colour glides to the
//             row, presses 2 px past it on the family spring and comes back,
//             and the row's icon hops.
#include <cstdint>
#include "navCarryMotion.h"   // NavCarryMotion::glide/px, NavObject::wobble (navWobble.h)

#ifndef NAV_SELECT_SHEET
#define NAV_SELECT_SHEET 0
#endif
#if NAV_SELECT_SHEET < 0 || NAV_SELECT_SHEET > 2
#error NAV_SELECT_SHEET must be 0 (today), 1 (Glide), or 2 (Spring)
#endif

namespace NavSelectSheet {

enum class Style : uint8_t { Today = 0, Glide = 1, Spring = 2 };
enum class Page : uint8_t { Menu, Preferences };
constexpr int MaxRows = 6;                // the menu's five lines and Sort; Preferences' five rows

// The sheet's panel-local frame (= the screen at rest), footer B: the white runs
// to the screen's foot, the strip's keyline is row 170 (NAV_BAR_TOP - 2).
constexpr int Keyline = 170;
constexpr int BandLeft = 20, BandRight = 235;   // the highlight's outer columns (= the strip's hint edges)
constexpr int LabelInset = 10;                  // highlight edge to the words (and to a value's end)

// The two fonts the sheet prints with: FontGraphic height() and capCentreRow().
struct Font { int height = 16, capCentre = 7; };

struct Layout {
    Style style = Style::Glide;
    Page page = Page::Menu;
    int rows = 0;
    bool icons = false;
    int header = 0;                 // the header row's axis (title, and the New folder hint)
    int axis[MaxRows] = {};         // each row's axis
    int up = 0, down = 0;           // highlight rows above / below the axis, inclusive
    int labelX = 0;                 // the words' pen x (left-to-right; mirrored for RTL)
    int iconCentre2 = 0;            // icon ink centre x, doubled (icons only)
    int valueRight = BandRight - LabelInset;  // a value's right ink edge (Preferences)
    int backAt[MaxRows] = {};       // where the arrow back of a value with two arrows begins, 0: it has none
    int onEnd[MaxRows] = {};        // and where its arrow on ends
    int pitch = 0;
    int base = 0;                   // where the panel stands with all of it (Q0): a short list whose last line has a value is a short sheet
    // Where to print the title so its capitals centre on the axis.
    int headerY(const Font &f) const { return header - f.capCentre; }
    int top(int i) const { return axis[i] - up; }
    int bottom(int i) const { return axis[i] + down; }
    int mirror(int x) const { return 255 - x; }
};

// The last line has a value and can be all that is left of the sheet (Sheet::value): it lies next to the strip, the others and the
// title over it, and what would be empty paper stays above the screen. A few rows of it are not worth a gap at the foot.
inline void toStrip(Layout &l) {
    const int down = l.rows && l.rows < 5 ? (5 - l.rows) * l.pitch : 0;
    for (int i = 0; i < l.rows; ++i) l.axis[i] += down;
    if (down >= 40) { l.header += down; l.base = -down; }
}
inline Layout layout(Style s, Page p, int rows, bool value = false) {
    Layout L;
    L.style = s; L.page = p;
    L.rows = rows < 0 ? 0 : rows > MaxRows ? MaxRows : rows;
    if (s == Style::Spring) {
        // Header 24 (small title), five rows 26 apart from 47: the ring (26 rows)
        // clears the header by 5 and the keyline by 6; the white starts 5 above
        // the title's capitals. Icons (24 rows of ink) keep 2 px between them.
        const bool six = L.rows > 5;
        L.pitch = six ? 22 : 26; L.header = 24; L.up = six ? 11 : 13; L.down = six ? 10 : 12;
        for (int i = 0; i < L.rows; ++i) L.axis[i] = (six ? 46 : 47) + L.pitch * i;
        L.icons = p == Page::Menu;
        L.iconCentre2 = 2 * (BandLeft + 6) + 23;          // ink 26..49
        L.labelX = L.icons ? BandLeft + 6 + 24 + 8 : BandLeft + LabelInset;
    } else {
        // Compact header on axis 29, five rows 24 apart from 54. The band
        // has 20 rows and its last row ends 10 above the footer keyline.
        // Six: 21 apart from 48, and the last still ends 7 above it.
        const bool six = L.rows > 5;
        L.pitch = six ? 21 : 24; L.header = six ? 27 : 29; L.up = 10; L.down = 9;
        for (int i = 0; i < L.rows; ++i) L.axis[i] = (six ? 48 : 54) + L.pitch * i;
        L.labelX = BandLeft + LabelInset;
    }
    if (value) toStrip(L);
    return L;
}

// Long localized headings get a second line. Keep its final ink clear of
// the first selection outline and the fifth row clear of the footer keyline.
inline void twoLineHeader(Layout &l, bool value = false) {
    const bool six = l.rows > 5;
    l.header = 22; l.pitch = six ? 21 : 24; l.base = 0; l.icons = false; l.labelX = 23;
    for (int i = 0; i < l.rows; ++i) l.axis[i] = (six ? 54 : 58) + l.pitch * i;
    if (value) toStrip(l);
}

// ---- Colours (RGB15) -------------------------------------------------------------------
inline int ch(uint16_t c, int s) { return (c >> s) & 31; }
inline uint16_t rgb15(int r, int g, int b) { return uint16_t((r & 31) | (g & 31) << 5 | (b & 31) << 10); }
// a -> b by num/den, per channel, rounded.
inline uint16_t mix(uint16_t a, uint16_t b, int num, int den) {
    auto m = [&](int s) { const int x = ch(a, s), y = ch(b, s); return x + ((y - x) * num + (y >= x ? den / 2 : -den / 2)) / den; };
    return rgb15(m(0), m(5), m(10));
}
// Luma x 1000, 0..31000.
inline int luma(uint16_t c) { return 299 * ch(c, 0) + 587 * ch(c, 5) + 114 * ch(c, 10); }
// On a dark page a theme's own accent can be too dark for the line round a choice: it goes lighter in steps, about the same hue,
// until the page carries it. On a light page it stays as it is. (The open case on the other screen uses the same steps.)
constexpr int DarkPage = 15500, MiddlePage = 22000, LightLine = 19000;
inline uint16_t lineOn(uint16_t accent, uint16_t paper) {
    if (luma(paper) >= DarkPage) return accent;
    auto up = [&](int s) { return ch(accent, s) + (31 - ch(accent, s) + 7) / 8; };
    for (int k = 0; k < 32 && luma(accent) < LightLine; ++k) accent = rgb15(up(0), up(5), up(10));
    return accent;
}
inline int lumaGap(uint16_t a, uint16_t b) { const int d = luma(a) - luma(b); return d < 0 ? -d : d; }
// THE RULE FOR EVERY MARK (row, sheets, pages, open case): what is chosen gets the colour the theme's own frame round the chosen tile has
// (`frame`, 16 colours): the first that stands out from the sheet's paper. A frame of black, white and grey has none to give: then the
// strongest colour of the frame, or else of the theme's sheet. Only a colour that dots really have counts (`used`: a bit for each), and never
// the magenta that means see-through in a theme's file. `ink`: the words' own, where the frame has nothing that stands out.
inline uint16_t markOf(const uint16_t *frame, unsigned used, const uint16_t *own, unsigned ownUsed, uint16_t paper, uint16_t ink) {
    auto drawn = [](const uint16_t *p, unsigned u, int i) { return p && (u >> i & 1) && (p[i] & 0x7fff) != 0x7c1f; };
    auto strong = [](uint16_t c) { int lo = 31, hi = 0; for (int s = 0; s < 15; s += 5) { const int v = ch(c, s); if (v < lo) lo = v; if (v > hi) hi = v; } return hi - lo; };
    uint16_t mark = ink;
    // Only the frame's own colour ends the search here: words with a tint (a frame that is all see-through leaves them) do not.
    for (int i = 1; i < 16; ++i) if (drawn(frame, used, i) && lumaGap(frame[i], paper) > 7000) { mark = frame[i]; if (strong(mark) >= 5) return mark; break; }
    int most = 9;
    for (int k = 0; k < 2 && most == 9; ++k) for (int i = 1; i < 16; ++i)
        if (const uint16_t *p = k ? own : frame; drawn(p, k ? ownUsed : used, i) && strong(p[i]) > most) { mark = p[i]; most = strong(mark); }
    return mark;
}

// The highlight's sprite palette (OBJ, 16 entries; 0 transparent) and the
// selected words' ink, from the family's selection colour (the Browse row's
// START border, its most used colour), the sheet's paper and its ink.
enum Pal : uint8_t { PalClear = 0, PalKey = 1, PalGloss = 2, PalFill = 3, PalShade = 4, PalInk1 = 5, PalInk2 = 6, PalInk3 = 7,
                     PalQuietEdge = 8, PalQuietInner = 9,
                     PalCount = 8 };
struct Colours {
    uint16_t obj[16] = {};      // the highlight's (and the chevrons') sprite palette
    uint16_t onBand[4] = {};    // a selected row's words on the band: levels 0..3 (0 unused)
    bool recolour = false;      // Glide: the selected row's words take onBand
};
inline Colours colours(Style s, uint16_t accent, uint16_t paper, uint16_t ink) {
    Colours c;
    const uint16_t white = rgb15(31, 31, 31), black = 0;
    // An accent the paper swallows (Persona: a black frame on a near-black
    // sheet) gives way to the words' own ink, which the paper always carries.
    if (lumaGap(accent, paper) < 6000) accent = ink;
    const bool darkAccent = luma(accent) < 15500;
    if (s == Style::Glide) {
        // The band: a keyline a step darker than the accent, a gloss row, the
        // accent, a shade row - the Browse selection frame's own build.
        c.obj[PalKey] = mix(accent, black, 1, 4);
        c.obj[PalGloss] = mix(accent, white, 2, 5);
        c.obj[PalFill] = accent;
        c.obj[PalShade] = mix(accent, black, 1, 8);
        // Words on the band: white on a dark or saturated accent, the sheet's own
        // ink on a pale one - whichever parts from the band more.
        const uint16_t selInk = lumaGap(white, accent) >= lumaGap(ink, accent) ? white : ink;
        c.onBand[1] = mix(accent, selInk, 1, 3);
        c.onBand[2] = mix(accent, selInk, 2, 3);
        c.onBand[3] = selInk;
        c.recolour = true;
    } else {
        // The ring: outer keyline, the accent, and an inner light line.
        c.obj[PalKey] = mix(accent, black, darkAccent ? 0 : 1, 4);
        c.obj[PalGloss] = mix(accent, white, 1, 2);
        c.obj[PalFill] = accent;
        c.obj[PalShade] = mix(accent, black, 1, 8);
    }
    // The chevrons draw in the sheet's own ink levels (as the words do).
    c.obj[PalInk1] = mix(paper, ink, 1, 3);
    c.obj[PalInk2] = mix(paper, ink, 2, 3);
    c.obj[PalInk3] = ink;
    c.obj[PalQuietEdge] = mix(paper, accent, 1, 5);
    c.obj[PalQuietInner] = mix(paper, accent, 1, 8);
    return c;
}

// ---- The highlight's picture -----------------------------------------------------------
// Three 4bpp pieces, each laid out as rows of palette indices: a left cap and a
// right cap 16 px wide and a middle 32 px wide, all `height` rows (up + down + 1).
// The corners step 2, 1, 0 (a quarter circle of radius 2.5 on the pixel grid),
// the same corner on all four; the right cap is the left one read backwards.
constexpr int CapW = 16, MidW = 32, PieceH = 32;
inline int cornerInset(int row, int height) {
    const int k = row < height - 1 - row ? row : height - 1 - row;   // rows from the nearer edge
    return k == 0 ? 2 : k == 1 ? 1 : 0;
}
// Index at (x, row) of a piece; x counts from the band's outer edge for a cap
// (0 = the outermost column), anywhere for the middle (cap = false).
inline uint8_t pieceIndex(Style s, bool cap, int x, int row, int height) {
    if (row < 0 || row >= height) return PalClear;
    const int inset = cap ? cornerInset(row, height) : 0;
    if (cap && x < inset) return PalClear;
    const bool edgeRow = row == 0 || row == height - 1;
    // The outline: the top and bottom rows, the outermost column, and the
    // corner's step (the first pixel of the rows that are inset).
    const bool outline = edgeRow || (cap && (x == inset && (inset > 0 || row <= 2 || row >= height - 3)));
    if (s == Style::Spring) {
        // A ring three pixels deep: keyline, accent, inner light line; clear inside.
        const int depthY = row < height - 1 - row ? row : height - 1 - row;
        const int depthX = cap ? x - inset : 99;
        const int d = depthY < depthX ? depthY : depthX;
        // The long rails pass behind words during travel. Keep them quiet;
        // the short end caps carry the strong selection colour.
        if (depthX > 2 && depthY <= 2)
            return depthY == 0 ? PalQuietEdge : depthY == 1 ? PalQuietInner : PalClear;
        if (outline || d == 0) return PalKey;
        if (d == 1) return PalFill;
        if (d == 2) return PalGloss;
        return PalClear;
    }
    // A moving horizontal keyline reads as a strike through the words it
    // passes. The filled direction keeps its strong colour at the ends;
    // its long edges are the same quiet ramp as the fill.
    if (outline) return edgeRow ? (row == 0 ? PalGloss : PalShade) : PalKey;
    if (row == 1) return PalGloss;
    if (row == height - 2) return PalShade;
    return PalFill;
}

// ---- Motion ---------------------------------------------------------------------------
using NavCarryMotion::Glide;
using NavCarryMotion::GlideShape;
// One row in 6 ticks, every step smaller than the one before it: 24 px as
// 10 7 3 2 1 1, 26 px as 10 8 4 2 1 1; a wrap across the list (104 px) in 11,
// 16 18 17 15 12 10 8 4 2 1 1. No tick stands still before the last.
constexpr GlideShape RowShape{128, 4096, 512};
// The panel: 192 px in 11 ticks - 24 33 30 26 23 19 15 12 7 2 1 - then the
// contact beat. (Searched: the brake never drops more than 7 px a tick.)
constexpr GlideShape PanelShape{168, 6144, 832};
constexpr int PanelTravel = 192;
// Drawn up: a line with a value has been changed, and what it changes lies under the sheet. The sheet goes up until that line is
// the first on the screen (it is the last of the list), and stays there with it and its hints. LiftAxis: where the line then is.
constexpr int LiftAxis = 14;
// Leaving never brakes on the screen: from rest, 8 px faster every tick (8, 16,
// 24 ... 56): off in 7 ticks, at full speed, as a thrown sheet leaves.
constexpr int LeaveAccel = 8 * 256;
constexpr int ContactKick = 420;     // Q8/tick: the carry's DipKick, about 2 px and back
constexpr int HopKick = 700;         // Q8/tick: an icon's hop, about 4 px up, one 1 px rebound
constexpr int NudgeKick = 520;       // Q8/tick: a chevron's nudge toward the press, about 2 px
constexpr int SpringLimit = 8 * 256;

// The dim behind the sheet (REG_BLDY on the bottom background, 0..8 of 16), following the panel: none when it is off the
// screen, all of it where it stands (`full` above the screen's rows). Drawn up by `lift` it shows what lies under it, in full light.
inline int dimFor(int panelY, int lift = 0, int full = 0) {
    const int off = panelY < 0 ? -panelY : panelY, none = lift ? lift : PanelTravel;
    return off >= none ? 0 : off <= full ? 8 : (8 * (none - off) + (none - full) / 2) / (none - full);
}

enum class Phase : uint8_t { Hidden, Entering, Shown, Leaving };

struct Sheet {
    Style style = Style::Glide;
    Layout L;
    Phase phase = Phase::Hidden;
    int rows = 0, row = 0;
    int chosen = -1;                 // the row A was decided on (snapshot at the decision)
    int turned = -1;                 // the row left or right was decided on, -1: it has no value (a snapshot as well: the bar may be further by now)
    unsigned moves = 0;              // rows moved by decisions (the main thread's sound counts them)
    // The panel: offset from rest in Q8 (negative above, positive below).
    Glide panel;
    int panelDip = 0, panelDipVel = 0;
    bool up = false;                 // drawn up to its line with a value
    int way = 1;                     // the way it goes to where it stands (rest())
    int dim = 0;                     // what lies under it (REG_BLDY, 0..8 of 16)
    int valueRow = -1;               // the menu's line with a value; the bar begins on it
    int turnRow = -1;                // another: left and right turn its value and nothing else, A takes it as any line's A does
    bool lifts = false;              // changing it draws the sheet up
    int from = -1;                   // -1 enters from the top (Glide), +1 from below (Spring)
    // The highlight: its axis in Q8 (panel-local), and the contact spring.
    Glide hl;
    int hlDip = 0, hlDipVel = 0, hlDir = 0;
    bool travelling = false;
    // Icons (Spring) and the chevrons (Preferences): springs, Q8.
    int hop[MaxRows] = {}, hopVel[MaxRows] = {};
    int nudge[2] = {}, nudgeVel[2] = {};
    int press = 0;                   // A's beat: frames left of the band's lit step

    int penRow = -1, penX = 0;       // the pen's last line and place (backArrow)
    bool penBack = false;

    int axisQ8(int i) const { return L.rows ? L.axis[i < 0 ? 0 : i >= L.rows ? L.rows - 1 : i] * 256 : 0; }

    // A new page on the same sheet (the Menu, or Preferences). The highlight
    // glides from wherever it is to `row`'s place on the new grid, unless the
    // sheet is not up yet, where it simply starts there.
    void setPage(Page p, int count, int at) {
        const bool there = phase != Phase::Hidden;
        up = false; penRow = -1;
        L = layout(style, p, count, p == Page::Menu && valueRow >= 0);
        rows = L.rows;
        row = rows ? (at < 0 ? 0 : at >= rows ? rows - 1 : at) : 0;
        chosen = -1;
        for (int i = 0; i < MaxRows; ++i) { hop[i] = 0; hopVel[i] = 0; }
        nudge[0] = nudge[1] = nudgeVel[0] = nudgeVel[1] = 0;
        if (!there || !rows) { hl.x = axisQ8(row); hl.v = 0; travelling = false; hlDip = hlDipVel = 0; }
        else { hlDir = axisQ8(row) >= hl.x ? 1 : -1; travelling = true; }
    }
    void open(Style s, Page p, int count, int at) {
        style = s;
        from = s == Style::Spring ? 1 : -1;
        phase = Phase::Hidden;
        dim = 0; way = -from; up = lifts = false; valueRow = turnRow = -1;
        setPage(p, count, at);
        panel.x = from * PanelTravel * 256; panel.v = 0;
        panelDip = panelDipVel = 0;
        press = 0;
    }
    // The panel starts in (the page is ready) / goes back where it came from.
    void enter() { if (phase == Phase::Hidden) { phase = Phase::Entering; panel.x = from * PanelTravel * 256; panel.v = 0; } }
    void leave() {
        if (phase == Phase::Hidden) return;
        phase = Phase::Leaving;
        panel.x += panelDip; panelDip = panelDipVel = 0;   // from where it is drawn
        if (from * panel.v < 0) panel.v = 0;                // a sheet still arriving turns back from rest
    }

    void gone() { phase = Phase::Hidden; up = false; dim = 0; }   // nobody sees it go

    bool lifted() const { return up; }
    // Drawn up, and here to stay: on its way out, and once it is off the screen, what lies under it speaks again.
    bool quiet() const { return up && (phase == Phase::Entering || phase == Phase::Shown); }
    int rest() const { return (up ? LiftAxis - L.axis[row] : L.base) * 256; }
    // For the pen: how far the panel stands from its full place, and the line at a row of the page (panel-local), -1: none.
    int standsAt() const { return rest() / 256; }
    // The arrow back is left, all else on the line A. The value ends at the right, so its arrow moves with the word: a finger that
    // stays where it was goes on the way it went.
    bool backArrow(int i, int x) {
        if (i != penRow || x < penX - 12 || x > penX + 12) penBack = L.backAt[i] && x >= L.backAt[i] - 12 && x < L.backAt[i] + 12;
        penRow = i; penX = x;
        return penBack;
    }
    // On the other one a finger on the arrow on goes on, and only the rest of the line is A. That arrow stays where it is.
    bool arrowOn(int i, int x) const { return i == turnRow && L.onEnd[i] && x >= L.onEnd[i] - 18 && x < L.onEnd[i] + 12; }
    int lineAt(int y) const { for (int i = 0; i < rows; ++i) if (y >= L.top(i) && y <= L.bottom(i)) return i; return -1; }
    // The value of the bar's line changes: `dir` 0 is A.
    void value(int dir) {
        if (dir) change(dir);
        choose();
        up = lifts && row == valueRow && phase != Phase::Leaving;
    }

    // A decision of the pad's owner, the VBlank it was made in (navInput's
    // judge()). Up/down move the row at once, wrapping; A records the row it
    // chose; left/right nudge a chevron.
    void step(int delta) {
        if (!rows) return;
        up = false;
        row = ((row + delta) % rows + rows) % rows;
        hlDir = delta > 0 ? 1 : -1;
        travelling = true;
        ++moves;
    }
    void choose() { chosen = row; press = 4; }
    void change(int dir) {
        const int k = dir < 0 ? 0 : 1;
        nudgeVel[k] += dir < 0 ? -NudgeKick : NudgeKick;
    }

    // One VBlank.
    void tick() {
        // The panel.
        const int stands = rest();
        if (phase == Phase::Shown && panel.x != stands) phase = Phase::Entering;
        if (phase == Phase::Entering) {
            if (panel.x != stands || panel.v != 0) {
                way = stands > panel.x ? 1 : -1;
                NavCarryMotion::glide(panel, stands, PanelShape);
                if (panel.x == stands && panel.v == 0) {
                    phase = Phase::Shown;
                    panelDipVel = (up ? 1 : way) * ContactKick;   // on into its seat, and back; drawn up it sags instead: what its edge covers stays covered
                }
            } else phase = Phase::Shown;
        } else if (phase == Phase::Leaving) {
            panel.v += from * LeaveAccel;
            panel.x += panel.v;
            if (from * panel.x >= PanelTravel * 256) { phase = Phase::Hidden; panel.x = from * PanelTravel * 256; panel.v = 0; }
        }
        if (phase == Phase::Shown || panelDip || panelDipVel) NavObject::wobble(panelDip, panelDipVel, SpringLimit);
        const int dark = dimFor(panelY(), up ? L.axis[row] - LiftAxis : 0, -L.base);
        dim += dark > dim + 2 ? 2 : dark < dim - 2 ? -2 : dark - dim;
        // The highlight.
        if (rows) {
            const int target = axisQ8(row);
            if (hl.x != target || hl.v != 0) {
                NavCarryMotion::glide(hl, target, RowShape);
                if (hl.x == target && hl.v == 0 && travelling) {
                    travelling = false;
                    if (style == Style::Spring) {
                        hlDipVel += hlDir * ContactKick;           // presses on past the row and comes back
                        hopVel[row] -= HopKick;                     // and the row's icon hops
                    }
                }
            } else travelling = false;
            NavObject::wobble(hlDip, hlDipVel, SpringLimit);
            for (int i = 0; i < MaxRows; ++i) NavObject::wobble(hop[i], hopVel[i], SpringLimit);
        }
        for (int k = 0; k < 2; ++k) NavObject::wobble(nudge[k], nudgeVel[k], SpringLimit);
        if (press) --press;
    }

    // What is drawn this frame, in whole pixels.
    int panelY() const {
        if (phase == Phase::Hidden) return -PanelTravel;
        return NavCarryMotion::px(panel.x + panelDip);
    }
    bool panelAtRest() const { return phase == Phase::Shown && panel.x == rest(); }
    int highlightAxis() const { return NavCarryMotion::px(hl.x + hlDip); }
    int iconLift(int i) const { return NavCarryMotion::px(hop[i]); }
    // Nothing will move from here on (the tests' "still").
    bool still() const {
        if (phase == Phase::Entering || phase == Phase::Leaving) return false;
        if (phase == Phase::Shown && panel.x != rest()) return false;
        if (panelDip || panelDipVel || hl.v || hlDip || hlDipVel || press) return false;
        if (rows && hl.x != axisQ8(row)) return false;
        for (int i = 0; i < MaxRows; ++i) if (hop[i] || hopVel[i]) return false;
        return !(nudge[0] || nudge[1] || nudgeVel[0] || nudgeVel[1]);
    }
    // How much of row i's capitals the band covers, 0..256 (Glide recolours by
    // it): the ten rows around the axis, which every font's capitals fill.
    int coverage(int i) const {
        const int top = L.axis[i] - 5, bottom = L.axis[i] + 5;                  // [top, bottom)
        const int a = highlightAxis();
        const int bandTop = a - L.up, bandBottom = a + L.down + 1;
        const int lo = top > bandTop ? top : bandTop, hi = bottom < bandBottom ? bottom : bandBottom;
        return hi <= lo ? 0 : (hi - lo) * 256 / 10;
    }
};

}  // namespace NavSelectSheet
