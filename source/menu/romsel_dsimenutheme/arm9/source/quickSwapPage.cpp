// IN HOME THE PAGE IS A PIECE THAT IS LOADED ("choice", coldPages.h), and lies where the scene of a Close lies otherwise. What the row, the pad and the refresh interrupt ask of it, and what a
// start, a hop and a Close need of the list, stays in the program: QS_STAYS. The ways in are doors (coldTiles.cpp). The scene has the same pull: each has its own, for only one of them is there.
#ifdef HOME_GUEST_HW
#define NavPull NavPullChoice
#define NavEnding NavEndingChoice
#define QS_STAYS __attribute__((section(".text.stays"), noinline))
#define QS_STAYS_TABLE __attribute__((section(".rodata.stays")))
#define QS_STAYS_AS(name) __attribute__((section(".text.stays." name), noinline))      // (of a class that is no other file's: a section of its own)
#else
#define QS_STAYS
#define QS_STAYS_TABLE
#endif
#include "navPull.h"   // before nds.h: the console library has a type called rgb
#include "navTrig.h"
#include "quickSwapPage.h"
#include "coldPages.h"
#if QUICK_SWAP
#pragma GCC optimize("Os")      // what runs row by row says so itself (QS_ARM): the image has room for the prepared theme only if the rest is small
#include <nds.h>
#include <calico/arm/common.h>
#define QS_WORDS(d, s, n) armCopyMem32(d, s, n)       // eight words at a time, from fast memory
#include "quickSwapCards.h"
#include "pausedPrint.h"
#include "quickSwapTone.h"
#include "nearLine.h"
#if !QUICK_SWAP_MENU
#include "quickSwapWake.h"
#endif
#include <memory>
#if QUICK_SWAP_MENU
#include "quickSwapMenu.h"
#else
#include "homeGuest/menuHome.h"
#include "homeEnding.h"
#include "homeGuest/homeWayBack.h"
#include "homeGuestRuntime.h"
#include "homeGuestAbi.h"
#endif
#include "common/home_hop.h"
#include "common/twlmenusettings.h"
#include "graphics/ThemeTextures.h"
#include "graphics/topSprites.h"
#include "graphics/draw2d.h"
#include "graphics/memoryFirst.h"
#include "graphics/fontHandler.h"
#include "graphics/navFooter.h"
#include "navHistory.h"
#include "navGameTitle.h"
#include "navFolderPop.h"
#include "navGameIdentity.h"
#include "navListing.h"
#include "navInput.h"
#include "navEarly.h"
#include "navBeside.h"
#include "coverLoad.h"
#include "common/systemdetails.h"
#include <unistd.h>
#include <string>
void coverJobDrop();                                    // fileBrowse.cpp: the row's own
#include "sound.h"
#include "gamePreview.h"
#include "navObjectScene.h"
#include "gameSfx.h"
#include "gameCase.h"
#include "gameCaseDrawn.h"
#include "common/homeNotes.h"
#include "common/bootstrapsettings.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <new>

extern void bgOperations(bool waitFrame, bool yieldToNavInput);
#if !QUICK_SWAP_MENU
extern volatile u32 __hg_vblank_count;
extern void homeSoundSwap(unsigned i, int rate = 1024);
bool homeMenuIsPausedPath(const std::string &path);     // homeGuest/menuHome.cpp
void menuHomeAnew();                                    // this Home goes, and a new one opens quick swap
bool menuHomeReturn();                                  // back into the held game; false: Home can not be put aside
void menuHomeHop();
void homeSavesFirst();      // fileBrowse.cpp
void menuHomeLeftFrom(u32 bits); bool menuHomeWayFirst();
void menuHomePlain(bool on);                            // the colour behind the upper picture: the stroke's, or its own again
#endif
void gameCaseTick();
extern "C" { volatile u32 quickSwapTimes[8], quickSwapWay[8], quickSwapOpen[8], quickSwapHop[8];}          // for the measurement: 0 refreshes painted, 1 lines in all, 2 at most, 5 refreshes missed, 6 the loader's answer, 7 the step of the opening

#if !QUICK_SWAP_MENU
void homeSoundCue(unsigned i); void homeSoundCue(unsigned i, int rate, int volume); void homeSoundEndings(); bool homeSwapSoundOpen();
void homeSoundPipe(int rate, int gain);
void homeSoundPullLevel(unsigned i, int gain);
#endif
namespace {
using namespace QuickSwap;
constexpr int WholeDots = 256 * 192, New = 8;                                     // New: the game that waits to start, where another one has its number
constexpr int Bar = 170, Tapped = 9, Away = 244, NoteW = 160;                     // the bottom bar; so many refreshes lie between the first tap and this visit, less the one a tap needs to be seen here (t16n: called 13 after the button went down, a tap counts when it is let go); a large card out of sight
constexpr int TopPose = HGA_PHOTO_WAITS;                                                     // the held game's picture as large as the one on the card above (graphics/topSprites.h topPhotoBox: 168 x 126 dots from 44, 27)
constexpr u32 Piece = 32768, Bit = 8192;                                          // read in one go: while the choice is up, and while Home has nothing to do

// ------------------------------------------------------------------ the card
enum class Kept { Little, Top, Low };
class Part {                                            // a piece of the place's own file (home_hop.h HOP_PICTURES)
    FILE *f = nullptr; u32 left = 0, at = 0;            // at: read by its sector on the card
public:
    bool on() const { return f || at; }
    QS_STAYS static FILE *file(int place, u32 sector) {
        char path[64]; snprintf(path, sizeof(path), "%s", HOP_SPOT_PATH); path[strlen(path) - HOP_DIGIT] = char('0' + place);
        FILE *f = fopen(path, "rb"); if (!f) return nullptr;
        setvbuf(f, nullptr, _IONBF, 0);
        if (fseek(f, long(sector) * 512, SEEK_SET)) { fclose(f); return nullptr; }
        return f;
    }
    QS_STAYS bool open(u32 place, Kept k) {
        QS_STAYS_TABLE static constexpr u16 From[] = {0, 56, 248}, Sectors[] = {48, 192, 192};
        close(); left = Sectors[int(k)] * 512u;
        if (place >= 8) at = place + From[int(k)]; else f = place ? file(int(place), HOP_PICTURES + From[int(k)]) : nullptr;
        return on();
    }
    QS_STAYS u32 read(void *to, u32 bytes) {
        const u32 n = std::min(bytes, left);
        if (at) { if (!hgSdReadSectors(at, n / 512, to)) return 0; at += n / 512; left -= n; return n; }
        if (!f) return 0;
        const u32 got = fread(to, 1, n, f); left -= got; return got;
    }
    QS_STAYS void close() { if (f) fclose(f); f = nullptr; at = 0; }
};

struct Game {
    char path[256] = {}, name[160] = {};
    bool gone = false;                                  // given up as one left the choice: off the list when nothing is painted from it any more
    int place = 0; u32 picture = 0;                     // its place on the card (home_hop.h), and the same number again if there are pictures, or their first sector
    u32 turn = 0, leftIs = 0;                           // as its place says them: this very stay (homeNotes.h shutPlace)
    time_t left = 0;                                    // when one went away from it
    u32 since = 0, how = 0;                             // pictures played since its last save; HOP_KEY_* (home_hop.h)
    u16 *small = nullptr; volatile bool has = false; bool none = false, lower = false;      // its picture, 128 x 96; none: there is none; lower: the lower screen's, for the upper one is of one colour or nearly
    Words *words = nullptr; volatile unsigned said = 0; volatile int kind = 0;      // what its card says; for which opening that was written, and for how much room (kindIs)
};
struct Large { u16 *dots = nullptr; int id = -1; volatile bool ready = false; int rows = 0; };      // 168 x 126, ready to be shown
struct Whole { u16 *dots = nullptr; int id = -1; u32 have = 0; volatile bool ready = false; bool none = false; Part file; };      // a whole picture on its way in
struct Shot { int homeDy = 192, dy = 0, level = 16; };      // what the next blank writes

#if !QUICK_SWAP_MENU
#include "cameraInto.h"
#endif
struct All {
    alignas(32) u8 sector[512];         // the first thread's: a head, a path, the word beside a picture
    alignas(4) u16 line[256];           // the row that is being made: the painting thread's, and before it runs the first one's
    alignas(8) u8 stack[8192];
    Thread thread;
    Game games[Most]; Rules rules;
    Spans upper, lower; Plan plan[4]; Card card[Most]; Title title[2]; u8 note[2][NoteW * 12];      // quickSwapScene.h
#if !QUICK_SWAP_MENU
    ZoomMap zoom;
#endif
    NavPull::Slot slot;                 // the slot of a closing (quickSwapPull.h)
    Large large[3]; Whole top, low;
    u16 *ground = nullptr, *page = nullptr, *shown = nullptr;      // the page without games and words; as it stands; the lower picture asleep (and room for a hop, and for a card that is pulled in)
};
#if !QUICK_SWAP_MENU
Wake *waking;
#endif
All *all; int count;                                    // the held one and those that wait
bool folderLent;                                        // low.dots lies in the folder's room (folderLends)
bool listed, made; volatile bool noted;                 // made: the ground is there; noted: the two lines for where nothing lies are written, and may be shown
unsigned opening;                                       // the number of this one
volatile bool up, wants, opens, ended, returns, handed, stood, byTap; // the choice has the screens; it is to open; Home's part of a hop is over; back to the game; the way back is the stroke's
constexpr int LargeDrop = -2; volatile int dropped;      // the held game's picture rests so much lower than on its way to the card (visitTick)
volatile bool covers;                                   // Home's page stands as a picture, and is out of sight itself (begins)
bool homeLies, crossBack;                               // that picture lies in low.dots until the first lower one comes; and the page goes over into it again
volatile int homeward;                                  // to Home's row: 1 the page is on its way there, 2 Home's own is ready, 3 it stands
// ONE GAME TOO MANY: this one waits to start until one of the open ones is chosen to close (quickSwapFull). frees: which, -1 none yet. The loader keeps that one until the new game
// has really run; a start that fails gives it back (quickSwapKept).
std::string newPath, newName; int frees = -1; bool noPage; int lent;      // lent: the one that goes is in the slot already, and Home's own picture is the wallpaper alone (homeEnding.h)
static volatile bool replacementBack;                  // B since X, including the gap before the cartridge can catch it
int freesPlace;                                         // (the menu) the place of the one chosen to go
int starts;                                             // A with nobody held: this one is started from the row (0: none)
bool fromRow;                                           // the double tap began in Home
volatile bool lit, busy;                                // the thread may paint; it does
volatile u32 xOnlyAt;                                   // fresh sample required for each repeat, including after lid sleep
volatile unsigned keysDue; volatile u32 penDue;            // penDue: where the pen came down, bit 16: it did
volatile int said = -1;      // what GO answered: -1 not asked yet, 0 it comes, else HOP_NO_*
volatile int recall;         // B or POWER after that yes: 1 the loader is to be asked, 2 it has taken it back, and the page stands again (recalls)
int refused, refusedId = -1, asked, chooses = -1, sure;      // sure: the place the loader was asked about ahead, in this visit
u32 visitVb, lastVb, openVb; volatile u32 wantVb; u8 *print; bool sent, mainAbove, placesDue, moved; time_t leftAt;
int lowerAt = -1;                                       // how far the held game's lower picture is: rows, HGA_LOWER_DONE: there, -1: there is none
Shot shot, next;
u16 *screen; const u16 *stage, *border;                 // the menu's own copy of the upper picture, and its wallpaper

// the thread's own
int zoomT, zoomWas, goT; bool goesBack, rowDue, outDue;         // how far the camera is in; into the held game; out to the row with one that was refused; the camera is to come out again
volatile bool full; volatile int topJob; int jobNext;   // the whole picture has its true size; the next blank puts it there
int bareT;                                              // how far the page has gone over into the wallpaper alone (enters): of D2CrossSteps
const u16 *wholeFrom, *oldUp;                           // the whole picture; what stands above beneath the cards while the wallpaper comes up or goes, null: the plain colour
int waits[Most], waiting, waitT;                        // those that are closed and still lie there: they go into the slot one after another
int finalDip, pullF = -1, mouth, pullOf = -1; bool pullLow, lifted; volatile bool pullBusy; Placed pullPlaced;      // the closing (quickSwapPull.h): its refresh, -1 none; how far the slot stays up in between; whose it is, on the lower screen; its card has left the page; its memory is in use
// Where no page of Home's stands below, the screen does it: the page's twelve sprites have a level of their own over the plain colour. Dot by dot it took a third of a refresh, and the white
// frame of the card above grew at every second one only. 1: what stands there goes, half of Home's page or the game's own picture; 2: the page comes.
int fades; volatile int lowLevel = 16;
__attribute__((always_inline)) constexpr int rise(int t) { return t ? std::min(16, (t * 4 + 2) / 3) : 0; }
int crossT = D2CrossSteps;                              // how far the page is out of what stood here before (draw2d.cpp)
int layLate;                                            // laying the page down takes most of a refresh, and so does the wallpaper above while it comes up: that is first. How far the level has gone on meanwhile
int topLarge = -1;                                      // of this game all->top is the large print as the camera shows it at the end of its way (goes)

QS_STAYS_TABLE constexpr char NoWord[] = "";      // (the compiler would share the one of a piece)
QS_STAYS bool others() { return count > 1; }
// Nobody is held any more (closed in the choice or in the row) while others wait: they are found the same way, the held one's place stays empty.
QS_STAYS bool nobody() { return homeMenuStayed(); }
// Whose picture stands on the card above Home's row: 0 the held one's, else the waiting one's of the tile. -1: another tile's object, or a cover.
int cardOf() {
#if QUICK_SWAP_MENU
    const int place = int(homeRowWaits());
    if (place && navHeldOnStage()) for (int i = 1; i < count; ++i)
        if (all->games[i].place == place && !all->games[i].gone) return i;
    return -1;
#else
    if (!navHeldOnStage()) return -1;
    const u16 *const p = homeMenuOpenPicture(); for (int i = 1; p && i < count; ++i) if (all->games[i].small == p) return i;
    return !p && homeMenuPausedSelection() && !homeMenuHeldBox() ? 0 : -1;
#endif
}
int rowOn() {                                           // the open game Home's or the menu's row stands on; below 1: none that waits
#if QUICK_SWAP_MENU
    const int n = int(homeRowWaits()); for (int i = 1; n && i < count; ++i) if (all->games[i].place == n) return i;
    return -1;
#else
    return cardOf();
#endif
}
std::string shutPath;                                   // the held one was closed in the choice, and then another one was gone into: its place is given back at the next visit

// A row is put together in the memory next to the processor (nearLine.h). In the main memory, line by line of its cache, a dot took three times as long. The flying folder has that place, and the
// first thread may be in the middle of one of its rows: what lies there is put back. Only around what runs to its end without a pause; never one in another.
struct Near { Near() { armCopyMem32(all->line, FolderToss::nearLine(), sizeof(all->line)); } ~Near() { armCopyMem32(FolderToss::nearLine(), all->line, sizeof(all->line)); } Near(const Near &) = delete; Near &operator=(const Near &) = delete; };

// ------------------------------------------------------------------ in step with the beam
u32 beamLine() { const u32 v = __hg_vblank_count, l = REG_VCOUNT; return v * 263 + (l < 192 ? l + 71 : l - 192); }
constexpr int Top = 71;                                 // lines from the vertical blank to row 0
u32 sweep;                                              // the vertical blank this picture belongs to, in lines
void sleepTo(int y) {                                   // the main thread has the time until then
    if (int(beamLine() - sweep) >= Top + y - 2) return;
    lcdSetVCountCompare(true, y); irqEnable(IRQ_VCOUNT);
    while (int(beamLine() - sweep) < Top + y) threadIrqWait(true, IRQ_VCOUNT | IRQ_VBLANK);
}
// Rows y0 .. y1 onto the screen, never half the old and half the new: ahead of the beam, or behind it. behind: they are seen from the next blank on, and if that has only just begun, ahead in it.
// lateAhead: so it was; what the other screen has of the same card goes out at once then, too, else one half of it would be a refresh ahead of the other.
bool lateAhead;
template <class Row> void out(int y0, int y1, bool behind, Row row) {
    if (y0 >= y1) return;
    const bool pair = behind; while (int(beamLine() - sweep) >= 263) sweep += 263, behind = int(beamLine() - sweep) > 44;      // it took longer than a refresh: the beam is in the next one
    const bool ahead = !behind && int(beamLine() - sweep) < Top + y0 - 8; lateAhead = pair && ahead;
    if (!ahead) sleepTo(std::max(y0, y1 - (y1 - y0) / 4));
    const Near near; for (int y = y0; y < y1; ++y) { while (!ahead && int(beamLine() - sweep) <= Top + y) {} row(y); }
}

// Rows y0 .. y1 of the lower screen, each made and put at once, behind the beam: they are seen from the next blank on, together with the upper ones, which go out in it. They end with the beam.
int pace = 192;                                         // so many lines a row takes in there, of 256, as the last ones did
template <class Row> void follow(int y0, int y1, Row row) {
    if (y0 >= y1) return;
    while (int(beamLine() - sweep) >= 263) sweep += 263;
    // What the beam has passed is done at once, and only when it has been caught up with there is a sleep, of so many rows. (With one sleep of two fifths of them all, a picture that takes longer
    // began too late: the third one of a trade was over 340 lines on, and the next refresh was lost for it.) The near line is the main thread's again in every sleep.
    constexpr int Few = 24; int busy = 0;
    for (int y = y0; y < y1;) {
        sleepTo(std::min(y1 - 1, y + Few)); while (int(beamLine() - sweep) <= Top + y) {}
        const Near near; const u32 begun = beamLine();
        do row(y); while (++y < y1 && int(beamLine() - sweep) > Top + y);
        busy += int(beamLine() - begun);
    }
    pace = busy * 256 / (y1 - y0);
}

// Rows of the upper screen, each made and put at once: ahead of the beam, which they outrun; begun too late for that: behind it.
bool overtaken;
bool together;                                          // the last picture's rows went out on both screens at once (bothOut)
bool upDue;                                             // the upper screen's rows of the last picture have yet to go out: a card on its way through the hinge is seen on both, and the lower one's rows are there a blank later
template <class Row> void race(int y0, int y1, Row row) {
    while (int(beamLine() - sweep) >= 263) sweep += 263;
    const bool ahead = int(beamLine() - sweep) < Top + y0 - 4;
    if (!ahead) sleepTo(y0 + (y1 - y0) * 2 / 5);
    const Near near; for (int y = y0; y < y1; ++y) { while (!ahead && int(beamLine() - sweep) <= Top + y) {} row(y); if (ahead && int(beamLine() - sweep) > Top + y) overtaken = true; }
}

// Dots a .. b of a row, both even, straight onto the upper screen; putTo: into this picture instead.
u16 *putTo;
QS_ARM void put(int y, int a, int b, const u16 *from) {
    if (putTo) { if (a < b) armCopyMem32(putTo + y * 256 + a, from, (b - a) * 2); return; }
#if QUICK_SWAP_MENU
    if (a < b) armCopyMem32(topAt(a, y), from, (b - a) * 2);
#else
    for (int n; a < b; a += n, from += n) { n = std::min(64 - (a & 63), b - a); armCopyMem32(reinterpret_cast<void *>(TopBlocks + (y >> 6) * 0x8000 + (a >> 6) * 0x2000 + (y & 63) * 128 + (a & 63) * 2), from, n * 2); }
#endif
}

extern volatile bool barDue; extern bool barLate;
const u16 *wallRow(int y) { return (y < 20 ? screen : y >= 172 ? border : stage) + y * 256; }
// WHERE HOME'S PICTURE IS ANOTHER THAN THE WALLPAPER: its box or its card, a third of the screen. Only there is one mixed into the other; with all of it at every step a picture took three refreshes.
struct { int x0, y0, x1, y1; } differs;
void differsIn(const u16 *old, bool more) {             // more: as well as where it was so before
    if (!more) differs = {256, 192, 0, 0};
    for (int y = 20; y < 192; ++y) {
        const u32 *const o = reinterpret_cast<const u32 *>(old + y * 256), *const w = reinterpret_cast<const u32 *>(wallRow(y)); int a = 0, e = 128;
        while (a < 128 && !((o[a] ^ w[a]) << 17 | (o[a] ^ w[a]) >> 16 << 17)) ++a; if (a == 128) continue;
        while (!((o[e - 1] ^ w[e - 1]) << 17 | (o[e - 1] ^ w[e - 1]) >> 16 << 17)) --e;
        differs = {std::min(differs.x0, a * 2 - 8), std::min(differs.y0, std::max(20, y - 8)), std::max(differs.x1, e * 2 + 8), std::max(differs.y1, y + 9)};
    }
}
#include "quickSwapScene.h"
#include "quickSwapCard.h"

#if QUICK_SWAP_MENU
void topSpritesRelease(int) { armCopyMem32(BG_GFX_SUB, screen, WholeDots * 2); holds = false; }      // the menu's picture again
// All the page has is the menu's again. (`all` stays: the painting thread's own.)
void roomBack() {
    for (u16 **p : {&all->ground, &all->page, &all->shown, &all->top.dots}) { delete[] *p; *p = nullptr; }
    all->top.file.close(); all->top.id = -1; all->top.ready = topMade = made = listed = false; barClean.reset(); kept = nullptr;
    for (Large &l : all->large) { delete[] l.dots; l = Large(); }
    for (Game &g : all->games) { delete[] g.small; delete g.words; g = Game(); }
    count = 0;
}
#endif

// ------------------------------------------------------------------ what moves
void sounds(const State &s) {
    if (s.said == Stepped || s.said == Undoes) homeSoundSwap(6); else if (s.said == Stopped) homeSoundSwap(5);
    else if (s.said == Goes) soundAsk = 1; else if (s.said == Returns || s.said == Stays) soundAsk = 2;
}
#include "quickSwapPull.h"
void largeWhole(int slot, int y, u16 *line) {           // a row of a large picture as the camera shows it at the end of its way: the whole screen
    const u16 *const from = all->large[slot].dots + (y * 21 >> 5) * LargeW; for (int x = 0; x < 256; ++x) line[x] = from[x * 21 >> 5] | 0x8000;
}
// The page as it stands when it comes, unseen: every card in its place, and whose picture stands above now (on, -1: none of theirs) is that card from here on.
#if !QUICK_SWAP_MENU
static_assert(WayBackLarge[0] == LargeX + LargeW / 2 && WayBackLarge[1] == LargeY + LargeH / 2 && WayBackLarge[2] == LargeW && WayBackLarge[3] == LargeH && WayBackLarge[4] == Rim && WayBackLarge[5] == Foot);
#endif
void sceneOpens(int on, bool risen, int behind) {      // risen: it is the held game's, and stands large above already, framed (homeGuest/homeWayBack.h). behind: whose small one on Home's card it has covered
    static constexpr Fx Photo[] = {LargeX + LargeW / 2, LargeY + LargeH / 2, LargeW, LargeH, 0, 0, 0}; const State &s = all->rules.s; const int w = wantsTop(s);
    for (Air &a : air) a = Air();
    for (Card &c : all->card) c = Card();
    for (Layer &l : upWas) l = Layer();
    for (Layer &l : lowWas) l = Layer();
    for (volatile bool &o : wordsOff) o = true;
    upDue = false; above = titleOf[0] = titleOf[1] = titleHeld = -1; topInk = noteInk[0] = noteInk[1] = noteWas[0] = noteWas[1] = restT = 0; ring = Ring(); frameWas = Frame(); wallLevel = wallWas = 0; kindIs = s.extra ? 3 : std::max(1, std::min(3, s.lows)); slotWas[0] = slotWas[1] = 192; mouth = finalDip = 0; pullF = -1;
    for (int i = 0; i < s.lows; ++i) if (const int k = s.low[i]; k != w) { Card &c = all->card[k]; c.on = true; c.at = seat(s, k); c.at.set(); }
    if (on >= 0 && all->games[on].has) { all->card[on].on = false; Fx large[7]; topPose(on, large); comesFrom(on, risen ? large : oldUp ? RowCard : Photo, on == w ? Up : Down); }      // (it waits above until the page below stands)
    // The two trade places here as well: the one that was covered comes out from behind and goes through the hinge to its place below, once the page stands.
    if (behind > 0 && behind != w && all->card[behind].on && comesFrom(behind, RowCard, Down)) { all->card[behind].on = false; Air &a = *airOf(behind); a.under = true; a.side = a.to[0] < Fx(126) ? -1 : 1; }
    if (on >= 0 && airOf(on) && oldUp) wallLevel = wallWas = 16;      // no second image of the print in the wallpaper. Behind the photo the paper comes out of the plain colour around it, while its white frame grows
    if (w >= 0 && !airOf(w)) {
        Fx from[7]; hinge(from, on); comesFrom(w, from, Up);
        if (Air *a = airOf(w)) {
            a->side = from[0] < Fx(126) ? -1 : 1;
            if (Air *b = on < 0 ? nullptr : airOf(on)) {
                a->near_ = b->near_ = false; b->side = -a->side;
            }
        }
    }
    wholeUp = true; wholeLow = 192; homeWas = 192; sceneTakes(); lowerMake(false);
}
// And the upper one's rows, the long part of it: the lower page comes meanwhile (quickSwapBlank).
void sceneUpper() { const Near near; for (int y = oldUp ? 20 : 0; y < 192; ++y) { upRow(y, 0, 256); if (!oldUp) topPut(FolderToss::nearLine(), y, 1); } }
// Back to Home's row: the picture of its card goes to its place on the card from where one sees it, large above or on its card below; what else stands above leaves to the side.
void homeAims() {
    for (Air &a : air) if (a.k >= 0) { if (a.k == rowOf) { if (a.way != Row) aimAir(a, Row); } else if (a.way == Up) aimAir(a, Retreat); }
    if (above >= 0) {
        Fx from[7]; hinge(from, rowOf);
        leavesTop(above == rowOf ? Row : Retreat, from[0] < Fx(126) ? -1 : 1);
    }
    if (rowOf >= 0 && all->card[rowOf].on && leavesPage(rowOf, Row)) {
        if (Air *a = airOf(rowOf)) a->side = -a->side;
    }
}
bool airGone() { for (const Air &a : air) if (a.k >= 0 && placedAir(a, false).top() < 192) return false; return true; }      // none is seen above any more
bool airRests() { for (const Air &a : air) if (a.k >= 0 && !((a.way == Row || a.way == Retreat) && a.rests)) return false; return true; }
void goesHome() {
    if (homeLies && crossT < D2CrossSteps && all->low.id < 0) { crossBack = true; crossT = crossT ? std::max(0, D2CrossSteps - 2 - crossT) : D2CrossSteps; }      // Home's page is still going over into this one: it comes back out of it the same way (a second page came up over it)
    homeward = 1; rowDue = false; lent = !QUICK_SWAP_MENU && frees >= 0; soundAsk = frees >= 0 ? 0 : 2; waiting = 0; pullCut();
    // whose picture the row's card will show: of the tile one came from, or of the one that was refused; a game that starts from the row has none, nor has a tile without
    rowOf = starts || frees >= 0 ? -1 : refused ? refusedId : fromRow ? cardOf() : -1; if (rowOf >= 0 && ((all->rules.s.shut >> rowOf & 1) || !all->games[rowOf].has || all->games[rowOf].none)) rowOf = -1;
}
// The card under the pen, with a little room around it; the open one lies above the others. -1: none.
int penOn(int x, int y) {
    const State &s = all->rules.s;
    for (int i = -1; i < s.lows; ++i) { const int k = i < 0 ? s.sel : s.low[i]; if (!s.has(k) || !all->card[k].on) continue; const Placed c = all->card[k].placed(); if (x >= c.left() - 3 && x < c.right() + 3 && y >= c.top() - 3 && y < c.bottom() + 3) return k; }
    return -1;
}
int down0(int v) { return v > 40 ? v - v / 4 - 3 : std::max(0, v - std::max(1, v * 29 >> 6)); }
#include "quickSwapZoom.h"
// Everything that moves, a refresh on.
void moves(unsigned keys, bool sampledX, bool advance) {
    Rules &rules = all->rules;
    if (refuse) {                                       // the loader has said no: to its tile in the row, where the menu tells and asks (refusedAsk). With something closed in here the page stands again, so that Y still works, and its card tells
        refuse = false; said = -1; rules.no(); soundAsk = 2; outDue = true;
        if (rules.s.undo && refused != HOP_NO_GAME && refused != HOP_NO_CHIP && refused != HOP_NO_NOW) all->games[refusedId].said = 0;      // (the held one can not wait: that is a question, not this game's fault, and the row asks it)
        else rowDue = true;
    }
#if !QUICK_SWAP_MENU
    static unsigned owed;                               // a B while the loader's answer is on its way
    if (recall == 2) { recall = 0; said = -1; rules.no(); outDue = true; }
    if (rules.s.mode != Go) owed = 0;
    else if (keys |= owed, owed = 0; keys & (B | Tap)) {
        if (!said) { if (!recall && !(rules.s.shut & 1)) { recall = 1; soundAsk = 2; } }      // (of a held one that was closed nothing is kept: no way back)
        else if (said < 0 && rules.s.t >= Ours) owed = keys & (B | Tap);
    }
#endif
    if (rowDue) { keys = 0; if (!zoomT && !full && !topJob && !outDue) { rules.home(); goesHome(); } }
    if (const u32 pen = penDue; pen && !(rules.s.mode == Open && rules.s.t < Opens - 1)) { penDue = 0; if (const int k = penOn(pen & 255, pen >> 8 & 255); k >= 0) { rules.pen = k; keys |= Pen; } }      // while the page comes up it waits: then the cards are where they were seen to go
    const int on = rules.s.sel; const bool settled = rules.holding && !waiting && pullF < 0 && !pullBusy && mouth == 32 && goesOn() == int(pullLow) && ring.ink == 32 && ring.rests && (above == on || (rules.s.has(on) && all->card[on].on && all->card[on].at.rests));
    const State &s = rules.tick(keys, said != 0, sampledX, settled, advance); sounds(s);
    if (s.said == Frees) {
#if QUICK_SWAP_MENU
        replacementBack = false;
#endif
        frees = s.sel; soundAsk = 1; waits[waiting++] = frees; waitT = 0; }
    if (s.said == Closes) { if (!rules.repeat) soundAsk = 1; if (waiting < Most) waits[waiting++] = s.was; waitT = 0; }
    if (s.said == Undoes) { waiting = int(std::remove(waits, waits + waiting, s.sel) - waits); if (pullF >= 0 && pullOf == s.sel) pullCut(); }
    if (s.said == Goes || s.said == Returns) { waiting = 0; pullCut(); }
    if (s.said == Goes && s.mode == Go) {
#if !QUICK_SWAP_MENU
        waking = nullptr;
#endif
        if (nobody()) { starts = s.sel; rules.home(); goesHome(); soundAsk = 1; }      // no game to change places with: the row, and there it starts
        else { for (auto &h : quickSwapHop) h = 0; quickSwapHop[0] = __hg_vblank_count; goT = 0; }
    }
    if (s.mode == Back && !homeward && !goesBack && !rowDue) {
        if (frees >= 0) { if (!waiting && pullF < 0 && !pullBusy && !flying() && !all->card[frees].on) goesHome(); }      // first it goes into the slot
        else if ((fromRow && s.said != Goes) || (s.shut & 1)) goesHome();
        else { byTap = keys & Tap; goesBack = true; goT = 0; }
    }
    if (goesBack && (!hgHwPhotoVisit() || goT > 150)) { returns = true; return; }      // (without the game's picture Home goes as it always does)
    if (waiting) { if (pullBegins(waits[0])) { std::copy(waits + 1, waits + waiting, waits); --waiting; waitT = 0; } else if (pullF < 0 && ++waitT > 60) { std::copy(waits + 1, waits + waiting, waits); --waiting; waitT = 0; } }      // (it can not be had: the short way, settle)
    pullMoves(); ++goT;
    if (homeward) {
        if (homeward == 2) next.homeDy = !crossBack ? down0(next.homeDy) : crossT < D2CrossSteps ? next.homeDy : 0;      // (its picture stands in its place already: the page itself instead)
        const bool bare = airRests() && above < 0; if (homeward == 2 && (bare || (above < 0 && airGone())) && !lent && !mouth && (oldUp || wallLevel == 16)) { oldUp = screen; wallLevel = std::max(0, wallLevel - 3); }      // the wallpaper goes over into Home's own picture
        if (homeward == 2 && !next.homeDy && bare && !mouth && (lent ? oldUp || wallLevel == 16 : !wallLevel && !wallWas)) homeward = 3;
    } else if (next.homeDy < 192) next.homeDy = std::min(192, next.homeDy + (192 - next.homeDy) / 3 + 6);
    if (bareT && (all->rules.s.mode != Go || said > 0 || recall)) bareT = crossT = 0;      // taken back: the page comes over the wallpaper again
    next.level = fades == 2 ? rise(crossT + layLate) : std::min(16, next.level + 3);
    if ((!homeward || !oldUp) && wallLevel < 16) wallLevel = std::min(16, wallLevel + (oldUp ? 3 : 2));      // (still coming out of the plain colour when Home is wanted again: that goes on, or it stayed dark and was bright at once)
    if (!zoomT) next.dy = down0(next.dy);
    camera(); if (!zoomT && !full && !topJob && !jobNext) sceneMoves(!homeward && (next.homeDy < 192 || next.dy || crossT < D2CrossSteps));
}
void ready() {                                          // the numbers for the next blank
    homeWas = shot.homeDy; const auto ime = REG_IME; REG_IME = 0; shot = next; if (jobNext) topJob = jobNext; REG_IME = ime; jobNext = 0;
}
#if !QUICK_SWAP_MENU
// The camera no longer needs the still behind it after the final hardware
// handoff. A reverse zoom redraws that still before it ever samples it.
static_assert(sizeof(Wake) <= 256 * 192 * sizeof(u16));
#endif
void enters(u32 now) {                                  // the selected game fills the screen while the loader reads it
    if (!full) return;
    u32 live[3] = {}; if (!said) hgSdHopLive(live);
    if (!said && !quickSwapHop[1]) { quickSwapHop[1] = now; quickSwapHop[6] = live[0]; }
    if (live[2]) { if (live[0] >= live[2] && !quickSwapHop[2]) quickSwapHop[2] = now; if (live[1] && !quickSwapHop[3]) quickSwapHop[3] = now; if (live[1] >= live[2] && !quickSwapHop[4]) quickSwapHop[4] = now; quickSwapHop[7] = live[2]; }
    const bool done = live[2] && live[1] >= live[2];
#if !QUICK_SWAP_MENU
    const State &s = all->rules.s;
    if (said || recall || done) {
        // quickSwapStand copies the actual sprite pixels to the game.
        if (waking && waking->touched) topPut(all->top.dots, 0, 192);
        waking = nullptr;
    } else if (live[2] && !all->games[s.sel].none && !all->games[s.sel].lower &&
               !all->top.none && !pullBusy && !topJob) {
        if (!waking) {
            waking = new (all->shown) Wake;
            // One seed per accepted transfer. A retry has its own pattern,
            // even if it reaches the same picture on the same refresh.
            static u32 sequence;
            const u32 seed = ++sequence * 0x9e3779b9u ^ now ^ (quickSwapHop[0] << 8)
                           ^ (opening * 65537u) ^ all->games[s.sel].turn;
            waking->begin(live[0], live[2], s.shut & 1, seed);
        }
        waking->update(all->top.dots, live[0], live[1], live[2], [](int x, int y, u32 ab, u32 cd) {
            volatile u32 *p = topRow(x, y) + ((x & 63) >> 1);
            p[0] = ab; p[1] = cd;
        });
    }
#endif
    // Its lower screen is not known: the page has stayed, and toward the end of the wait it goes over into the wallpaper alone, the very picture the loader has there next.
    const bool stays = all->low.none; if (stays && !said && !recall && bareT < D2CrossSteps && live[2] && live[1] * 2 >= live[2]) d2CrossStep(all->low.dots, bareT++);
    if (!said && !recall && done && (!stays || bareT == D2CrossSteps)) { ended = true; quickSwapHop[5] = now; }
}
__attribute__((noinline)) void refresh(u32 now) {      // (a gate stays in the program, and what is built into it with it)
    int elapsed = int(now - lastVb); lastVb = now; if (elapsed < 1) return;
    if (elapsed > 1) quickSwapTimes[5] = quickSwapTimes[5] + elapsed - 1;
    if (elapsed > 4) elapsed = 4;
    sweep = now * 263; overtaken = lateAhead = together = false; if (upDue) { upDue = false; upperOut(); }      // with the lower rows of the same picture, and first: they have the whole way before the beam
    if (fades == 2 && crossT == D2CrossSteps - 2 && wallLevel < 16 && !homeward && !crossBack) layLate = std::min(2, layLate + 1);
    else if (crossT < D2CrossSteps && !zoomT && !zoomWas && !full && !topJob) {
        if (fades != 2 || crossT >= D2CrossSteps - 2) d2CrossStep(crossBack ? all->low.dots : all->page, crossT);      // (the last two lay it down as it is by now)
        if (++crossT == D2CrossSteps) { fades = layLate = 0; d2CrossBetween(nullptr, nullptr); }
    }      // here it runs ahead of the beam; after the rows below it had to wait for it, a refresh each time
    for (int i = 0; i < elapsed && !returns; ++i) {
        // The speaker and painter can straddle a blank. A torn ARM7 sample
        // pauses the count briefly. Only a fresh, X-only sample can close.
        const auto ime = REG_IME; REG_IME = 0;
        const unsigned keys = keysDue; keysDue = 0;
        const u32 stamp = xOnlyAt, age = __hg_vblank_count - stamp;
        REG_IME = ime;
        moves(keys, stamp && age <= 30, !i && !age);      // no reading for a while (the card was busy) is no letting go: only a reading without X is, and that sets no stamp
    }
    if (returns || ended) return;
    ready();
    if (zoomT || zoomWas || full || topJob) {
        zoomOut(); if (all->rules.s.mode == Go) enters(now); else if (goesBack && full && !topJob) returns = true;
        return;
    }
    // The card that goes into the slot leaves the page, and what lies behind it is laid: unseen, for it stands there until its first picture
    const bool lifts = liftDue; if (lifts) { liftDue = false; pullPlaced = pullLow ? placedLow(pullOf) : placedTop(); lifted = true; if (pullLow) all->card[pullOf].on = false; else { above = -1; topInk = 0; } }
    if (barLate && !pullBusy) { barLate = false; barDue = true; }
    const bool bar = barDue; sceneTakes(); if (lifts) { lowerMake(false); all->lower.clear(); all->upper.clear(); pullAsk = true; }
    const bool pictures = pullPictures(); if (pictures) pullShow();
    upDue = !pictures || pullLow;
    if (now - slowAt > 60) slow = false;
    if (upDue && alone && !slow && int(beamLine() - now * 263) < Top + std::min(all->upper.y0, 192) - 12) { overtaken = false; upperOut(); upDue = false; }      // one card in the middle of its screen: in this very refresh
    lowerMake(crossT == D2CrossSteps && !crossBack && !pictures);
    if (bar && pictures && pullLow) { barLate = true; for (int y = 176; y < 192; ++y) lowPut(y, 0, 256, all->page + y * 256); }      // the pull has the rows above that until it is over
    together = straight && upDue;
    if (together) { upDue = false; bothOut(); }
    else if ((!pictures || !pullLow) && crossT == D2CrossSteps && !crossBack) lowerOut();
    if (lateAhead && upDue) { upDue = false; upperOut(); } else lateAhead = false;
    const u32 whole = beamLine() - now * 263; quickSwapTimes[0] = quickSwapTimes[0] + 1; quickSwapTimes[1] = quickSwapTimes[1] + whole; if (whole > quickSwapTimes[2]) quickSwapTimes[2] = whole;
}
// The held game comes back: its card above, and under the page the plain ground, as on Home's own way back. Its lower picture, known or not, does not lie there: the loader shows that
// ground while it gives the game its memory back, so the picture came, went for five refreshes and came again. true: there was something to do.
bool comesBack() {
    if (pullBusy) { pullOver = true; pullEnd(); return true; }
    if (titleStep(0)) return true;
    Whole &w = all->low; if (QUICK_SWAP_MENU) return false;
    if (w.id == New && w.ready) { if (!zoomT || !navHistoryPending()) return false; navHistorySave(true); return !navHistoryPending(); }      // what Home still has to write goes to the card while the camera moves: afterwards the game waited for it over the plain colour
    w.file.close(); w.ready = false; w.id = New; w.none = false;
    std::fill_n(w.dots, WholeDots, u16(d2StrokePlain | 0x8000));
    w.ready = true; return true;
}
COLD_GATE void refreshes(u32 now) { refresh(now); }       // (only while the page is up: lit)
// So long after the refresh began that a picture is not begun in it any more, in lines: 24. With rows of the upper screen that the lower one shows the rest of: as long as they are ahead of the
// beam (a refresh later the strip over the hinge stood, and the one below it had moved). After a picture that took a little more than a refresh: a third of one, else the next is lost for it.
// After one with both screens' rows together, four fifths of one: what follows has a whole refresh after that, and the rows of such a one are done in 170 lines (at 150 one that ended at 151 was let go by).
QS_STAYS bool late() { const u32 l = REG_VCOUNT; return (l < 192 ? l + 71 : l - 192) > (together ? 210u : lateAhead ? 100u : upDue ? 62u : 24u); }
QS_STAYS int paints(void *) {
    u32 now = 0;
    for (;;) {
        if (__hg_vblank_count == now || late()) threadWaitForVBlank();
        now = __hg_vblank_count;
        if (lit && !returns && !ended) { busy = true; if (lit) refreshes(now); busy = false; } else lastVb = now;
    }
    return 0;
}
}

// ------------------------------------------------------------------ the vertical blank
QS_STAYS int quickSwapBlank(int down) {
    if (!up || stood) {
#if !QUICK_SWAP_MENU
        if ((wants || opens) && dropped != LargeDrop) dropped = dropped - 1;
        if (!stood && d2LeafStands() && (covers || down == 192)) { if (fades == 1 && lowLevel) lowLevel = std::max(0, lowLevel - 3); else if (fades == 2 && crossT < D2CrossSteps - 2) lowLevel = rise(++crossT); d2LeafPose(192, 0, fades ? lowLevel : 16); d2Slide(192); hgHwStrokeLowerSlid(true); return 1; }      // one picture goes over into the other (menuHome.cpp crossesOver, begins): Home's page is out of sight
#endif
        return 0;
    }
    if (handed) {                                       // the way back: the page goes down as Home's own does, or has gone already (full)
        if (dropped) dropped = dropped + (dropped < 0 ? 1 : -1);
        d2LeafPose(192, full ? 192 : down, 16); d2Slide(192); d2LeafCopy(); hgHwStrokeLowerSlid(true); return 1;
    }
    // A whole picture and the size it is shown in change in the same blank: too late in this one, everything stands as it was.
    static Shot last; const bool late = topJob && (REG_VCOUNT < 192 || REG_VCOUNT > 235); const Shot s = late ? last : shot; last = s;
    d2LeafPose(s.homeDy, s.dy, s.level); d2Slide(s.homeDy); hgHwStrokeLowerSlid(true);
    if (zoomT == 1) topMarksGone();
    topSpritesAssert(); topSpritesFade(16);
    if (topJob && !late) { topWhole(wholeFrom); full = true; topJob = 0; }
    d2LeafCopy();
    return 2;
}
QS_STAYS bool quickSwapUp() { return up; }
QS_STAYS int quickSwapDrop() { return dropped; }
QS_STAYS bool quickSwapHomes() { return up && homeward; }
QS_STAYS bool quickSwapWhole() { return stood || (up && (zoomT || full || (!oldUp && wallWas < 16))); }      // (while the wallpaper comes up out of the plain colour the painter has the clock's line in it, as pale as the rest: written past it, it stood there in full for a refresh. stood: until Home is back; the clock's line that had waited came into the last picture while that was copied)
QS_STAYS int quickSwapFrom() { return !up || !all ? 4096 : full ? 0 : above ? 4096 : TopPose; }
static void stops() { coverStops(); lit = false; fades = 0; d2CrossBetween(nullptr, nullptr); while (busy) swiWaitForVBlank(); pullF = -1; mouth = waiting = 0; lifted = liftDue = false; pressure = 0; pipeService(true); pullAsk = false; pullOver = true; pullEnd(); }      // nothing of it is written after this
static void homesAgain() { topSpritesKept(screen); gameCasePausePaint(false); }      // Home's upper picture is Home's
#if !QUICK_SWAP_MENU
// Retain the list and its small prints, which Home borrows. The five full
// surfaces must not crowd out the next page or survive a failed allocation.
// During a game switch two of them hold live video memory until quickSwapBack.
QS_STAYS static bool roomsUsed() { return !all || up || stood || busy || pullBusy; }
QS_STAYS static void roomsGo() {
    for (u16 **p : {&all->ground, &all->page, &all->shown}) { delete[] *p; *p = nullptr; } made = topMade = false;
    for (Large &l : all->large) { delete[] l.dots; l = Large(); }
    barClean.reset();
}
QS_STAYS void quickSwapTrim() {
    if (roomsUsed()) return;
    coverStops(); if (folderLent) { folderLent = false; all->low.dots = nullptr; NavFolderPop::giveBack(); }
    for (Whole *w : {&all->top, &all->low}) { w->file.close(); delete[] w->dots; w->dots = nullptr; w->id = -1; w->have = 0; w->ready = w->none = false; }
    roomsGo();
}
// A request that cannot be refused found nothing (hgNew.cpp). What lies here was made ahead and is made again: it goes before Home does. Not while the page itself is at
// work, nor while a cover is read into it. (No file is closed: the request can come from anywhere, and what was read of the two whole ones stays with them.)
static bool within; static u32 aheadAt;
namespace { struct Within { const bool was = within; Within() { within = true; } ~Within() { within = was; } }; }
extern "C" QS_STAYS bool hgMemoryWanted() {
    if (within || roomsUsed() || !all->ground || scanFile || coverReads >= 0) return false;
    roomsGo(); topLarge = -1; aheadAt = __hg_vblank_count + 600; return true;
}
#else
static void quickSwapTrim() { roomBack(); }
#endif
void quickSwapGone() { if (!up) return; stops(); up = handed = false; keysDue = 0; penDue = 0; d2LeafEnd(); homesAgain(); if (folderLent) quickSwapTrim(); }
#if QUICK_SWAP_MENU
static bool can() { return homeWaitsAny(); }
#else
QS_STAYS static bool can() { return nobody() ? all && count > 1 : homeMenuPausedGameInfo() && (all || !listed); }
#endif
// Every key pressed in the choice was the choice's: the row, whose own queues have seen them too, hears none of them, now or at the next visit. What is pressed from here on is the row's.
static void keysGone() { navKeyCatcherResync(); navPadBackToRow(); scanKeys(); }
static bool flagDue; static u32 owedVb; static volatile bool tapOwed;      // the loader's word of a second tap is still to be read; and one that came before Home knew which game is held
QS_STAYS void quickSwapEarly() { if (can()) { tapOwed = false; wants = true; wantVb = __hg_vblank_count; } else if (!tapOwed) { tapOwed = true; owedVb = __hg_vblank_count; } }
#if !QUICK_SWAP_MENU
// Every blank with a sample of the keys: what could not be answered at the visit's first moment is answered now. It was dropped, and two taps led Home.
QS_STAYS void quickSwapAsked(u16 flags) {
    if (flagDue) { flagDue = false; if (flags & 1) { fromRow = true; quickSwapEarly(); return; } }
    if (tapOwed && !wants && !up) { if (__hg_vblank_count - owedVb > u32(Line)) tapOwed = false; else quickSwapEarly(); }
}
#endif
#if QUICK_SWAP_MENU
// THE MENU'S OWN SIDE. A tap on POWER, as the menu takes it (navPowerReply.cpp): true when it was the second of two, or the page's. The first one is answered as ever.
bool quickSwapMenuTap(u32 taps, u32 at) {
    static u32 before; static bool one;
    if (up || wants || opens) { if (up && !handed) keysDue = keysDue | Tap; return true; }
    if (!can()) return false;
    if (taps < 2 && !(one && at - before <= SwapTap)) { one = true; before = at; return false; }
    one = false; fromRow = wants = true; wantVb = vblankCount; return true;
}
void quickSwapMenuOver() { if (up || wants || opens) return; newPath.clear(); frees = -1; noPage = false; freesPlace = 0; }
int quickSwapMenuFrees(const std::string &path) {
    const int k = newPath == path ? freesPlace : 0;
    newPath.clear(); frees = -1; noPage = false; freesPlace = 0;
    return k && replacementBack ? -1 : k;
}
// The end of the menu's vertical blank: the pad while the page is up or on its way, and what the next picture is.
void quickSwapMenuVBlank() {
    static u16 held; const u16 now = navKeysNow(), down = now & ~held; held = now;
    if ((down & KEY_B) && frees > 0) replacementBack = true;
    if (!up && !wants && !opens) return;
    touchPosition pen; quickSwapPress(down, false, down & KEY_TOUCH && touchRead(&pen) ? 0x10000u | u32(pen.py) << 8 | pen.px : 0, (now & ~KEY_TOUCH) == KEY_X);
    quickSwapBlank(0);
}
#else
QS_STAYS void quickSwapVisit() { sent = false; sure = 0; lowerBegin(); delete[] print; print = nullptr; visitVb = __hg_vblank_count; wants = up = lit = returns = ended = handed = fromRow = covers = false; dropped = 0; goneOff(); refused = 0; homeward = 0; keysDue = 0; penDue = 0; chooses = -1; said = -1;
    // A swap can leave directly for a game, without returning through quickSwapStarts.
    newPath.clear(); frees = -1; noPage = false; starts = 0;
    menuHomeLeftFrom(0); HomeGuestKeys now; tapOwed = false; flagDue = !hgReopened(); if (flagDue && hgServiceKeySample(&now)) quickSwapAsked(now.reserved0);      // called back by the second tap of a double one that began in Home
}
#endif
QS_STAYS bool quickSwapWanted() { return wants; }
#if !QUICK_SWAP_MENU
QS_STAYS bool quickSwapMayCome() { return wants || up || opens || tapOwed || flagDue; }
#endif
QS_STAYS bool quickSwapPress(u16 down, bool tap, u32 pen, bool xAlone) {
    xOnlyAt = xAlone ? __hg_vblank_count : 0;
    if (up || wants || opens) {
        if (up ? !handed : int(__hg_vblank_count - wantVb) >= 4) {      // what is pressed while it is on its way counts, too: tap, tap, A in one go
            unsigned k = tap ? Tap : 0; if (down & KEY_A) k |= A; if (down & KEY_B) k |= B; if (down & KEY_X) k |= X; if (down & KEY_Y) k |= Y; if (down & KEY_LEFT) k |= Left; if (down & KEY_RIGHT) k |= Right; if (down & KEY_UP) k |= QuickSwap::Up; if (down & KEY_DOWN) k |= QuickSwap::Down; keysDue = keysDue | k; if (pen) penDue = pen; }
        return true;
    }
    if (!tap || int(__hg_vblank_count - visitVb) > Line - Tapped || !can()) return false;
    wants = true; wantVb = __hg_vblank_count; if (!newPath.empty() || !nobody()) hgHwStrokeUpperTo(TopPose); hgHwStrokeLowerBack(); return true;      // Home's page has only just begun to come: it goes again
}

// ------------------------------------------------------------------ the first thread
#if !QUICK_SWAP_MENU
// Of a game that waits, or is to start: from its file, as its tile has it. (Not in homeEnding.cpp: the choice asks for it, and that one's piece lies in the same place.)
QS_STAYS std::string homeEndingTitleOf(const std::string &path) {
    struct Titles { char16_t of[8][128]; };
    std::string title; std::unique_ptr<Titles> t(new (std::nothrow) Titles{});
    if (FILE *f = t && !NavListing::rowIconType(path.c_str()) ? fopen(path.c_str(), "rb") : nullptr) {
        u32 at = 0, id = 0; u16 version = 0;
        if (!fseek(f, 0x234, SEEK_SET) && fread(&id, 1, 4, f) == 4 && id == 0x00030017) title = "Nintendo DSi Menu";      // the console's own menu, as in the row
        else if (!fseek(f, 0x68, SEEK_SET) && fread(&at, 1, 4, f) == 4 && at && !fseek(f, at, SEEK_SET) && fread(&version, 1, 2, f) == 2 && !fseek(f, at + 0x240, SEEK_SET) && fread(t.get(), 1, sizeof(Titles), f) >= 6 * 256) {
            const int titles = version >= 3 ? 8 : version == 2 ? 7 : 6;
            title = NavGameTitle::body(t->of[NavGameTitle::language(version, ms().getGameLanguage(), ms().getTitleLanguage(), [&](int i) { return i >= titles || !t->of[i][0]; })]);
        }
        fclose(f);
    }
    return title.empty() ? NavGameTitle::stem(path.substr(path.rfind('/') + 1)) : title;
}
static bool noRun;
QS_STAYS bool quickSwapRefused() { return noRun; }
// Home stays. (Two taps led into the game and back into Home, as often as they were tried, and the page this one was to come out of was left lying on the
// lower screen's blocks: the next visit showed its own page twice, one a third below the other.)
QS_STAYS void quickSwapNoPage() {
    noRun = true; chooses = -1; wants = false; if (!newPath.empty()) noPage = true;
    hgAsideWorn = true;                                  // the next Home is a new one, with all its memory: kept, it had none for this page at any later try either (29 Dec)
    homeWayOver(); if (d2LeafStands()) { d2LeafEnd(); d2BaseAgain(); }
    gameCasePausePaint(false);
}
#endif
void quickSwapRun() {
    navHeldRideEnds();
#if QUICK_SWAP_MENU
    sent = false; sure = 0; returns = ended = handed = false; refused = 0; homeward = 0; said = -1; starts = 0; fromRow = true;
    if (!can() || vblankCount - wantVb > 60) { wants = false; return; }      // (something else had the menu until now)
    launchStillAheadDrop(); homeWaitsPaintEnd(); homeWaitsCheckAhead(0, {}, {}, ""); snd().swapBank();      // their memory is the page's
#endif
#if !QUICK_SWAP_MENU
    if (menuHomeWayFirst()) return;
    const Within here; homeSwapSoundOpen();
#endif
    const int chosen = chooses; chooses = -1; opens = true; wants = false; navEarlyDisarm(); navEarlyCancel();      // (an arrow or Y would have started the row's movement by itself)
    const bool begun = begins(chosen); opens = false;
#if QUICK_SWAP_MENU
    if (!begun) { roomBack(); return; }
#else
    noRun = false; if (!begun) { quickSwapTrim(); hgSpareMemory(); }      // (begins() may have given Home's reserve)
#endif
#if !QUICK_SWAP_MENU
    if (!begun) { quickSwapNoPage(); if (chosen <= 0 && newPath.empty() && !nobody()) menuHomeAnew(); return; }      // no memory
#endif
    struct StopPipe { ~StopPipe() { pressure = 0; pipeService(true); } } stopPipe;
    while (up && !homeMenuLeaving()) {
        if (homeward) {
            keysGone();
            for (pullOver = true, pullAsk = false; pullBusy;) pullEnd();
            if (soundAsk) soundsNow();
            topSpritesBehind(screen); gameCasePausePaint(false);
            while (gives()) ;
#if !QUICK_SWAP_MENU
            { extern void homeTileClosed(); homeTileClosed(); }
            if ((all->rules.s.shut & 1) && !nobody()) { // the held one was closed: now it is given up. Not possible (a save is under way for two seconds): it is still held, and nothing is lost
                playedNote(0); bool gone = false; for (int i = 0; i < 120 && !(gone = homeMenuGiveUp()); ++i) swiWaitForVBlank();
                if (gone) { extern void homeCardStand(); homeCardStand(); homeEndingStays(); navFooterBehindSheet(); for (int i = 0; i < 4; ++i) bgOperations(true, false); }      // (unseen: its tile and its bar say Play before the page comes)
            }
#endif
            return;
        }
        if (returns) { keysGone(); if (soundAsk) soundsNow(); while (gives()) ; if (full) dropped = 0; handed = true; menuHomeLeftFrom(byTap ? HGA_HW_REPORT_CHOICE : 0); if (!menuHomeReturn()) handed = false; else if (full) hgHwStrokeLowerGone(); return; }
        if (ended) { keysGone(); menuHomeHop(); return; }
#if !QUICK_SWAP_MENU
        if (recall) { recalls(); continue; }
#endif
        if (soundAsk) soundsNow();
        pipeService();
        pullServes();
        const bool more = goesBack ? comesBack() : all->rules.s.mode == Go ? goes() : piece(all->rules.holding ? Bit : Piece) || ahead();      // (X is held: the next one is to come as soon as it may)
#if !QUICK_SWAP_MENU
        if (static int read; !more && read != opening && !pullBusy && homeSwapSoundOpen()) { read = opening; homeSoundEndings(); }      // the pull's sounds; asked for once, whether they are there or not
#endif
        // Always until the next refresh once there is nothing more to do, and in a pull after every piece: its painter has the time nobody else takes. (An arrow that waits in the
        // row's own queue, for the row to answer, ended this wait at once: from then on the painter had none, and the card went the short way.)
        if (!more && !pullBusy && all->rules.s.mode == Stand && restT > 12 && navHistoryPending()) navHistorySave();
        bgOperations(!more || pullBusy, false);
    }
}
// Home's page is ready below the screen's edge, and its upper picture in the held copy.
void quickSwapToRow() {
    if (!quickSwapHomes()) return;
#if !QUICK_SWAP_MENU
    const Within here;
#endif
    differsIn(screen, wallLevel < 16); homeward = 2;
#if QUICK_SWAP_MENU
    while (homeward != 3) { if (soundAsk) soundsNow(); swiWaitForVBlank(); }
    stops();
#else
    while (homeward != 3) { if (homeMenuLeaving()) return; swiWaitForVBlank(); }      // (an exit asked for meanwhile, the lid: nothing moves any more)
    stops();
#endif
#if !QUICK_SWAP_MENU
    if (lent) { gameCaseLeaveNow(); for (int y = 20; y < 192; ++y) armCopyMem32(screen + y * 256, wallRow(y), 512); topPut(screen + 20 * 256, 20, 172); }      // what stands above stays: it is Home's own picture from now on
#endif
    do swiWaitForVBlank(); while (REG_VCOUNT < 192 || REG_VCOUNT > 250);
    const auto ime = REG_IME; REG_IME = 0; up = false; homeward = 0; keysDue = 0; penDue = 0; d2LeafOver(); topSpritesRelease(); menuHomePlain(false); REG_IME = ime;
    goneOff();
#if QUICK_SWAP_MENU
    roomBack();
#else
    quickSwapTrim(); hgSpareMemory();
#endif
}
bool quickSwapReady() {                                // in the hidden visit at a game's start, a piece a call. false: all of it is there
    if (!can()) return false;
#if !QUICK_SWAP_MENU
    const Within here;
#endif
    readList(); if (!all || count < 2) return false;
    if (!room()) { quickSwapTrim(); return false; }
    if (!made) { groundMake(); return true; }
    return piece(Piece);
}
void quickSwapAhead(const std::string &on, bool idle) {
    static int rests; static u32 restVb;
    if (up || wants || !all) return;
#if !QUICK_SWAP_MENU
    const Within here;
    if (folderLent) { quickSwapTrim(); return; }        // (after a hop)
#endif
    const int id = quickSwapOf(on); if (id != rests) { rests = id; restVb = __hg_vblank_count; }
    // the frame has rested on a game that waits: as on the page, for A brings it from here, too
    if (id > 0 && !nobody() && can() && int(__hg_vblank_count - restVb) >= 12) { if (placesDue) { placesStep(); return; } if (asks(id, true)) return; }
    // A failed speculative read must not restart the double-tap window.
    static u32 retryAt;
    if (!idle || count < 2 || int(__hg_vblank_count - visitVb) < 90 || (retryAt && int(__hg_vblank_count - retryAt) < 0)) return;
    retryAt = 0;
#if !QUICK_SWAP_MENU
    if (aheadAt && int(__hg_vblank_count - aheadAt) < 0) return;
    aheadAt = 0;
#endif
    if (!room()) { quickSwapTrim(); retryAt = __hg_vblank_count + 90; return; }
    if (!made) { groundMake(); return; }
    piece(Bit) || lowerStep();
}
QS_STAYS bool quickSwapChoose(const std::string &path) {
    const int id = quickSwapOf(path); if (id <= 0 || nobody() || !can()) return false;      // (nobody is held: it starts as every game does, and goes on where it was)
    if (asked == id) { asked = 0; return false; }      // it was refused: the menu's own question comes
    chooses = id; keysDue = keysDue | A; fromRow = wants = true; wantVb = __hg_vblank_count; return true;      // (A was the key: it goes in as soon as the choice stands)
}
QS_STAYS std::string quickSwapStarts() {
    if (!newPath.empty()) {
#if QUICK_SWAP_MENU
        if (frees > 0 && all) freesPlace = all->games[frees].place;
#endif
        if (frees >= 0 || noPage) return newPath;
        // A or touch can resume an existing game instead. Only B leaves starts empty.
        newPath.clear();
    }
    const int id = starts; starts = 0; return id > 0 && id < count ? all->games[id].path : NoWord; }
// POWER with nobody held (Home's vertical blank). true: it was quick swap's. The first of two says nothing: the "?" is for a menu in which nothing is paused.
QS_STAYS bool quickSwapPower() {
    static u32 before; const u32 now = __hg_vblank_count;
    if (up || wants || opens) { if (up && !handed) keysDue = keysDue | Tap; return true; }
    if (!can()) return false;
    if (now - before <= u32(Line)) { before = 0; quickSwapFromRow(); } else before = now;
    return true;
}
QS_STAYS bool quickSwapFromRow() { if (!can()) return false; fromRow = wants = true; wantVb = __hg_vblank_count; return true; }
QS_STAYS int quickSwapCount() { return quickSwapOn() && can() ? count - nobody() - int(std::count_if(all->games, all->games + count, [](const Game &g) { return g.gone; })) : 0; }
// ------------------------------------------------------------------ the open games
QS_STAYS bool quickSwapOn() { readList(); return others(); }
QS_STAYS int quickSwapOf(const std::string &path) {
    if (!quickSwapOn() || path.empty()) return -1;
    if (homeMenuIsPausedPath(path)) return 0;
    for (int i = 1; i < count; ++i) if (!all->games[i].gone && !strcasecmp(path.c_str(), all->games[i].path)) return i;
    return -1;
}
#if !QUICK_SWAP_MENU
QS_STAYS uint32_t navPrintStamp(const u16 *small) {
    if (all && small) for (int i = 1; i < count; ++i) if (all->games[i].small == small) return all->games[i].left ? u32(all->games[i].left - 946684800) : 0;
    return 0;
}
#endif
QS_STAYS const u16 *quickSwapPicture(int id) {
    if (!all || id <= 0 || id >= count || all->games[id].gone) return nullptr;
    Game &g = all->games[id]; for (int i = 0; placesDue && i < 4; ++i) placesStep();
    if (!have(g.small, SmallDots)) return nullptr;
    smallStep(id); return g.has && !g.none ? g.small : nullptr;
}
QS_STAYS void quickSwapList(void (*note)(const std::string &)) { if (quickSwapOn()) for (int i = count - 1; i > 0; --i) if (!all->games[i].gone) note(all->games[i].path); }
QS_STAYS std::string quickSwapLandOn() { return refused && refusedId > 0 && refusedId < count && !all->games[refusedId].gone ? all->games[refusedId].path : NoWord; }
QS_STAYS int quickSwapAsks(const std::string &path) {
    if (!refused || up || quickSwapOf(path) != refusedId) return SwapAskNot;
    const int no = refused; refused = 0; asked = refusedId; refusedId = -1;
    return no == HOP_NO_NOW ? SwapAskSaving : no == HOP_NO_CHIP ? SwapAskNotNow : no == HOP_NO_GAME ? SwapAskNever : no == HOP_NO_CARD || no == HOP_NO_FAT ? SwapAskCard : SwapAskLost;
}
// The held one could wait, but every place is taken: the choice asks which one goes. true: it is about to open, and the start comes back here afterwards (quickSwapStarts).
QS_STAYS bool quickSwapFull(const std::string &path, const std::string &name) {
    if (!newPath.empty() && newPath == path && (frees >= 0 || noPage)) return false;
#if QUICK_SWAP_MENU
    // (no loader here: the card says it. The page is left behind by the time the start comes back: freesPlace)
    if (freesPlace && newPath == path) return false;
    newPath.clear(); frees = -1; freesPlace = 0; noPage = false;
    if (!homeWaitsFull()) return false;
    newPath = path; newName = name; fromRow = wants = true; wantVb = __hg_vblank_count; return true;
#endif
    u32 no; readList(); newPath.clear(); frees = -1; noPage = false;
    if (!all || !can() || nobody() || !hgSdHop(HGA_SD_HOP_ASK, 0, nullptr, 0, &no) || no != HOP_NO_ROOM) return false;
    newPath = path; newName = name; chooses = count - 1; fromRow = wants = true; wantVb = __hg_vblank_count; return true;
}
#if !QUICK_SWAP_MENU
// The one that was chosen to go, for its ending (after quickSwapKeep). false: nobody chose on the page.
QS_STAYS bool quickSwapLent(HomeEndingGone &to) {
    const int was = lent; lent = 0; if (!was || frees < 0 || !all) return false;
    const Game &g = all->games[frees]; const HomeGuestGameInfo *const own = homeMenuPausedGameInfo();
    to = HomeEndingGone{frees ? std::string(g.path) : std::string(own ? own->ndsPath : NoWord), g.name, nullptr, 0, 0, 0, 0, nullptr}; return true;
}
#endif
QS_STAYS void quickSwapKept() {                                  // the start did not happen: what was to go is kept, and the held one is Home's again
    u32 no; if (all) hgSdHop(HGA_SD_HOP_KEEP, HOP_KEEP_BACK | (frees > 0 ? all->games[frees].place : 0), nullptr, 0, &no);
    newPath.clear(); frees = -1; noPage = false; sent = false;
}
QS_STAYS std::string quickSwapOldest() { return count > 1 ? all->games[count - 1].path : NoWord; }
QS_STAYS bool quickSwapShut(const std::string &path) {
    for (int i = 0; placesDue && i < 4; ++i) placesStep();
    const int id = quickSwapOf(path); if (id <= 0) return true;
    if (!placeGiven(id)) return false;
    leaves(id); asked = 0; return true;
}
QS_STAYS void quickSwapLost(const std::string &path) { leaves(quickSwapOf(path)); asked = 0; }
QS_STAYS int quickSwapKeep(bool oldestGoes, const std::string &path) {
    readList(); if (!all) return SwapNever;
    if (newPath != path) { newPath.clear(); frees = -1; }      // (chosen for another start)
    u32 no; if (oldestGoes) frees = count - 1; if (frees > 0 && !all->games[frees].place) { placesDue = true; for (int i = 0; placesDue && i < 4; ++i) placesStep(); }
    if (frees >= 0) playedNote(frees);
    if (!frees) return SwapKept;                        // the held one itself was chosen: it does not wait, and ends when the other one starts
    alignas(32) static char root[512]; memset(root, 0, sizeof(root)); snprintf(root, 256, "%s", path.c_str());
    // Nobody chooses any more. The held one's picture wants 127 KB in one piece, and with six games open there were none left: it waited without a picture and a time.
    quickSwapTrim();
    while (lowerStep()) ;
    sendPrint();
    for (int i = 0; i < 120; ++i) {                     // a save under way: asked again
        if (!hgSdHop(HGA_SD_HOP_KEEP, frees > 0 ? all->games[frees].place : 0, frees > 0 ? root : nullptr, frees > 0 ? 512 : 0, &no)) return SwapNever;
        if (no != HOP_NO_NOW) break;
        bgOperations(true, false);
    }
    return !no ? SwapKept : no == HOP_NO_ROOM ? SwapFull : no == HOP_NO_CHIP || no == HOP_NO_NOW ? SwapNotNow : SwapNever;
}

// ------------------------------------------------------------------ from one game to the other
// HOME'S LAST TWO PICTURES STAND until the other game's own take their place (home_hop.h HOP_STAND_*): both as plain dots, the first engine showing
// block B, the second one block C as its layer, and each on the screen on which that game has it. So the lower screen goes to block A first, ahead of
// the beam; behind it B and C are written unseen; then one blank turns everything over.
QS_STAYS bool quickSwapStands() { return stood; }
#if !QUICK_SWAP_MENU
bool quickSwapStand() {
    stops(); if (!up || topSpritesHeld()) return false;
    constexpr u32 Bytes = WholeDots * 2; const u16 *const low = full ? all->low.dots : all->page;
    // Home stays: what lies in blocks A and C comes back at the next POWER (quickSwapBack). Block B's is in main memory anyway.
    armCopyMem32(all->top.dots, reinterpret_cast<const void *>(0x06400000), Bytes);
    armCopyMem32(all->shown, reinterpret_cast<const void *>(0x06020000), Bytes);
    leftAt = time(nullptr);
    swiWaitForVBlank();
    auto ime = REG_IME; REG_IME = 0; stood = true;
    *(vu16 *)0x0400006C = 0; *(vu16 *)0x0400106C = 0;
    VRAM_A_CR = VRAM_ENABLE; REG_DISPCNT = 0x00020000;
    REG_IME = ime;
    armCopyMem32(reinterpret_cast<void *>(0x06800000), low, Bytes);
    d2LeafEnd(); d2HopKeep(); up = false;
    VRAM_B_CR = VRAM_C_CR = VRAM_ENABLE;
    u16 *const first = reinterpret_cast<u16 *>(0x06820000), *const second = reinterpret_cast<u16 *>(0x06840000), *above = mainAbove ? first : second;
    for (int y = 0; y < 192; ++y) for (int bx = 0; bx < 4; ++bx, above += 64) armCopyMem32(above, reinterpret_cast<const void *>(TopBlocks + ((y >> 6) * 4 + bx) * 0x2000 + (y & 63) * 128), 128);
    armCopyMem32(mainAbove ? second : first, low, Bytes);
    swiWaitForVBlank();
    ime = REG_IME; REG_IME = 0;
    REG_DISPCNT = 0x00060000;
    VRAM_D_CR = VRAM_H_CR = VRAM_I_CR = VRAM_ENABLE; VRAM_C_CR = 0x84;
    *(vu32 *)0x04001000 = HOP_STAND_SUB; *(vu16 *)0x0400100E = HOP_STAND_BG3;
    *(vu16 *)0x04001030 = 0x100; *(vu16 *)0x04001032 = 0; *(vu16 *)0x04001034 = 0; *(vu16 *)0x04001036 = 0x100;
    *(vu32 *)0x04001038 = 0; *(vu32 *)0x0400103C = 0; *(vu16 *)0x04001050 = 0;
    *(vu16 *)0x04000304 = (*(vu16 *)0x04000304 & 0x7FFF) | (mainAbove ? 0x8000 : 0);
    REG_IME = ime;
    homesAgain();
    return true;
}
// THE NEXT POWER, IN THE OTHER GAME. The blocks have their own again. The game that came is the held one now, and the one Home came from is the first
// that waits: known without the card. Where its place is, the loader says when that is needed (placesStep).
QS_STAYS void quickSwapBack() {
    constexpr u32 Bytes = WholeDots * 2;
    stood = false;
    armCopyMem32(reinterpret_cast<void *>(0x06400000), all->top.dots, Bytes); armCopyMem32(reinterpret_cast<void *>(0x06020000), all->shown, Bytes);
    all->top.file.close(); all->low.file.close(); all->top.id = all->low.id = -1; all->top.ready = all->low.ready = false;
    int came = 0; for (int i = 1; i < count; ++i) if (homeMenuIsPausedPath(all->games[i].path)) came = i;
    if (came) {                                         // (0: the hop did not happen after all, and it is the same game)
        std::rotate(all->games, all->games + came, all->games + came + 1);
        for (Large &l : all->large) if (l.id >= 0) l.id = l.id == came ? 0 : l.id < came ? l.id + 1 : l.id;
        Game &was = all->games[1]; was.left = leftAt; was.place = 0; was.picture = 0; was.has &= !was.none; was.none = false; moved = true;
        if (all->rules.s.shut & 1) { shutPath = was.path; was.gone = true; }
        all->games[0].turn = was.turn + 1;              // as the hop counts (hop7.c use)
    }
    goneOff();
    placesDue = true;
}
QS_STAYS bool quickSwapMoved() { const bool was = moved; moved = false; return was; }
#endif
QS_STAYS const char *quickSwapComes() { return all->games[all->rules.s.sel].path; }
#endif
