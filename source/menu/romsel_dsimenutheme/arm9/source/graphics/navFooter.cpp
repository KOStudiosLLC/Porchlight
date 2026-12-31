#include "navAhead.h"
#include "launchCard.h"
#include "navFooter.h"
#include "draw2d.h"
#include "../homeGuest/menuHome.h"
#include "navFooterStrip.h"
#include "navFooterInk.h"
#include "fontHandler.h"
#include "FontGraphic.h"
#include "navSheetLayout.h"
#include "../navLibrary.h"
#include "../navTransition.h"
#include "../navInput.h"
#include "../navSelectSheetView.h"
#include "../themeLive.h"
#include "common/homeGuestFixed.h"
#include "../navSpriteBudget.h"
#include "../fileBrowse.h"
#include "../navHistory.h"
#include "../navUndo.h"
#include "language.h"
#include "common/twlmenusettings.h"
#include "common/tonccpy.h"
#include <nds.h>
#include <gl2d.h>
#include <cstdlib>
#include <cstring>
#include <utility>

extern bool showdialogbox, dboxInFrame;
extern volatile u32 vblankCount;
extern int file_count;
extern FontGraphic *smallFont;

using NavFooter::Hint;
using NavFooter::Strip;

namespace {
bool ready = false;

// ---- The bar ------------------------------------------------------------------------
// Four 64x32 sprites a page (rows 12..31 are the bar, 172..191 on screen): the
// first place, the second place's two halves (the carry's longest drop word
// needs 128 px), the third place. Two pages in bank G; the main thread writes
// the one not on screen and the VBlank turns to it.
constexpr int Sprites = 4;
constexpr int SpriteX[Sprites] = {NAV_FOOTER_X + NAV_FOOTER_MARGIN, NavFooter::BarHeldX, NavFooter::BarHeldX + 64, 168};
constexpr int SpritePlace[Sprites] = {0, 1, 1, 2};
// A packed bar (navFooterStrip.h barPack) has its words anywhere: its four pictures stand side by side.
constexpr int packedX(int k) { return SpriteX[0] + 64 * k; }
constexpr int SpriteTop = NAV_BAR_TOP - 12;
constexpr int Rows = 20;                         // the bar's rows inside a sprite
constexpr int PageBytes = Sprites * 1024;
static_assert(2 * PageBytes <= NAV_SPRITE_MAIN_FOOTER_BYTES, "two pages fit the footer's share of bank G");
static_assert(Sprites <= NAV_SPRITE_MAIN_FOOTER_OAMS, "the footer's OAM");

Strip staged;                       // what the last staged page says
bool stagedVisible = false, haveStaged = false;
volatile int front = 0, pending = -1;
volatile bool pausedPage[2];        // of each page: a paused game's line, whose middle word begins where Home's does
volatile bool keycap = false, pendingKeycap = false;   // does SELECT's cap stand in the first place of the shown page, of the next
volatile bool visible = false, pendingVisible = false;
volatile bool packed = false, pendingPacked = false;   // how its four pictures stand
volatile unsigned pendingChanged = 0;
u32 settleAt[3] = {};               // VBlank-owned: when each place last changed on screen

u32 selectionAt = 0;
int listHold = 0;                   // the list is being read again (NavFooterListHold)
std::u16string carryDrop, carryBack;
int carryDown = 1;
Hint shownPrimary;                  // the primary place as last staged, before fitting

#ifdef NAV_AHEAD
// Browse's bar and Recent's, each as it last stood: an up/down press shows the other one in its own refresh (navFooterRide).
struct Kept { alignas(4) u8 tiles[PageBytes]; Strip strip; volatile bool whole, paused; };
Kept kept[2];
volatile int rode = -1;             // put up by the VBlank handler; `staged` has yet to hear of it
volatile bool staging = false;      // the main thread is writing the page that is not shown
#endif

alignas(4) u8 raster[64 * Rows];
alignas(4) u8 tiles[1024];

// ---- The sheet ------------------------------------------------------------------------
Strip sheet;
bool sheetCaptured = false, sheetBare = false;
std::u16string sheetRow;
int sheetRowDepth = 0;

int weight() { return smallFont ? smallFont->controlWeight() : 0; }
unsigned tableCount = 0;
const NavArb::Row *table() { return navArbiterTable(tableCount); }

u16 blend(u16 a, u16 b, unsigned num, unsigned den) {
    auto ch = [&](int s) {
        const int ca = (a >> s) & 31, cb = (b >> s) & 31;
        return (ca + (cb - ca) * (int)num / (int)den) & 31;
    };
    return (u16)(ch(0) | ch(5) << 5 | ch(10) << 10);
}

u16 tileIndex(int page, int sprite) {
    return (u16)((NAV_SPRITE_MAIN_FOOTER_BYTE + page * PageBytes + sprite * 1024) / NAV_SPRITE_UNIT);
}

// What the bar depends on. The strip is worked out again only when one of
// these changes, so a pass of Browse's loop costs a comparison.
struct Inputs {
    unsigned ctx = ~0u; uint32_t cond = 0; int selection = -2, action = -1; unsigned primary = 0;
    bool paused = false, stayed = false, recent = false, settling = false; unsigned carry = 0; int weight = -1;
    NavPlace::Kind place = NavPlace::Kind::Top; bool onlyGames = false;
    int undo = 0;   // NavUndo: a way back is offered, "Deleted", its question, its answer counts
    bool operator==(const Inputs &o) const {
        return paused == o.paused && stayed == o.stayed && ctx == o.ctx && cond == o.cond && selection == o.selection && action == o.action &&
               primary == o.primary && recent == o.recent && settling == o.settling && carry == o.carry && weight == o.weight &&
               place == o.place && onlyGames == o.onlyGames && undo == o.undo;
    }
};
Inputs lastInputs;
#if defined(HOME_GUEST) && defined(NAV_AHEAD)
Inputs madeFrom[2];                                       // what each kept bar says it of
#endif
unsigned carryVersion = 0;
constexpr bool HomeSaysDetails = false;   // Home, the third place on a game: Y Details, or as on a folder the row above or below

// Open / Back / Play, and in "Deleted" Restore / Remove, in the player's language where the bar can say it (barWord), in this weight.
const std::u16string &verbOf(NavSelectionAction action, int weight) {
    static std::u16string verbs[2][6];
    static bool ready[2] = {};
    if (!ready[weight]) {
        const char16_t *english[6] = {u"", u"Open", u"Back", u"Play", u"Restore", u"Delete"};
        for (int i = 1; i < 6; ++i)
            verbs[weight][i] = NavFooter::barWord(0xE000, FontGraphic::utf8to16(navLibraryActionLabel((NavSelectionAction)i)), english[i], weight);
        ready[weight] = true;
    }
    return verbs[weight][(int)action];
}

// The bar as it should read now, from the owner's live rows and Browse's gates.
// False: no bar (a sheet is up, or another owner has the pad). `changed`: the
// inputs moved since the strip was last worked out.
#ifdef HOME_GUEST
bool behind = false;                                      // navFooterBehindSheet: the row's bar, while a sheet still has the pad
#else
constexpr bool behind = false;
#endif
void barOf(const Inputs &in, Strip &out);
bool barNow(Strip &out, bool &changed, bool initialComplete) {
    const unsigned ctx = behind ? navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse : navArbiterContext();
    changed = false;
    if (!behind && (showdialogbox || dboxInFrame)) return false;       // a sheet brings its own strip
    if (navCancelInputActive() || (launchCardOn() && !homePageStill)) return false;   // a launch's lead-in paints its own strip there
    if (ctx != NavArb::CtxBrowse && ctx != NavArb::CtxRecent && ctx != NavArb::CtxCarry && !NavUndo::asks()) return false;
    if (navBrowseWorks()) return false;                   // "Making the change...": no key answers, so none is offered
    Inputs in;
    in.ctx = ctx;
    in.cond = navArbiterConditionBits();
#ifdef HOME_GUEST
    static uint32_t rowCond = 0;                          // what the row's keys could do, before the sheet took the pad
    if (behind) in.cond = rowCond; else if (ctx != NavArb::CtxCarry) rowCond = in.cond;
#endif
    const NavSelectionAction action = navLibrarySelectionAction();
    in.cond = (in.cond & ~(NavArb::FUndo | NavArb::FDeleted)) | (NavUndo::offered() ? NavArb::FUndo : 0) |
              (action == NavSelectionAction::Restore ? NavArb::FDeleted : 0);   // as they are now: the row's loop says them a pass later
    in.action = int(action);
    in.primary = navLibraryPrimaryAction();
    in.selection = CURPOS + PAGENUM * 40;
    in.recent = navLibraryRecent();
    if (!in.recent && ms().showDirectories) in.place = NavUndo::here() ? NavPlace::Kind::Inside : navPlaceKind();
    in.onlyGames = in.recent && navBelowOnlyGames();
#ifdef HOME_GUEST
    in.paused = homeMenuPausedSelection(); in.stayed = homeMenuStayed();
#else
    in.paused = homePageStill || (action == NavSelectionAction::Play && navTileWaits());
#endif
    if (in.selection != lastInputs.selection || in.action != lastInputs.action || in.recent != lastInputs.recent)
        selectionAt = vblankCount;
    // A hidden first Home page has no old words to transition from. Produce
    // its final action now; subsequent service calls see the same settled
    // selection, so they cannot revert it to the temporary Choose label.
    // A row that has just taken another's place was chosen, not passed: its word stands at once too.
    static unsigned turns = 0;
    if (turns != navTransitionTurns() || navTransitionActive()) { turns = navTransitionTurns(); selectionAt = vblankCount - NavFooter::SettleFrames; }
    if (initialComplete) selectionAt = vblankCount - NavFooter::SettleFrames;
    in.settling = vblankCount - selectionAt < NavFooter::SettleFrames;
    in.carry = carryVersion;
    in.weight = weight();
    in.undo = NavUndo::offered() | NavUndo::here() << 1 | NavUndo::asks() << 2 | NavUndo::counts() << 3;
    if (in == lastInputs) return true;
    lastInputs = in;
    changed = true;
    barOf(in, out);
    return true;
}
void barOf(const Inputs &in, Strip &out) {
    const unsigned ctx = in.ctx;
    const NavSelectionAction action = NavSelectionAction(in.action);
    NavFooter::BarState s;
    s.ctx = ctx; s.cond = in.cond;
    s.selection = (NavFooter::Selection)in.action;
    s.primary = in.primary;
    s.settling = in.settling;
    s.place = in.place; s.onlyGames = in.onlyGames;
    s.verb = verbOf(action, in.weight);
    s.drop = carryDrop;
    s.back = carryBack;
    s.down = carryDown;
    s.undo = NavUndo::word();
    if (NavUndo::asks()) { s.keep = FontGraphic::utf8to16(STR_FO_KEEP); s.remove = FontGraphic::utf8to16(STR_FO_HOLD_REMOVE); }
    if (action == NavSelectionAction::Restore) s.gone = verbOf(NavSelectionAction::Remove, in.weight);
    const NavArb::Row *rows = table();
    out = NavFooter::barStrip(s, &shownPrimary, rows, tableCount);
#ifdef HOME_GUEST
    if (!in.stayed && (ctx == NavArb::CtxRecent || ctx == NavArb::CtxBrowse)) {   // no held game any more: the menu's own bar
        using namespace NavArb;
        // B leads as in the menu: out of the folder, and in "Recently played" back to the game (homeGuest/menuHome.cpp takes
        // the menu's own B there). On the game's own tile A says that already, and closing it belongs there.
        if (!in.paused && in.recent) out.slot[0] = NavFooter::barHint(0xE001, u"Resume", ActToBrowse, ctx, in.cond, rows, tableCount);
        else if (in.paused || in.place == NavPlace::Kind::Top) {
            NavFooter::Hint close = NavFooter::barHint(0xE002, u"Close", ActHomeClose, ctx, in.cond, rows, tableCount);
            if (in.paused || !close.empty()) out.slot[0] = std::move(close);     // on a folder X moves it: SELECT stands there, as in the menu
        }
        if (action == NavSelectionAction::Play && in.paused) {   // any other game's tile says Play itself: Details stands here, as in the menu
            out.slot[1] = NavFooter::barHint(0xE000, u"Resume", ActActivate, ctx, in.cond, rows, tableCount);
            out.held = true;
            if (HomeSaysDetails && in.primary == KY)
                out.slot[2] = NavFooter::barHint(0xE003, u"Details", ActDetails, ctx, in.cond, rows, tableCount);
        }
    }
#else
    if (in.paused) {   // Home's line: on Home's page (homePageStill), whose X is none of this program's, and on a game that waits (fileBrowse.cpp waitingAsk)
        const auto hint = [](char16_t mark, const char16_t *word, uint16_t act) { NavFooter::Hint h; h.mark[0] = mark; h.marks = 1; h.word = word; h.action = act; return h; };
        out.slot[0] = hint(0xE002, u"Close", NavArb::ActHomeClose);
        out.slot[1] = hint(0xE000, u"Resume", NavArb::ActActivate);
        if (HomeSaysDetails && in.primary == NavArb::KY) out.slot[2] = hint(0xE003, u"Details", NavArb::ActDetails);
    }
#endif
    shownPrimary = out.slot[1];
    NavFooter::barPack(out, in.weight);
    for (int i = 0; i < 3; ++i)
        if (!out.slot[i].empty() && !out.packed())
            out.slot[i] = NavFooter::fitHint(out.slot[i], i == 0 ? NavFooter::barFirstWidth(out.slot[1], in.weight) :
                NavFooter::barSlotWidth(i, in.paused ? NavFooter::HomeMiddleX : NavFooter::BarSlotX[1]) +
                (i == 1 && out.slot[2].empty() ? NavFooter::BarRight - NavFooter::BarSlotX[2] + NAV_GROUP_GAP_MIN : 0), in.weight);
}

// One sprite of the bar, into `tiles`.
void drawSprite(const Strip &next, int k, int w) {
    const int baseline = NavFooter::BarBaseline - NAV_BAR_TOP;   // in raster rows
    memset(raster, 0, sizeof(raster));
    for (int place = 0; place < 3; ++place) {
        const Hint &h = next.slot[place];
        if (h.empty() || (!next.packed() && place != SpritePlace[k])) continue;
        const int at = next.packed() ? next.at[place] : place != 1 ? NavFooter::BarSlotX[place] : next.held ? NavFooter::HomeMiddleX : NavFooter::barMiddleX(next.slot[0], w);
        NavFooter::drawHint(raster, 64, Rows, at - (next.packed() ? packedX(k) : SpriteX[k]), baseline, h, (u8)(1 + place), w);
    }
    memset(tiles, 0, sizeof(tiles));
    for (int y = 0; y < Rows; ++y) {
        const int sy = y + 12;
        for (int x = 0; x < 64; x += 2) {
            const int at = ((sy / 8) * 8 + x / 8) * 32 + (sy % 8) * 4 + (x % 8) / 2;
            tiles[at] = (u8)(raster[y * 64 + x] | raster[y * 64 + x + 1] << 4);
        }
    }
}

void stage(const Strip &next, bool show, bool initialComplete = false) {
    unsigned changed = 0;
    for (int i = 0; i < 3; ++i)
        if (!haveStaged || next.slot[i] != staged.slot[i] || (show && !stagedVisible)) changed |= 1u << i;
    int irq = enterCriticalSection();
    pending = -1;
    const int back = front ^ 1;
    leaveCriticalSection(irq);
#ifdef NAV_AHEAD
    staging = true;
    const unsigned ctx = behind ? lastInputs.ctx : navArbiterContext();   // (behind a sheet the pad is still the sheet's)
    Kept *keep = show && !lastInputs.settling && !NavUndo::offered() && (ctx == NavArb::CtxBrowse || ctx == NavArb::CtxRecent) ? &kept[navLibraryRecent()] : nullptr;
    if (keep) keep->whole = false;
#endif
    if (show) {
        const int w = weight();
        pausedPage[back] = lastInputs.paused;
#ifdef NAV_AHEAD
        if (keep) keep->paused = lastInputs.paused;
#endif
        for (int k = 0; k < Sprites; ++k) {
            drawSprite(next, k, w);
            tonccpy((u8 *)SPRITE_GFX + NAV_SPRITE_MAIN_FOOTER_BYTE + back * PageBytes + k * 1024, tiles, sizeof(tiles));
#ifdef NAV_AHEAD
            if (keep) memcpy(keep->tiles + k * 1024, tiles, sizeof(tiles));
#endif
        }
    }
    staged = next; stagedVisible = show; haveStaged = true;
    irq = enterCriticalSection();
    if (initialComplete) {
        for (int i = 0; i < 3; ++i) settleAt[i] = vblankCount - NavFooter::SettleFrames;
    }
    pendingChanged = initialComplete ? 0u : changed;
    pendingVisible = show;
    pendingPacked = next.packed();
    pendingKeycap = next.slot[0].keycap;
    pending = back;
#ifdef NAV_AHEAD
    staging = false;
#endif
    leaveCriticalSection(irq);
#ifdef NAV_AHEAD
    if (keep) {
        keep->strip = next; keep->whole = true;
#ifdef HOME_GUEST
        madeFrom[navLibraryRecent()] = lastInputs;
#endif
    }
#endif
}

void hideOam() {
    for (int k = 0; k < Sprites; ++k) OAM[(NAV_SPRITE_MAIN_FOOTER_OAM + k) * 4] = ATTR0_DISABLED;
}

// Where a sheet's hints go: the first at the strip's left, the last ending at
// its right, the rest spaced evenly between - ink to ink, as the bars are.
// Too many words for the strip: equal columns, each word cut to its column.
NavFooter::Spots spots;
void placeSheet(std::list<TextEntry> &text) {
    NavFooter::Spots placed;
    constexpr int L = NavSheet::Left + 4, R = NavSheet::Right - 4;
    std::u16string words[NavFooter::Slots];
    int ink[NavFooter::Slots] = {}, left[NavFooter::Slots] = {}, n = 0, sum = 0;
    const Hint *hints[NavFooter::Slots] = {};
    for (const auto &h : sheet.slot) {
        if (h.empty()) continue;
        hints[n] = &h;
        words[n] = NavFooter::hintText(h);
        ink[n] = calcSmallFontInk(words[n], &left[n]);
        sum += ink[n];
        ++n;
    }
    if (!n) return;
    // Right to left: the same order read from the other edge (B at the right).
    if (ms().rtl())
        for (int i = 0, j = n - 1; i < j; ++i, --j) {
            std::swap(words[i], words[j]); std::swap(ink[i], ink[j]); std::swap(left[i], left[j]); std::swap(hints[i], hints[j]);
        }
    const bool columns = n > 1 && (R - L - sum) / (n - 1) < NAV_GROUP_GAP_MIN;
    const int column = (R - L) / n;
    int x = L;
    for (int i = 0; i < n; ++i) {
        if (columns) {
            x = L + i * column;
            Hint cut = *hints[i];
            while (!cut.word.empty() && calcSmallFontInk(NavFooter::hintText(cut), nullptr) > column - NAV_GROUP_GAP_MIN) {
                if (cut.word.back() == u'…') cut.word.pop_back();
                if (!cut.word.empty()) cut.word.pop_back();
                cut.word += u'…';
                if (cut.word == u"…") break;
            }
            words[i] = NavFooter::hintText(cut);
            ink[i] = calcSmallFontInk(words[i], &left[i]);
        } else if (n > 1 && i == n - 1) x = R - ink[i];
        text.emplace_back(false, x - left[i], smallFontBarY(), std::u16string_view(words[i]), Alignment::left,
                          (FontPalette)hints[i]->palette);
        text.back().control = true;
        placed.add(x, x + ink[i], NavFooter::penKey(hints[i]->mark[0]));
        if (!columns && n > 1) x += ink[i] + (R - L - sum) / (n - 1);
    }
    if (navTextAheadSheet()) return;   // drawn in store: it is not the page that stands
    const int irq = enterCriticalSection();
    spots = placed;
    leaveCriticalSection(irq);
}
}  // namespace

// Bank G is the bottom screen's sprite memory once navFxInit() has mapped it;
// the library's own gate (DSi theme, both screens) is read where it is needed,
// so a theme chosen after the video setup is honoured.
bool navFooterEnabled() { return ready && navLibraryEnabled(); }

void navFooterInit() {
    ready = true;
    haveStaged = false; stagedVisible = false; visible = pendingVisible = false; pending = -1;
    hideOam();
}

void navFooterThemeCame() {
    lastInputs = Inputs{};
    haveStaged = false;             // the same words, in other letters
#ifdef NAV_AHEAD
    const int irq = enterCriticalSection();
    kept[0].whole = kept[1].whole = false;
    leaveCriticalSection(irq);
#endif
}

void navFooterCarry(const char *drop, const char *back, int down) {
    carryDown = down;
    carryDrop = drop ? FontGraphic::utf8to16(drop) : std::u16string();
    carryBack = back ? FontGraphic::utf8to16(back) : std::u16string();
    ++carryVersion;
}

NavFooterListHold::NavFooterListHold() { ++listHold; }
NavFooterListHold::~NavFooterListHold() { --listHold; }
NavFooterListFree::NavFooterListFree() { --listHold; }
NavFooterListFree::~NavFooterListFree() { ++listHold; }

#ifdef NAV_AHEAD
void navFooterKeep() {
    if (!navFooterEnabled()) return;
    Kept &keep = kept[navLibraryRecent()];
    const Hint primary = shownPrimary;
    Strip next;
    bool changed = false;
    lastInputs = Inputs{};
    if (barNow(next, changed, true) && next.count()) {
        keep.whole = false;
        const int w = weight();
        for (int k = 0; k < Sprites; ++k) { drawSprite(next, k, w); memcpy(keep.tiles + k * 1024, tiles, sizeof(tiles)); }
        keep.strip = next; keep.paused = lastInputs.paused; keep.whole = true;
#ifdef HOME_GUEST
        madeFrom[navLibraryRecent()] = lastInputs;
#endif
    }
    shownPrimary = primary; lastInputs = Inputs{};
}
// Recent's bar names the row below. That row can become another kind while Recent is away: its copy must say so before it is shown.
void navFooterBelow(bool onlyGames) {
    Kept &keep = kept[1];
    Hint &down = keep.strip.slot[2];
    const std::u16string word = onlyGames ? u"Games" : u"Folders";
    if (!keep.whole || down.empty() || down.word == word) return;
    keep.whole = false;
    down.word = word;
    drawSprite(keep.strip, Sprites - 1, weight());
    memcpy(keep.tiles + (Sprites - 1) * 1024, tiles, sizeof(tiles));
    keep.whole = true;
}
void navFooterRide(int view) {
    if (!ready || staging || !visible || !kept[view].whole) return;
    const int back = front ^ 1;
    tonccpy((u8 *)SPRITE_GFX + NAV_SPRITE_MAIN_FOOTER_BYTE + back * PageBytes, kept[view].tiles, PageBytes);
    pausedPage[back] = kept[view].paused;
    front = back; pending = -1; rode = view;
    keycap = kept[view].strip.slot[0].keycap;
    packed = kept[view].strip.packed();
    for (auto &at : settleAt) at = vblankCount - NavFooter::SettleFrames;
}
#endif
#ifdef HOME_GUEST
void navFooterBehindSheet() {
    if (!navFooterEnabled()) return;
#ifdef NAV_AHEAD
    const int away = navLibraryRecent() ^ 1;
    const bool had = kept[away].whole;
    kept[0].whole = kept[1].whole = false;
#endif
    Strip next;
    bool changed = false;
    lastInputs = Inputs{};
    behind = true;
    if (barNow(next, changed, true) && next.count()) stage(next, true, true);
    behind = false;
#ifdef NAV_AHEAD
    // The other row's too, for the same tile of it: the first way there after the Close shows its own bar at once, like every other.
    if (had && homeMenuStayed()) {
        Inputs in = madeFrom[away];
        in.paused = in.settling = false; in.stayed = true; in.onlyGames = away && navBelowOnlyGames(); in.weight = weight();
        const Hint primary = shownPrimary;
        barOf(in, next);
        shownPrimary = primary;
        for (int k = 0; k < Sprites; ++k) { drawSprite(next, k, in.weight); memcpy(kept[away].tiles + k * 1024, tiles, sizeof(tiles)); }
        kept[away].strip = next; kept[away].whole = true;
    }
#endif
}
#endif
static bool withRow = false;
void navFooterWithRow() { withRow = true; navFooterService(); withRow = false; }
static volatile bool aside = false;
void navFooterAside(bool on) { aside = on; }
void navFooterRowWaits(bool waits) {
    extern bool displayGameIcons; extern void navSheetUnderAside(bool);
    displayGameIcons = !waits; aside = waits; navSheetUnderAside(waits);
}
void navFooterRows(u8 *rows) {
    if (!ready || !visible || aside) return;
    for (int k = 0; k < Sprites; ++k) {
        const u8 *const t = (const u8 *)SPRITE_GFX + NAV_SPRITE_MAIN_FOOTER_BYTE + front * PageBytes + k * 1024;
        const int home = homePageStill && !packed && SpritePlace[k] == 1 ? NavFooter::HomeMiddleX - NavFooter::BarSlotX[1] : 0, left = (packed ? packedX(k) : SpriteX[k]) + home;
        for (int y = 0; y < Rows; ++y) for (int x = 0, r = y + NAV_BAR_TOP - SpriteTop; x < 64; ++x)
            if (left + x < 256 && (t[(r >> 3) * 256 + (x >> 3) * 32 + (r & 7) * 4 + ((x & 7) >> 1)] >> ((x & 1) * 4) & 15)) rows[y * 256 + left + x] = 4 * (int)FontPalette::navFooter + 3;
    }
}
void navFooterService(bool initialComplete) {
    if (aside) return;
    if (listHold) return;                   // the list is being read again: its count is not final
    if (navTransitionRowComing() && !withRow) return;   // the hints on screen are those of the title on screen
    // A sheet's opaque panel covers the existing bar. Keep that complete bar
    // underneath so dismissal exposes it in the same frame as Browse.
    static u32 sheetVb = 0;
#ifdef NAV_AHEAD
    if (rode >= 0 && rode != navLibraryRecent()) return;   // the menu itself has yet to go to the view on screen
    if (rode >= 0) {
        const int irq = enterCriticalSection();
        const int view = rode; rode = -1;
        leaveCriticalSection(irq);
        staged = kept[view].strip; stagedVisible = haveStaged = true;
        lastInputs.carry = ~0u;             // whatever it was worked out from, look again
    }
#endif
    const bool sheetUp = showdialogbox || dboxInFrame;
    if (sheetUp) sheetVb = vblankCount;
    // Drawn up to one line, the sheet leaves the row in full light, and none of this bar's keys answer: it is out of sight then
    // (navFooterVBlank) and comes with the refresh in which the sheet goes. The tile has another place: its words do not settle anew.
    // Nor do those of a bar that was away (a question, a sheet of its own): nobody ran past a tile meanwhile.
    static bool comesBack = false;
    if (navSelectViewLifted()) comesBack = true;
    if (navSelectViewRetainsBrowseBar() || (sheetUp && haveStaged && stagedVisible)) return;
    if (!navFooterEnabled()) return;
    const unsigned ctx = navArbiterContext();
	// Keep the outgoing hints through the complete row slide. The arbiter
	// changes to Browse/Recent before the frozen row has left the screen, so
	// its context alone would switch the footer onto the wrong visible row.
	bool turning = ctx == NavArb::CtxTransition;
#ifndef NAV_AHEAD
	turning = turning || navTransitionActive();
#endif
	if (turning && !showdialogbox && !dboxInFrame) return;
    // Gone from the screen a little before its owner hands the pad back: the bar stands through that too.
    if (vblankCount - sheetVb < 20 && !sheetUp && haveStaged && stagedVisible && !navCancelInputActive()
        && ctx != NavArb::CtxBrowse && ctx != NavArb::CtxRecent && ctx != NavArb::CtxCarry) return;
    Strip next;
    bool changed = false;
    const bool bar = barNow(next, changed, initialComplete || comesBack);
    comesBack = !bar;
    if (!bar) {
        lastInputs = Inputs{};                  // coming back is a change
        if (!haveStaged || stagedVisible) stage(Strip{}, false);
        return;
    }
    if (!changed) return;
    const bool show = next.count() > 0;
    if (!haveStaged || show != stagedVisible || (show && next != staged)) stage(next, show, initialComplete);
#ifdef NAV_AHEAD
    else if (show && !lastInputs.settling && !NavUndo::offered() && (ctx == NavArb::CtxBrowse || ctx == NavArb::CtxRecent)) {
        // Nothing to write, the other row had left the same words here. This row's own copy must say them too, or the next
        // up/down press puts up what it said before.
        Kept &keep = kept[navLibraryRecent()];
        const int irq = enterCriticalSection();
        const bool stale = rode < 0 && !(keep.whole && keep.strip == next);
        if (stale) keep.whole = false;
        const int page = pending >= 0 ? pending : front;
        leaveCriticalSection(irq);
        if (stale) {
            memcpy(keep.tiles, (const u8 *)SPRITE_GFX + NAV_SPRITE_MAIN_FOOTER_BYTE + page * PageBytes, PageBytes);
            keep.strip = next; keep.paused = lastInputs.paused; keep.whole = true;
        }
#ifdef HOME_GUEST
        madeFrom[navLibraryRecent()] = lastInputs;   // the same words of another tile: after a Close they can differ
#endif
    }
#endif
}

#ifndef HOME_GUEST
void navFooterAway() {
    if (!navFooterEnabled()) return;
    lastInputs = Inputs{};
#ifdef NAV_AHEAD
    for (Kept &keep : kept) keep.whole = false;
#endif
    if (!haveStaged || stagedVisible) stage(Strip{}, false);
}
#endif

bool navFooterCommitted() {
    if (!navFooterEnabled()) return true;
    if (!haveStaged || pending >= 0 || lastInputs.settling) return false;
    if (visible != stagedVisible) return false;
    if (visible) {
        for (int i = 0; i < 3; ++i)
            if (vblankCount - settleAt[i] < NavFooter::SettleFrames) return false;
    }
    return true;
}

// A place whose words change fades in, but not where nobody sees it (another theme, under closed screens), nor at an up/down slide: at every press it blinked.
static u32 settleFrom() { return vblankCount - (navTransitionActive() || HG_GUEST_VALUE(themeLiveUnder(), false) ? NavFooter::SettleFrames : 0); }
void navFooterVBlank() {
    if (!ready) return;
    if (pending >= 0) {
        front = pending;
        pending = -1;
        keycap = pendingKeycap;
        packed = pendingPacked;
        visible = pendingVisible;
        for (int i = 0; i < 3; ++i)
            if (pendingChanged & (1u << i)) settleAt[i] = settleFrom();
    }
    static bool quiet = false;                                     // (put aside for a manual's page: it is there again at once, not faded in anew)
    if (!visible || aside || navSelectViewQuietShown()) { quiet = visible && !aside; hideOam(); return; }
    if (quiet) { quiet = false; for (u32 &at : settleAt) at = settleFrom(); }
    // The bar's own ink (navFooterInk.h, BG entries 44..47): a place that
    // changed starts at the ramp's faint step and reaches full ink in six frames.
    const int slot = 4 * (int)FontPalette::navFooter;
    const u16 faint = BG_PALETTE[slot + 1], full = BG_PALETTE[slot + 3];
    for (int i = 0; i < 3; ++i) {
        const u32 age = vblankCount - settleAt[i];
        SPRITE_PALETTE[NAV_SPRITE_MAIN_FOOTER_PALETTE * 16 + 1 + i] =
            age >= NavFooter::SettleFrames ? full : blend(faint, full, age, NavFooter::SettleFrames);
    }
    for (int k = 0; k < Sprites; ++k) {
        u16 *o = (u16 *)&OAM[(NAV_SPRITE_MAIN_FOOTER_OAM + k) * 4];
        const int pressed = k == 0 && keycap && navSelectViewKeyPressed() ? 1 : 0;   // the keycap only: in a folder B stands there
        const int home = (homePageStill || pausedPage[front]) && !packed && SpritePlace[k] == 1 ? NavFooter::HomeMiddleX - NavFooter::BarHeldX : 0;   // (0 in Home itself)
        o[0] = ATTR0_WIDE | ATTR0_COLOR_16 | ((SpriteTop + pressed) & 255);
        o[1] = ATTR1_SIZE_64 | (((packed ? packedX(k) : SpriteX[k]) + home) & 511);
        o[2] = ATTR2_PRIORITY(2) | ATTR2_PALETTE(NAV_SPRITE_MAIN_FOOTER_PALETTE) | tileIndex(front, k);
    }
}

unsigned navFooterTouch(int x) {
    if (!navFooterEnabled() || !stagedVisible) return 0;
    // NavArb's key bits are libnds's (navInput.cpp pins them).
    return NavFooter::barPlaceKeys(staged, NavFooter::barPlaceAt(staged, x));
}

static int aheadContext = -1;
void navFooterSheetCapture(std::list<TextEntry> &text) {
    sheetCaptured = false;
    if (!navFooterEnabled() || !(showdialogbox || navTextAheadSheet())) return;
    Hint hints[12];
    int n = 0;
    for (auto it = text.begin(); it != text.end();) {
        if (it->large || it->selectButton || it->y < 150) { ++it; continue; }
        Hint row[8];
        const int k = NavFooter::parseRow(it->message, row, 8);
        if (!k) { ++it; continue; }
        for (int i = 0; i < k && n < 12; ++i) { row[i].palette = (uint8_t)it->palette; hints[n++] = row[i]; }
        it = text.erase(it);
    }
    if (sheetRowDepth) {
        Hint row[8];
        const int k = NavFooter::parseRow(sheetRow, row, 8);
        for (int i = 0; i < k && n < 12; ++i) { row[i].palette = (uint8_t)FontPalette::dialog; hints[n++] = row[i]; }
    }
    if (!n) return;
    const NavArb::Row *rows = table();
    sheet = NavFooter::sheetStrip(hints, n, aheadContext >= 0 ? unsigned(aheadContext) : navArbiterContext(), navArbiterConditionBits(), rows, tableCount);
    sheetCaptured = true; if (aheadContext < 0) sheetBare = false;
}

void navFooterSheetPlace(std::list<TextEntry> &text) {
    if (sheetCaptured) placeSheet(text);
}

void navFooterSheetWiped() {
    if (navTextAheadSheet()) return;
    const int irq = enterCriticalSection();
    spots.n = 0;
    leaveCriticalSection(irq);
}
unsigned navFooterSheetTouch(int x, int y) {
    extern bool dboxInFrame, dboxStopped;
    if (!navFooterEnabled() || !showdialogbox) return 0;
#if NAV_SELECT_SHEET
    if (navSelectViewActive()) return navSelectViewTouch(x, y);
#endif
    return dboxInFrame && dboxStopped && !sheetBare && y >= NAV_BAR_TOP - 2 ? spots.key(x) : 0;
}

void navFooterSheetBare(bool bare) { sheetBare = bare; }
void navFooterAheadContext(int context) { aheadContext = context; }

bool navFooterSheetActive() { return navFooterEnabled() && showdialogbox; }

void navFooterDrawPanel(int panelY) {
    if (!navFooterEnabled()) return;
#if NAV_SELECT_SHEET
    if (navSelectViewActive()) {
        const u16 paper = navSelectViewPaper();
        if (!navSheetGoesOn()) d2Box(NavSheet::Left, panelY + NAV_BAR_TOP - 2, NavSheet::Right - 1, panelY + NAV_BAR_BOTTOM, paper);
        d2Box(NavSheet::Left + 4, panelY + NAV_BAR_TOP - 2, NavSheet::Right - 5, panelY + NAV_BAR_TOP - 2,
                    NavSelectSheet::mix(paper, BG_PALETTE[15], 1, 4));
        return;
    }
#endif
    // The strip's paper: the sheet's own colour carried down over its lower edge,
    // with a keyline between the sheet's body and its controls. The letters are the theme's for its sheet (BG entry 15);
    // where even that sheet is too close to them, white or black, whichever is farther.
    const u16 ink = BG_PALETTE[15] & 0x7fff;
    u16 paper = navSheetPaper();
    const bool clash = std::abs(nav_ink_luma601(ink) - nav_ink_luma601(paper)) < NAV_FOOTER_CONTRAST_FLOOR;
    if (clash) paper = nav_ink_luma601(ink) < 128 ? 0x7fff : 0;
    if (clash || !navSheetGoesOn()) d2Box(NavSheet::Left, panelY + NAV_BAR_TOP - 2, NavSheet::Right - 1, panelY + NAV_BAR_BOTTOM, paper);
    if (!sheetBare) d2Box(NavSheet::Left + 4, panelY + NAV_BAR_TOP - 2, NavSheet::Right - 5, panelY + NAV_BAR_TOP - 2,
                          paper == 0x7fff ? RGB15(23, 25, 28) : NavSelectSheet::mix(paper, ink, 1, 4));
}

#if QUICK_SWAP && defined(HOME_GUEST)
void navFooterPanelInto(unsigned short *dots) {
    const u16 ink = BG_PALETTE[15] & 0x7fff; u16 paper = navSheetPaper();
    const bool clash = std::abs(nav_ink_luma601(ink) - nav_ink_luma601(paper)) < NAV_FOOTER_CONTRAST_FLOOR;
    if (clash) paper = nav_ink_luma601(ink) < 128 ? 0x7fff : 0;
    if (clash || !navSheetGoesOn()) for (int y = NAV_BAR_TOP - 2; y <= NAV_BAR_BOTTOM; ++y) for (int x = NavSheet::Left; x < NavSheet::Right; ++x) dots[y * 256 + x] = paper | 0x8000;
    for (int x = NavSheet::Left + 4; x <= NavSheet::Right - 5; ++x) dots[(NAV_BAR_TOP - 2) * 256 + x] = (paper == 0x7fff ? RGB15(23, 25, 28) : NavSelectSheet::mix(paper, ink, 1, 4)) | 0x8000;
}
#endif

NavFooterSheetRow::NavFooterSheetRow(std::u16string_view row) { sheetRow = std::u16string(row); ++sheetRowDepth; }
NavFooterSheetRow::~NavFooterSheetRow() { if (--sheetRowDepth == 0) sheetRow.clear(); }
