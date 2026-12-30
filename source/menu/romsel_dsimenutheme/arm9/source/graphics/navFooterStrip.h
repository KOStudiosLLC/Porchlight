#pragma once
// navFooterStrip.h - what the footer says, from the registry rows that act.
//
// Footer direction B (lane/footer-b; study: ds/lanes-20260925/footer/README.md).
// Browse keeps its footer on the bottom bar. A sheet brings its own control
// strip: it arrives with the sheet, sits where Browse's footer was, and leaves
// with it. Both obey one rule: the footer never promises a button that does
// nothing. So no hint exists on its own. Every hint names a key, and it is
// shown only while a row of the input registry (common/navShortcutTable.h)
// answers that key in the pad's current owner context, under the current
// conditions. The row's action is recorded with the hint; the host test
// (tools/host-tests/footer_strip_test.py) checks every context against the
// table and every sheet's printed row against the loop that consumes it.
//
// Plain integer C++ and std::u16string, no libnds: the console and the host
// test compile exactly this file.
//
// It draws with the menu's system font but holds none of its tables: the three
// functions below are FontGraphic.cpp's (the one place the console keeps them;
// the host test defines them from navSystemFont.h itself). And it reads the
// registry through the table it is handed: navInput.cpp's (navArbiterTable),
// so the console keeps one copy of that too, without its cite strings.
#include <algorithm>
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <string_view>
#include "navControlBar.h"
#include "../navPlace.h"
#ifndef NAVARB_NO_CITES
#define NAVARB_NO_CITES 1   // the console carries no cite strings
#endif
#include "common/navShortcutTable.h"

int navFooterTextInk(const char16_t *s, size_t n, int *left, int weight);
void navFooterTextDraw(uint8_t *buf, int w, int h, int x, int baseline, const char16_t *s, size_t n,
                       uint8_t ink, int weight);
bool navFooterTextCovers(const char16_t *s, size_t n);

namespace NavFooter {

constexpr int Slots = 4;

// One hint: one or two marks ("/ OK" is one hint), the word, and
// the registry action behind its first bound mark. `keycap` is the SELECT key,
// which is drawn, not a mark.
struct Hint {
    char16_t mark[2] = {0, 0};
    uint8_t marks = 0;
    bool keycap = false, arrow = false;   // arrow: the last mark is up or down as a plain triangle, on the bar only
    std::u16string word;
    uint16_t action = 0;
    uint8_t palette = 0;      // the sheet's own ink for this hint (FontPalette), 0 on the bar
    bool empty() const { return !marks && !keycap; }
    bool operator==(const Hint &o) const {
        return mark[0] == o.mark[0] && mark[1] == o.mark[1] && marks == o.marks && keycap == o.keycap && arrow == o.arrow &&
               word == o.word && action == o.action && palette == o.palette;
    }
    bool operator!=(const Hint &o) const { return !(*this == o); }
};
struct Strip {
    Hint slot[Slots];
    bool packs = false;    // the bar of a way back, of "Deleted" and of its question (navUndo.h): longer words may leave their places (barPack)
    int at[Slots] = {};    // ... and then stand here
    bool packed() const { return at[0] != 0; }
    bool held = false;               // Home, the waiting game's own tile: "Resume" in the middle (HomeMiddleX)
    bool operator==(const Strip &o) const {
        if (held != o.held) return false;
        for (int i = 0; i < Slots; ++i) if (slot[i] != o.slot[i]) return false;
        return true;
    }
    bool operator!=(const Strip &o) const { return !(*this == o); }
    int count() const { int n = 0; for (const auto &h : slot) n += !h.empty(); return n; }
};

// ---- Marks and the keys they stand for --------------------------------------------
inline uint32_t markKeys(char16_t m) {
    using namespace NavArb;
    switch (m) {
        case 0xE000: return KA;
        case 0xE001: return KB;
        case 0xE002: return KX;
        case 0xE003: return KY;
        case 0xE004: return KL;
        case 0xE005: return KR;
        case 0xE006: return Dpad;
        case 0xE079: return KUp;
        case 0xE07A: return KDown;
        case 0xE07B: return KLeft;
        case 0xE07C: return KRight;
        case 0xE07D: return KUp | KDown;
        case 0xE07E: return KLeft | KRight;
        default: return 0;
    }
}
inline bool isMark(char16_t c) { return markKeys(c) != 0; }

// The row of `ctx` that answers one of `keys` under `cond`, as the owner's own
// buttons press it: its action, or 0 when nothing answers. Only kinds a key
// press or hold triggers count; a chord member or a combo is not a hint.
inline uint16_t rowAction(uint32_t keys, unsigned ctx, uint32_t cond,
                          const NavArb::Row *rows, unsigned n) {
    using namespace NavArb;
    for (unsigned i = 0; i < n; ++i) {
        const Row &r = rows[i];
        if (!(r.sources & SrcPhysical) || !rowLive(r, ctx, cond)) continue;
        if (r.kind != Press && r.kind != Repeat && r.kind != Tap && r.kind != Continuous && r.kind != Hold) continue;
        if (r.keys & keys) return r.action;
    }
    return 0;
}

// A hint bound to the registry: each mark that no live row answers is taken
// away, and a hint left with no mark is no hint at all.
inline bool bind(Hint &h, unsigned ctx, uint32_t cond,
                 const NavArb::Row *rows, unsigned n) {
    uint8_t kept = 0;
    char16_t out[2] = {0, 0};
    uint16_t action = 0;
    for (int i = 0; i < h.marks; ++i) {
        const uint16_t a = rowAction(markKeys(h.mark[i]), ctx, cond, rows, n);
        if (!a) continue;
        if (!action) action = a;
        out[kept++] = h.mark[i];
    }
    h.mark[0] = out[0]; h.mark[1] = out[1]; h.marks = kept; h.action = action;
    return kept != 0;
}

// Where a hint goes on a sheet: B (back, cancel) first, then A, then Y, then
// everything else - the same order in every sheet.
inline int sheetOrder(const Hint &h) {
    const uint32_t k = markKeys(h.mark[0]);
    return k == NavArb::KB ? 0 : k == NavArb::KA ? 1 : k == NavArb::KY ? 2 : 3;
}

// ---- A sheet's printed control row -------------------------------------------------
// The row a sheet prints (its own words, in its own language) is split into
// hints: one or more marks, joined by "/" or nothing, then the words up to the
// next mark. Separators around a hint (", " and spaces) go. Words before the
// first mark are not a hint and are dropped ("SELECT/" in one translation).
// A row with no A, B, X or Y mark is not a control row. Returns how many hints.
inline int parseRow(std::u16string_view row, Hint *out, int max) {
    bool buttons = false;
    for (char16_t c : row) if (c >= 0xE000 && c <= 0xE003) buttons = true;
    if (!buttons) return 0;
    int n = 0;
    size_t i = 0;
    const auto separator = [](char16_t c) { return c == u' ' || c == u',' || c == u'　' || c == u'،' ||
                                                   c == u'‎' || c == u'‏' || c == u'\n'; };
    while (i < row.size() && !isMark(row[i])) ++i;
    while (i < row.size() && n < max) {
        Hint h;
        while (i < row.size() && (isMark(row[i]) || row[i] == u'/')) {
            if (isMark(row[i]) && h.marks < 2) h.mark[h.marks++] = row[i];
            ++i;
        }
        size_t end = i;
        while (end < row.size() && !isMark(row[end])) ++end;
        size_t a = i, b = end;
        while (a < b && separator(row[a])) ++a;
        while (b > a && (separator(row[b - 1]) || row[b - 1] == u'/')) --b;
        h.word = std::u16string(row.substr(a, b - a));
        if (h.marks) out[n++] = h;
        i = end;
    }
    return n;
}

// A sheet's strip from the hints of its printed rows, bound to the rows of
// the owner that act once the sheet is shown (FPromptShown: the strip is part
// of the page that opens that gate). Unbound hints are dropped; two hints that
// want the same place keep their printed order.
inline Strip sheetStrip(const Hint *hints, int count, unsigned ctx, uint32_t cond,
                        const NavArb::Row *rows, unsigned n) {
    Hint bound[16];
    int b = 0;
    for (int i = 0; i < count && b < 16; ++i) {
        Hint h = hints[i];
        if (bind(h, ctx, cond | NavArb::FPromptShown, rows, n)) bound[b++] = h;
    }
    Strip s;
    int used = 0;
    for (int order = 0; order < 4 && used < Slots; ++order)
        for (int i = 0; i < b && used < Slots; ++i)
            if (sheetOrder(bound[i]) == order) s.slot[used++] = bound[i];
    return s;
}

// ---- Browse, Recent and the carry: the bottom bar --------------------------------
// Three fixed places on the bar, inside the page arrows' corners (19..237).
// SELECT stays where it has always been (x 29: NAV_FOOTER_X plus the pinned
// margin). Each place is as wide as the widest thing it ever says in the bold
// weight too (footer_strip_test.py measures every one), so a word never
// pushes another sideways: "Not now" 64, "Choose" and "Details" 58, "Folders" with its arrow 59.
// The system font's capitals are 9 rows; their centre row is 4 above the
// baseline (navSystemFont.h NAV_SYSFONT_CAP_CENTRE; the host test holds them equal).
constexpr int CapCentre = 4;
constexpr int BarBaseline = NAV_BAR_AXIS + CapCentre;
constexpr int BarSlotX[3] = {NAV_FOOTER_X + NAV_FOOTER_MARGIN, 101, 168};
// Home says "Resume" in the middle on the waiting game's tile, 63 in the bold weight, and only "Close" (47) before it: that one tile's
// middle word begins here (Strip::held). Every other tile has the menu's places; in "Recently played" the first place says "Resume" there.
constexpr int HomeMiddleX = 97;
#ifdef HOME_GUEST
constexpr int BarHeldX = HomeMiddleX;                        // where the middle word's sprites begin: room for both
#else
constexpr int BarHeldX = BarSlotX[1];
#endif
constexpr int BarRight = NAV_FOOTER_X + NAV_FOOTER_W - NAV_FOOTER_MARGIN;
inline int barSlotWidth(int i, int middle = BarSlotX[1]) {
    const int x[3] = {BarSlotX[0], middle, BarSlotX[2]};
    return (i + 1 < 3 ? x[i + 1] - NAV_GROUP_GAP_MIN : BarRight) - x[i];
}

// What Browse knows about the selection (navLibrary.cpp's own gates).
enum Selection : uint8_t { SelNone, SelOpen, SelBack, SelPlay };
struct BarState {
    unsigned ctx = NavArb::CtxBrowse;
    uint32_t cond = 0;
    Selection selection = SelNone;   // navLibrarySelectionAction()
    uint32_t primary = 0;            // navLibraryPrimaryAction(): NavArb::KA, KY or 0
    bool settling = false;           // the selection changed less than SettleFrames ago
    std::u16string verb;             // Open / Back / Play, in the system font's reach
    std::u16string drop, back;       // the carry's two words (navLibraryCarryFooter)
    int down = 1;                    // the carry: Down goes with the drop (1), with the way back (-1), or is not said (0)
    NavPlace::Kind place = NavPlace::Kind::Top;   // Browse: where the row lies; Top also when B leads nowhere
    bool onlyGames = false;          // Recent: no folder waits in the row below
    std::u16string undo;             // what B takes back until the next other key (navUndo.h), empty: nothing
    std::u16string keep, remove;     // the question in place: B, and A once it counts. Another owner than Browse has the pad for it
    std::u16string gone;             // on a game in "Deleted": what X asks for
};
constexpr unsigned SettleFrames = 6;

// A bar hint is shown only while its key's live row is the action the word
// names: Up says Recent only where Up goes to Recent (outside the library it
// lifts), Y says Details only where Y opens Details.
inline Hint barHint(char16_t mark, const char16_t *word, uint16_t want, unsigned ctx, uint32_t cond,
                    const NavArb::Row *rows, unsigned n) {
    Hint h;
    h.mark[0] = mark; h.marks = 1; h.word = word;
    if (!bind(h, ctx, cond, rows, n) || h.action != want) return Hint{};
    return h;
}

// `shown`: the primary place as the bar shows it now. A step to an entry that
// offers the same thing (game to game) changes nothing there, so the neutral
// word is only for a step that would change the verb.
inline Strip barStrip(const BarState &s, const Hint *shown, const NavArb::Row *rows, unsigned n) {
    using namespace NavArb;
    Strip out;
    if (s.ctx == CtxCarry) {
        // The carry's own words (the lead's design, 2026-09-25): what A drops
        // now, and what B does. Its rows: ActCarryCancel, ActCarryDrop.
        // Down puts down what was lifted, and from the row above it goes back.
        auto word = [&](char16_t mark, const std::u16string &text, uint16_t want, bool down) {
            Hint h;
            if (text.empty()) return h;
            h.mark[0] = mark; h.mark[1] = 0xE07A; h.marks = 1 + down; h.word = text;
            if (!bind(h, s.ctx, s.cond, rows, n) || h.action != want) return Hint{};
            h.arrow = h.marks == 2;
            return h;
        };
        out.slot[0] = word(0xE001, s.back, ActCarryCancel, s.down < 0);
        out.slot[1] = word(0xE000, s.drop, ActCarryDrop, s.down > 0);
        return out;
    }
    out.packs = !s.keep.empty() || !s.undo.empty() || !s.gone.empty();
    if (!s.keep.empty()) {
        out.slot[0] = barHint(0xE001, s.keep.c_str(), ActDialogCancel, s.ctx, s.cond, rows, n);
        out.slot[1] = barHint(0xE000, s.remove.c_str(), ActDialogOk, s.ctx, s.cond, rows, n);
        return out;
    }
    if (s.ctx != CtxBrowse && s.ctx != CtxRecent) return out;
    // In a folder the way out. At the top, and in Recent, SELECT: the menu on its release (a Tap row).
    if (s.place != NavPlace::Kind::Top)
        out.slot[0] = barHint(0xE001, s.place == NavPlace::Kind::InFolders ? u"Folders" : u"Back", ActBack, s.ctx, s.cond, rows, n);
    Hint menu;
    menu.keycap = true; menu.word = u"Menu";
    menu.action = rowAction(KSelect, s.ctx, s.cond, rows, n);
    if (out.slot[0].empty() && menu.action == ActSelectMenu) out.slot[0] = menu;
    // The primary place: while the selection settles, A's neutral word, so a
    // quick run across games and folders never flickers between verbs; then
    // what Browse offers for this entry.
    if (s.selection != SelNone) {
        const uint16_t opens = s.gone.empty() ? ActActivate : ActRestore;
        Hint settled;
        if (s.primary == KY) settled = barHint(0xE003, u"Details", ActDetails, s.ctx, s.cond, rows, n);
        else if (s.primary == KA && !s.verb.empty()) settled = barHint(0xE000, s.verb.c_str(), opens, s.ctx, s.cond, rows, n);
        out.slot[1] = s.settling && !(shown && *shown == settled)
                    ? barHint(0xE000, u"Choose", opens, s.ctx, s.cond, rows, n) : settled;
    }
    // What lies there: Recent above, the folders below.
    out.slot[2] = s.ctx == CtxRecent ? barHint(0xE07A, s.onlyGames ? u"Games" : u"Folders", ActToBrowse, s.ctx, s.cond, rows, n)
                                     : barHint(0xE079, u"Recent", ActToRecent, s.ctx, s.cond, rows, n);
    out.slot[2].arrow = !out.slot[2].empty();
    if (!s.gone.empty()) out.slot[2] = barHint(0xE002, s.gone.c_str(), ActRemoveDeleted, s.ctx, s.cond, rows, n);
    if (!s.undo.empty()) { out.slot[0] = barHint(0xE001, s.undo.c_str(), ActUndo, s.ctx, s.cond, rows, n); out.slot[2] = Hint{}; }
    return out;
}

// The bar's place under a tap at x: each place answers from half a gap before
// it to half a gap before the next; the carry's long drop word runs on into
// the empty third place. -1: nothing is there.
inline int barPlaceAt(const Strip &s, int x) {
    int place = 0;
    for (int i = 1; i < 3; ++i)
        if (x >= (s.packed() ? s.at[i] : BarSlotX[i]) - NAV_GROUP_GAP_MIN / 2) place = i;
    if (place == 2 && s.slot[2].empty()) place = 1;
    return s.slot[place].empty() ? -1 : place;
}
// The keys a place's tap presses: the keycap is SELECT, a hint its first mark's.
inline uint32_t barPlaceKeys(const Strip &s, int place) {
    if (place < 0) return 0;
    const Hint &h = s.slot[place];
    return h.keycap ? NavArb::KSelect : markKeys(h.mark[0]);
}

// ---- The pen on a sheet's strip ----------------------------------------------------
// Where the strip's words were drawn, and the one key each stands for. A mark for two keys (Turn, Change) steps on; the whole pad is no button.
inline uint32_t penKey(char16_t m) {
    const uint32_t k = markKeys(m);
    return m == 0xE07E ? uint32_t(NavArb::KRight) : k & (k - 1) ? 0 : k;
}
struct Spots {
    struct Spot { int16_t left = 0, right = 0; uint32_t key = 0; } at[Slots];
    int n = 0;
    void add(int left, int right, uint32_t key) { if (key && n < Slots) at[n++] = {int16_t(left), int16_t(right), key}; }
    // A finger is wider than a letter: half the smallest gap between two words belongs to each.
    uint32_t key(int x) const {
        for (int i = 0; i < n; ++i) if (x >= at[i].left - NAV_GROUP_GAP_MIN / 2 && x < at[i].right + NAV_GROUP_GAP_MIN / 2) return at[i].key;
        return 0;
    }
};

// ---- Drawing one hint in the system font -------------------------------------------
// The SELECT keycap, exactly as fontHandler.cpp draws it (27 x 9, 3x5 letters).
inline void drawKeycap(uint8_t *buf, int w, int h, int x, int y, uint8_t ink) {
    static const uint8_t letters[6][5] = {{7,4,7,1,7}, {7,4,6,4,7}, {4,4,4,4,7},
                                          {7,4,6,4,7}, {7,4,4,4,7}, {7,2,2,2,2}};
    auto dot = [&](int px, int py) { if (px >= 0 && px < w && py >= 0 && py < h) buf[py * w + px] = ink; };
    for (int k = 2; k < 25; ++k) { dot(x + k, y); dot(x + k, y + 8); }
    for (int k = 2; k < 7; ++k) { dot(x, y + k); dot(x + 26, y + k); }
    dot(x + 1, y + 1); dot(x + 25, y + 1); dot(x + 1, y + 7); dot(x + 25, y + 7);
    for (int l = 0; l < 6; ++l)
        for (int yy = 0; yy < 5; ++yy)
            for (int xx = 0; xx < 3; ++xx)
                if (letters[l][yy] & (4 >> xx)) dot(x + 2 + l * 4 + xx, y + 2 + yy);
}

// Up or down as a plain solid triangle, 9 wide and 5 high, its middle row on the capitals' (the cross with one arm
// filled, which sheets keep, was read as "a cross" and not as a direction).
constexpr int ArrowW = 9, ArrowH = 5, ArrowGap = 4;
inline void drawArrow(uint8_t *buf, int w, int h, int x, int baseline, bool up, uint8_t ink) {
    for (int r = 0; r < ArrowH; ++r)
        for (int half = up ? r : ArrowH - 1 - r, k = -half; k <= half; ++k) {
            const int px = x + ArrowW / 2 + k, py = baseline - CapCentre - ArrowH / 2 + r;
            if (px >= 0 && px < w && py >= 0 && py < h) buf[py * w + px] = ink;
        }
}

// A bar hint's marks as the font prints them ("\uE001/\uE000"), and the
// hint as one string, the way a sheet prints it.
inline std::u16string hintMarks(const Hint &h) {
    std::u16string s;
    for (int i = 0; i < h.marks; ++i) { if (i) s += u'/'; s += h.mark[i]; }
    return s;
}
inline std::u16string hintText(const Hint &h) {
    std::u16string s = hintMarks(h);
    if (!h.word.empty()) { if (!s.empty()) s += u' '; s += h.word; }
    return s;
}
// Mark (or keycap) to word, ink to ink: one system-font word space, 5 px, as
// on every bar (navControlBar.h navMarkWordGap).
constexpr int MarkGap = 5;
// The triangle stands alone or after a button that does the same: how far in it starts.
inline int arrowAt(const Hint &h, int weight) {
    return h.marks < 2 ? 0 : navFooterTextInk(h.mark, 1, nullptr, weight) + ArrowGap;
}
inline int hintInk(const Hint &h, int weight) {
    const int lead = h.keycap ? NAV_SELECT_W : h.arrow ? arrowAt(h, weight) + ArrowW : [&] { const auto m = hintMarks(h); return navFooterTextInk(m.data(), m.size(), nullptr, weight); }();
    if (h.word.empty()) return lead;
    return lead + MarkGap + navFooterTextInk(h.word.data(), h.word.size(), nullptr, weight);
}
// The word cut with an ellipsis until the hint fits `width` (a fixed place
// never grows into its neighbour).
inline Hint fitHint(Hint h, int width, int weight) {
    while (!h.word.empty() && hintInk(h, weight) > width) {
        if (h.word.back() == u'\u2026') h.word.pop_back();
        if (h.word.empty()) break;
        h.word.pop_back();
        while (!h.word.empty() && h.word.back() == u' ') h.word.pop_back();
        if (h.word.empty()) break;
        h.word += u'\u2026';
    }
    return h;
}
// The middle place's word in the player's language, if the system font has its letters and it stands whole between its two
// neighbours; otherwise the English one, as the bar's other words are. ("Takaisin" with its button is 66 wide in the bold weight, the place 59.)
inline std::u16string barWord(char16_t mark, const std::u16string &word, const char16_t *english, int weight) {
    Hint h; h.mark[0] = mark; h.marks = 1; h.word = word;
    return !word.empty() && navFooterTextCovers(word.data(), word.size()) && hintInk(h, weight) <= barSlotWidth(1) ? word : english;
}
// Where the middle place begins on a bar whose first place says `first`: a longer word than was reckoned with there moves it over.
inline int barMiddleX(const Hint &first, int weight) {
    return first.empty() ? BarSlotX[1] : std::max(BarSlotX[1], BarSlotX[0] + hintInk(first, weight) + NAV_GROUP_GAP_MIN);
}
// A bar that packs, with a word longer than its place: all three whole, as near to their places as that lets them; only when they are too long
// together is the longest cut.
inline void barPack(Strip &s, int weight) {
    constexpr int Gap = NAV_GROUP_GAP_MIN, Room = BarRight - NAV_FOOTER_X - NAV_FOOTER_MARGIN;
    const auto ink = [&](int i) { return s.slot[i].empty() ? 0 : hintInk(s.slot[i], weight); };
    int w[3] = {ink(0), ink(1), ink(2)};
    if (!s.packs || (w[0] <= barSlotWidth(0) && barMiddleX(s.slot[0], weight) + w[1] <= (w[2] ? BarSlotX[1] + barSlotWidth(1) : BarRight) && w[2] <= barSlotWidth(2))) return;
    const auto of = [&](int i) { return w[i] ? w[i] + Gap : 0; };
    if (const int over = of(0) + of(1) + of(2) - Gap - Room; over > 0) {
        const int longest = w[0] >= w[1] && w[0] >= w[2] ? 0 : w[1] >= w[2] ? 1 : 2;
        s.slot[longest] = fitHint(s.slot[longest], w[longest] - over, weight);
        w[longest] = ink(longest);
    }
    s.at[0] = BarSlotX[0];
    s.at[2] = w[2] ? std::min(std::max(BarSlotX[2], s.at[0] + of(0) + of(1)), BarRight - w[2]) : BarRight + Gap;
    s.at[1] = std::max(s.at[0] + of(0), std::min(std::max(BarSlotX[1], s.at[0] + of(0) + Gap), s.at[2] - of(1)));   // twice the gap where there is room
}
// ... and how long that word may be: up to what the middle word leaves.
inline int barFirstWidth(const Hint &middle, int weight) {
    return std::max(barSlotWidth(0), std::min(64, BarSlotX[2] - BarSlotX[0] - 2 * NAV_GROUP_GAP_MIN - (middle.empty() ? 0 : hintInk(middle, weight))));
}
// One hint into an 8-bit buffer, its first ink at `x` (buffer coordinates),
// capitals on `baseline`; a mark's centre row and the keycap's centre row sit
// on the capitals' centre row, as on every bar.
inline void drawHint(uint8_t *buf, int w, int h, int x, int baseline, const Hint &hint, uint8_t ink, int weight) {
    int lead = 0;
    if (hint.keycap) {
        drawKeycap(buf, w, h, x, baseline - CapCentre - (NAV_SELECT_H - 1) / 2, ink);
        lead = NAV_SELECT_W;
    } else if (hint.arrow) {
        lead = arrowAt(hint, weight);
        if (lead) {
            int left = 0;
            navFooterTextInk(hint.mark, 1, &left, weight);
            navFooterTextDraw(buf, w, h, x - left, baseline, hint.mark, 1, ink, weight);
        }
        drawArrow(buf, w, h, x + lead, baseline, hint.mark[hint.marks - 1] == 0xE079, ink);
        lead += ArrowW;
    } else {
        const std::u16string m = hintMarks(hint);
        int left = 0;
        lead = navFooterTextInk(m.data(), m.size(), &left, weight);
        navFooterTextDraw(buf, w, h, x - left, baseline, m.data(), m.size(), ink, weight);
    }
    if (hint.word.empty()) return;
    int left = 0;
    navFooterTextInk(hint.word.data(), hint.word.size(), &left, weight);
    navFooterTextDraw(buf, w, h, x + lead + MarkGap - left, baseline, hint.word.data(), hint.word.size(), ink, weight);
}

}  // namespace NavFooter
