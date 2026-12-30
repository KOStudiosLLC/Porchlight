#include "navFolderPop.h"
#if NAV_FOLDER_POP
#define POP_HELD (NAV_FOLDER_SMALL ? 3 : 4)                    // pictures for so many games
#ifdef __arm__
#include <calico.h>
#define STAMP_COPY(to, from, bytes) armCopyMem32(to, from, bytes)
#define POP_COPY(to, from, bytes) armCopyMem32(to, from, bytes)
#endif
#define STAMP_LOW 3
#if defined(HOME_GUEST_HW) && defined(__arm__)
// Home over a game sends the upper screen's picture with the processor, out of slow memory: in a long run of folders a picture took a good refresh, and every second one was lost. There its rows go onto the screen as they are made.
#include "graphics/topSprites.h"
#include "graphics/graphics.h"
extern volatile u32 vblankCount;
#define FOLDER_STRAIGHT 1
static inline int beamNow() { const int l = REG_VCOUNT; return l < 192 ? l + 71 : l - 192; }      // lines since the last blank; row y of the screen is shown in line 71 + y
static u32 straightVb = 0;                                       // the refresh it is made in: from the next one on the beam is behind it
#define STAMP_STRAIGHT(to, dots, y, a, e) topRowToo(to, dots, 20 + (y), a, e)
#define STAMP_BEHIND(y) if (straight()) while (vblankCount == straightVb && beamNow() <= 71 + 20 + (y)) {}
#else
#define FOLDER_STRAIGHT 0
#endif
#include "folderPopBody.h"
#include "folderPopPaint.h"
#include "folderToss.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "gameCaseInteriorRaster.h"
#include "graphics/draw2d.h"
#include "graphics/launchCard.h"
#include "graphics/navRowTile.h"
#include "graphics/ThemeTextures.h"
#include "graphics/topBox.h"
#include "iconTitle.h"
#include "navCatalogue.h"
#include "navSelectSheetView.h"
#include "navSpriteBudget.h"
#include "navThings.h"
#include "sound.h"
#include "navTrace.h"
#include "navTransition.h"
#include "navInput.h"
#include <nds.h>
#include <new>
#if NAV_FOLDER_SMALL
#include <malloc.h>
#include <unistd.h>
#endif

extern volatile u32 vblankCount;
#if NAV_FOLDER_SMALL
extern "C" char *fake_heap_end;
#endif
extern int titleboxXspacing;
#pragma GCC optimize ("Os")   // what every dot needs is in folderPopDraw.h

extern int navObjectFolderAt(uint32_t id);
extern bool navObjectBeside(int way, uint32_t &id, NavObject::Source &src, int &sheets, int &system);   // navObjectScene.cpp

namespace NavFolderPop {
namespace {
using namespace FolderPop;
// Small (Home, next to a held game): Two folders' boards and one folder's games, which the next one gets as soon as the stage is free (a third one's and a second one's in More); one picture
// of the stage; the shading for painting is unpacked each time. The same picture, a little later where one folder follows another.
// It tosses them all the same, as the menu does (26 Dec 2026: "not consistent across regular home and suspended home"): three finished pictures more, 60 KB.
constexpr bool Small = NAV_FOLDER_SMALL;
// Its back stands ready as a finished picture (folderPopDraw.h, StandingBack), it draws with a drawer of its own, and its games come up, go out and come back by themselves, in every refresh (navFolderLets.h).
// Home has the memory for that (74 KB) as long as a folder is on the stage and nobody else wants it (grow(), givesWay()); without it the folder is drawn as the menu gets to it.
struct Fast { StandingBack back; Drawer drawer; };             // drawer: its own, for it draws at any moment, also while somebody else has the shared room
Fast *fast = nullptr;
constexpr bool Tosses = NAV_FOLDER_TOSS;             // one folder follows another as finished pictures (folderToss.h); else it drops away and the next one comes up
constexpr int Sets = Small ? 2 : 3, Decks = Small ? 1 : Tosses ? 2 : Sets, Kept = Tosses ? 4 : 6, Strips = Small ? 1 : 2, Games = std::min(Most, int(NavFolderContents::MaxChildren)), Places = Small ? Games : std::min(Most, Games + 1), LineWide = Tosses ? 256 : Wide, LineLeft = Tosses ? int(StageCompose::StageColumn) : 0, Nowhere = -1;   // the last place: a game that has just been put into it
static_assert(Places <= Held, "every game has its pictures");

// A picture as every tile has it.
struct Art {
    alignas(4) uint8_t tiles[512]; uint16_t colours[16]; bool there : 1, flipX : 1, flipY : 1, folder : 1; uint8_t stack, borrowed = 0;   // stack: a folder's front without a picture of its own: the one that its tile borrows, on so many sheets; borrowed: a game's picture is the theme's, 1 + its system
    void set(const uint8_t *t, const uint16_t *c, bool fx, bool fy, int sheets = 0) { there = t && c; stack = there ? uint8_t(sheets) : 0; flipX = fx; flipY = fy; if (there) { memcpy(tiles, t, sizeof tiles); memcpy(colours, c, sizeof colours); } }
    bool same(const uint8_t *t, const uint16_t *c, bool fx, bool fy, int sheets = 0) const { return there == (t && c) && (!there || (stack == sheets && flipX == fx && flipY == fy && !memcmp(tiles, t, sizeof tiles) && !memcmp(colours, c, sizeof colours))); }
    bool same(const Art &a) const { return folder == a.folder && same(a.there ? a.tiles : nullptr, a.colours, a.flipX, a.flipY); }
};
// What a folder is made from. Those that were opened are remembered: coming back out needs no card.
struct Raw { uint32_t id, used; Art own, game[Places]; int games; bool known, met, row; uint8_t gave, coming; };   // coming: the pictures of so many at the end are still being read; known: its games; met: its own picture (or that it has none); row: the games as their tiles showed them; gave: so many at the end were put into it just now
// A folder's pictures as they are drawn. The last few stay: back to a folder, or out of one, nothing has to be made.
struct Set {
    enum : uint8_t { Boards = 1, Picture = 2, Label = 4 };     // still to be made; the games' labels from 4 up
    uint32_t used, theme, made; uint8_t todo; Look look; Raw raw; Board face, in; Front front; struct Deck *deck;   // deck: its games' pictures, nullptr: somebody else has them
    bool stands() const { return raw.id && !(todo & (Boards | Picture)); }
    bool full() const, begun() const;                          // begun: enough of it is there for the first of its games to come up
};
struct Deck { Cards cards; Set *of; bool backs; };
bool Set::full() const { return stands() && raw.known && deck && deck->backs && !(todo >> 2); }
bool Set::begun() const { return stands() && raw.known && deck && deck->backs && !(todo & Label); }
constexpr int PaintRoom = sizeof(FolderPopArt::Shades::front) + sizeof(FolderPopArt::Shades::card) + sizeof(FolderPopArt::Shades::rear);
struct Room {
    Set set[Sets]; Deck deck[Decks]; Raw kept[Kept]; alignas(4) uint8_t back[sizeof(FolderPopArt::Shades::back)], soft[sizeof(FolderPopArt::Shades::soft)]; alignas(4) uint8_t paints[Small ? 1 : PaintRoom]; Tables tables; Icon icon; Covered covered;
    Art put[Places]; alignas(4) uint16_t strip[Strips][(Tall - Mid) * LineWide];    // what the rows under the stage hold without the folder; a line that is as wide as the screen where a folder can come from its side
    Stamp stamp[Tosses ? Toss::Most : 0];                      // finished pictures of the last folders, for their flight
    u16 tones[Tosses ? Toss::Low : 0][256];                    // the colours of those that lie lowest in the pile
    Peep peep[Tosses ? 1 : 0];                                 // the games as they looked out of the one that stood there
    Fast fast_[Small ? 0 : 1];
};
#ifndef FOLDER_ROOM
#define FOLDER_ROOM() new (std::nothrow) Room()
#endif
Room *room = nullptr; bool refused = false;
// A third folder's pictures and a second one's games, as the menu has them: the neighbour on either side is ready, and back on the last folder nothing is made anew.
// Without it the next folder of a quick second press came three refreshes later than in the menu. Home has it on the terms of Fast, and it goes first.
struct More { Set set; Deck deck; };
More *more = nullptr;
template <class T> struct Each {
    T *own; int count; T *extra;
    struct At { const Each &all; int i; T &operator*() const { return i < all.count ? all.own[i] : *all.extra; } void operator++() { ++i; } bool operator!=(const At &a) const { return i != a.i; } };
    At begin() const { return {*this, 0}; } At end() const { return {*this, count + (extra != nullptr)}; }
};
Each<Set> sets() { return {room->set, Sets, Small && more ? &more->set : nullptr}; }
Each<Deck> decks() { return {room->deck, Decks, Small && more ? &more->deck : nullptr}; }
#if NAV_FOLDER_SMALL
Room *lent = nullptr;                                          // the room, while something else has it: until then there is no folder
#endif

Folder f;                                                      // the one on the stage
Set *shown = nullptr;                                          // ... and its pictures
Set *next = nullptr; uint32_t wantedId = 0, wantedGeneration = 0, generations = 0;   // what the row stands on
Art gift[2]; int gifts = 0, giving = 0; uint32_t giftFor = 0;  // what is put into the folder that is asked for next; how many of them jump in as it rises
int late = 0, patience = 0;                                    // its other games, just read (room->put); ticks it may still wait for them
bool want = false, returns = false, some = false;                            // returns: it comes with its games on their way into it; some: it was opened before all of its games were read
bool inside = false, entered = false;                          // the row is its own and stands on the way back; it has been opened, and that row has not said yet where it stands
uint32_t cameFrom = 0, cameVb = 0;                             // the folder that was left a moment ago: it comes with its games, whatever holds the stage until then
Set *ahead = nullptr;                                          // ... not seen from outside yet: its games' pictures are made while its row is read
bool painted = false, lost = true, laid = false; uint32_t seen = 0, stripSeen = 0, stageSerial = 0, clock = 0, paintedVb = 0;
Ground ground; bool groundKnown = false; uint32_t themeKey = 0; Tile tile;
NavObject::Look looks;

#include "navFolderSounds.h"
#include "navFolderFall.h"
int sineOf(int a) { return sinLerp(int16_t(a)); }
Drawer &pen() { static_assert(sizeof(Drawer) <= GameCaseInteriorRaster::DrawingRoom, "the folder's drawer has outgrown the shared room"); if (!Small || fast) return fast->drawer; return *reinterpret_cast<Drawer *>(GameCaseInteriorRaster::drawingRoom()); }
uint32_t mixIn(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

Raw *keptFor(uint32_t id) { if (id) for (Raw &r : room->kept) if (r.id == id) return &r; return nullptr; }
void keep(const Raw &r) { Raw *to = keptFor(r.id); const bool row = to && to->row; if (!to) { to = &room->kept[0]; for (Raw &k : room->kept) if (k.used < to->used) to = &k; } *to = r; to->row = row; to->used = ++clock; if (r.coming) { to->known = false; to->games = to->coming = 0; } }

// The tile's own colours, the commonest first: the boards are made of them.
void readTile(const NavObject::Source &src) {
    uint32_t key = 2166136261u; if (src.material && src.materialPalette) for (unsigned i = 0; i < src.materialColours; ++i) key = mixIn(key, src.materialPalette[i]); key = mixIn(key, uint32_t(uintptr_t(src.material))) | 1;
    if (key == themeKey) return;
    themeKey = key; groundKnown = false; tile = Tile{}; if (!src.material || !src.materialPalette) return;
    int n[16] = {}; for (int i = 0; i < 64 * 64 / 2; ++i) { const uint8_t two = src.material[i]; ++n[two & 15]; ++n[two >> 4]; } n[0] = 0;
    for (; tile.tones < Tile::Most; ++tile.tones) { int b = 0; for (int i = 1; i < 16; ++i) if (n[i] > n[b]) b = i; if (!n[b]) break; tile.tone[tile.tones] = rgbOf(src.materialPalette[b]); tile.share[tile.tones] = n[b] >> 4; n[b] = 0; }
}
void readGround(const uint16_t *back) {
    ground.n = 0; for (int y = 41; y < 130; y += 6) for (int x = 38 + (y & 3); x < 154; x += 6) ground.add(back[y * 256 + x]);
    groundKnown = true;
}

// A place for this folder's pictures: its own from before, or the one longest unused.
Set &setFor(uint32_t id) {
    Set *to = nullptr; for (Set &s : sets()) if (s.raw.id == id) { to = &s; break; }
    if (!to) { for (Set &s : sets()) if (&s != shown || f.gone()) if (!to || s.used < to->used) to = &s; if (to == ahead) ahead = nullptr; to->raw = Raw{}; to->raw.id = id; to->todo = Set::Boards | Set::Picture; }
    to->used = ++clock; if (to->theme != themeKey) { to->theme = themeKey; to->todo |= Set::Boards | Set::Picture; }
    return *to;
}
// Several games, and all of them have the same picture (programs without one of their own mostly).
bool alike(const Raw &r) { const int n = r.games - r.coming; if (!r.known || n < 2 || !r.game[0].there || r.game[0].folder) return false; for (int i = 1; i < n; ++i) if (!r.game[i].same(r.game[0])) return false; return true; }
void takeOwn(Set &s, const uint8_t *t, const uint16_t *c, bool fx, bool fy, int sheets = 0) { s.raw.met = true; if (s.raw.own.same(t, c, fx, fy, sheets)) return; const bool was = s.raw.own.there && !s.raw.own.stack && !sheets; s.raw.own.set(t, c, fx, fy, sheets); s.todo |= was && s.stands() ? Set::Picture : Set::Boards | Set::Picture; }
void takeGames(Set &s, int n, const Art *art, int gave = 0, int coming = 0) {
    const int had = s.raw.known ? s.raw.games - s.raw.coming : 0, now = n - coming; const bool one = alike(s.raw); s.raw.gave = uint8_t(gave);
    for (int i = 0; i < n; ++i) if (i >= had || (i < now && !s.raw.game[i].same(art[i]))) { s.raw.game[i] = i < now ? art[i] : Art{}; s.todo |= uint8_t(Set::Label << i); }
    s.raw.coming = uint8_t(std::max(0, n - std::max(had, now))); s.raw.games = n; s.raw.known = true; if (const bool is = alike(s.raw); is != one || (is && s.todo >> 2)) s.todo |= uint8_t((Set::Label << n) - Set::Label); s.todo &= uint8_t((Set::Label << n) - 1); }

Art art[Games];
// The theme's own picture for a game without one: what its tile shows.
void borrow(Art &a) { a.there = (a.borrowed > 1 && systemIcon(a.borrowed - 1, a.colours, a.tiles)) || unknownIcon(a.colours, a.tiles); a.flipX = a.flipY = false; }
void borrowAnew(Raw &r) { for (int i = 0; i < r.games; ++i) if (r.game[i].borrowed) borrow(r.game[i]); }
int artOf(const NavFolderContents::Sample &sample) {
    int n = 0; for (int i = 0; i < sample.count && n < Games; ++i) { const NavFolderContents::Child &c = sample.children[i];
        Art &a = art[n++]; a.folder = c.kind == NavFolderContents::Kind::Folder; a.borrowed = 0; if (c.hasIcon || a.folder) { a.set(c.hasIcon ? c.icon : nullptr, c.palette, false, false); continue; }
        a.borrowed = uint8_t(1 + c.system); borrow(a); }
    return n;
}

// A folder without a picture of its own: the one that its tile borrows, or its system's.
void worn(NavObject::Source &src, int &sheets, int system) { if (!sheets || !system) return; Art &a = art[0]; if (!systemIcon(system, a.colours, a.tiles)) sheets = 0; src.icon = sheets ? a.tiles : nullptr; src.iconPalette = a.colours; }

// The shading that only painting needs: front, card, rear, one after the other.
void unpackPaints(uint8_t *to) { using namespace FolderPopArt; shades.front = to; shades.card = to + Size[OfFront]; shades.rear = shades.card + Size[OfCard]; unpack(OfFront, to); unpack(OfCard, to + Size[OfFront]); unpack(OfRear, to + Size[OfFront] + Size[OfCard]); }
// The same in the shared room, each when it is needed. The front lies at the room's end, behind the drawer: from one folder to the next it is mostly still there, and reading that it is takes a tenth of unpacking it.
void paintsFor(bool front, bool card, bool rear) {
    using namespace FolderPopArt; uint8_t *const all = GameCaseInteriorRaster::drawingRoom(), *const c = all + Cells + Grown * Grown * 2, *const r = c + Size[OfCard], *const f = all + ((GameCaseInteriorRaster::DrawingRoom - Size[OfFront]) & ~size_t(31));
    if (front) { static uint32_t stood = 0; auto reads = [&] { uint32_t h = 1; const uint32_t *w = reinterpret_cast<const uint32_t *>(f); for (int i = 0; i < Size[OfFront] / 4; i += 4, w += 4) h = (((h ^ w[0]) * 0x01000193u ^ w[1]) * 0x01000193u ^ w[2]) * 0x01000193u ^ w[3], h *= 0x01000193u; return h; };
        if (!stood || reads() != stood) { unpack(OfFront, f); stood = reads(); } shades.front = f; }
    if (card) { unpack(OfCard, c); shades.card = c; } if (rear) { unpack(OfRear, r); shades.rear = r; }
}
void parts(Deck &d) { if (d.of) { d.of->deck = nullptr; d.of->todo |= uint8_t(((Set::Label << Places) - 1) & ~(Set::Label - 1)); d.of = nullptr; } }
// The pictures of this folder's games: its own, or those of a folder that does not stand on the stage. False: it has to wait.
bool takeDeck(Set &s) {
    if (s.deck) return true;
    Deck *to = nullptr; for (Deck &d : decks()) if (!d.of) { to = &d; break; } else if (d.of != shown || f.gone()) if (!to || d.of->used < to->of->used) to = &d;
    if (!to) return false;
    parts(*to); to->of = &s; to->cards.alike = false; s.deck = to; s.todo = uint8_t((s.todo & (Set::Label - 1)) | (s.raw.known ? (Set::Label << s.raw.games) - Set::Label : 0)); return true;
}
// One piece of the pictures. False: nothing is left to make, or not yet.
bool makeOne(Set &s) {
    if (!s.raw.id) return false;
    static_assert(!Small || std::max(sizeof(Drawer), size_t(Cells + Grown * Grown * 2 + PaintRoom)) + 32 + sizeof(FolderPopArt::Shades::front) <= GameCaseInteriorRaster::DrawingRoom, "the front has no place behind the drawer"); cells = GameCaseInteriorRaster::drawingRoom(); grown = reinterpret_cast<u16 *>(cells + Cells); auto paints = [&](bool front, bool card, bool rear) { if (Small) paintsFor(front, card, rear); };
    Icon &icon = room->icon; auto from = [&](const Art &a) { icon.from(a.there ? a.tiles : nullptr, a.colours, a.flipX, a.flipY); };
    if (s.raw.met && s.todo & Set::Boards && groundKnown) { from(s.raw.own); s.look = lookFor(tile, ground, icon, s.raw.own.stack); const Look &m = s.look; makeBoard(s.face, m.face, m.lit, m.mid, m.dark); makeBoard(s.in, m.in, m.inLit, m.in, m.inDark, m.pastel); s.todo &= uint8_t(~Set::Boards); s.todo |= Set::Picture; if (alike(s.raw)) s.todo |= uint8_t((Set::Label << s.raw.games) - Set::Label); return true; }
    if (s.raw.met && s.todo & Set::Picture && !(s.todo & Set::Boards)) { from(s.raw.own); paints(true, false, false); makeFront(s.front, icon, s.look, s.raw.own.stack); s.todo &= uint8_t(~Set::Picture); s.made = ++clock; if (&s == shown) seen = 0; return true; }
    if (!takeDeck(s)) return false;
    Cards &cards = s.deck->cards; if (!s.deck->backs) { paints(false, false, true); makeCardBody(cards); s.deck->backs = true; return true; }
    if (s.todo >> 2 && alike(s.raw)) { if (s.todo & Set::Boards) return false; if (const int n = s.raw.games - s.raw.coming; s.todo & ((Set::Label << n) - Set::Label)) { from(s.raw.game[0]); paints(false, true, false); makeAlike(cards, n, icon, s.look.face); s.todo &= uint8_t(~((Set::Label << n) - Set::Label)); return true; } return false; }
    bool made = false; const bool all = cards.alike;             // all: they had two pictures between them, and now each gets its own: none is left with half of it
    for (int i = 0; i < Places; ++i) if (s.todo & Set::Label << i) { if (i >= s.raw.games - s.raw.coming) return made; if (s.raw.game[i].folder && !groundKnown) return made; from(s.raw.game[i]); if (s.raw.game[i].folder) makeSmall(cards, i, icon, lookFor(tile, ground, icon)); else { paints(false, true, false); makeCard(cards, i, icon); } s.todo &= uint8_t(~(Set::Label << i)); made = true; if (!all) return true; }
    if (made) return true;
    return false;
}

// The stage as it is without anything on it; from there on only what changes is drawn.
void emptied() { FolderToss::gaps() = false; for (int y = 0; y < Mid; ++y) room->covered.x[y][0] = room->covered.x[y][1] = Wide; room->covered.valid = true; seen = 0; lost = laid = false; }
// The bare stage and the folder on it go out as one picture: no frame without it in between.
struct Together { bool on = false; void begin() { if (!tex().bgSubDeferred()) { tex().deferBgSub(true); on = true; } } ~Together() { if (on) tex().deferBgSub(false); } };
const uint16_t *inks = nullptr;                               // the theme's own colours, if it has them
bool stripBusy = false;                                        // the menu is drawing it just now
void stripAnew(const ThemeTextures::CaseStage &s) {
    if (stripSeen != ThemeTextures::stripSerial) {             // somebody has drawn that strip anew: it is as it should be without the folder
        laid = false; stripSeen = ThemeTextures::stripSerial; const int at = Mid * 256;
        for (int y = 0; y < Tall - Mid; ++y) { memcpy(room->strip[0] + y * LineWide, s.first + at + y * 256 - LineLeft, LineWide * 2); if (Strips > 1 && s.second) memcpy(room->strip[Strips - 1] + y * LineWide, s.second + at + y * 256 - LineLeft, LineWide * 2); }
        for (int y = Mid; y < Tall; ++y) room->covered.x[y][0] = room->covered.x[y][1] = Wide;
    }
}
bool open(ThemeTextures::CaseStage &s, uint16_t *frame, uint8_t *alpha, Together &both) {
    const bool anew = lost || !ThemeTextures::_caseStageHeld;
    if (anew) { both.begin(); memset(alpha, 0, GameCaseRaster::Pixels); if (!tex().drawGameCase(frame, alpha, 4096)) return false; emptied(); }
    else tex().stageClaim();
    if (!tex().caseStageOpen(s, false, anew)) return false;
    inks = s.colours;
    if (stageSerial != s.serial) { stageSerial = s.serial; groundKnown = false; }
    if (!groundKnown) readGround(tex().stageGround());
    stripAnew(s);
    return true;
}
volatile bool painting = false;                                // the interrupt may come in the middle of a picture
int16_t solidFrom[Mid] = {}, solidTo[Mid] = {};                // ... and above it, in the picture that is there now: what is deleted bursts out of it (navBurst.h), from the hand as well
int16_t body[Tall - Mid][2] = {};                              // the rows on the line below the stage: from where to where nothing is seen through the folder
Target onto(const ThemeTextures::CaseStage &s) { FolderToss::gaps() = false; return {s.first, s.second, s.back0, s.back1, s.colours, room->strip[0] + LineLeft, room->strip[Strips - 1] + LineLeft, &room->covered, LineWide}; }
// Its back as a finished picture. -> it stands there (made now, if it is not and the folder is calm). f.kept says so to everything that moves.
StandingBack *board() { return fast ? &fast->back : nullptr; }
bool boardIs(const ThemeTextures::CaseStage &s) { const StandingBack *const k = board(); return k && k->of == shown->raw.id && k->look == shown->made && k->theme == themeKey && k->serial == s.serial; }
void onBoard() { f.kept.on = true; f.kept.home = false; f.kept.yaw = f.yaw.x + f.aside; f.kept.tilt = f.tilt.x; f.kept.roll = f.roll.x; }   // its front and its games go on swaying as they are, and the back follows in steps nobody sees (a fifth of a dot)
bool boardNear(float far) { const StandingBack &k = *board(); return k.open == (f.open.x > .3f) && std::fabs(k.yaw - f.yaw.x - f.aside) < far && std::fabs(k.tilt - f.tilt.x) < far && std::fabs(k.roll - f.roll.x) < far; }
void makeBoard(const ThemeTextures::CaseStage &s, bool shut = false) {   // shut: as if it were, however far it is open
    StandingBack &k = *board(); const float sq = f.squash.x; f.squash.x = 0; f.kept.on = f.kept.home = true; k.yaw = f.kept.yaw = f.yaw.x + f.aside; k.tilt = f.kept.tilt = f.tilt.x; k.roll = f.kept.roll = f.roll.x; k.open = !shut && f.open.x > .3f;
    const float open = f.open.x, give = f.give.x; if (!k.open) f.open.x = f.give.x = 0;   // as it is shut: how dark it is inside is the drawer's (darkAt)
    const int games = f.count; f.count = 0;                     // without them: one that hung in the air over its shadow left a hole there, as wide as it is
    Drawer &d = pen(); d.with(room->tables); d.count = d.airs = 0; d.frontDots = nullptr; d.build(f, shown->face, shown->in, shown->front, (shown->deck ? shown->deck : room->deck)->cards); d.keep(k, onto(s), 9 * 256, f);
    k.of = shown->raw.id; k.look = shown->made; k.theme = themeKey; k.serial = s.serial; ++k.made; f.squash.x = sq; f.open.x = open; f.give.x = give; f.count = games; onBoard();
}
extern bool letting, out; bool aloft();                        // it lets its games out, or takes them in, by itself; out: it has left the stage for that (navFolderLets.h)
#include "navFolderToss.h"
// At rest it can go by itself, in the very refresh of a press (topBox.h). Not where one folder is tossed onto the other: taken by the press it fell, and the next one came up from below.
void ready(const Drawer &d) {
    if (Tosses || f.gone() || f.doing != Folder::Doing::Rests || !want || flight.on() || toWay || f.carried || std::fabs(f.outY) > 2 || d.lift) return;
    int16_t l[Mid], r[Mid], sl[Mid], sr[Mid];
    for (int y = Mid; y < Tall; ++y) if (room->covered.x[y][0] < room->covered.x[y][1]) return;
    for (int y = 0; y < Mid; ++y) { const Drawer::Extent &x = d.extent[y]; l[y] = room->covered.x[y][0]; r[y] = room->covered.x[y][1]; sl[y] = x.solid0; sr[y] = x.solid1; if (l[y] >= r[y]) l[y] = r[y] = 0; if (sl[y] >= sr[y]) sl[y] = sr[y] = l[y]; }
    tex().stageFolderReady(l, r, sl, sr);
}
void close(const Drawer &d, const Sides &w) { const int top = std::min(d.rowFirst, w.top), end = std::max(d.rowEnd, w.end); if (top < end) tex().caseStageClose(top, end - 1, std::min(d.colFirst, w.a), std::max(d.colEnd, w.e), false); ThemeTextures::_caseStageStraight = false; }

bool keeps(const ThemeTextures::CaseStage &s) {
    if (!fast) return false;
    const bool lets = f.doing == Folder::Doing::Lets, held = f.kept.on; if (letting && held && !f.gone() && boardIs(s)) { if (!lets) onBoard(); return true; }
    f.kept.on = false; if (f.gone() || s.second || !shown || f.carried || !(f.doing == Folder::Doing::Rests || (lets && f.since > 60 && !f.anyInAir())) || std::fabs(f.outY) > .3f) return false;
    auto calm = [](const Spring &q, float to, float off, float v) { return std::fabs(q.x - to) < off && std::fabs(q.v) < v; };
    if (!calm(f.size, 1, .002f, .002f) || !calm(f.roll, f.roll.x, 1, .04f) || !calm(f.tilt, f.tilt.x, 1, .05f) || !calm(f.yaw, f.yaw.x, 1, .10f) || !calm(f.squash, 0, .012f, .01f) || f.fly.size != 1 || !looks.idle()) return false;
    bool hops = f.pops != Folder::Up; for (int i = 0; i < f.count; ++i) hops |= std::fabs(f.card[i].up.v) > .2f;   // a game moves: the new back can wait, no picture is left out for it
    if (boardIs(s) && boardNear(hops ? 1 : .3f)) onBoard(); else makeBoard(s);
    return true;
}
void drawOn(const ThemeTextures::CaseStage &s) {
    const bool none = f.gone() || aloft(); if (none) f.kept.on = false;
    const bool kept = !none && keeps(s); const Sides wide = sides(s); Drawer &d = pen(); d.with(room->tables); d.count = d.airs = 0; d.frontDots = nullptr; d.till = stripBusy ? Mid : Tall;   // the menu draws the line under the stage just now: it keeps what it has of the folder until that is done
    if (!none) { d.build(f, shown->face, shown->in, shown->front, (shown->deck ? shown->deck : room->deck)->cards, !kept); if (kept) { d.seen = mixIn(mixIn(d.seen, board()->made), uint32_t(d.movedY << 16 ^ (d.movedX & 0xFFFF)) ^ uint32_t(d.squashed)); d.seen += !d.seen; } if (d.seen == seen) { if (!letting) peepsAhead(s); return; } } else d.seen = 0;
    Target to = onto(s);
    topBoxUnready();
    const bool was = painting; painting = true;
    if (kept) { to.line = FolderToss::nearLine(); d.drawOver(to, *board()); } else
    d.draw(to, int((9 + f.y.x * -.4f) * 256));
    if (d.till == Tall) for (int y = 0; y < Tall - Mid; ++y) { body[y][0] = d.extent[Mid + y].solid0; body[y][1] = d.extent[Mid + y].solid1; }
    for (int y = 0; y < Mid; ++y) { solidFrom[y] = d.extent[y].solid0; solidTo[y] = d.extent[y].solid1; }
    painting = was; close(d, wide); ready(d);
    seen = d.till == Tall ? d.seen : 0; painted = !none || d.till != Tall; paintedVb = vblankCount;
}
void paint(uint16_t *frame, uint8_t *alpha) {
    ThemeTextures::CaseStage s; Together both; if (!open(s, frame, alpha, both)) return;
    if (Tosses && flying) paintFlight(s); else drawOn(s);
}

#if NAV_FOLDER_SMALL
// By the menu's own thread, as everything that asks for memory: what goes by itself is asleep then.
bool grows = false;                                            // ... and does not give away what it is just getting
void grow() {
    if (!room || (fast && more)) return;
    auto spare = [](size_t bytes) { constexpr size_t Leaves = 64 * 1024; const size_t top = reinterpret_cast<uintptr_t>(sbrk(0)), end = reinterpret_cast<uintptr_t>(fake_heap_end); return size_t(mallinfo().fordblks) + (end > top ? end - top : 0) >= bytes + Leaves; };
    grows = true; if (!fast && spare(sizeof(Fast))) fast = new (std::nothrow) Fast;
    if (fast && !more && spare(sizeof(More))) more = new (std::nothrow) More(); grows = false;
}
// The third place goes: what is still needed of it moves into one of the two that stay.
bool sheds() {
    if (!more) return false; Set *const from = &more->set, *to = nullptr; Deck &games = more->deck, &stays = room->deck[0];
    if (games.of && (games.of == shown || (games.of == next && stays.of != shown))) { parts(stays); stays = games; stays.of->deck = &stays; games.of = nullptr; } else parts(games);
    if (from == shown || from == next || from == ahead) for (Set &s : room->set) if (&s != shown && &s != next && (!to || s.used < to->used)) to = &s;
    if (to == ahead || (!to && from == ahead)) ahead = nullptr;
    if (to) { if (to->deck) to->deck->of = nullptr; *to = *from; if (to->deck) to->deck->of = to; for (Set **const one : {&shown, &next, &ahead}) if (*one == from) *one = to; }
    else if (from->deck) from->deck->of = nullptr;
    More *const was = more; more = nullptr; delete was; return true;
}
bool slim() { if (painting || grows) return false; if (sheds()) return true; if (!fast) return false; Fast *const was = fast; letting = f.kept.on = false; fast = nullptr; delete was; return true; }
#else
void grow() {}
bool slim() { return false; }
#endif
// Whose picture is still to be made: these wait between the boards.
void bareOnes() { for (int i = 0; i < f.count; ++i) f.card[i].bare = f.card[i].in && shown->todo & Set::Label << i; }
void begin() {
    Fall::live = false; flight.clear(); flying = false; toWay = 0; peepOf = 0; const int way = tossIn; tossIn = 0;   // (whatever is still in the air left another one)
    shown = next; next = nullptr; some = out = false; looks = NavObject::Look{}; grow();
    if (inside) { f.opened(); return; }
    if (Tosses && way && !returns && !giving) { gapped(); Alone::first = true; flight.turn(shown->raw.id, stampFor(*shown), way); flight.step(); f.tiles = nullptr; f.lies(shown->begun() ? shown->raw.games : 0); f.carried = false; cameFrom = 0; ahead = nullptr; bareOnes(); return; }
    const int n = (returns || giving ? shown->full() : shown->begun()) ? shown->raw.games : 0; f.tiles = returns && n && !giving ? &Fall::row : nullptr;
    if (giving && n) f.receive(n, giving); else if (returns && n) f.takeBack(n); else { f.arrive(n); if (fast) f.yaw.x = -23; }   // (its back does not turn on the way up)
    if (giving) gifts = 0;
    f.carried = false; returns = false; giving = 0; cameFrom = 0; ahead = nullptr; bareOnes();
}
// The row inside stands on the way back, or will in a moment: the folder stays, open.
bool stays() { return want ? inside : entered && f.since < 90 && !navTransitionHolding() && Fall::row.first == 1 && ms().cursorPosition[ms().secondaryDevice] == 0; }
void falls();
void leave(bool asked) { toWay = 0; if (f.gone()) return; if (f.doing == Folder::Doing::Lets) { if (asked) f.ready(); } else { f.leaves(); falls(); } }
#include "navFolderLets.h"
bool canLook() { return !f.gone() && !flying && !toWay && want && shown && shown->raw.id == wantedId && (f.doing == Folder::Doing::Rests || (inside && f.doing == Folder::Doing::Lets && f.since > 30)) && !f.carried; }
}

static void moveIn() {
    sine = sineOf; heard = Heard::noted; FolderPopArt::unpack(FolderPopArt::OfBack, room->back); FolderPopArt::unpack(FolderPopArt::OfSoft, room->soft); shades.back = room->back; shades.soft = room->soft; if constexpr (!Small) { unpackPaints(room->paints); fast = room->fast_; } room->tables.learn(); if (Tosses) flight.tones = room->tones;
}
bool here() {
    if (room) return true;
#if NAV_FOLDER_SMALL
    if (lent) return false;
#endif
    if (refused) return false;
    if (GameCaseInteriorRaster::drawingRoom()) room = FOLDER_ROOM(); if (navTrace()) { char note[64]; snprintf(note, sizeof note, "folder: room %u", unsigned(sizeof(Room))); navLogNote(note); } if (!room) { refused = true; navLogNote("folder: no memory for the new one"); return false; }
    moveIn(); return true;
}
#if NAV_FOLDER_SMALL
static_assert(sizeof(Room) >= 256 * 192 * sizeof(u16), "the manual's picture lies here while it is read (gameCover.cpp, FolderLoan)");
void *lend(size_t bytes) {
    if (!room || bytes > sizeof(Room) || want || !f.gone() || painted) return nullptr;
    vanish(); shown = ahead = nullptr; gifts = late = patience = 0; cameFrom = 0; sheds(); lent = room; room = nullptr; return lent;
}
void giveBack() {
    if (!lent) return;
    room = new (lent) Room(); lent = nullptr; stripSeen = ThemeTextures::stripSerial - 1; moveIn();   // as at the start: what it knew of folders it reads again
}
#endif
static __attribute__((noinline)) void selects(uint32_t id, const NavObject::Source &tiles, bool within, int sheets, int system) {
    NavObject::Source src = tiles; worn(src, sheets, system);
    readTile(src); inside = within; entered = false; const uint32_t left = vblankCount - cameVb < 180 ? cameFrom : 0; const bool home = !within && id && left == id; if (!home) { cameFrom = 0; ahead = nullptr; }
    const bool same = want && wantedId == id; if (!same) wantedGeneration = ++generations;
    const int at = rowAt(), was = rowWas == Nowhere && left && !home && !within ? navObjectFolderAt(left) : rowWas, way = at < was ? -1 : 1; rowWas = at;   // (on from a folder that was left a moment ago and is not there yet: from the side as well)
    if (Tosses && !same) tossIn = was != Nowhere && at != was && !within && !home && !gifts ? way : 0;
    want = true; wantedId = id;
    if (!f.gone() && shown && shown->raw.id == id) {           // it stands there
        if (shown->theme != themeKey) { shown->theme = themeKey; shown->todo |= Set::Boards | Set::Picture; }   // on another tile now
        next = nullptr; toWay = 0; if (Tosses && flying && flight.left()) turnsBack(way); if (within) { out = false; f.stays(); return; } if (f.doing == Folder::Doing::Leaves) f.comes(); else if (f.doing == Folder::Doing::Lets) { Fall::turn(f); f.takeBack(f.count); }   // (an empty folder was opened: it is still the one to be shown)
        takeOwn(*shown, src.icon, src.iconPalette, src.iconFlipX, src.iconFlipY, sheets); return;
    }
    if (Tosses && !same && at != was) lastWay = way;
    if (Tosses && !f.gone() && !within && !home && !gifts && f.doing == Folder::Doing::Rests && !f.carried && shown && shown->stands()) { if (!same) toWay = way; }
    else if (!f.gone()) leave(true);
    if (!next || next->raw.id != id) giving = 0;
    if (within) {                                              // the tile is the way back's: the folder's own picture is known from before
        next = &setFor(id); returns = false; late = giving = patience = 0; const Raw *const r = keptFor(id); const bool own = r && r->met && r->own.there;
        takeOwn(*next, own ? r->own.tiles : nullptr, own ? r->own.colours : nullptr, own && r->own.flipX, own && r->own.flipY, own ? r->own.stack : 0); return; }
    if (next && next->raw.id == id) { takeOwn(*next, src.icon, src.iconPalette, src.iconFlipX, src.iconFlipY, sheets); return; }
    next = &setFor(id); if (next->raw.coming) { next->raw.known = false; next->raw.games = next->raw.coming = 0; next->todo &= Set::Label - 1; }   // it was left before all of them were read: they are read again
    takeOwn(*next, src.icon, src.iconPalette, src.iconFlipX, src.iconFlipY, sheets);
    if (const Raw *const r = keptFor(id); r && r->known && !next->raw.known) takeGames(*next, r->games, r->game);
    returns = home && next->raw.known;
    late = giving = patience = 0; if (gifts && giftFor && giftFor != id) gifts = 0;
    if (!gifts) { next->raw.gave = 0; return; }
    giving = gifts; if (next->raw.gave) return;                // put into it a moment ago: they jump in as it rises, behind the ones that it had
    giftFor = id; const bool sure = next->raw.known || gifts > 1; const int had = next->raw.known ? std::min(next->raw.games, Places - gifts) : 0; Art *const all = room->put;
    for (int i = 0; i < had; ++i) all[i] = next->raw.game[i];
    for (int i = 0; i < gifts; ++i) all[had + i] = gift[i];
    takeGames(*next, had + gifts, all, gifts); patience = sure ? 0 : 24; if (Raw *const r = keptFor(id)) *r = Raw{};
}
// What was flying is settled behind it (~Mine), and that draws: by then the 1.2 KB of the function above are off the main stack.
void select(uint32_t id, const NavObject::Source &tiles, bool within, int sheets, int system) { const Mine menus; selects(id, tiles, within, sheets, system); }
void unwant() { const Mine menus; const bool out = goes(); want = returns = inside = entered = false; giving = 0; next = nullptr; if (!out) leave(false); }
void release() { const Mine menus; const bool out = goes(); want = returns = inside = entered = false; giving = 0; next = nullptr; if (!out) leave(true); }
void repaint() { lost = true; }
// Another wallpaper, and perhaps the same tile on it: the boards are chosen anew all the same.
void themeCame() {
    const Mine menus; themeKey = 0; groundKnown = false; if (!room) return;
    for (Raw &r : room->kept) if (r.id && r.known) borrowAnew(r);
    for (Set &s : sets()) { s.theme = 0; if (s.raw.id && s.raw.known) { borrowAnew(s.raw); s.todo |= uint8_t((Set::Label << s.raw.games) - Set::Label); } }
}
bool dressed() { return f.gone() || !want || !shown || (shown->theme == themeKey && shown->stands() && (!shown->raw.known || shown->full())); }
// The line below the stage belongs to the menu, and the folder may reach over it. Who draws that line anew says so.
static bool overLine() { bool on = false; if (room && painted) for (int y = Mid; y < Tall; ++y) on |= room->covered.x[y][0] < room->covered.x[y][1]; return on; }
// That line is new, and the folder's picture still has the old one in it, where one sees past it and through its shadow. There the new one takes its place at once, as dark as the old one was: else its letters are cut until the next picture.
// A row of it, in the stage's columns; shown: with the folder, was: the old line, line: the new one (out may be shown or line).
static void through(uint16_t *out, const uint16_t *shown, const uint16_t *was, const uint16_t *line, int y) {
    const int a = room->covered.x[Mid + y][0], b = room->covered.x[Mid + y][1], in = body[y][0], end = std::max(body[y][0], body[y][1]); int light = 32, full = 32;   // light of full: how much of it the shadow leaves, over the last dots
    for (int x = a; x < b; ++x) { const uint16_t s = shown[x], o = was[x], n = line[x]; if (x >= in && x < end) { out[x] = s; continue; }
        const int ls = (s & 31) + (s >> 5 & 31) + (s >> 10 & 31), lo = (o & 31) + (o >> 5 & 31) + (o >> 10 & 31); if (ls <= lo) { light += ls - (light >> 3); full += lo - (full >> 3); }
        if (n == o || s == o) { out[x] = n == o ? s : n; continue; }
        const int k = std::clamp(light * 32 / std::max(full, 1), 0, 32); out[x] = uint16_t((n & 31) * k >> 5 | ((n >> 5 & 31) * k >> 5) << 5 | ((n >> 10 & 31) * k >> 5) << 10 | 0x8000); }
}
Line under(uint16_t *screen, const uint16_t *line, int rows) {
    if (painting) return Line::Later;
    if (stripSeen != ThemeTextures::stripSerial || rows > Tall - Mid || !overLine()) return Line::Free;
    constexpr int Left = StageCompose::StageColumn;
    for (int y = 0; y < rows; ++y, screen += 256, line += 256) { const int16_t *const c = room->covered.x[Mid + y]; const int a = Left + (c[0] < c[1] ? c[0] : 0), b = Left + (c[0] < c[1] ? c[1] : 0); memcpy(screen, line, size_t(a) * 2); memcpy(screen + b, line + b, size_t(256 - b) * 2); uint16_t *const was = room->strip[0] + y * LineWide; if (c[0] < c[1]) through(screen + Left, screen + Left, was + LineLeft, line + Left, y); memcpy(was, line + Left - LineLeft, LineWide * 2); }
    stripSeen = ThemeTextures::stripSerial + 1; return Line::Laid;    // (its caller counts it as drawn anew)
}
static uint16_t *held(int which, int y) { return reinterpret_cast<uint16_t *>(GameCaseInteriorRaster::drawingRoom()) + (which * (Tall - Mid) + y) * LineWide; }
static bool lineKnown = false;                                  // the line that it stands over is the one that was kept
bool lineOpens(const uint16_t *first, const uint16_t *second) {
    stripBusy = true;                                          // until it is sent
    if (painting || !overLine() || (second && Strips < 2)) return false;
    lineKnown = stripSeen == ThemeTextures::stripSerial; painting = true; for (int y = 0; y < Tall - Mid; ++y) { memcpy(held(0, y), first + y * 256 + StageCompose::StageColumn - LineLeft, LineWide * 2); if (second) memcpy(held(1, y), second + y * 256 + StageCompose::StageColumn - LineLeft, LineWide * 2); }
    return true;
}
void lineCloses(uint16_t *first, uint16_t *second) {
    for (int k = 0; k < (second ? 2 : 1); ++k) for (int y = 0; y < Tall - Mid; ++y) { uint16_t *const to = (k ? second : first) + y * 256 + StageCompose::StageColumn; const int16_t *const c = room->covered.x[Mid + y]; uint16_t was[LineWide], *const kept = room->strip[k ? Strips - 1 : 0] + y * LineWide; memcpy(was, kept, sizeof was); memcpy(kept, to - LineLeft, sizeof was); if (c[0] < c[1]) through(to, held(k, y) + LineLeft, (lineKnown ? was : kept) + LineLeft, to, y); }
}
void lineSent() { stripSeen = ThemeTextures::stripSerial; painting = stripBusy = false; }   // (sending it counts as drawing: what lies there now is not the line without the folder)
void lineDrawn() { stripBusy = false; }
void vanish(bool cleared) {
    const Mine menus;
    if (aloft() && !painted && Fall::way == Fall::Out) { if (!cleared) lost = true; return; }   // it has given the stage back itself, and its games are still on their way down
    want = returns = inside = entered = false; giving = 0; next = nullptr; f.vanish(); Fall::live = false; flight.clear(); flying = false; toWay = tossIn = 0; rowWas = rowAt(); peepOf = besideOf = 0; Heard::quiet(); if (!room) return;
    if (cleared) emptied(); else lost = true;
    if (!painted) return;
    if (!cleared) ThemeTextures::stageMoved();                 // it stands there still: whoever comes next lays the whole stage first
    painted = false; seen = 0; int first = Tall, last = 0; for (int y = Mid; y < Tall; ++y) { int16_t *const c = room->covered.x[y]; if (c[0] < c[1]) { first = std::min(first, y); last = y; } }
    ThemeTextures::CaseStage s; if (first > last || stripSeen != ThemeTextures::stripSerial || !tex().stripOpen(s.first, s.second)) return;
    for (int y = first; y <= last; ++y) { int16_t *const c = room->covered.x[y]; if (c[0] >= c[1]) continue; memcpy(s.first + y * 256 + c[0], room->strip[0] + (y - Mid) * LineWide + LineLeft + c[0], size_t(c[1] - c[0]) * 2); if (Strips > 1 && s.second) memcpy(s.second + y * 256 + c[0], room->strip[Strips - 1] + (y - Mid) * LineWide + LineLeft + c[0], size_t(c[1] - c[0]) * 2); c[0] = c[1] = Wide; }
    tex().caseStageClose(first, last, -LineLeft, Wide + LineLeft, false); ThemeTextures::stageMoved(); stripSeen = ThemeTextures::stripSerial;
}
static u32 enteredVb = 0;
void enter(uint32_t id) {
    const Mine menus; enteredVb = vblankCount;
    rowWas = Nowhere; tossIn = 0; besideOf = 0;
    if (f.gone() || !shown || shown->raw.id != id) { if (next && next->raw.id == id) keep(next->raw); want = false; next = nullptr; if (toWay) leave(true); return; }
    if (f.count && shown->raw.known) for (int i = 0; i < Places && !shown->full() && makeOne(*shown); ++i) {} bareOnes();   // opened while they come up: the last pictures are made now
    keep(shown->raw); int there = 0; while (there < f.count && !f.card[there].bare) ++there;
    if (there < f.count) { f.count = shown->raw.games = there; shown->raw.coming = 0; shown->todo &= uint8_t((Set::Label << there) - 1); some = true; }   // whose picture is not even read is on its tile only
    want = inside = false; entered = true; next = nullptr; f.carried = false; f.enter(); if (f.count && Fall::start(shown->raw, shown->look, shown->deck, f.count, Fall::Out)) f.tiles = &Fall::row;
    lets();
}
// It stands open, and none of its games was read when it was opened: here they are, with the row. Now they jump out, and it goes as it always does.
__attribute__((cold, noinline, optimize("Os"))) static void fills(uint32_t folder, const NavFolderContents::Sample &sample) {
    const Mine menus; if (!room || !entered || f.doing != Folder::Doing::Lets || f.count || f.shutting >= 0 || !shown || shown->raw.id != folder) return;
    takeGames(*shown, artOf(sample), art); for (int i = 0; i <= Places && !shown->full() && makeOne(*shown); ++i) {}      // (their backs first, if there are none yet)
    if (!shown->full()) return;
    f.seat(shown->raw.games); f.due = 0; for (int i = 0; i < f.count; ++i) Folder::hide(f.card[i]);
    if (f.count && Fall::start(shown->raw, shown->look, shown->deck, f.count, Fall::Out)) f.tiles = &Fall::row;
}
void bring(uint32_t folder, const NavFolderContents::Sample &sample) {
    if (!folder || !sample.ready) return;
    if (sample.given) return fills(folder, sample);
    Raw *r = keptFor(folder); if (!r) { r = &room->kept[0]; for (Raw &k : room->kept) if (k.used < r->used) r = &k; *r = Raw{}; r->id = folder; }
    r->games = artOf(sample); for (int i = 0; i < r->games; ++i) r->game[i] = art[i]; r->known = true; r->row = sample.row; r->used = ++clock;
    for (Set &s : sets()) if (s.raw.id == folder) takeGames(s, r->games, r->game);
}
void back(uint32_t folder) {
    const Mine menus;
    rowWas = Nowhere; tossIn = 0; besideOf = 0;
    const Raw *const r = keptFor(folder); if (!f.gone() && shown && shown->raw.id == folder) { want = true; inside = entered = false;
        if (r && r->known && f.doing == Folder::Doing::Lets && !f.anyInAir()) { takeGames(*shown, r->games, r->game); f.out(r->games); if (f.count) { f.tiles = &Fall::row; Fall::lift(shown->raw, shown->look, shown->deck, f.count); } }   // (it stood there open: they leave their tiles)
        wantedId = folder; wantedGeneration = ++generations; next = nullptr; if (f.doing == Folder::Doing::Lets) { Fall::turn(f); f.takeBack(f.count); } else f.comes(); return; }
    leave(true); next = ahead = nullptr; want = returns = inside = entered = false; cameFrom = folder; cameVb = vblankCount; if (!r) return;
    if (r->known) { const Set *look = nullptr; for (const Set &s : sets()) if (s.raw.id == folder && s.stands()) look = &s; Fall::rise(*r, look ? look->look : lookOf(tile.tones ? tile.tone[0] : Rgb{28, 28, 27}, 28), look && look->full() ? look->deck : nullptr); }
    if (!r->met) { if (r->known) { ahead = &setFor(folder); takeGames(*ahead, r->games, r->game); } return; }
    want = returns = true; wantedId = folder; wantedGeneration = ++generations; Set &s = setFor(folder); next = &s;
    takeOwn(s, r->own.there ? r->own.tiles : nullptr, r->own.colours, r->own.flipX, r->own.flipY, r->own.stack); if (r->known) takeGames(s, r->games, r->game);
}
// All that is known of it goes on under the new name. What is still remembered of a folder that had that name before is nobody's.
void renamed(uint32_t from, uint32_t to) {
    if (!room || !from || !to || from == to) return;
    const auto goes = [&](uint32_t &id) { if (id == to) id = 0; else if (id == from) id = to; };
    for (Raw &r : room->kept) goes(r.id);
    for (Set &s : sets()) goes(s.raw.id);
    for (int i = 0; Tosses && i < Toss::Most; ++i) goes(room->stamp[i].id);
    for (uint32_t *id : {&wantedId, &giftFor, &cameFrom, &besideOf, &peepOf}) goes(*id);
}
void receive(const NavFolderContents::Sample &what) { if (what.count > 0) { gifts = std::min(2, artOf(what)); for (int i = 0; i < gifts; ++i) gift[i] = art[i]; giftFor = 0; } }
uint32_t generation(uint32_t id) { return want && wantedId == id ? wantedGeneration : 0; }
bool children(uint32_t id, uint32_t g, const NavFolderContents::Sample &sample) {
    if ((!sample.ready && !sample.given) || !want || wantedId != id || wantedGeneration != g) return false;
    Set *const s = next && next->raw.id == id ? next : shown && !f.gone() && shown->raw.id == id ? shown : nullptr; if (!s) return false;
    if (const int g = s->raw.gave) { if (!sample.ready) return true;                           // the card may not know yet what has just been put into it
        const Art *const put = s->raw.game + s->raw.games - g; const int n = artOf(sample); int had = 0; Art *const all = room->put; bool met[Games] = {};   // (folders without a picture all look alike: one for each)
        for (int i = 0; i < n && had < Places - g; ++i) { bool it = false; for (int k = 0; k < g && !it; ++k) if (!met[k] && put[k].same(art[i])) it = met[k] = true; if (!it) all[had++] = art[i]; }
        for (int k = 0; k < g; ++k) all[had + k] = put[k];
        late = had + g; return true; }
    if (!sample.ready) { if (sample.given > 0 && !(s->raw.known && !s->raw.coming)) takeGames(*s, artOf(sample), art, 0, sample.count - sample.given); return true; }   // the first ones: they do not wait for the others
    if (const Raw *const r = keptFor(id); r && r->row && s->raw.known && !s->raw.coming) return true;   // it was open, and these are its tiles' pictures
    takeGames(*s, artOf(sample), art); return true;
}
bool updateIcon(uint32_t id, const uint8_t *bytes, const uint16_t *palette, bool flipX, bool flipY) {
    if (!bytes || !palette || !want || wantedId != id) return false;
    Set *const s = next && next->raw.id == id ? next : shown && !f.gone() && shown->raw.id == id ? shown : nullptr; if (!s || !s->raw.own.there || f.busy() || letting) return false;
    takeOwn(*s, bytes, palette, flipX, flipY); return true;
}
bool paper(const NavObject::Source &src, uint32_t id, Paper &to) {
    if (!here()) return false;
    readTile(src); if (!groundKnown) { const uint16_t *const back = tex().stageGround(); if (!back) return false; readGround(back); }
    const Art *worn = nullptr; if (!id) id = wantedId; if (!src.icon) { for (const Set &s : sets()) if (s.raw.id == id && s.raw.own.stack) worn = &s.raw.own; if (const Raw *const r = keptFor(id); !worn && r && r->own.stack) worn = &r->own; }   // it borrows one
    if (worn) room->icon.from(worn->tiles, worn->colours, worn->flipX, worn->flipY); else room->icon.from(src.icon, src.iconPalette, src.iconFlipX, src.iconFlipY); const Look m = lookFor(tile, ground, room->icon, worn);
    to = {{m.face.r, m.face.g, m.face.b}, {m.in.r, m.in.g, m.in.b}, m.night}; return true;
}
bool onStage() { return painted || !(f.gone() || aloft()); }
bool byItself() { return letting || flying; }
void begins() { atOnce(); }
bool shape(TopBoxShape &s) {
    if (!painted || flying || f.gone()) return false;
    s = {solidFrom, solidTo, Wide, 0, Mid, 0, Wide, 0, Mid, 0};
    for (int y = 0; y < Mid; ++y) {
        if (const auto &c = room->covered.x[y]; c[0] < c[1]) { s.cx0 = std::min<int>(s.cx0, c[0]); s.cx1 = std::max<int>(s.cx1, c[1]); s.cy0 = std::min(s.cy0, y); s.cy1 = y + 1; }
        if (solidFrom[y] < solidTo[y]) { s.x0 = std::min<int>(s.x0, solidFrom[y]); s.x1 = std::max<int>(s.x1, solidTo[y]); s.y0 = std::min(s.y0, y); s.y1 = y + 1; }
    }
    return s.x0 < s.x1;
}
bool stands() { return painted && want && !flying && !toWay && f.doing == Folder::Doing::Rests; }
bool wanted() { return want; }
bool givesWay() { ++mine; const bool gave = slim(); --mine; return gave; }           // somebody needs memory: without its own the folder goes on as before, a little slower
bool comesBack() { return letsOn() && f.doing != Folder::Doing::Lets; }
bool opens() {                                                 // from A until the last of its games stands on its tile (one that stays open round the way back is Lets for as long as it stands)
    if (vblankCount - enteredVb >= 60) return false;
    if (f.doing == Folder::Doing::Lets) return true;
    if (Fall::way != Fall::Out) return false;
    for (int i = 0; i < Fall::games; ++i) if (!Fall::now[i].there) return true;
    return false;
}
bool holds() { return opens() && !f.gone() && (!letting || want || navTransitionHolding() || navTransitionRowComing()); }   // (Home, and a folder drawn by the menu: until it has gone)
bool brings() { return Fall::way == Fall::Out && opens() && !holds(); }
bool awaited(uint32_t id) { return room && !want && id && cameFrom == id; }
bool still() {
    if (f.gone()) return !want;
    if (flight.on() || toWay) return false;
    if (stays() && f.doing == Folder::Doing::Lets) return want && f.since > 30 && f.shutting < 0 && !f.anyInAir() && std::fabs(f.outY) < .3f && std::fabs(f.outV) < .1f && std::fabs(f.y.v) < .08f && std::fabs(f.open.v) < .01f;
    if (f.doing != Folder::Doing::Rests || f.since < 30 || f.carried || !looks.idle() || std::fabs(f.outY) > .3f || std::fabs(f.outV) > .1f || std::fabs(f.y.v) > .08f || std::fabs(f.x.v) > .08f || std::fabs(f.open.v) > .01f) return false;
    if (shown->raw.known && f.count != shown->raw.games) return false;
    for (int i = 0; i < f.count; ++i) if (f.card[i].at != At::Pocket || f.card[i].in || std::fabs(f.card[i].up.v) > .1f || std::fabs(f.card[i].roll.v) > .1f) return false;
    return true;
}
bool look(bool drawn, int holdTicks) { return looks.press(drawn && canLook(), holdTicks); }
bool looking() { return !looks.idle(); }
void lookRelease() { looks.release(); }
bool carried() { return !f.gone() && f.carried; }
bool carry(NavObject::CarryEvent e, int arg) {
    const Mine menus;     using Event = NavObject::CarryEvent; if (f.gone() || !want || !shown || shown->raw.id != wantedId || f.doing != Folder::Doing::Rests || flying || toWay) return false;
    const float way = arg < 0 ? -1 : arg > 0 ? 1 : 0;
    switch (e) {
    case Event::Lift: if (arg <= 0) return false; f.carried = true; f.y.kick(-1.6f); return true;
    case Event::Step: if (way == 0) return false; f.x.kick(way * 3.4f); return true;
    case Event::Bump: if (way == 0) return false; f.held(way); return true;
    case Event::Turn: case Event::Home: if (way == 0) return false; f.x.kick(way * 4.2f); return true;
    case Event::Place: case Event::PutBack: if (!f.carried) return false; f.carried = false; return true;
    default: return false;
    }
}

void rowComes(int slot) { const Mine menus; Fall::rowComes(slot); }
void gamesVBlank() { Fall::vblank(f.gone()); Heard::refresh(); }
void awaits(int elapsed) { if (patience > 0) patience -= elapsed; if (want && next) makeOne(*next); }
void prepare() { if (f.gone() && !painted) givesWay(); if (ahead && !next && !makeOne(*ahead)) ahead = nullptr; }
bool tick(int elapsed, uint16_t *frame, uint8_t *alpha, bool bare) {
#if FOLDER_STRAIGHT
    Alone::came = vblankCount;
#endif
    const Mine menus;
    stripBusy = false; if (f.gone() && !painted && !want) return false;
    const bool self = letsOn();                                // it goes on by itself, in every refresh: here is only what else there is to be done
    if (!self) elapsed = std::min<int>(elapsed, vblankCount - letVb);   // (what it has gone by itself is done)
    const bool ours = bare || painted; static u32 tickVb; if (const int gone = int(vblankCount - std::max(tickVb, Fall::since)); !self && Fall::way != Fall::None && Fall::live && gone < 12) { if (Fall::way == Fall::Out && !Fall::below()) { if (gone > elapsed) Fall::later(); } else elapsed = std::clamp(gone, elapsed, 8); } tickVb = vblankCount;   // the games on the lower screen have not waited; before the first one is there, all of it goes on from where it was seen
    if (want && next && !groundKnown && ours) { ThemeTextures::CaseStage s; Together both; open(s, frame, alpha, both); }
    if (const int most = flying ? 2 : 3; elapsed > most && (flying || f.doing == Folder::Doing::Leaves)) elapsed = most;   // the menu stood still (another list is read): it goes on from where it was seen, it is not suddenly gone
    if (Tosses && setsOff && flying && elapsed > 1) elapsed = 1;
    if (Tosses && ours && toWay && want && next && next->stands()) { launch(); if (!Alone::goesOn()) elapsed = 0; }   // the press counts from the picture that was seen last: nothing goes on the old way first
    if (ours && !self) for (int i = 0; i < elapsed && !f.gone(); ++i) {
        f.behind = i >= 3; Heard::behind = elapsed - 1 - i; looks.tick(canLook()); f.aside = float(looks.yaw) * (360.f / 32768);
        listComes();
        if (Tosses && flight.on()) { const bool self = Alone::goesOn(); flyOn(!self); if (self && !flying) elapsed = i + 1; }   // (what it has flown by itself is done)
        if (!flying || f.doing == Folder::Doing::Leaves || f.outY != 0) f.tick();
        if (f.gone()) { flight.clear(); flying = false; peepOf = 0; }
    }
    if (ours && !self) Fall::look(f);
    if (Set *const s = late && want ? next && f.gone() ? next : !next && shown && f.doing == Folder::Doing::Rests ? shown : nullptr : nullptr; s && s->raw.gave) { takeGames(*s, late, room->put, s->raw.gave); late = patience = 0; }
    if (patience > 0) patience -= elapsed;
    if (Set *const s = want ? next ? next : !f.gone() ? shown : nullptr : nullptr) {
        bool aside = !letting || s != shown; if (!aside && !(s->todo & (Set::Boards | Set::Picture)) && !alike(s->raw) && !(s->deck && s->deck->cards.alike)) { bareOnes(); aside = true; for (int i = 0; i < f.count; ++i) aside &= !(s->todo & Set::Label << i) || f.card[i].in; }   // a picture that nobody sees yet is made while it goes on
        const Free free(aside); int i = f.gone() && ours ? 3 : flying && s == shown ? 0 : 1; for (; i > 0 && makeOne(*s); --i) if (s == next && s->stands() && (f.gone() || toWay)) break;
        if (Tosses && i > 0 && s == shown && f.doing == Folder::Doing::Rests && !letting && !flight.on() && f.since > 20 && s->stands() && !stamped(*s)) stampFor(*s);   // nothing else is to be done: its picture for the next step
    }
    if (!f.gone() && shown && !next && f.doing == Folder::Doing::Rests && f.count != shown->raw.games && (shown->raw.gave ? shown->full() : shown->begun())) { const int pops = f.pops; f.games(shown->raw.games, shown->raw.gave, some && !shown->raw.gave && f.count < shown->raw.games); some = false; if (flight.on() && pops < 0) f.pops = pops; }
    if (!f.gone() && shown) bareOnes();
    if (ours && f.gone() && want && next && next->stands() && ((!returns && !giving) || !next->raw.known || (next->full() && patience <= 0))) begin();
    if (Tosses && ours && toWay && want && next && next->stands()) launch();
    if (!ours) return false;
    if (self) { if (Tosses && f.doing == Folder::Doing::Rests) inTheRest(); return true; }
    if (f.gone() && !painted) return true;                     // it is coming: its pictures are being made
    if (painted && !f.gone() && navTransitionHolding() && vblankCount - paintedVb < 2) return true;   // the other list is being read: it gets the time between
    if (Tosses && toWay && painted && !flying && std::fabs(f.outY) < 1) return true;   // the next one is being made: that comes first
    if (!Alone::goesOn()) { const uint32_t now = vblankCount; paint(frame, alpha); if (Tosses) { if (flying && vblankCount != now) tex().bgSubCommitLate(); Alone::flownVb = vblankCount; if (painted) Alone::first = false; } }
    if (f.doing == Folder::Doing::Takes || f.doing == Folder::Doing::Rests) takes(); if (Tosses && f.doing != Folder::Doing::Takes) inTheRest();
    return true;
}
}
#endif
