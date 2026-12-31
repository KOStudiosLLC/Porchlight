#include "navAhead.h"
#include "navTransition.h"
#include "navFx.h"
#include "navEarly.h"
#include "navMotion.h"
#include "graphics/navRowPass.h"
#include "graphics/navRowDeal.h"
#include "navLibrary.h"
#include "navTrace.h"
#include "navCatalogue.h"
#include "graphics/fontHandler.h"
#include "graphics/iconHandler.h"
#include "graphics/draw2d.h"
#include "graphics/navSheetText.h"
#include "graphics/navFooter.h"
#include "graphics/ThemeTextures.h"
#include "graphics/ThemeConfig.h"
#include <nds.h>
#include <cstdio>
#include <cstring>
#include <new>

extern bool displayGameIcons;
extern volatile u32 vblankCount;
#ifdef HOME_GUEST_HW
extern "C" bool hgHwPreparing(void);   // homeGuestRuntime.h
#define HOME_UNSEEN hgHwPreparing()
#else
#define HOME_UNSEEN false
#endif

namespace {
volatile bool textPending = false;
enum Phase { Idle, Capture, Snapshot, Holding, Playing };
volatile Phase phase = Idle;
struct Sprite { int x, y, flip; glImage image; NavRowPart part = NavRowPart::Slides; s8 tile = 0; };
NavRowPart part = NavRowPart::Slides;   // of what is drawn next
s8 tile = 0;                            // ... and which tile it belongs to, counted from the chosen one
NavRowDeal rowDeal, lastDeal;           // the row changes its order under the chosen tile; the order before, while tiles of it still leave
bool faceOnly = false;
constexpr unsigned Capacity = 128;
// Two frozen row copies. Each owns the icon snapshot pool of the same index,
// so capturing one never overwrites pixels the other is still showing.
// `outgoing` is the row leaving the screen. `incoming` is only valid after a
// reversal: the copy that had been leaving stands in for the returning view
// until its listing is loaded again and the live row takes its place.
struct Batch { Sprite sprites[Capacity]; unsigned count; int folder = -1; };   // folder: the one it stands in (navInFolder.h)
Batch batches[2];
int outgoing = 0, incoming = -1;
int poolOf[2] = {0, 1}, sparePool = NDS_ICON_SNAPSHOT_POOLS > 2 ? 2 : -1;    // whose icon pictures are where
Sprite leaving[24];                     // lastDeal's tiles, their pictures in the spare pool
unsigned leavingCount = 0;
// Browse and Recent each keep the picture they were last drawn as (batch and icon pool 0 = Browse, 1 = Recent): the row on
// screen renews its own every frame. An up/down press slides both pictures from the next frame on, and the loaded row takes
// over from its picture wherever the slide has got to. `kept`: that view's picture is whole. `riding`: such a slide is under way.
bool kept[2] = {};
int aside = -1;                  // a row that was set up out of sight (navTransitionKeep): its picture stays as it was taken until the other row is drawn again
volatile bool riding = false;
volatile unsigned ahead = 0;     // turns the browse loop has not come to yet
unsigned turns = 0;
#ifdef NAV_AHEAD
// ... and the words of its title panel, so that they change with the first moved frame (a step sideways does the same).
u8 *words[2] = {};
constexpr unsigned WordBytes = 256 * 80;   // the panel ends above the row
void keepWords(int view) {
    if (!words[view]) words[view] = new (std::nothrow) u8[WordBytes];
    if (words[view]) memcpy(words[view], FontGraphic::pageBuf[false], WordBytes);
}
// New words go to the screen before anything is copied for later. The blank is short: with the copies first the picture had
// begun, and the line above the title stood one picture longer than the title under it.
void wordsUp(const u8 *in) { if (in) { navSheetTextOvertaken(); d2TextRows(d2TextShown(), in, WordBytes / 256); } }
int wordsTurned = -1;   // the slide has turned round while the browse loop writes the other row's words: straight to the screen
int wordsDue = -1;   // the row being left: its words are kept and the other's shown with the first moved frame
void showWords(int view) {
    if (!words[view]) return;
    memcpy(FontGraphic::pageBuf[false], words[view], WordBytes);
    DC_FlushRange(FontGraphic::pageBuf[false], WordBytes);
    FontGraphic::textTouched[false] = true;
    textPending = true;
}
// The same for the tiles to the left (0) and to the right (1) of the selected one: drawn ahead while the row rests. `sideKey`:
// the tile and the page they were drawn for, 0 none.
u8 *side[2] = {};
unsigned sideKey[2] = {}, sideFrom = 0;
volatile unsigned sideTurns = 0;
volatile int sideDue = -1;
void showSide(int way) {
    // The words that go become the other side's: that is where their tile is now. No third buffer, a row at a time.
    u32 *shown = reinterpret_cast<u32 *>(FontGraphic::pageBuf[false]), *in = reinterpret_cast<u32 *>(side[way]), *out = reinterpret_cast<u32 *>(side[way ^ 1]);
    for (unsigned i = 0; i < WordBytes / 4; ++i) { const u32 now = shown[i]; shown[i] = in[i]; out[i] = now; }
    ++sideTurns;
    sideKey[way] = 0; sideKey[way ^ 1] = sideFrom;
    DC_FlushRange(FontGraphic::pageBuf[false], WordBytes);
    FontGraphic::textTouched[false] = true;
    textPending = true;
}
#endif
bool vertical = false, paged = false;   // paged: the row goes on in the same folder, which stands while its tiles go by
int liveFolder = -1; unsigned drawnTiles = 0;   // drawnTiles: so many pieces of the leaving page are drawn already, below the front
int direction = 1, frame = 0, oldOffset = 0, newOffset = 0;
u32 slideVb = 0;                                 // when the last row began to go up or down
// Pixels the outgoing row has travelled, 0..extent. Motion is a function of
// this visible position rather than of elapsed frames, so an interruption
// resumes exactly where both rows are instead of jumping to an endpoint.
int travel = 0;
bool rowScope = false, renewing = false;
unsigned traceEntry = 0;
struct SnapshotStats {
    u32 count, deferred, maxTicks, maxSprites, outsideBlank;
    int startLine, endLine;
};
volatile SnapshotStats snapshotStats = {};
struct UploadStats { unsigned count, visible; int startLine, endLine; };
volatile UploadStats uploadStats = {};
// reversals: slides continued from their visible position by an inverse
// vertical input. finishes: slides settled at their endpoint by a commit.
struct MotionStats { unsigned reversals, finishes; };
volatile MotionStats motionStats = {};

#if NAV_ROW_PASS
// Up and down under the standing frame: two rows of tiles go by, a picture goes over the frame's own tile on a shorter way, and
// frame and label are those of the row that is coming from this far on. Title, hints and page line answer the key at once.
constexpr int StandChange = 36, StandWay = 44;
// Cut to the face of the standing tile, as the theme's own art has it (ThemeTextures::tileFace).
bool cropFace(Sprite &s) {
    const auto &f = tex().tileFace();
    const int left = std::max(0, 96 + f.left - s.x), right = std::max(0, s.x + s.image.width - 96 - f.right);
    const int y = tc().titleboxRenderY(), top = std::max(0, y + f.top - s.y), bottom = std::max(0, s.y + s.image.height - y - f.bottom);
    s.image.width -= left + right; s.image.height -= top + bottom;
    if (s.image.width <= 0 || s.image.height <= 0) return false;
    s.image.u_off += (s.flip & GL_FLIP_H) ? right : left; s.image.v_off += (s.flip & GL_FLIP_V) ? bottom : top;
    s.x += left; s.y += top;
    return true;
}
constexpr int StandPath[] = {8, 24, 43, 59, 72, 82, 89, NavMotion::RowHeight};
bool layered() { return vertical && (phase == Holding || phase == Playing || (phase == Capture && incoming >= 0)); }
#endif

int extent() { return vertical ? NavMotion::RowHeight : NavMotion::RowSpan; }
// Next point of the ease-out curve strictly beyond the visible position. An
// uninterrupted slide visits distance(1..Frames) exactly as before; a resumed
// one moves at most one curve step and never stands still.
int advance(int position, int span) {
#if NAV_ROW_PASS
    if (vertical) {
        for (const int d : StandPath) if (d > position) return d;
        return span;
    }
#endif
    for (int f = 1; f <= NavMotion::Frames; ++f) {
        const int d = NavMotion::distance(f, span);
        if (d > position) return d;
    }
    return span;
}
// A folder or a page: the row that is left starts to move at once and gives this far, slower and slower, until the next one is
// read; it goes on from there. Not further: as wide as the space between two tiles, and behind it there is nothing to show yet.
int lean(int position) {
    constexpr int most = NavMotion::RowOver + 4;
    return position + (most - position + 2) / 3;
}
void place() {
    oldOffset = -direction * travel;
    newOffset = oldOffset + direction * extent();
}

bool crop(Sprite &s, int over = 0) {
    const auto c = NavMotion::clip(s.x, s.y, s.image.width, s.image.height, NavMotion::RowTop, over);
    s.image.width -= c.left + c.right;
    s.image.height -= c.top + c.bottom;
    if (s.image.width <= 0 || s.image.height <= 0) return false;
    s.image.u_off += (s.flip & GL_FLIP_H) ? c.right : c.left;
    s.image.v_off += (s.flip & GL_FLIP_V) ? c.bottom : c.top;
    s.x += c.left; s.y += c.top;
    return true;
}
void draw(Sprite s, int offset) {
    // Crop to the row's own part first (RowOver), then to the screen. This
    // prevents offscreen carousel neighbours leaking into the other row/page.
    if (!crop(s, vertical ? 0 : NavMotion::RowOver)) return;
    if (vertical) s.y += offset; else s.x += offset;
    if (crop(s)) d2Sprite(s.x, s.y, s.flip, &s.image);
}
void drawBatch(int index, int offset, unsigned from = 0, bool front = true) {
    if (index < 0) return;
    const Batch &batch = batches[index];
    for (unsigned i = from; i < batch.count; ++i) {
        const Sprite &s = batch.sprites[i];
        if (s.part == NavRowPart::Front && paged && !vertical) { if (front) draw(s, 0); }
        else draw(s, offset);
    }
}
// The folder's back, wherever its row stands.
void folderBacks() {
    if (phase == Idle || (phase == Capture && incoming < 0)) { d2Back(0, liveFolder, 0, 0); return; }
    if (vertical) {
        const int coming = phase == Playing ? navLibraryRecent() : incoming;
        if (batches[outgoing].folder >= 0) d2Back(0, batches[outgoing].folder, 0, oldOffset);
        else if (coming >= 0) d2Back(0, batches[coming].folder, 0, newOffset);
        return;
    }
    if (phase != Holding && phase != Playing) return;
    if (paged) { d2Back(0, batches[outgoing].folder, 0, 0); return; }
    if (phase == Playing) d2Back(0, liveFolder, newOffset, 0);
    d2Back(1, batches[outgoing].folder, oldOffset, 0);
}
// A row that is changing its order. held: all of the row that goes, while the one that comes is made. Otherwise what of it is
// still to be seen: the empty places under the tiles that come (bare), or the tiles on their way out.
void drawDeal(bool held, bool bare) {
    const Batch &batch = batches[outgoing];
    for (unsigned i = 0; i < batch.count; ++i) {
        Sprite s = batch.sprites[i];
        const bool own = s.part == NavRowPart::Slides && NavRowDeal::in(s.tile);
        if (!held && (!own || (bare ? !rowDeal.bare(s.tile) : !rowDeal.leaves(s.tile)))) continue;
        if (own) s.x += rowDeal.gone(s.tile);
        if (crop(s)) d2Sprite(s.x, s.y, s.flip, &s.image);
    }
}
#if NAV_ROW_PASS
void drawPart(int index, NavRowPart which, int offset) {
    if (index < 0) return;
    const Batch &batch = batches[index];
    for (unsigned i = 0; i < batch.count; ++i) {
        Sprite s = batch.sprites[i];
        if (s.part != which) continue;
        if (which == NavRowPart::Slides || which == NavRowPart::Front) { draw(s, offset); continue; }
        if (which == NavRowPart::Rides && offset) { s.y += offset * StandWay / NavMotion::RowHeight; if (!cropFace(s)) continue; }
        if (crop(s)) d2Sprite(s.x, s.y, s.flip, &s.image);
    }
}
bool stands(int index) {
    for (unsigned i = 0; i < batches[index].count; ++i) if (batches[index].sprites[i].part == NavRowPart::Under || batches[index].sprites[i].part == NavRowPart::Rides) return true;   // a frame that is its own tile has only the picture
    return false;
}
// Both rows of an up/down slide, from the back to the front.
void drawLayers(int coming) {
    const int shown = coming >= 0 && travel >= StandChange ? coming : outgoing;
    drawPart(outgoing, NavRowPart::Slides, oldOffset); drawPart(coming, NavRowPart::Slides, newOffset);
    drawPart(outgoing, NavRowPart::Front, oldOffset); drawPart(coming, NavRowPart::Front, newOffset);
    // A row that has no standing tile (it is empty) brings its own middle one.
    for (const int row : {outgoing, coming}) if (row >= 0 && !stands(row)) drawPart(row, NavRowPart::Behind, row == outgoing ? oldOffset : newOffset);
    drawPart(shown, NavRowPart::Under, 0);
    drawPart(outgoing, NavRowPart::Rides, oldOffset); drawPart(coming, NavRowPart::Rides, newOffset);
    drawPart(shown, NavRowPart::Over, 0);
}
#endif

// A vertical Browse/Recent toggle interrupted by its own inverse continues
// from the visible position: the roles flip, the copy that was leaving stands
// in for the returning view, and the live row is captured into the other
// pool. Anything else - a page, a folder, or a vertical request during a
// horizontal slide - is an unrelated generation: two frozen layers describe
// two views only, so the current motion settles at its endpoint first.
bool reverse(bool alongVertical, int travelDirection) {
    if (phase != Playing || !vertical || !alongVertical || travelDirection != -direction) return false;
    // The VBlank handler reads all of this while drawing; flip it atomically.
    const int oldIME = enterCriticalSection();
    const bool playing = phase == Playing;
    if (playing) {
        direction = -direction;
        travel = extent() - travel;
        place(); // Exactly swaps the two offsets: the same pixels stay put.
        incoming = outgoing;
        outgoing ^= 1;
        batches[outgoing].count = 0;
        kept[outgoing] = false;
        frame = 0;
        ++motionStats.reversals;
        phase = Capture;
    }
    leaveCriticalSection(oldIME);
    return playing;
}
}

// The up/down press with both pictures at hand: nothing is waited for but the blank that copies the leaving row's icons,
// and that same blank draws the first moved frame. False: the picture of the other view is missing, take the long way.
#ifdef NAV_AHEAD
static volatile int besideDue = -1;    // the view whose hints, page line and page arrows go up in this blank
static bool corners[2][2] = {};
extern bool showLshoulder, showRshoulder;
void navTransitionCorners(int view, bool left, bool right) { corners[view][0] = left; corners[view][1] = right; }
// The words of the row or the tile that comes, on the shown page. What is copied in memory for later waits for the row's turn.
static bool wordsStand = false;   // they went up in this blank already
static void dueWordsUp() {
    if (wordsDue >= 0) wordsUp(words[wordsDue ^ 1]);
    if (wordsTurned >= 0) {
        const int view = wordsTurned; wordsTurned = -1;
        if (!textPending) wordsUp(words[view]);
    }
    // Not over the row's words: a side step taken back can still be due when the row goes up or down.
    if (wordsDue < 0 && sideDue >= 0 && !textPending) wordsUp(side[sideDue]);
}
static void besideUp() {
    const int view = besideDue;
    besideDue = -1;
    showLshoulder = corners[view][0]; showRshoulder = corners[view][1];
    navFooterRide(view);
    tex().pagerRide(view);
}
// The icons' copy of a row that leaves from rest can have taken the blank up to line 235: then the commits that cannot wait go
// first, and the hints and the page line, which stand at the foot of the screens, still go up in the same picture as the words.
void navTransitionBesideLate() { if (besideDue >= 0 && navTransitionCanRender() && (REG_VCOUNT >= 192 || REG_VCOUNT < 96)) besideUp(); }
void navTransitionBeside() {
    wordsStand = false;
    if (besideDue >= 0 && navTransitionCanRender() && REG_VCOUNT >= 192 && REG_VCOUNT <= 235) besideUp();
    // The words too, before the clip and the sound take their part of the blank: after them the picture may have begun. They are
    // written from the top down, a row in less than half the time a picture's line takes: any line of the blank is early enough, and
    // so is the picture's upper half of what lies above the first word. The theme says where that is (iconTitle.cpp's breadcrumbY).
    const int line = REG_VCOUNT, first = std::max(4, tc().titleboxTextY() - 22);
    if ((line >= 192 || line < first / 2) && navTransitionCanRender()) { dueWordsUp(); wordsStand = true; }
}
#endif
static bool rideNow(int view, int travelDirection) {
    const int other = view ^ 1;
    const int oldIME = enterCriticalSection();
    const bool turned = phase == Playing && vertical && travelDirection == -direction;
    const bool can = kept[view] && kept[other] && (phase == Idle || turned);
    if (can) {
#ifdef NAV_AHEAD
        wordsDue = view;   // not here: the icons' copy has the first lines of the blank
        besideDue = other;
#endif
        travel = turned ? extent() - travel : 0;
        if (turned) ++motionStats.reversals;
        vertical = true; direction = travelDirection; frame = 0;
        outgoing = view; incoming = other;
        place();
        riding = true; ahead = 0;
        phase = Snapshot;
    }
    leaveCriticalSection(oldIME);
    return can;
}
static void turnRound() {
    direction = -direction; travel = extent() - travel; frame = 0;
    const int back = outgoing; outgoing = incoming; incoming = back;
    place();
    ++motionStats.reversals;
#ifdef NAV_AHEAD
    wordsTurned = besideDue = incoming;
#endif
}
bool navTransitionTurnAhead(int travelDirection) {
    if (phase != Holding || !riding || incoming < 0 || travelDirection != -direction) return false;
    turnRound(); ++ahead;
    return true;
}
unsigned navTransitionAhead() { return ahead; }
void navTransitionCaughtUp(unsigned presses, bool shown) {
    const int irq = enterCriticalSection();
    if (presses > ahead) presses = ahead;
    ahead -= presses;
    if (shown && (presses & 1)) turnRound();
#ifdef NAV_AHEAD
    else if (incoming >= 0) besideDue = incoming;   // the row that was read may have put up its own
#endif
    leaveCriticalSection(irq);
}
bool navTransitionEarly(int travelDirection) { return rideNow(navLibraryRecent(), travelDirection); }
// A folder or a page: the row on screen begins to go. What comes in its place is read by the browse loop.
bool navTransitionEarlyAside(int travelDirection, bool page) {
    const int view = navLibraryRecent();
    if (phase != Idle || textPending || !kept[view]) return false;
    vertical = false; paged = page; direction = travelDirection; frame = travel = 0; riding = false;
    incoming = -1; outgoing = view; kept[view] = false;
    place();
    phase = Snapshot;
    return true;
}
// The early start was not for a row after all: the row that is still loaded takes its own place again, at rest.
void navTransitionEarlyBack() {
    if (phase != Snapshot && phase != Holding) return;
    if (!riding) { kept[outgoing] = false; travel = 0; phase = Idle; return; }   // its icons were copied for the row to go: a picture anew
#ifdef NAV_AHEAD
    if (wordsDue >= 0) wordsDue = -1; else showWords(navLibraryRecent());
    besideDue = navLibraryRecent();
#endif
    riding = false; ahead = 0; incoming = -1; travel = 0; phase = Idle;
}
#ifdef NAV_AHEAD
bool navSideWordsHave(int way, unsigned key) { return side[way] && sideKey[way] == key; }
bool navSideWordsDraw(int way, unsigned key, void (*draw)()) {
    for (u8 *&words : side) if (!words) words = new (std::nothrow) u8[WordBytes];
    if (!side[0] || !side[1]) return false;
    const unsigned before = sideTurns;
    const u8 *const page = navTextAhead(draw);
    if (!page) return false;
    const int irq = enterCriticalSection();
    // Not if the row has begun to move meanwhile: the two have changed places, or are about to.
    const bool same = before == sideTurns && sideDue < 0;
    if (same) { memcpy(side[way], page, WordBytes); sideKey[way] = key; }
    leaveCriticalSection(irq);
    return same;
}
void navSideWordsEarly(int way, unsigned from, unsigned to) { if (sideDue < 0 && navSideWordsHave(way, to)) { sideFrom = from; sideDue = way; } }
// A swap that comes after the new title is written would keep that title as the words of the tile that was left, and show them there
// on the way back. Both buffers stay what their keys say.
void navSideWordsDrop() { sideDue = -1; }
void navSideWordsEarlyBack(int way, unsigned from, unsigned to) {
    if (sideDue >= 0) sideDue = -1;
    else if (navSideWordsHave(way ^ 1, from)) { sideFrom = to; sideDue = way ^ 1; }
}
#endif
static bool ride(int view, int travelDirection) {
    // Begun by the interrupt; what has turned the slide since is behind it (navInput.cpp, sampleArrows).
    const bool begun = navEarlyTake(travelDirection < 0 ? KEY_UP : KEY_DOWN);
    if (!begun && phase == Holding && riding && ahead) { navTransitionCaughtUp(1, false); return true; }   // it has turned already
    if (!begun && !rideNow(view, travelDirection)) return false;
    while (phase == Snapshot) swiWaitForVBlank();   // the next listing overwrites the live icons
    return true;
}
bool navTransitionKept() { return kept[navLibraryRecent()]; }
void navTransitionForget(bool recentRow) { kept[recentRow] = false; }
static int adding = -1;   // the kept picture that gets what is drawn now
void navTransitionStandsIn(bool recentRow, int folder, void (*front)(), int line, int lines) {
    if (!kept[recentRow] || phase != Idle || navLibraryRecent() == recentRow) { kept[recentRow] = false; return; }
    const int irq = enterCriticalSection();
    batches[recentRow].folder = folder;
    adding = recentRow; front(); adding = -1;
    leaveCriticalSection(irq);
#ifdef NAV_AHEAD
    if (words[recentRow] && line >= 0 && (line + lines) * 256 <= int(WordBytes)) memset(words[recentRow] + line * 256, 0, lines * 256);
#endif
}
#ifndef HOME_GUEST
void navTransitionThemeCame() {
    const int irq = enterCriticalSection();
    kept[0] = kept[1] = false;      // the row on screen renews its own with the next frame
    sideKey[0] = sideKey[1] = 0; sideDue = -1;
    leaveCriticalSection(irq);
}
#endif
void navTransitionLabel(const glImage *was, const glImage *is) {
    if (!was || !is) return;
    const int irq = enterCriticalSection();
    for (Batch &batch : batches) for (unsigned i = 0; i < batch.count; ++i) {
        glImage &image = batch.sprites[i].image;
        if (image.textureID == was->textureID && image.u_off == was->u_off && image.v_off == was->v_off) image = *is;
    }
    leaveCriticalSection(irq);
}
static volatile bool keeping = false;
bool navTransitionKeeping() { return keeping; }
bool navTransitionKeep(bool recentRow) {
    if (phase != Idle || navLibraryRecent() != recentRow) return false;
    kept[recentRow] = false;
    keeping = true;
    for (int i = 0; i < 4 && !kept[recentRow]; ++i) swiWaitForVBlank();
    keeping = false;
    if (!kept[recentRow]) return false;
#ifdef NAV_AHEAD
    keepWords(recentRow);
#endif
    outgoing = recentRow; incoming = -1; travel = 0; riding = false;
    phase = Snapshot;                                // its icons, before the shown row's go over them
    for (int i = 0; i < 30 && phase == Snapshot; ++i) swiWaitForVBlank();   // a blank that never has the time must not hold a start for good
    const int irq = enterCriticalSection();
    const bool taken = phase != Snapshot;
    phase = Idle;
    if (taken) aside = recentRow; else kept[recentRow] = false;
    leaveCriticalSection(irq);
    return taken;
}

bool navTransitionBegin(bool alongVertical, int travelDirection, bool page) {
    if (!navLibraryEnabled()) return false;
    if (rowDeal.on) navTransitionFinish();   // another way altogether: the row stands in its order first
    navTraceHud(1, 0x4008);
    const int travelSign = travelDirection < 0 ? -1 : 1;
    const int view = navLibraryRecent();
    if (alongVertical && ride(view, travelSign)) return true;
    if (const unsigned started = navEarlyStarted() & NavEarlyAside; started && !alongVertical) {
        if (direction == travelSign) { navEarlyTake(started); while (phase == Snapshot) swiWaitForVBlank(); return true; }
        navEarlyCancel();
    }
    if (reverse(alongVertical, travelSign)) {
        navTraceHud(1, 0x400b);
    } else {
        navTransitionFinish();
        navTraceHud(1, 0x4009);
        vertical = alongVertical; paged = page; direction = travelSign;
        frame = travel = 0;
        // The row on screen keeps its own picture (`kept`): with that there is nothing to capture first.
        const int irq = enterCriticalSection();
        const bool whole = kept[view] && phase == Idle;
#ifdef NAV_AHEAD
        if (whole && alongVertical && !textPending) keepWords(view);
#endif
        // The other view takes its place: its picture stays whole, and the way back finds it. A page or a folder is another row.
        incoming = -1; outgoing = view; kept[view] = whole && alongVertical;
        if (!whole) batches[view].count = 0;
        place();
        phase = whole ? Snapshot : Capture;
        leaveCriticalSection(irq);
    }
    // Only capture one actual rendered frame. Texture copies are bounded RAM
    // work; loading the next listing cannot overwrite the outgoing icons.
    // Texture uploads temporarily map their VRAM bank away from the GPU.
    // Disabling IRQs here did not stop visible scanout from using that bank.
    // Wait until the next blanking interval has copied the captured icons.
    while (phase == Capture || phase == Snapshot) {
        navTraceHud(1, 0x4100 + phase);
        swiWaitForVBlank();
        navTraceHud(1, 0x4200 + phase);
    }
    navTraceHud(1, 0x400a);
    return true;
}

// One picture of it. The order before may still have a tile to see out when this one stands already.
static bool dealOn() {
    const bool before = lastDeal.tick(), now = rowDeal.tick();
    if (before && !now) rowDeal.on = rowDeal.here = true;
    return before || now;
}
// The row on screen is about to stand in another order: its tiles leave for their new places from the next picture on, while the
// caller makes the row that comes; navTransitionDealt() lets that one in, each of its tiles where the going one has it by then.
bool navTransitionDeal(const s8 (&to)[NavRowDeal::Places]) {
    if (!navLibraryEnabled()) return false;
    const int view = navLibraryRecent();
    if (!(phase == Playing && rowDeal.on)) navTransitionFinish();
    const int irq = enterCriticalSection();
    const bool whole = kept[view] && phase == Idle;
    leavingCount = 0; lastDeal.on = false;
    if (rowDeal.on && rowDeal.here && sparePool >= 0) {
        const Batch &batch = batches[view];
        for (unsigned i = 0; i < batch.count && leavingCount < std::size(leaving); ++i) {
            const Sprite &s = batch.sprites[i];
            if (s.part == NavRowPart::Slides && NavRowDeal::in(s.tile) && rowDeal.leaves(s.tile)) leaving[leavingCount++] = s;
        }
        if (leavingCount) { lastDeal = rowDeal; std::swap(poolOf[view], sparePool); }
    }
    rowDeal.begin(to);
    vertical = riding = false; paged = true; direction = 1; frame = travel = 0;   // paged: the folder it lies in stands
    place();
    incoming = -1; outgoing = view; kept[view] = false;
    if (!whole) batches[view].count = 0;
    phase = whole ? Snapshot : Capture;
    leaveCriticalSection(irq);
    while (phase == Capture || phase == Snapshot) swiWaitForVBlank();
    return true;
}
void navTransitionDealt(const s8 (&from)[NavRowDeal::Places]) {
    if (phase != Holding || !rowDeal.on) return;
    const int irq = enterCriticalSection();
    rowDeal.deal(from, lastDeal);
    phase = Playing;
    leaveCriticalSection(irq);
}
int navTransitionDealShift(int tileBeside) { return rowDeal.shift(tileBeside); }
bool navTransitionDealing() { return rowDeal.on; }

void navTransitionVBlank() {
    // Capture before the admission test; draw later so the HUD cannot delay it.
    traceEntry = phase != Idle ? 0x6000 + unsigned(phase)*512 + (REG_VCOUNT & 511) : 0;
    if (phase != Snapshot) return;
    // A delayed IRQ must not upload halfway through the visible screen.
#ifndef HG_PAINTED
    // Only hardware textures contend with scanout. Guest uploads copy
    // between ordinary RAM buffers in the serial menu render hook.
    // Before a game nothing of Home's is on the screen, and the beads that still fly there have this part of the blank:
    // waiting for it cost the start up to eight refreshes.
    if (!HOME_UNSEEN && (REG_VCOUNT < 192 || REG_VCOUNT >= 210)) {
        if (navTrace()) ++snapshotStats.deferred;
        navTraceHud(0, traceEntry);
        return;
    }
#endif
    const u32 start = navTicks();
    const int startLine = REG_VCOUNT;
    Batch &batch = batches[outgoing];
    snapshotIconTextures(poolOf[outgoing]);
    for (unsigned i = 0; i < batch.count; ++i) remapSnapshotIcon(batch.sprites[i].image, poolOf[outgoing]);
    const int endLine = REG_VCOUNT;
    if (navTrace()) {
        const u32 ticks = navTicks() - start;
        ++snapshotStats.count;
        if (ticks > snapshotStats.maxTicks) snapshotStats.maxTicks = ticks;
        if (batch.count > snapshotStats.maxSprites) snapshotStats.maxSprites = batch.count;
        if (endLine < 192) ++snapshotStats.outsideBlank;
        snapshotStats.startLine = startLine;
        snapshotStats.endLine = endLine;
    }
    phase = Holding;
}

int navTransitionRowAt(bool going) {
    if (vertical || (phase != Holding && phase != Playing)) return 0;
    return going ? oldOffset : phase == Playing ? newOffset : 0;
}
bool navTransitionLifts(int x, int y) {
    if (vertical || (phase != Holding && phase != Playing)) return false;
    Batch &row = batches[outgoing];
    auto picture = [&](const Sprite &s) { return s.image.width == 32 && s.image.height == 32 && std::abs(s.y + 16 - y) <= 10; };
    int its = 0, far = 28;
    for (unsigned i = 0; i < row.count; ++i) {
        const Sprite &s = row.sprites[i];
        if (const int by = std::abs(s.x + 16 - x); picture(s) && by < far) { its = s.x; far = by; }
    }
    // The key's is there twice: in the row, and once more riding over the frame.
    for (unsigned i = 0; far < 28 && i < row.count; ++i)
        if (Sprite &s = row.sprites[i]; picture(s) && s.x == its) s.image.width = 0;   // nothing of it is left to draw (crop())
    return true;
}

void navTransitionIconUpload(int startLine,int endLine) {
    if (!navTrace() || !navTransitionActive()) return;
    ++uploadStats.count;
	if (startLine<192 || startLine>=214 || endLine<192 || endLine>=214) ++uploadStats.visible;
    uploadStats.startLine=startLine; uploadStats.endLine=endLine;
}

void navTransitionReport(void *file) {
    if (!file || !navTrace()) return;
    const int oldIME = enterCriticalSection();
    const SnapshotStats stats = {snapshotStats.count, snapshotStats.deferred,
        snapshotStats.maxTicks, snapshotStats.maxSprites, snapshotStats.outsideBlank,
        snapshotStats.startLine, snapshotStats.endLine};
    const UploadStats uploads={uploadStats.count,uploadStats.visible,uploadStats.startLine,uploadStats.endLine};
    const MotionStats motion = {motionStats.reversals, motionStats.finishes};
    leaveCriticalSection(oldIME);
    fprintf(static_cast<FILE *>(file),"row: icon_uploads=%u visible=%u last_line=%d..%d\r\n",
        uploads.count,uploads.visible,uploads.startLine,uploads.endLine);
    fprintf(static_cast<FILE *>(file),
        "row: snapshots=%lu deferred=%lu max_us=%lu max_sprites=%lu outside_blank=%lu last_line=%d..%d\r\n",
        (unsigned long)stats.count, (unsigned long)stats.deferred,
        (unsigned long)navTicksToUs(stats.maxTicks), (unsigned long)stats.maxSprites,
        (unsigned long)stats.outsideBlank, stats.startLine, stats.endLine);
    fprintf(static_cast<FILE *>(file), "row: reversals=%u finishes=%u\r\n", motion.reversals, motion.finishes);
}

bool navTransitionActive() { return phase != Idle || textPending; }
bool navTransitionLanding() { return vertical && vblankCount - slideVb < 12; }
bool navTransitionCanRender() {
    // Capture already submitted the outgoing frame. While its texture copy
    // awaits early VBlank, preserve that frame instead of queuing another
    // swap. A late handler must be able to finish and recover an early IRQ;
    // repeatedly submitting geometry here can keep it one frame behind.
    #ifdef HG_PAINTED
    // The captured batch is already published. While the next listing is
    // built, do not spend each blank submitting the identical row again.
    if (phase == Holding) return false;
#endif
    return phase != Snapshot;
}
unsigned navTransitionTurns() { return turns; }
bool navTransitionHolding() { return phase == Holding; }
bool navTransitionRowComing() { return phase == Capture || phase == Snapshot || phase == Holding; }
bool navTransitionOwnsText() { return (!rowDeal.on && (phase == Capture || phase == Snapshot || phase == Holding)) || textPending; }
bool navTransitionPlay(unsigned arrows, unsigned ends, int slot) {
    if (phase != Holding) return true;
    // Update the anchored title once the new selection is ready. It never
    // shares the row transform, and intermediate loading clears stay hidden.
    DC_FlushRange(FontGraphic::pageBuf[false], 256 * 192);
    const int irq = enterCriticalSection();
    if (ahead) { leaveCriticalSection(irq); return false; }
    textPending = true;
    if (!riding) frame = 0;
    riding = false;
    phase = Playing;
    ++turns;
    // The live row now draws exactly where its stand-in was.
    incoming = -1;
    if (arrows) navEarlyArm(arrows, ends, slot);
    leaveCriticalSection(irq);
    navFxRowTurn(vertical, direction);
    // The row already moves on VBlank. Service its first two visible frames
    // before the browser can enter a cold preview/card read (same seam as lift).
    navFxLiftReady();
    return true;
}
void navTransitionFinish() {
    if (navEarlyStarted() & (KEY_UP | KEY_DOWN)) navEarlyCancel();   // not a folder's or a page's: its button is what settles the rest
    if (phase == Playing) {
        // A commit interrupts the presentation; finish at the already
        // committed selection rather than replaying a queue of animations.
        // Directional input never comes here: see navTransitionBegin.
        travel = extent();
        ++motionStats.finishes;
    }
    while (phase == Playing || textPending) {
        navTraceHud(1, 0x4300 + phase);
        swiWaitForVBlank();
        navTraceHud(1, 0x4400 + phase);
    }
}
void navTransitionFrameBegin() {
    rowScope = false;
#ifdef NAV_AHEAD
    if (!wordsStand) dueWordsUp();
    wordsStand = false;
    const bool wholePage = textPending;
    if (wordsDue >= 0) {
        const int left = wordsDue;
        wordsDue = -1;
        if (!textPending) keepWords(left);
        showWords(left ^ 1);
    }
    if (sideDue >= 0) { const int way = sideDue; sideDue = -1; if (!textPending) showSide(way); }
    // Only the words are new and they stand: the whole page is not written once more, the other screen needs the time.
    if (textPending && !wholePage) { textPending = false; navSheetUnderDrop(); }
#endif
    if (textPending) {
#ifdef HG_PAINTED
        dmaCopyWords(2, FontGraphic::pageBuf[false], bgGetGfxPtr(2), 256 * 192);
#else
        navSheetTextOvertaken();
        d2TextBlit(d2TextShown(), FontGraphic::pageBuf[false]);
        navSheetUnderDrop();
#endif
        textPending = false;
    }
    if (phase == Capture) { batches[outgoing].count = 0; batches[outgoing].folder = -1; }
    liveFolder = -1; drawnTiles = 0;
    // Only a row at rest or in an up/down slide renews its picture: a page or folder slide still shows the old one.
    if (aside != int(navLibraryRecent())) aside = -1;
    renewing = aside < 0 && (phase == Idle || (phase == Playing && vertical));
    if (renewing) { batches[navLibraryRecent()].count = 0; batches[navLibraryRecent()].folder = -1; kept[navLibraryRecent()] = false; }
    if (phase == Playing || (phase == Holding && riding)) {
        if (!frame && vertical) { slideVb = vblankCount; navVbSpanEnd(NavVbRowToSlide); }
        ++frame;
        if (rowDeal.on) { if (!dealOn()) travel = extent(); }
        else travel = advance(travel, extent());
        place();
    } else if ((phase == Capture || phase == Holding) && rowDeal.on) {
        dealOn();
        if (phase == Capture) rowDeal.taken();
    }
    else if (phase == Holding && !vertical) { travel = lean(travel); place(); }
}
static void spriteGoes(int x, int y, int flip, const glImage *image);
void navTransitionSprite(int x, int y, int flip, const glImage *image) {
    if (!image) return;
#if NAV_ROW_PASS
    if (faceOnly) {
        Sprite s{x, y, flip, *image};
        if (cropFace(s)) spriteGoes(s.x, s.y, s.flip, &s.image);
        return;
    }
#endif
    spriteGoes(x, y, flip, image);
}
static void spriteGoes(int x, int y, int flip, const glImage *image) {
    if (adding >= 0) {
        Batch &to = batches[adding]; Sprite s{x, y, flip, *image};
        if (to.count >= Capacity) kept[adding] = false; else if (crop(s)) to.sprites[to.count++] = {x, y, flip, *image, NavRowPart::Front, 0};
        return;
    }
    if (!rowScope) { d2Sprite(x, y, flip, image); return; }
    if (renewing) {
        Batch &own = batches[navLibraryRecent()];
        if (own.count < Capacity) { if (Sprite s{x, y, flip, *image}; crop(s)) own.sprites[own.count++] = {x, y, flip, *image, part, tile}; }
        else renewing = false;   // more than fits: no picture rather than half of one
    }
    switch (phase) {
    case Capture: {
        Sprite sprite{x, y, flip, *image};
        Batch &batch = batches[outgoing];
        if (batch.count < Capacity && crop(sprite)) {
            // Keep original texture coordinates (crop is only a visibility check).
            batch.sprites[batch.count++] = {x, y, flip, *image, part, tile};
        }
#if NAV_ROW_PASS
        if (layered()) return;
#endif
        // A reversal captures the live row where it is; a fresh one at rest.
        if (incoming >= 0) draw({x, y, flip, *image}, oldOffset);
        else d2Sprite(x, y, flip, image);
        return;
    }
    case Holding: return;
    case Playing:
#if NAV_ROW_PASS
        if (vertical) return;   // recorded above; drawn with the other row, layer by layer
#endif
        draw({x, y, flip, *image}, rowDeal.on || (part == NavRowPart::Front && paged) ? 0 : newOffset); return;
    default: d2Sprite(x, y, flip, image); return;
    }
}
void navTransitionRowBegin() {
    rowScope = true; part = NavRowPart::Slides; tile = 0;
    if (!rowDeal.on) return;
    if (lastDeal.on) for (unsigned i = 0; i < leavingCount; ++i) {
        Sprite s = leaving[i]; s.x += lastDeal.gone(s.tile);
        if (!lastDeal.leaves(s.tile)) continue;   // it has turned round: the row that is here has it
        if (crop(s)) d2Sprite(s.x, s.y, s.flip, &s.image);
    }
    if (phase == Playing) drawDeal(false, true);
}
void navTransitionRowTile(int beside) { tile = s8(std::clamp(beside, -100, 100)); }
void navTransitionRowTiles() { if (phase == Playing && rowDeal.on) drawDeal(false, false); }
void navTransitionRowPart(NavRowPart next) { part = next; }
void navTransitionFolder(int which) {
    liveFolder = which;
    if (renewing) batches[navLibraryRecent()].folder = which;
    if (phase == Capture) batches[outgoing].folder = which;
}
void navTransitionFrontComes() {
    if (phase != Playing || vertical || !paged || rowDeal.on) return;   // a new order draws its leaving tiles itself (navTransitionRowTiles)
    const Batch &old = batches[outgoing]; unsigned n = 0;
    while (n < old.count && old.sprites[n].part != NavRowPart::Front) draw(old.sprites[n++], oldOffset);
    drawnTiles = n;
}
void navTransitionRowFace(bool only) { faceOnly = only; }
void navTransitionRowPause(bool paused) { rowScope = !paused; }
void navTransitionRowEnd() {
    rowScope = false;
    folderBacks();
    if (renewing) kept[navLibraryRecent()] = displayGameIcons && batches[navLibraryRecent()].count > 1;   // not the bare row before its tiles
    renewing = false;
#if NAV_ROW_PASS
    if (layered()) { drawLayers(phase == Playing ? navLibraryRecent() : incoming); return; }
#endif
    // Draw frozen rows below the stationary speech-bubble tip and overlays.
    switch (phase) {
    case Capture: drawBatch(incoming, newOffset); return; // stand-in keeps the composite
    case Holding:
        if (rowDeal.on) { drawDeal(true, false); return; }
        drawBatch(outgoing, oldOffset); drawBatch(incoming, newOffset); return;
    case Playing: if (!rowDeal.on) drawBatch(outgoing, oldOffset, drawnTiles, !drawnTiles); return;
    default: return;
    }
}
void navTransitionFrameEnd() {
    if (traceEntry) navTraceHud(0, traceEntry);
    if (phase == Capture) {
        phase = Snapshot;
#ifdef HG_PAINTED
        // No hardware-bank handoff. The closed sprite batch is stable now.
        navTransitionVBlank();
#endif
    }
    else if (phase == Playing && travel >= extent()) { phase = Idle; rowDeal.on = lastDeal.on = false; }
}
