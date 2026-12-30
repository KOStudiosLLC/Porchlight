#include "navAhead.h"
#include "navSheetText.h"
#include "draw2d.h"
#include "navFooter.h"
#include "navSheetLayout.h"
#include "../navSelectSheetView.h"
#include "FontGraphic.h"
#include "fontHandler.h"
#include "common/twlmenusettings.h"
#include "common/tonccpy.h"
#include <nds.h>
#include "common/homeGuestFixed.h"
#include "myDSiMode.h"
#include "../overviewScroll.h"
#include <cstring>
#include <new>

extern bool showdialogbox, dboxStopped, dbox_showIcon, dbox_iconUp;
extern float dbox_Ypos;
extern void bgOperations(bool);
#ifdef HOME_GUEST
extern void homeEndingStep();             // homeEnding.cpp: nothing to do but while a question stands
#endif
extern volatile u32 vblankCount;

namespace {
// Two text pages; the screen shows `front`, the main thread writes the other.
// On hardware they are the plain text layer's two tile sets (draw2d.h: no
// rotation layer, so no reference point to latch); in the Home guest they are
// the virtual engine's two 8-bit bitmaps, numbered as the old layout was.
constexpr int pageA = 6, pageB = 10;
#ifndef HG_PAINTED
constexpr int layerPage(int page) { return page == pageA ? D2TextPageA : D2TextPageB; }
#endif
volatile int front = pageA, pending = -1;
volatile bool pendingModal = false, ready = false, frontModal = false;
// While the start's scene stands over the menu there is one page alone (draw2d.cpp, TEXT_PAGE), and it counts as the first. Were the
// two still taken in turn, the menu could take the page on the screen for the hidden one once the scene is gone, and write it in full view.
int hiddenPage() {
#ifdef START_PICTURE
    if (startPictureUp) return pageA;
#endif
    return front == pageA ? pageB : pageA;
}
volatile int submittedY = -192;
volatile bool submittedVisible = false;
bool presenting = false;
bool blankSafe = false;
int appliedY = 0;
volatile unsigned lateBlanks = 0;
// The scroll is written by the handler that shows the panel it belongs to
// (the drawing is committed there too, draw2d.h), never by a DMA: the latch is
// a plain word that nothing reads.
volatile u32 hgScrollLatch;
volatile u32 *const scrollLatch = &hgScrollLatch;
bool scrollDma = false;
// What the last publication carried (navPresentTextIfChanged).
bool published = false, publishedModal = false;
bool holding = false; int heldBack = -1;   // navTextHold
int laidPage = -1, laidTop = -1, laidBottom;   // navPresentTextRows(later): laid and not released; or the first time, when the whole page goes: at the release
// The words of the page a sheet covers (draw2d.h): behind the sheet from its first frame on, until the page's own are back. A
// caller that clears the page before it draws it again shows no empty one between.
volatile bool underReady = false, underOn = false, underNext = false, pendingInk = false;
volatile int underLeft = 0;
constexpr int UnderAfter = 15;
volatile bool underStale = true, publishing = false;   // the words behind are not those of the page on the screen (any more)
bool movingTheme() {
    return ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL;
}
}

void navSheetUnderAside(bool aside) { const int irq = enterCriticalSection(); if (underOn) d2UnderShow(!aside); leaveCriticalSection(irq); }
void navSheetUnderDrop() {
    underStale = true;
    underNext = false;
#ifndef HG_PAINTED
    if (underOn) { d2UnderShow(false); underOn = false; }
#endif
}
void navSheetUnderNext(const u8 *page) {
    // Still seen (a row laid before the sheet drawn up was on the screen): they go in a blank, not half-way down a picture.
    if (underOn) swiWaitForVBlank();
    const int irq = enterCriticalSection();
    navSheetUnderDrop();
    leaveCriticalSection(irq);
#ifndef HG_PAINTED
    underNext = d2UnderTake(page);
#endif
}
void navSheetUnderSeen(bool seen) {
#ifndef HG_PAINTED
    if (seen && underNext) { underNext = false; underLeft = UnderAfter; d2UnderShow(true); underOn = true; }
    else if (!seen && underOn) { d2UnderShow(false); underOn = false; underStale = true; }
#endif
}
// THE WORDS OF A SHEET THAT SCROLL. They used to be written anew for every step by the page's own loop, which also draws the
// box: eleven refreshes from the press to the first move, and then one step in five. Now they are written once, into a strip of
// two bits a dot, and the vertical blank that reads the pad puts the rows in view on the page it shows (about ten lines' time).
#ifndef HG_PAINTED
namespace {
constexpr int BodyWords = 54;                 // 216 dots from column 20, four to a byte
NavSheetBody body;
u8 *bodyRows = nullptr;
u32 bodyInk[2][256];                          // four dots in their own ink, and in that of a line cut off at the foot
OverviewScroll bodyMotion(0, 1, 0);
volatile bool bodyRuns = false;
volatile int bodyAt = 0;
int bodyDone = 0, bodyPage = -1, bodyShown = -1;

__attribute__((target("arm"), optimize("O2"))) void bodyPut(int page, int scroll) {
    const u8 *row = bodyRows + scroll * BodyWords;
    int line = scroll / body.line, in = scroll % body.line;
    const int view = body.bottom - body.top, thumb = std::max(8, view * view / (view + body.most)), thumbTop = body.top + scroll * (view - thumb) / body.most;
    u32 *const tiles = static_cast<u32 *>(d2TextTiles(page, body.top, body.bottom));
    for (int y = body.top; y < body.bottom; ++y) {
        const u32 *const ink = bodyInk[body.top + line * body.line + body.height - scroll > body.bottom];
        u32 *dst = tiles + (y >> 3) * 32 * 16 + (y & 7) * 2 + 2 * 16 + 1;   // column 20
        *dst = ink[*row++]; dst += 15;
        for (int t = 0; t < 26; ++t, dst += 16, row += 2) { dst[0] = ink[row[0]]; dst[1] = ink[row[1]]; }
        dst[0] = ink[*row++];
        dst[1] = body.muted + (y >= thumbTop && y < thumbTop + thumb ? 3 : 1);
        if (++in == body.line) { in = 0; ++line; }
    }
}
void bodyVBlank() {
    if (!bodyRuns || !frontModal) return;
    const unsigned keys = ~REG_KEYINPUT;
    const int way = keys & KEY_SELECT ? 0 : (keys & KEY_DOWN ? 1 : 0) - (keys & KEY_UP ? 1 : 0);
    const int at = bodyAt = bodyMotion.update(way, vblankCount), page = d2TextShown();
    if (at == bodyShown && page == bodyPage) return;
    if (bodyDone < body.lines && bodyDone * body.line < at + body.bottom - body.top) return;   // the page's own words stand until the strip has them
    bodyPut(page, at); bodyShown = at; bodyPage = page;
}
}
bool navSheetBodyBegin(const NavSheetBody &shape) {
    navSheetBodyEnd();
    if (shape.most <= 0 || !movingTheme()) return false;
    body = shape;
    if (!(bodyRows = new (std::nothrow) u8[(body.lines * body.line + body.bottom - body.top) * BodyWords]())) return false;
    for (int set = 0; set < 2; ++set) for (int four = 0; four < 256; ++four) {
        u32 dots = 0;
        for (int i = 0; i < 4; ++i) if (const u32 ink = four >> (2 * i) & 3) dots |= ((set ? body.muted : body.ink) + ink) << (8 * i);
        bodyInk[set][four] = dots;
    }
    bodyMotion = OverviewScroll(body.most, body.line, vblankCount);
    bodyMotion.limit(0);
    bodyAt = bodyDone = 0; bodyPage = bodyShown = -1;
    return true;
}
int navSheetBodyNext() { return bodyRows && bodyDone < body.lines ? bodyDone : -1; }
void navSheetBodyLine(const u8 *page) {
    u8 *out = bodyRows + bodyDone * body.line * BodyWords;
    for (int y = 0; y < body.line; ++y) {
        const u8 *in = page + y * 256 + 20;
        for (int i = 0; i < BodyWords; ++i, in += 4) *out++ = (in[0] & 3) | (in[1] & 3) << 2 | (in[2] & 3) << 4 | (in[3] & 3) << 6;
    }
    ++bodyDone;
    const int irq = enterCriticalSection();
    bodyMotion.limit(bodyDone == body.lines ? body.most : std::min(body.most, bodyDone * body.line - (body.bottom - body.top)));
    leaveCriticalSection(irq);
}
bool navSheetBodyRun(bool on) {
    if (!bodyRows) return false;
    if (on == bodyRuns) return true;
    const int irq = enterCriticalSection();
    if (!on || (pending < 0 && !publishing)) {   // not while another page still stands
        bodyMotion.suspend(vblankCount);
        if (on) bodyPage = -1;
        bodyRuns = on;
    }
    leaveCriticalSection(irq);
    return true;
}
int navSheetBodyAt() { return bodyAt; }
void navSheetBodyEnd() { bodyRuns = false; delete[] bodyRows; bodyRows = nullptr; }
#else
static void bodyVBlank() {}
bool navSheetBodyBegin(const NavSheetBody &) { return false; }
int navSheetBodyNext() { return -1; }
void navSheetBodyLine(const u8 *) {}
bool navSheetBodyRun(bool) { return false; }
int navSheetBodyAt() { return 0; }
void navSheetBodyEnd() {}
#endif

bool navSheetTextCanAdvance() { return blankSafe; }
int navSheetTextPresentedY() { return frontModal ? -appliedY / 256 : -192; }

bool navSheetTextReady() { return ready || !movingTheme(); }
bool navSheetTextAgain() { if (!frontModal || pending >= 0) return false; ready = true; return true; }

void navSheetTextSubmitted(int y, bool visible) {
    submittedY = y;
    submittedVisible = visible;
    if (scrollDma) *scrollLatch = -y * 256;
}

void navSheetTextVBlank() {
    // An IRQ may be serviced late. Changing the scroll or the sprites during
    // scanout would show half of one picture over half of another.
    // A late pass leaves BOTH the panel submission and text registers alone.
#ifdef HG_PAINTED
    blankSafe = REG_VCOUNT >= 192 && REG_VCOUNT <= 260;
#else
    // The drawing closed by the previous handler goes to the screen here, in
    // the same pass as the text that belongs to it.
    blankSafe = d2VBlank();
#endif
    if (!blankSafe) { ++lateBlanks; return; }
    // Geometry submitted by the previous handler is the panel presented now.
    // BG2 must use THAT offset, not this handler's next animation position.
    const bool visible = submittedVisible;
    // The first drawing of a row can take longer than the blank has left. Words changed after it would stand half old and half new for this
    // refresh: they wait for the next one. A sheet's go with their panel, which the drawing has just moved.
    const bool over = REG_VCOUNT < 192 && !frontModal && !pendingModal;
    // An icon is drawn with the panel, and what is drawn now stands at the next refresh: words changed at once had the old page's icon over them
    // for one (B in a game's options). It goes first, and they come with its going.
    const bool iconFirst = pending >= 0 && frontModal && pendingModal && visible && dbox_iconUp && !dbox_showIcon;
    if (iconFirst) dbox_iconUp = false;
    else if (pending >= 0 && !over && (!frontModal || pendingModal || !visible)) {
        front = pending;
        frontModal = pendingModal;
        dbox_iconUp = dbox_showIcon;      // the icon belongs to the page: it comes and goes with it
        underStale = true;
        // Only these two compile-time pages can be published. The libnds
        // helper's runtime assertion pulls console/stdio locks into the IRQ.
#ifdef HG_PAINTED
        REG_BG2CNT = (REG_BG2CNT & ~(31 << 8)) | ((front == pageA ? pageA : pageB) << 8);
#else
        d2TextShow(layerPage(front));
        if (frontModal) { if (underReady) { d2UnderShow(true); underOn = true; } underReady = false; }
        else if (pendingInk) navSheetUnderDrop();
        else underLeft = UnderAfter;
#endif
        pending = -1;
    }
    if (!frontModal) dbox_iconUp = dbox_showIcon;
    if (underOn && !frontModal && --underLeft < 0) navSheetUnderDrop();
    const int y = frontModal ? -submittedY * 256 : 0;
#ifdef HG_PAINTED
    if (appliedY != y) { REG_BG2Y = y; appliedY = y; }
    // Out-of-bitmap coordinates are transparent, never wrap through row 255.
    REG_BG2CNT &= ~BIT(13);
#else
    // The layer's map is 512 lines tall and clear below the page: a scrolled
    // page never comes round into view.
    if (appliedY != y) { d2TextScroll(y / 256); appliedY = y; }
#endif
    bodyVBlank();
    if (!visible && !showdialogbox) ready = false;
}

#ifdef HOME_GUEST_HW
// THE QUESTION ABOUT THE HELD GAME CAN BE ANSWERED AS SOON AS IT WAS SEEN: every word of it on the screen for one whole refresh. The panel
// creeps on for a dozen refreshes after that, and a yes in those used to do nothing.
static constexpr int WordsTop = 20;      // the sheet's highest letters stand on this row at rest: so much higher the panel may still be
static volatile bool wordsAsk; static u32 wordsSince;
void navSheetWordsAsk(bool on) { wordsSince = 0; wordsAsk = on; }
bool navSheetWordsSeen() {
    if (!wordsAsk) return false;
    if (navSheetTextPresentedY() < -WordsTop) { wordsSince = 0; return false; }
    if (!wordsSince) wordsSince = vblankCount | 1;
    return s32(vblankCount - wordsSince) >= 1;
}
#endif

// Both pages hold the same but for the rows navPresentTextRows() writes: it alone sets this, every whole publication ends it.
static bool pagesAlike = false;
// Newer words go straight onto the page on the screen (navTransition.cpp, in this same blank): one that a long drawing has held back is older and
// must not come over them. Whoever writes them says so in textTouched, and the loop hands the whole page over anew.
void navSheetTextOvertaken() {
    if (heldBack >= 0 && !frontModal) { heldBack = -1; published = pagesAlike = false; }   // the same for a page that waits for its box (navTextHold)
    if (pending < 0 || pendingModal || frontModal) return;
    pending = -1; published = false; pagesAlike = false;
}
void navPresentText() {
    if (presenting) return;
    pagesAlike = false;
    const bool modal = showdialogbox && movingTheme();
    const u8 *src = FontGraphic::textBuf[false];
    bool ink = false;
    if (modal) {
        for (int y = NavSheet::Top; y < NavSheet::Bottom && !ink; ++y)
            for (int x = NavSheet::Left; x < NavSheet::Right; ++x)
                if (src[y * 256 + x]) { ink = true; break; }
        // Initial clears must not start an empty entrance. On dismissal the
        // last complete page stays on the panel even if its caller clears first.
        if (!ink) return;
    }
    const bool opening = modal && !ready;
    // Everything written so far goes into this publication. A write that lands
    // during the copy (the trace HUD's, from an interrupt) marks the bitmap
    // again after it, so the next pass publishes it.
    FontGraphic::textTouched[false] = false;
    const int irq = enterCriticalSection();
    publishing = true; laidPage = laidTop = heldBack = -1;
    pending = -1; // do not publish a page while the main thread replaces it
#ifndef HG_PAINTED
    front = d2TextShown() == layerPage(pageB) ? pageB : pageA;   // a page of tiles shows its words by itself (tilePageMenu.cpp): never write into the page on the screen
#endif
    const int back = hiddenPage();
    leaveCriticalSection(irq);
#ifndef HG_PAINTED
    if (opening && !frontModal && !underOn) underReady = d2UnderTake();
    if (!modal) {
        const u32 *word = reinterpret_cast<const u32 *>(src), *const end = word + 256 * 192 / 4;
        while (word < end && !*word) ++word;
        pendingInk = word < end;
    }
#endif
#ifndef HG_PAINTED
    if (modal) d2TextBlit(layerPage(back), src, NavSheet::Top, navFooterSheetActive() ? 192 : NavSheet::Bottom, NavSheet::Left, NavSheet::Right);
    else d2TextBlit(layerPage(back), src);
#else
    u8 *dst = reinterpret_cast<u8 *>(BG_GFX) + back * 0x4000; // Home: the virtual engine's BG2 pages
    tonccpy(dst, src, 256 * 192);
    // These rows exist in BG2's 256-row bitmap even though the screen has 192.
    // Clear them once per publication so a negative scroll never reveals junk.
    dmaFillWords(0, dst + 256 * 192, 256 * 64);
    if (modal) {
        dmaFillWords(0, dst, NavSheet::Top * 256);
        // Footer B: the sheet's strip is part of its page, down to the screen's foot.
        const int bottom = navFooterSheetActive() ? 192 : NavSheet::Bottom;
        if (bottom < 192) dmaFillWords(0, dst + bottom * 256, (192 - bottom) * 256);
        for (int y = NavSheet::Top; y < bottom; ++y) {
            toncset(dst + y * 256, 0, NavSheet::Left);
            toncset(dst + y * 256 + NavSheet::Right, 0, 256 - NavSheet::Right);
        }
    }
#endif
    // Single final publication; the IRQ only flips registers, never lays out
    // text, reads a font, allocates, or copies a full bitmap during scanout.
    pendingModal = modal;
    if (holding && !modal && !frontModal) heldBack = back;
    else pending = back;
    publishing = false;
    published = true; publishedModal = modal;
    if (modal) ready = true;
    if (opening) dboxStopped = false;
    if (opening || (!modal && frontModal)) {
        presenting = true;
        do {
            bgOperations(true);
#ifdef HOME_GUEST
            if (opening) homeEndingStep();   // the question about the held game: what stands above begins to turn with the sheet, not after it
#endif
        } while (opening ? (showdialogbox && !dboxStopped && !navSelectViewLifted() && !navSheetWordsSeen()) : (frontModal || pending >= 0));
        presenting = false;
    }
}

void navTextHold(bool on) {
    holding = on;
    if (on || heldBack < 0) return;
    pending = heldBack; heldBack = -1;
}

bool navTextHeldNow() {
    if (heldBack < 0 || frontModal || publishing || underOn) return false;
    const int page = heldBack; heldBack = pending = -1; holding = false; front = page; underStale = true;
#ifdef HG_PAINTED
    REG_BG2CNT = (REG_BG2CNT & ~(31 << 8)) | (page << 8);
#else
    d2TextShow(layerPage(page));
#endif
    return true;
}

// Again, with nothing else than these rows changed since the last publication, and quickly: for something that moves on the page with every
// refresh. The first time the whole page goes, and from then on the other page differs in these rows only: the same ones every time.
void navPresentTextRows(int top, int bottom, bool later) {
    static int from, to; static bool sheet;
    if (presenting) return;
    const bool modal = showdialogbox && movingTheme();
#ifndef HG_PAINTED
    if (pagesAlike && top == from && bottom == to && modal == sheet && modal == frontModal && ready == modal && !holding) {
        FontGraphic::textTouched[false] = false;
        const int irq = enterCriticalSection(); publishing = true; pending = -1; const int back = hiddenPage(); leaveCriticalSection(irq);
        const u8 *const src = FontGraphic::textBuf[false] + top * 256;
        if (!modal) d2TextRows(layerPage(back), src, bottom - top, top);
        else for (int y = top; y < bottom; ++y) {                 // a sheet's page ends at its sides, as above
            alignas(4) u8 row[256] = {}; memcpy(row + NavSheet::Left, src + (y - top) * 256 + NavSheet::Left, NavSheet::Right - NavSheet::Left); d2TextRows(layerPage(back), row, 1, y);
        }
        pendingModal = modal; if (later) { laidPage = back; return; }
        pending = back; publishing = false; return;
    }
#endif
    if (later) { laidTop = top; laidBottom = bottom; return; }
    const bool stood = pending < 0 && heldBack < 0;          // or the page before never came to the screen: the one there has older words elsewhere too
    navPresentText(); pagesAlike = stood && (!modal || (top >= NavSheet::Top && bottom <= NavSheet::Bottom)); from = top; to = bottom; sheet = modal;
}
void navPresentTextNow() {
    if (laidPage >= 0) { pending = laidPage; publishing = false; laidPage = -1; }
    else if (laidTop >= 0) { const int top = laidTop; laidTop = -1; navPresentTextRows(top, laidBottom); }
}

void navPresentTextIfChanged() {
    // lane/renderer-speed: Browse's idle pass reaches this on every iteration.
    // Skipped only when publishing again would put up the page already up: no
    // write to the bitmap since the last publication, the same modality, and
    // BG2 still on the page this file last flipped to (nothing else has
    // reprogrammed it). A modal page that found no ink was not published, so
    // it is looked at again, as before.
    const bool modal = showdialogbox && movingTheme();
    if (published && !FontGraphic::textTouched[false] && modal == publishedModal
#ifdef HG_PAINTED
        && int((REG_BG2CNT >> 8) & 31) == front
#else
        && d2TextShown() == layerPage(front)
#endif
        ) return;
    navPresentText();
}

#ifdef NAV_AHEAD
namespace {
u8 heldInk[NavSheetEarlyKinds][192] = {};    // its rows that are not empty
u32 *held[NavSheetEarlyKinds] = {};          // a page's 768 tiles in their order: the hidden page takes them as they are
volatile bool holds[NavSheetEarlyKinds] = {};
volatile int begun = -1, copyDue = -1;
volatile u32 begunVb = 0;
constexpr unsigned PageBytes = 32 * 24 * 64;
}
extern volatile u32 vblankCount;

bool navSheetEarlyHold(int kind, const u8 *page) {
    holds[kind] = false;
    if (!page || !dsiFeatures()) return false;
    if (!held[kind]) held[kind] = new (std::nothrow) u32[PageBytes / 4];
    if (!held[kind]) return false;
    u32 *out = held[kind];
    memset(out, 0, PageBytes); memset(heldInk[kind], 0, sizeof(heldInk[kind]));
    for (int y = NavSheet::Top; y < (navFooterEnabled() ? 192 : NavSheet::Bottom); ++y) {
        const u8 *from = page + y * 256;
        u8 *to = reinterpret_cast<u8 *>(out) + (y >> 3) * 32 * 64 + (y & 7) * 8;
        for (int x = NavSheet::Left; x < NavSheet::Right; ++x) if ((to[(x >> 3) * 64 + (x & 7)] = from[x])) heldInk[kind][y] = 1;
    }
    holds[kind] = true;
    return true;
}
bool navSheetEarlyReady(int kind) {
    if (!holds[kind] || begun >= 0) return false;
    if (!underStale) return underReady;
    if (underOn || frontModal || pending >= 0 || showdialogbox || FontGraphic::textTouched[false]) return false;
    underReady = false; underStale = false;
    const bool whole = d2UnderTake();
    const int irq = enterCriticalSection();
    underReady = whole && !underStale;
    leaveCriticalSection(irq);
    return underReady;
}
bool navSheetEarlyStart(int kind) {
    if (!holds[kind] || begun >= 0 || !underReady || underStale || underOn || frontModal || pending >= 0 || publishing || showdialogbox
        || presenting || FontGraphic::textTouched[false]) return false;
    begun = copyDue = kind; begunVb = vblankCount;
    published = publishedModal = true;
    ready = true;
    return true;
}
void navSheetEarlyCopy() {
    if (copyDue < 0) return;
    const int back = hiddenPage();
    tonccpy(d2TextTiles(layerPage(back), 0, 192, heldInk[copyDue]), held[copyDue], PageBytes);   // (not known: the words after it wrote all 48 KB, 7 ms of one blank)
    copyDue = -1;
    pendingModal = true; pending = back;
}
bool navSheetEarlyTake(int kind) {
    if (begun < 0) return false;
    if (begun != kind) { navSheetEarlyBack(); return false; }
    while (copyDue >= 0 || !frontModal) swiWaitForVBlank();
    begun = -1;
    return true;
}
bool navSheetEarlyStale() { return begun >= 0 && vblankCount - begunVb > 40; }
void navSheetEarlyBack() {
    if (begun < 0) return;
    while (copyDue >= 0 || !frontModal) swiWaitForVBlank();
    begun = -1;
    showdialogbox = false;
    fontTextTouched(false);
    navPresentText();   // the row's words, once the panel has gone
}
void navSheetEarlyAwait() { while (showdialogbox && !dboxStopped && !navSelectViewLifted()) bgOperations(true); }
#endif
