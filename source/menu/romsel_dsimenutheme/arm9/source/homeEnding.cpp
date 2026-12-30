#include "homeEnding.h"
#ifdef HOME_GUEST
#ifdef ENDING_TIMES
extern void endingMark(int part);
#define ENDING_MARK(part) endingMark(part)
#endif
#include "navEnding.h"   // before nds.h: the console library has a type called rgb
#include "navPull.h"
#include "navTrig.h"
#include <nds.h>
#include "homeGuest/menuHome.h"
#include "homeGuest/homeAhead.h"
#include "homeGuest/homeCircle.h"
#include "homeGuest/homeStart.h"
#include "homeGuest/homeTile.h"
#include "navInput.h"
#include "homeGuestRuntime.h"
#include "navGameTitle.h"
#include "navListing.h"
#include "iconTitle.h"
#include "navHomebrewTitle.h"
#include "navObjectScene.h"
#include "gameCase.h"
#include "coldPages.h"
#include "gameCaseDrawn.h"
#include "gamePreview.h"
#include "cardRun.h"
#include "screenClock.h"
#include "gameSfx.h"
#include "graphics/ThemeTextures.h"
#include "graphics/topSprites.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "myDSiMode.h"
#include "navBeside.h"
#include "navGameIdentity.h"
#include "navArtwork.h"
#include "navGameKey.h"
#include "coverLoad.h"
#include "dsiMenuIcon.h"
#include "ndsheaderbanner.h"
#include "fileBrowse.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <malloc.h>
#include <unistd.h>

extern volatile u32 vblankCount;
extern void bgOperations(bool waitFrame);
extern void homeSoundCue(unsigned);
#ifdef ENDING_TIMES   // TEST IMAGES ONLY: what each frame cost and when each pose was there, read from a saved state (tools/ending_times.py)
u16 endingTimes[180][4], endingReady[40], endingPart[4]; u32 endingTimeCount, endingFreeLow = ~0u;
static u32 lines() { return ScreenClock::now(); }
u32 endingBlock[4];   // as the slot comes: free memory, its largest piece; the same with the art loaded
u32 endingAsked[12];   // the question: when each thing was there (vblankCount)
#define QUESTION_MARK(n) (endingAsked[n] = endingAsked[n] ? endingAsked[n] : vblankCount)
void endingMark(int part) { static u32 last; const u32 now = lines(); if (part) endingPart[part - 1] = u16(now - last); last = now; }
#endif
#ifndef QUESTION_MARK
#define QUESTION_MARK(n) ((void)0)
#endif
// HOME ON THE CONSOLE LOADS THIS FILE when it is wanted (coldPages.h, ColdPageScene; the ways in: coldTiles.cpp). What the row asks all the time, and what runs before main(), stays.
#ifdef COLD_TILES
#define ENDING_STAYS __attribute__((section(".text.stays"), noinline))
#else
#define ENDING_STAYS
#endif
// The staging runs once a refresh at most, or reads the card: for size (13 KB of Home). What draws comes from the headers and is made at the
// end of this file, for speed as before: the row draws with some of it too.
#pragma GCC push_options
#pragma GCC optimize("Os")
extern void homeSoundFadeOut();              // menuHome.cpp: the music goes over the scene's last third of a second
extern void homeSoundFadeBack();
extern void homeSoundEndings();              // menuHome.cpp: the scene's own sounds, read with the rest of its parts
extern bool boxArtLoaded;

namespace {
using namespace NavEnding;
using Trig = NavTrig; Trig trig;
constexpr int FadeOut = 24, Enough = 10, Breath = 8;   // so many pictures of the pull ahead and none is late; its first breath may be stretched
constexpr size_t FaceBytes = FacePixels * sizeof(u16), SleeveBytes = 2 * FaceBytes + 16 * 128 * sizeof(u16);
using Pixel = std::unique_ptr<u16[]>;
Pixel taken(size_t bytes) { return Pixel(new (std::nothrow) u16[bytes / sizeof(u16)]); }

// One game: its name, and its cartridge's front. A scan of the cartridge where the card has one; else the game's
// own cover art on the sticker; else the icon its own file carries, on plain paper.
struct Game {
    std::string path, title, named;
    char id[NavGameIdentity::KeySize] = {}, inside[NavGameIdentity::KeySize] = {};   // navGameKeyOf(): its box; its card and booklet
    Pixel card; bool sticker = false, ready = false;
    bool known = false;                      // ready before the question was asked, with its keys: its file is not opened for them (homeEndingAhead)
    std::string picture;                     // all the art it has is this cover picture
    char box[NavGameIdentity::KeySize] = {}; u8 icon[512] = {}; u16 palette[16] = {}; OwnBox::From from; bool drawn = false;   // it has no art at all, and no drawn box on the card: that is drawn here
    [[gnu::flatten]] ENDING_STAYS Game() {}
    bool row = false;                        // all but its label is known from the row it rests in; `drawn`: its box there is a drawn one
} held, target, early;                       // early: the held game's label, read while its tile rests
enum class Ahead : u8 { No, Reads, There, Not } ahead = Ahead::No;
bool rings;                                 // the scene's sounds were asked for ahead
Pixel sleeve, booklet, plastic;
FILE *file;
u8 *into; size_t left;
u8 step;                                     // 0 nothing to do; 2 on, below; Files: the two games' files are not read yet
constexpr u8 Sounds = 6, Files = 7;
std::string knownName;                       // the held game's, as its tile says it: one game for as long as Home runs
bool alone;                                  // a start after a Close: there is no held game
std::string aheadOf;                         // the row rests on this file after a Close: `target` has its label already, or is getting it
const HomeEndingGone *given;                 // another one than the held game goes: `held` is that one then, and this its picture
bool closing, asked, runs, over, inDetails, drawing, decoding, frontOnly;
bool shutStands;                             // the closing scene was seen to its end: the shut box stands on the stage
const u16 *clipUp;                           // the picture of the clip the start begins with
bool filmed, flown, calledBack;              // the start begins with the clip that is up, or with its tile (navEnding.h, film, tile); B took it back
bool boxed;                                  // the held game's box was made for the question already: its front is in `cover`

const char *root() { return ms().secondaryDevice ? "fat" : "sd"; }
void stop() { if (file) fclose(file); file = nullptr; left = 0; }
// Opens a picture file of the box-art sets and stands at `skip` bytes of its pixels, or says no.
bool openArt(const char *set, const char *magic, const char *id, unsigned needs, size_t skip, void *to, size_t bytes, const char *end = ".bin") {
    char path[96];
    if (GameCaseDrawn::is(id) && strcmp(set, "caseinside")) GameCaseDrawn::path(path, sizeof(path), id);
    else NavGameIdentity::keptPath(path, sizeof(path), root(), set, id, end);
    stop();
    if (!to || !id[0] || !(file = fopen(path, "rb"))) return false;
    u8 h[32];
    if (fread(h, 1, 32, file) != 32 || memcmp(h, magic, 4) || h[4] != 1 || (h[5] & needs) != needs || memcmp(h + 8, NavGameIdentity::keptId(id), 4)
        || h[12] != 128 || h[13] != 128
        // Match the case and contents readers in gameCase.cpp even for a single face.
        || (!strcmp(magic, "TWCB") ? h[5] > 7 || h[14] != 16 : h[5] > 3 || h[14] == 255 || h[15] != 0)
        || (skip && fseek(file, 32 + skip, SEEK_SET))) { stop(); return false; }
    into = static_cast<u8 *>(to); left = bytes;
    return true;
}
// 0 still reading, 1 whole, -1 cut short
bool besideClip;                             // it runs while the label is read ahead
int readOn() {
    const size_t n = std::min<size_t>(left, flown || besideClip ? 8192 : 16384);   // beside a tile that flies, or a clip: less than a refresh
    if (fread(into, 1, n, file) != n) { stop(); return -1; }
    into += n; left -= n;
    if (left) return 0;
    stop(); return 1;
}
// The last resort, drawn at once: its icon on plain paper. Whatever is found better goes over it.
void iconCard(Game &g, const u8 *icon, const u16 *palette) {
    if (!g.card) return;
    for (int i = 0; i < FacePixels; ++i) g.card[i] = 0xFFFF;
    for (int y = 0; y < 96; ++y) for (int x = 0; x < 96; ++x) {
        const int ix = x / 3, iy = y / 3, tile = (iy >> 3) * 4 + (ix >> 3), byte = icon[tile * 32 + (iy & 7) * 4 + ((ix & 7) >> 1)], c = ix & 1 ? byte >> 4 : byte & 15;
        if (c) g.card[(y + 16) * 128 + x + 16] = palette[c] | 0x8000;
    }
    g.sticker = g.ready = true;
}
// The game that starts as in the menu is the one the row rests on: the card is asked for its label alone, the one the menu gives it (gameCase.cpp, labelPiece).
bool fromRow(Game &g) {
    const std::string file = navSlotFile(CURPOS);
    if (file.empty() || g.path.size() <= file.size() || g.path.compare(g.path.size() - file.size() - 1, std::string::npos, "/" + file)) return false;
    const char *key = navGameKey(CURPOS, Kept::Inside); if (!*key) key = GameCaseDrawn::keyFor(CURPOS);
    snprintf(g.inside, sizeof(g.inside), "%s", key); g.drawn = gameCaseBoxDrawn();
    iconCard(g, bnriconTile[CURPOS].icon, bnriconTile[CURPOS].palette);
    return g.row = true;
}
void identity(Game &g) {
    FILE *f = fopen(g.path.c_str(), "rb");
    if (!f) return;
    u32 at = 0;
    std::string said;
    struct Banner { u16 version, crc[15]; u8 icon[512]; u16 palette[16]; char16_t titles[8][128]; };
    std::unique_ptr<Banner> b(new (std::nothrow) Banner{});
    const int kind = NavListing::rowIconType(g.path.c_str());   // a game of another console: its row's icon, and its file's name
    const bool banner = b && !kind && !fseek(f, 0x68, SEEK_SET) && fread(&at, 1, 4, f) == 4 && at &&
        !fseek(f, at, SEEK_SET) && fread(b.get(), 1, sizeof(Banner), f) >= 0x240 + 6 * 256;
    if (banner || (b && kind && systemIcon(kind, b->palette, b->icon))) {
        if (banner) {
            if (!fseek(f, 0x234, SEEK_SET) && fread(&at, 1, 4, f) == 4 && at == 0x00030017) {   // the console's own menu: its name and icon as in the row (iconTitle.cpp)
                b->version = 1;
                memcpy(b->icon, dsiMenuTiles, sizeof(b->icon)); memcpy(b->palette, dsiMenuPalette, sizeof(b->palette));
                for (auto &title : b->titles) memcpy(title, u"Nintendo DSi Menu", sizeof(u"Nintendo DSi Menu"));
            }
            const int titles = b->version >= 3 ? 8 : b->version == 2 ? 7 : 6;
            const int lang = NavGameTitle::language(b->version, ms().getGameLanguage(), ms().getTitleLanguage(), [&](int i) { return i >= titles || !b->titles[i][0]; });
            g.title = NavGameTitle::body(b->titles[lang]);
            said = NavHomebrewTitle::read(b->titles[lang]).title;
        }
        iconCard(g, b->icon, b->palette);
    }
    u16 header = 0;
    if (fseek(f, 0x15E, SEEK_SET) || fread(&header, 1, 2, f) != 2) header = 0;
    fclose(f);
    if (!kind) navGameKeyOf(g.path, g.title, g.id, g.inside);
    if (g.title.empty()) { const size_t slash = g.path.find_last_of('/'); g.title = NavGameTitle::stem(g.path.substr(slash == g.path.npos ? 0 : slash + 1)); }
    // No artwork file: the box the menu has drawn for it, if it has (gameCaseDrawn.h).
    if (b && (!g.id[0] || !gameCaseFileWhole(g.id))) {
        g.named = g.id[0] || g.inside[0] || said.empty() ? g.title : said;   // homebrew's box has its name alone, as in the row
        // Homebrew may bring its own box, in itself or beside it, and is then drawn from that (ownBox.h), as in the row.
        const bool own = banner && !g.id[0] && !g.inside[0];
        if (own) { g.from.program = g.path; const std::string beside = NavBeside::file(g.path, NavBeside::Cover); if (access(beside.c_str(), F_OK) == 0) g.from.beside = beside; }
        GameCaseDrawn::keyOf(g.named, b->icon, b->palette, g.box, own ? GameCaseDrawn::ownSum(header, g.from.beside, g.from.original = NavArtwork::original(nullptr, header)) : 0);
        const std::string name = g.path.substr(g.path.rfind('/') + 1), covers = std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/boxart/";
        for (const std::string &at : {NavBeside::file(g.path, NavBeside::Cover), covers + name + ".png", covers + NavGameIdentity::keptId(g.id) + ".png"})   // in the row's order
            if (g.picture.empty() && at != g.from.beside && access(at.c_str(), F_OK) == 0) g.picture = at;
        memcpy(g.icon, b->icon, sizeof(g.icon)); memcpy(g.palette, b->palette, sizeof(g.palette));
        if (g.picture.empty()) { strcpy(g.id, g.box); g.drawn = !gameCaseFileWhole(g.box); }
    }
}
Pixel cover;
extern "C" char *fake_heap_end;
size_t room() {
    const auto info = mallinfo(); const auto top = reinterpret_cast<uintptr_t>(sbrk(0)), end = reinterpret_cast<uintptr_t>(fake_heap_end);
    return size_t(info.fordblks) + (end > top ? end - top : 0);
}
constexpr size_t Least = (70 + 45 + 100) * 1024;   // as for a row's: the pixels, what draws or decodes them, and what is never touched
// A cover picture by its first bytes, of a size the row takes: enough for the game that starts. Of its box nothing is seen, its cartridge has the unknown one's
// label either way, and decoding it held the start up for most of a second.
bool isPicture(const std::string &path) {
    u8 h[24]; FILE *f = path.empty() ? nullptr : fopen(path.c_str(), "rb"); if (!f) return false;
    const bool whole = fread(h, 1, sizeof(h), f) == sizeof(h); fclose(f);
    const u32 w = whole ? h[16] << 24 | h[17] << 16 | h[18] << 8 | h[19] : 0, high = whole ? h[20] << 24 | h[21] << 16 | h[22] << 8 | h[23] : 0;
    return whole && !memcmp(h, "\x89PNG", 4) && !memcmp(h + 12, "IHDR", 4) && w && high && w <= 256 && high <= 192;
}
// Its cover picture, read and decoded as the row's is (coverLoad.h): the front of an otherwise plain case.
// 0 still at it, 1 there, -1 it cannot be. One that is no picture: the drawn box, as in the row.
int pictured(Game &g) {
    if (!decoding) {
        if (room() < Least) return -1;
        coverLoadStart(g.picture.c_str(), nullptr, 0); decoding = true;
    }
    const auto now = coverLoadStep();
    if (now == CoverLoad::Busy) return 0;
    decoding = false;
    CoverPixels image; unsigned w = 0, h = 0;
    if (now != CoverLoad::Ready || !coverLoadTake(image, w, h) || !w || !h || w > 256 || h > 192) { g.picture.clear(); strcpy(g.id, g.box); g.drawn = true; return 0; }
    const bool shuts = closing && &g == &held && (sleeve || (sleeve = taken(FaceBytes)));
    for (int i = 0; i < FacePixels; ++i) {
        const u8 *p = &image[4 * ((i >> 7) * h / 128 * w + (i & 127) * w / 128)];
        const u16 c = 0x8000 | p[0] >> 3 | (p[1] >> 3) << 5 | (p[2] >> 3) << 10;
        if (cover) cover[i] = c;
        if (shuts) sleeve[i] = c;
    }
    frontOnly = frontOnly || shuts;
    if (step == 1 && cover) gameCaseShowHeldMade(g.id, cover.get(), false);
    return 1;
}
// The box the menu has not drawn yet: its front into `cover`, all of it into the sleeve of the case that closes.
// 0 still drawing, 1 there, -1 it cannot be (the plain card and case then).
int drawnBox(Game &g) {
    if (!g.picture.empty()) return pictured(g);
    if (!g.drawn || (!GameCaseDrawn::inHand(g.id) && !drawing && room() < Least)) return -1;
    const auto now = GameCaseDrawn::drawFor(g.id, g.named, g.icon, g.palette, g.from, 12000);   // beside a sheet that stands still
    drawing = now == GameCaseDrawn::Draw::On;
    if (drawing) return 0;
    if (now == GameCaseDrawn::Draw::No) { g.drawn = false; return -1; }
    const u16 *box = GameCaseDrawn::inHand(g.id);
    if (cover) memcpy(cover.get(), box, FaceBytes);
    if (closing && &g == &held && (sleeve || (sleeve = taken(SleeveBytes)))) memcpy(sleeve.get(), box, SleeveBytes);
    if (step == 1) gameCaseShowHeldMade(g.id, box, true);
    GameCaseDrawn::taken();
    return 1;
}
bool stage(); bool clearStage(); bool photo(); bool stageTaken();
// Which games these are, from their files; then the stage is the held game's.
u8 filed;                                    // of the two: one's is some refreshes of the card
// The game of the tile one stands on has a box in a file of its own: by the keys the row has found for it, and its name is known. So its file is not opened.
bool byRow(Game &g) {
    if (g.title.empty() || !g.card) return false;
    const char *const id = navGameKey(ms().cursorPosition[ms().secondaryDevice], Kept::Case); if (!id[0] || GameCaseDrawn::is(id) || !gameCaseFileWhole(id)) return false;
    strcpy(g.id, id); strcpy(g.inside, navGameKey(ms().cursorPosition[ms().secondaryDevice], Kept::Inside)); return true;
}
void files() {
    if (!filed++ && !alone && !held.known) { held.card = taken(FaceBytes); identity(held); if (!closing) return; }
    if (!closing) { target.card = taken(FaceBytes); if (alone ? !(flown || filmed) || !fromRow(target) : !byRow(target)) identity(target); }
    if (alone) { if (!filmed && !flown && stage() && !inDetails) clearStage(); step = 3; return; }
    step = !given && stage() && !inDetails && !stageTaken() && !clearStage() ? 1 : 2;
}
u8 part;                                     // within a step
constexpr auto Own = GameCaseDrawn::Whose::Question;
void nextStep() { ++step; part = 0; stop(); }
// No scan of its cartridge: the card it has at its start and in Details too (gameCase.cpp, openFallbackLabel), never one cut out of its box.
void unknownCard(Game &g) {
    stop();
    if (!(file = fopen("nitro:/graphics/fallback-card-label.bin", "rb"))) { part = 9; return; }
    into = reinterpret_cast<u8 *>(g.card.get()); left = FaceBytes; g.ready = false; part = 6;
}
// The cartridge of one game. Returns true when nothing more can be done for it.
bool cartridge(Game &g) {
    switch (part) {
    case 0: part = !g.card ? 9 : openArt("caseinside", "TWBI", g.inside, 2, 2 * FaceBytes, g.card.get(), FaceBytes) ? 1 : 2; if (part == 1) g.ready = false; break;
    case 1: { const int r = readOn(); if (r > 0) { g.sticker = false; g.ready = true; part = 9; } else if (r < 0) part = 2; break; }
    case 2: if (g.row) { if (g.drawn && GameCaseDrawn::openCase(CURPOS, Own)) { g.ready = false; part = 4; } else unknownCard(g); break; }
        // Drawn from its icon and name: so is its label, and the box is not needed for it (Home has none kept: drawing one took more than a second).
        if (GameCaseDrawn::is(g.id) && g.picture.empty()) { part = 9; if (GameCaseDrawn::openCase(g.named, g.icon, g.palette, g.from, Own)) { g.ready = false; part = 4; } break; }
        if (boxed && &g == &held) { part = 5; break; }
        if (!GameCaseDrawn::is(g.id) && gameCaseFileWhole(g.id)) { unknownCard(g); break; }
        cover = taken(FaceBytes); part = !cover ? 9 : openArt("caseart", "TWCB", g.id, 1, 0, cover.get(), FaceBytes) ? 3 : 5; break;
    case 3: {
        const int r = readOn();
        if (r > 0) unknownCard(g);
        else if (r) part = 5;   // cut short: its cover picture, or its drawn box
        break;
    }
    case 4: if (GameCaseDrawn::inside(g.card.get(), g.row ? 4 : 32, Own)) { g.sticker = false; g.ready = true; part = 9; } break;   // the same card as out of its case
    case 5: {
        if (&g == &target && !decoding && isPicture(g.picture)) { unknownCard(g); break; }
        const int r = boxed && &g == &held ? 1 : drawnBox(g);
        if (r) part = 9;
        if (r > 0 && g.picture.empty()) { if (GameCaseDrawn::openCase(g.named, g.icon, g.palette, g.from, Own)) { g.ready = false; part = 4; } }
        else if (r > 0) unknownCard(g);
        break;
    }
    case 6: if (readOn()) { g.sticker = false; g.ready = true; part = 9; } break;   // cut short, it is what has come of it: the scene does not wait for ever
    default: cover.reset(); return true;
    }
    return false;
}
void loadStep() {
    switch (step) {
    case 1: {   // no picture and no artwork file: its box is made first, and the question stands under it all the same
        if (!cover) cover = taken(FaceBytes);
        const int r = cover ? drawnBox(held) : -1;
        boxed = r > 0;
        if (r < 0) cover.reset();
        if (r) nextStep();
        break;
    }
    case 2: if (held.known || cartridge(held)) nextStep(); break;
    case 3: if (closing || cartridge(target)) nextStep(); break;
    case 4: if (!closing) { step = Sounds; break; }
        switch (part) {
        case 0: if (sleeve) { nextStep(); break; }
            sleeve = taken(SleeveBytes); part = openArt("caseart", "TWCB", held.id, 1, 0, sleeve.get(), SleeveBytes) ? 1 : 2; break;
        case 1: { const int r = readOn(); if (r > 0) nextStep(); else if (r < 0) part = 2; break; }
        default: { const int r = sleeve ? drawnBox(held) : -1; if (r < 0) sleeve.reset(); if (r) nextStep(); }
        }
        break;
    case 5:
        switch (part) {
        case 0: plastic = taken(FaceBytes); if (plastic) GameCaseInteriorRaster::casePlastic(plastic.get());
            booklet = taken(2 * FaceBytes); part = openArt("booklets", "TWBI", held.inside, 1, 0, booklet.get(), 2 * FaceBytes, "/case.bin")      // where it lies apart (gameCase.cpp, contentsStep)
                || openArt("caseinside", "TWBI", held.inside, 1, 0, booklet.get(), 2 * FaceBytes)
                || (NavGameIdentity::keptId(held.inside) != held.inside      // in English there is only the label: the booklet as it was made
                    && (openArt("booklets", "TWBI", NavGameIdentity::keptId(held.inside), 1, 0, booklet.get(), 2 * FaceBytes, "/case.bin")
                        || openArt("caseinside", "TWBI", NavGameIdentity::keptId(held.inside), 1, 0, booklet.get(), 2 * FaceBytes))) ? 1 : 2; break;
        case 1: { const int r = readOn(); if (r > 0) nextStep(); else if (r < 0) part = 2; break; }
        default: booklet.reset(); nextStep();
        }
        break;
    case Sounds: homeSoundEndings(); step = 0; break;
    case Files: files(); break;
    default: step = 0;
    }
}
void loadsEnd() { stop(); step = 0; GameCaseDrawn::letGo(); GameCaseDrawn::shutCase(Own); if (decoding) coverLoadCancel(); drawing = decoding = frontOnly = boxed = false; }
void artGone() {
    // The held game is the same for as long as Home runs: its label waits for the next question. (With an artwork file; without one there is more to find out.)
    if (!given && held.card && held.ready && !held.sticker && held.id[0] && !held.box[0]) {
        early.path = held.path; memcpy(early.id, held.id, sizeof(early.id)); memcpy(early.inside, held.inside, sizeof(early.inside));
        early.card = std::move(held.card); early.ready = early.known = true; ahead = Ahead::There;
    }
    held.card.reset(); target.card.reset(); cover.reset(); sleeve.reset(); booklet.reset(); plastic.reset();
    held.ready = target.ready = false;
}
void drop() { aheadOf.clear(); loadsEnd(); artGone(); }
// As much of the starting game's label as `us` allow. True: it is there, or cannot be.
bool labelOn(u32 us) { for (const u32 from = ScreenClock::now(); step && step != Sounds && ScreenClock::us(from) < us;) loadStep(); return !step || step == Sounds; }
// THE POSES ARE PAINTED BELOW THE MENU'S OWN THREAD, in the time it leaves over (navEnding.h); one at a time, each in
// memory of its own, and never the last of Home's memory: a pose that would cut into it is refused, not asked for.
constexpr size_t Keep = 64 * 1024, PosesBytes = 192 * 1024;
void *takePose(size_t bytes) {
    const size_t left = room();
#ifdef ENDING_TIMES
    if (left < endingFreeLow) endingFreeLow = left;
#endif
    return left >= bytes + Keep ? malloc(bytes) : nullptr;
}
using Scenes = Show<Trig>;
Thread painter; alignas(8) u8 painterStack[12 * 1024];
volatile bool painted;
int paintPoses(void *show) { static_cast<Scenes *>(show)->work(); painted = true; return 0; }
#ifdef ENDING_TIMES
void freeNow(u32 *to) { to[0] = room(); to[1] = 0; for (size_t n = 1 << 20; n; n -= 16 * 1024) if (void *p = malloc(n)) { free(p); to[1] = n; break; } }
#endif
bool stage() { return !ms().macroMode && ms().showBoxArt && !ThemeTextures::bgSubLocked(); }
bool photo() { return !alone && !given && hgHwPhotoVisit() && topHeldPhoto(); }
// The stage for the held game: its card, or without a picture its box. Whatever stands there goes its own way first.
// False: it has neither, and the stage is empty until its box is made.
bool clearStage() {
    gamePreviewRelease(false); gameSfxRelease(); gameCaseDrawnDrop();
    if (photo()) { gameCaseLeave(); navHeldSelect(); return true; }
    navObjectRelease();
    if (gameCaseShowHeld(held.id)) return true;
    gameCaseLeave();
    return false;
}

// THE STAGE WHILE THE QUESTION STANDS: what is there stays as it is, and the slot comes up under it (navPull.h). A no lets the slot go
// down again, beside the row (homeEndingBack); a yes goes on from there.
enum class There : u8 { No, Nothing, Picture, Given, Box, Block };   // No: something moves; Given: the picture of one that waits (HomeEndingGone)
There there() {
    if (given && given->row) return navHeldOnStage() ? There::Picture : There::Nothing;
    if (given) return given->dots ? There::Given : There::Nothing;
    if (photo()) return navHeldStands() ? There::Picture : There::No;
    if (gameCaseRestsWhole()) return There::Box;
    if (navObjectStandsWhole()) return There::Block;
    return gameCaseOnStage() || navObjectOnStage() || gamePreviewOwnsTopScreen() ? There::No : There::Nothing;
}
struct Asked {
    std::unique_ptr<NavEnding::Stage> stand; std::unique_ptr<Scenes> show;
    std::unique_ptr<NavPull::Net> net; NavPull::Slot slot;             // net: only where the held picture stands
    // The pull is painted ahead, while the question stands, for it is always the same: a thread below this one paints into the ring, the
    // blank takes one picture out a refresh and lays it into the shown picture itself. The stage keeps what stood there. (Painting one takes
    // up to 200 lines; half of a refresh is free.)
    std::unique_ptr<NavPull::Ahead> ahead; void *ring = nullptr;
    volatile int shows = 0, lies = 0;                                  // for the blank: the picture of the pull it lays there, 0 none; how much lower the stage lies
    volatile int pushes = 0, rocks = 0, most = 0; volatile bool pushed = false, due = false;   // the slot goes on by itself while a file is read (pushOn): where it is, how often it pushed; enough
    volatile bool rolls = false;                                       // the menu's thread is busy: the blank takes the next picture by itself
    int up = 0; bool drawn = false; u32 last = 0, since = 0;           // how far the slot is up, of NavPull::High
    bool paints = false, back = false, tried = false;                  // the painter was started; the question is over and the slot goes; the stage could not be had, once is enough
    volatile bool parts = false;                                       // what cartridge and case are painted from is read: the painter may, where its ring is full
    [[gnu::always_inline]] bool moves() const { return show && (back || up < NavPull::High); }
} live;
void painterStops() { if (live.show) live.show->stop = true; if (live.ahead) live.ahead->stop = true; }
void painterRests() { if (live.paints) { painterStops(); threadJoin(&painter); live.paints = false; } if (live.show) live.show->stop = false; }
// The ring is full, or the whole pull is in it, and the question still stands: cartridge and case meanwhile, or the slot has to wait for them
// with one push more. Only with memory for them all beside the ring: what finds none now would never come.
// Once the whole pull is in it, the ring is the blank's alone, and the poses go on through the scene. `whole`: that is so.
void besideRing(bool whole) { if (!live.parts || (live.shows && !whole) || room() < Keep + PosesBytes * !!live.ring || !live.show->one()) swiWaitForVBlank(); }
int paintPull(void *) {
    live.ahead->paint(*live.stand, trig, [] { besideRing(false); });
    while (!live.show->stop) besideRing(true);
    painted = true; return 0;
}
void painterStarts(int (*what)(void *)) {
    painterRests(); painted = false; live.paints = true;
    threadPrepare(&painter, what, live.show.get(), painterStack + sizeof(painterStack), MAIN_THREAD_PRIO + 8);
    threadAttachLocalStorage(&painter, nullptr); threadStart(&painter);
}
// The slot swallows on while the menu's thread reads: a thread above that one draws it, a picture a refresh, up to the push it waits with. It draws at least one.
Thread pusher;
int pushAt(int f, int rock) { return f == P::Pushed && rock ? f - (rock % 10 <= 5 ? rock % 10 : 10 - rock % 10) : f; }   // it waits: the last push goes back a little and comes again
void sends(const Sent &s);
int pushOn(void *) {
    for (bool due = live.due;; due = false) {                    // what the last refresh is still owed at once, then one step a refresh
        bool goes = due;
        if (!due) {
            swiWaitForVBlank();
            if (live.pushes < live.most) { live.pushes = live.pushes + 1; goes = true; }        // as far as the flight is painted,
            else if (live.most == P::Pushed) { live.rocks = live.rocks + 1; goes = true; }      // or the push the slot waits with
        }
        if (goes) { const int seen = pushAt(live.pushes, live.rocks); const Sent s = NavPull::close(*live.show, *live.stand, nullptr, live.slot, trig, seen, live.up, true); live.lies = NavPull::lies(seen, true); sends(s); }
        if (live.pushed) return 0;
    }
}
constexpr size_t PushStack = 8 * 1024;
void ringGone() { live.ahead.reset(); free(live.ring); live.ring = nullptr; }
void pullGone() { if (!live.ring) return; live.shows = 0; painterRests(); ringGone(); }
// Without memory for it the pull is painted as it goes, which is right but too slow.
void pullAhead() {
    pullGone(); live.parts = false; if (!live.net) return;
#ifdef HOME_GUEST_HW
    live.ahead.reset(new (std::nothrow) NavPull::Ahead); if (!live.ahead) return;
    for (size_t kb : {384, 352, 320}) if (room() >= kb * 1024 + Keep && (live.ring = memalign(32, kb * 1024))) {
        if (live.ahead->begin(live.ring, u32(kb * 1024), *live.net, *live.stand)) { painterStarts(paintPull); return; }
        free(live.ring); live.ring = nullptr;
    }
    live.ahead.reset();
#endif
}
void loadedArt(Art &art) {
    art.card = held.card.get(); art.cardSticker = held.sticker; art.next = target.card.get(); art.nextSticker = target.sticker;
    art.clip = clipUp; art.tile = flown; art.sleeve = sleeve.get(); art.frontOnly = frontOnly; art.booklet = booklet.get(); art.plastic = plastic.get();
}
// The large picture of one that waits, as the page has left it: its white edge, its soft shadow.
void givenShot(Shot &s) {
    constexpr int Rim = 5; const int w = given->w + 2 * Rim, h = given->h + 2 * Rim, x = given->x - Rim, y = given->y - Rim;
    u8 *const block = static_cast<u8 *>(takePose(size_t(w * h * 2 + h * 4))); if (!block) { s.state = 2; return; }
    s.row = reinterpret_cast<Shot::Row *>(block); s.dots = reinterpret_cast<u16 *>(block + h * 4); s.w = w; s.h = h; s.x0 = x - NavEnding::Stage::Left; s.y0 = y - NavEnding::Stage::Top;
    s.cx = (2 * s.x0 + w) * 128; s.cy = (2 * s.y0 + h) * 128; s.size = One; s.wall = true;
    for (int r = 0; r < h; ++r) {
        u16 *const to = s.dots + r * w; s.row[r] = {0, u8(w), 0, 0}; for (int i = 0; i < w; ++i) to[i] = 0xFFFF;
        if (r >= Rim && r < h - Rim) for (int i = 0; i < given->w; ++i) to[Rim + i] = given->dots[(r - Rim) * given->w + i] | 0x8000;
    }
    const int sw = w + 12, sh = std::min(h + 12, 192 - y); s.soft = static_cast<u8 *>(takePose(size_t(sw * sh)));
    if (s.soft) { s.sx0 = s.x0 - 12; s.sy0 = s.y0; s.sw = sw; s.sh = sh; for (int r = 0; r < sh; ++r) for (int i = 0; i < sw; ++i) s.soft[r * sw + i] = u8(given->soft(x - 12 + i, y + r)); }
    s.state = 1;
}
// Takes the stage and what stands on it. `hand`: the new cartridge is in the player's. `stays`: what is up is not drawn anew, the scene's first picture takes over from it.
bool takeStage(There what, bool hand, bool stays = false) {
    const bool card = what == There::Picture, stood = what == There::Box || what == There::Block;
    const GameCaseStage at = gameCaseStageTake();
    if (what == There::Box) gameCaseMask(); else if (what == There::Block) navHeldWhole(at.pixels, at.alpha);
    else if (!card && !hand) memset(at.alpha, 0, NavEnding::Pixels);
    live.stand.reset(new (std::nothrow) NavEnding::Stage);
    NavEnding::Stage *const stand = live.stand.get();
    for (int i = 0; stand && i < 40 && !tex().stageOpen(stand->screen, stand->back, stand->rest); ++i) {
        if (stood) return false; if (stays) { bgOperations(true); continue; } if (card) navHeldWhole(at.pixels, at.alpha); tex().drawGameCase(at.pixels, at.alpha); bgOperations(true); }
    Art art; loadedArt(art);
    if (stand && stand->back) {          // as launchCard.cpp looks at it: every fourth dot of where the card stands
        u32 light = 0;
        for (int y = 28; y < 160; y += 4) for (int x = 58; x < 200; x += 4) light += LaunchCardFace::lightOf(stand->back[y * 256 + x]);
        art.dark = light < LaunchCardFace::DarkStage;
    }
    live.show.reset(stand && stand->screen ? new (std::nothrow) Scenes{trig, *at.scene, at.pixels, at.alpha, takePose, free, closing ? Kind::Close : Kind::Switch, art, navHeldSide(), hand} : nullptr);
    if (!live.show) return false;
    if (card) {
        Pose p = live.show->turned(0, 0, One, NavObject::HeldLift, StageCamera::Kind::Card); p.camera = NavObject::cameraFor(NavObject::Kind::Held);
        navHeldWhole(at.pixels, at.alpha); live.show->takePhoto(One, Scenes::seen(p)); memset(at.alpha, 0, NavEnding::Pixels);
    }
    if (what == There::Given) givenShot(live.show->shot[Scenes::Photo]);
    if (stood) { NavPull::shadeOf(at.pixels, at.alpha, stand->screen, stand->back); NavPull::takeStood(*live.show); memset(at.alpha, 0, NavEnding::Pixels); }
    if (hand) { gameCaseSetDetails(false); gamePreviewRelease(false); gameSfxRelease(); gameCaseLeave(); memset(at.alpha, 0, NavEnding::Pixels); }
    return true;
}
// The stage is given back. `stood`: with what was taken on it as it was, and that goes on from there.
void giveStage(bool stood) {
    live.lies = 0; pullGone(); if (live.show) { painterRests(); live.show->dropAll(); }
    const bool had = live.stand != nullptr;
    live.net.reset(); live.show.reset(); live.stand.reset(); live.up = 0; live.drawn = live.back = false;
    if (had) ThemeTextures::stageMoved();
    if (had && stood) { gameCasePausePaint(false); navObjectRepaint(); }
}
// Reading the parts beside the ring: only with room for them all (sleeve, cover, booklet, plastic, sounds). Else that waits until the picture is in.
bool partsFit() { return !live.ring || room() >= Keep + (closing ? SleeveBytes + 4 * FaceBytes : 2 * FaceBytes) + 48 * 1024; }
bool stageTaken() { return live.show != nullptr; }
bool slotStage() { return !alone && !inDetails && stage(); }
void sends(const Sent &s) { if (s.x0 < s.x1 && s.y0 < s.y1) tex().stageSend(s.x0, s.y0, s.x1, s.y1); }
// What stands there is the question's from here on. True: the stage is ready for the slot.
bool begins(There what) {
    if (!takeStage(what, false) || ((what == There::Picture || what == There::Given) && live.show->shot[Scenes::Photo].state != 1) || (what >= There::Box && live.show->shot[Scenes::Stood].state != 1)) { giveStage(true); return false; }
#ifdef ENDING_TIMES
    freeNow(endingBlock);
#endif
    if (what == There::Picture || what == There::Given) { live.net.reset(new (std::nothrow) NavPull::Net); if (live.net) { live.net->breeze = vblankCount; live.net->take(live.show->shot[Scenes::Photo]); } }
    live.show->now = 0; live.stand->begin(); live.up = 0; live.last = vblankCount; QUESTION_MARK(6);
    // The stage's first picture comes before the painter: only then does the stage know where the paused picture stands, and the pull what it has to clear.
    sends(NavPull::close(*live.show, *live.stand, live.net.get(), live.slot, trig, 0, 0, true)); live.drawn = true;
    pullAhead();
    return true;
}
void slotComes() {
    if (live.show || live.tried || !slotStage() || (!photo() && !given && (step == Files || step == 1)) || !tex().gameCaseBackdropReady()) return;
    const There what = there(); if (!live.since) live.since = vblankCount | 1;
    const int waits = int(vblankCount - live.since);                    // -1 in the refresh it began in, every second time
    if (what == There::No || (what == There::Nothing && waits < 20)) { live.tried = waits > 120; return; }   // it is on its way in, or out
    live.tried = true; QUESTION_MARK(5); begins(what);
}
// The slot goes on by what has passed, up or down. True: it is not there yet.
bool slotMoves(bool up) {
    const u32 now = vblankCount; const int by = int(std::min<u32>(3, now - live.last)), to = up ? NavPull::High : 0, step = by * (NavPull::High / NavPull::Up); live.last = now;
    if (live.drawn && live.up == to) return false;
    const int next = up ? std::min(to, live.up + step) : std::max(0, live.up - step);
    if (!live.drawn || next != live.up) { live.up = next; live.drawn = true; QUESTION_MARK(7); sends(NavPull::close(*live.show, *live.stand, live.net.get(), live.slot, trig, 0, live.up, true)); }
    return live.up != to;
}
}
#ifdef HOME_GUEST_HW
// From the VBlank handler, first of all that goes to the upper screen.
void homeEndingVBlank() {
    if (int f = live.shows) { if (live.rolls && f < P::Shuts - 1) live.shows = ++f; live.ahead->show(f, [](const u16 *dots, int y, int lo, int hi) { topRow(dots, y, lo, hi); }); }
    topStageLies(live.lies);
}
#endif
// After a no, from the stage's own tick (gameCase.cpp), while the row goes on: the slot goes down, what stood is the row's again.
// False: the stage is not, or no longer, the question's.
bool homeEndingBack() {
    if (!live.back) return false;
    if (live.ring && painted) { pullGone(); artGone(); }                       // the row wants the memory
    else if (live.paints && painted) {
        painterRests(); artGone();
        for (int i = 0; i < Scenes::Count; ++i) if (i != Scenes::Photo && i != Scenes::Stood) { live.show->drop(live.show->shot[i]); live.show->shot[i].state = 0; }
    }
    const bool left = ThemeTextures::bgSubLocked() || gameCaseInDetails() || gamePreviewOwnsTopScreen();                        // the stage is another's by now
    if (!left && slotMoves(false)) return true;
    giveStage(true); artGone();
    return false;
}

// The exit was refused after all: the stage is the menu's again.
// A Switch gives the held game up first: when the new one then cannot be started there is no held game whose picture could stand there.
void homeEndingPutBack() {
    homeSoundFadeBack(); homeTileOver(); runs = over = false; giveStage(false); drop(); gameCasePausePaint(false);
    if (homeMenuStayed()) navHeldDrop();
    navObjectReset(); boxArtLoaded = false;
}
// No exit follows: Home goes on without a held game (menuHome.cpp, homeMenuGiveUp). The case that shut is where the row's
// box rests, so it is that box from here on. Without a scene, or without its artwork, the row puts it up as at any rest.
void homeEndingStays() {
    const bool stands = shutStands && sleeve && held.id[0] && !frontOnly;
    asked = runs = over = false; knownName.clear();
    gameCasePausePaint(false); navHeldDrop(); navObjectReset(); boxArtLoaded = false;   // the picture of the closed game is not wanted again either
    if (stands && !gameCaseStandsFrom(held.id, sleeve.get(), true)) boxArtLoaded = false;   // it is not this tile's: that one's own comes
    else if (stands && GameCaseDrawn::is(held.id)) gameCaseKeep();   // a game without a cover: it stands until it is known whether there is a clip; put away, its box had to be drawn anew for two seconds
    drop(); early = Game{}; ahead = Ahead::No;
}
// THE HELD GAME'S LABEL IS READ WHILE ITS TILE RESTS, so that a quick yes finds it there. By the keys the row has found for it. One
// piece; true: the card was used. A game without an artwork file or without a picture comes as before, after its files are read.
bool homeEndingAhead(int slot) {
    // Then the scene's sounds: a quick yes is heard too.
    if (!asked && ahead == Ahead::There && !rings && room() >= Least) { rings = true; homeSoundEndings(); return true; }
    if (asked || live.show || live.back || ahead >= Ahead::There || homeMenuStayed() || !homeMenuPausedSelection() || !photo()) return false;
    if (ahead == Ahead::No) {
        if (file || room() < Least + FaceBytes) return false;
        early = Game{}; strcpy(early.id, navGameKey(slot, Kept::Case)); strcpy(early.inside, navGameKey(slot, Kept::Inside)); part = 0; ahead = Ahead::Not;
        if (early.id[0] && !GameCaseDrawn::is(early.id) && gameCaseFileWhole(early.id) && (early.card = taken(FaceBytes))) ahead = Ahead::Reads;
        return true;
    }
    if (cartridge(early)) { early.known = early.ready; ahead = early.ready ? Ahead::There : Ahead::Not; }
    return true;
}
void homeEndingAheadDrop() { if (!aheadOf.empty()) { drop(); target = Game{}; } }
bool homeEndingAhead() {
    if (asked || runs || !homeMenuStayed()) return false;
    const bool busy = gamePreviewBusy(), clip = gamePreviewOwnsTopScreen();
    const std::string file = navSlotFile(CURPOS);
    if (busy && !gameCaseInDetails() && aheadOf == file) return false;       // the clip that comes has the card; what is read by then stays
    if (busy || gameCaseInDetails() || (!clip && !stage())) { homeEndingAheadDrop(); return false; }
    if (!clip && (gameCaseArrives() || gameCaseDrawnAwaited())) return false;
    if (aheadOf != file || (target.row && target.drawn != gameCaseBoxDrawn())) {
        homeEndingAheadDrop();
        if (file.empty() || isDirectory[CURPOS] || room() < Least + FaceBytes + Keep) return false;
        target = Game{}; target.path = "/" + file; target.card = taken(FaceBytes);
        if (!target.card || !fromRow(target)) { target = Game{}; return false; }
        aheadOf = file; step = 3; part = 0; closing = false;   // the last scene was a Close: with that still said, step 3 is passed over and the icon on plain paper stays
        return true;
    }
    if (!step || step == Sounds) return false;
    if (clip) { besideClip = true; loadStep(); besideClip = false; }         // a piece; the row asks one refresh in five (fileBrowse.cpp)
    else labelOn(7000);
    return true;
}
namespace {
void asks(const std::string &path, const std::string &name, bool keeps, const HomeEndingGone *gone) {
    // Asked again while the last no still takes the slot down: it comes up again from where it is.
    const bool again = live.back && path.empty() && target.path.empty() && live.up;
    if (again) { painterRests(); live.back = false; pullAhead(); } else giveStage(true);
    if (ahead == Ahead::Reads) { early = Game{}; ahead = Ahead::No; }
    // Its label is in hand, or half of it: only what it is called and where it lies is new.
    const bool inHand = homeMenuStayed() && target.row && !aheadOf.empty() && path.size() > aheadOf.size() && !path.compare(path.size() - aheadOf.size() - 1, std::string::npos, "/" + aheadOf);
    const u8 stepNow = step, partNow = part;
    if (!inHand) drop();
    GameCaseDrawn::drop();                                      // the row's boxes read or drawn ahead: this needs the room. The selected one's own stays
    given = gone; live.tried = again; live.since = 0; QUESTION_MARK(0);
    asked = true; closing = path.empty(); over = false; alone = !given && (homeMenuStayed() || keeps);
    const HomeGuestGameInfo *info = homeMenuPausedGameInfo();
    held = Game{}; if (!inHand) target = Game{};
    if (!alone && !given && ahead == Ahead::There && !knownName.empty()) { held = std::move(early); early = Game{}; ahead = Ahead::No; }
    held.path = given ? given->path : info ? info->ndsPath : ""; target.path = path;
    // The names are the question's own words. Unknown, the files say them, before anything else (one sector or two each).
    held.title = given ? given->title : knownName; target.title = name;
    step = inHand ? stepNow : Files; part = inHand ? partNow : 0; aheadOf.clear(); inDetails = gameCaseInDetails(); filmed = flown = calledBack = false; clipUp = nullptr;
    filed = 0; if (!alone) while (step == Files && (held.title.empty() || (!closing && target.title.empty()))) files();
    if (!alone && !inDetails && stage() && photo()) clearStage();   // its picture needs nothing of them: it comes at once
    gameCaseCoversGive();                                          // the row's covers: the pull and the poses want the room, and the row reads them again. What stands was copied
}
}
void homeEndingAsk(const std::string &path, const std::string &name) { asks(path, name, false, nullptr); }
void homeEndingHop(const std::string &path, const std::string &name, const HomeEndingGone *gone) { asks(path, name, true, gone); }
// A box still leaving sends away whatever else asks for the stage: the held game's picture asks until it is gone.
static void heldAsks() { if (asked && !alone && !inDetails && stage() && photo()) navHeldSelect(); }
// (Or it waits for room until the pull has given its memory back: then too, once enough of the pull is painted for an A.)
static bool waitsForRoom() { return step && live.show && live.ring && live.up == NavPull::High && (live.ahead->idle || live.ahead->drawn >= Enough) && !partsFit(); }
bool homeEndingRests() { return !asked || ((!step || waitsForRoom()) && !cardRunBusy() && (inDetails || !photo() || live.show || navHeldStands())); }
void homeEndingStep() {
    heldAsks();
    if (!asked) return;
    // The paused picture first, then its slot: a piece of a file beside it costs its way in two pictures of three, and the files wait well under the question.
    if (slotStage() && photo() && !live.show && !live.tried) { slotComes(); return; }
    if (step == Files && !alone && held.known && !live.show) { files(); if (step == 2) nextStep(); }     // nothing is left to find out: it begins at once, but the question is up first
    if (step && step != Files) QUESTION_MARK(1); if (held.ready && step > 2 && step != Files) QUESTION_MARK(2); if (target.ready && (!step || (step > 3 && step != Files))) QUESTION_MARK(3);
    slotComes();
    if (live.show && slotMoves(true)) return;              // nothing is read beside the slot on its way up
    // (Beside a box that stands and lives a pass takes three refreshes: three pieces in it then, or its cartridge comes half a second later.)
    if (step && !partsFit()) return;
    if (step) for (int n = !alone || step > 3 ? 1 : 3; n > 0 && step && (n == 1 || step <= 3) && !cardRunBusy(); --n) loadStep();
#ifdef ENDING_TIMES
    else if (live.show && (!live.paints || live.ring) && !endingBlock[2]) freeNow(endingBlock + 2);
#endif
    else if (live.ring) { if (!live.parts && live.show && held.ready) { loadedArt(live.show->art); live.parts = true; } }
    else if (live.show && !live.paints) { loadedArt(live.show->art); painterStarts(paintPoses); }   // the poses, while the player thinks
}
// A yes before the held picture stands: that comes first, for it is what goes into the slot.
void homeEndingWhole() { for (int i = 0; i < 150 && asked && slotStage() && !live.show && !live.tried; ++i) { homeEndingStep(); bgOperations(true); } }
void homeEndingCancel() {
    if (!asked) return;
    const bool stageStands = inDetails || (step == Files && !(stage() && photo()));   // a paused picture comes before the files are read
    asked = false;
    if (live.show && !alone) { loadsEnd(); live.back = true; live.last = vblankCount; if (live.ring) { pullGone(); artGone(); } else painterStops(); }      // the pull's pictures at once: the page's way back to the row needs that memory else { giveStage(true); drop(); }
    if (stageStands) return;
    boxArtLoaded = false;
    if (homeMenuPausedSelection()) { gameCaseHeldStays(); if (!photo() || !navHeldOnStage()) navObjectRelease(); }   // the picture is this tile's own: it stays
    else gameCaseHeldMakesWay();
}
// The scene's sounds. The click of a start that has the launch voice with it goes to the sound hardware, which is two refreshes quicker than Home's mixer.
struct Latch {
    int due = 1 << 30;
    void cue(unsigned sound, int frame) { if (sound == Clicks && homeAheadAtClick()) due = frame + 2; else homeSoundCue(sound); }
    void at(int f) { if (f < due) return; due = 1 << 30; if (!homeAheadGoes(Clicks)) homeSoundCue(Clicks); }
};
// THE CLOSE, and the Switch that is one with the next game's start behind it (navPull.h, navEnding.h). It answers the A in the next refresh with what it has: all that is still to be read or painted is so
// while the slot swallows, which it goes on doing for as long as that takes.
static bool closePlay(void (*beat)(bool, bool), bool (*unseen)()) {
    if (stage() && !live.show) {
        if (inDetails) { tex().drawGameCaseControls(false); gameCaseSetDetails(false); clearStage(); inDetails = false; }
        for (int i = 0; i < 90 && !live.show; ++i) {                      // the held picture comes, and nothing else stays
            if (photo()) navHeldSelect();
            const There what = there(); if (what != There::No && (what != There::Nothing || !photo() || i > 40)) { if (!begins(what)) break; continue; }
            bgOperations(true);
        }
    }
    const bool rowClose = closing && given && given->row;
    bool whole = true;
    if (live.show && live.stand) {
        Scenes &show = *live.show; NavEnding::Stage &st = *live.stand; memcpy(st.bar, st.screen, sizeof(st.bar));   // the clock has gone on since
        const bool chain = !closing; bool more = chain;       // a Switch: the next game's start is still to be read
        bool gives = show.gives = !held.path.empty();        // a game without a file runs from the real cartridge, and that one is still in the console
        int rock = 0, waited = 0; u32 last = vblankCount;
        // A very early A: the slot goes on coming up from the next refresh on, and as slowly as the painter needs; what then is still missing
        // the first breath gives, two refreshes to a picture. Something moves in every other refresh at least, and nobody waits.
        int slow = 0, heardAt = 1; homeSoundEndings();
        if (live.ring) {
            for (;;) {
                const int left = NavPull::High - live.up; if (left <= 0 && live.ahead->drawn >= 1) break;
                if (left > 0) { const int time = std::clamp((Enough - live.ahead->drawn) * 3 / 2 - Breath, (left + 7) / 8, 2 * NavPull::Up); live.up = std::min<int>(NavPull::High, live.up + (left + time - 1) / time); sends(NavPull::close(show, st, live.net.get(), live.slot, trig, 0, live.up, gives)); }
                bgOperations(true); if (homeMenuLeaving() || ++waited > 60) break;
            }
            slow = heardAt = std::clamp((Enough - live.ahead->drawn) * 3 / 2, 0, int(Breath)); ++heardAt; last = vblankCount; waited = 0;
        }
        std::unique_ptr<u8, decltype(&free)> stack(nullptr, free);
        // Reads for three refreshes at most, then the music and the sheet have their turn.
        const auto reads = [&](int &f, auto &&piece) {
            if (!stack) stack.reset(static_cast<u8 *>(memalign(8, PushStack)));
            const bool flies = chain && f >= Chain::Gone && show.limit() > f, goes = stack && gives && ((f >= P::Shuts && f <= P::Pushed) || flies); const u32 since = vblankCount;
            if (goes) {
                const int by = int(std::min<u32>(3, vblankCount - last)); live.most = flies ? show.limit() : int(P::Pushed);
                live.due = by && f < live.most; live.pushes = std::max(f, std::min(f + by, int(live.most))); live.rocks = rock; live.pushed = false;
                threadPrepare(&pusher, pushOn, nullptr, stack.get() + PushStack, MAIN_THREAD_PRIO - 1); threadAttachLocalStorage(&pusher, nullptr); threadStart(&pusher);
            }
            int sounds = NavEnding::P::Shuts * 100;            // no round of the flight goes past the next sound: that is this thread's
            if (flies) for (const Cue &c : cuesOf(Kind::Switch)) if (const int at = show.cueAt(c); at > f) sounds = std::min(sounds, at);
            while (piece() && goes && vblankCount - since < 3 && (!flies || live.pushes + 1 < sounds)) { }
            if (goes) { live.pushed = true; threadJoin(&pusher); f = live.pushes; rock = live.rocks; last = vblankCount; }
        };
        bool circle = true;                                  // still to be asked for
        Latch latch;
        bool stretched = false; int given = 0;                                       // refreshes the breath has been stretched by
        bool pulls = false;                                  // its sound ends with the snap: it begins as much later as the breath is stretched
        for (int f = 1, heard = 0;;) {
            const int end = chain ? show.ends() : !gives ? int(NavPull::NothingEnds) : (homeMenuStayed() || rowClose) ? int(P::Still) : int(P::End);      // the case is in its place: the row goes on from here
            const int seen = pushAt(f, rock);
            live.up = std::min<int>(NavPull::High, live.up + 8);
            if (live.ring && f >= P::Shuts) { live.shows = 0; if (!live.ahead->idle) painterRests(); live.ahead->ends(st); ringGone(); }   // the last picture is there since the last refresh
#ifdef ENDING_TIMES
            const u32 t0 = lines(); for (u16 &p : endingPart) p = 0;
            endingMark(0);
#endif
            if (live.ring) live.shows = f;
            else { const Sent s = NavPull::close(show, st, live.net.get(), live.slot, trig, seen, live.up, gives); live.lies = NavPull::lies(seen, gives); sends(s); }
#ifdef ENDING_TIMES
            endingMark(4);
            if (endingTimeCount < 180) { u16 *e = endingTimes[endingTimeCount++]; e[0] = seen; e[1] = lines() - t0; e[2] = vblankCount; e[3] = u16(step | (unseen ? 16 : 0) | (live.paints ? 32 : 0) | (more ? 64 : 0) | (stack ? 128 : 0) | (painted ? 256 : 0)); }
            for (int i = 0; i < Scenes::Count; ++i) if (show.shot[i].state && !endingReady[i]) endingReady[i] = f + 1;
#endif
            for (const Cue &c : cuesOf(Kind::Close)) if ((c.sound == PullIn ? f + given + stretched >= heardAt && !pulls : c.frame > heard && c.frame <= f) && c.frame < (!gives ? P::Spits - 1 : chain ? int(P::Top) : end)) { pulls |= c.sound == PullIn; homeSoundCue(c.sound); }
            if (chain) for (const Cue &c : cuesOf(Kind::Switch)) if (const int at = show.cueAt(c); at > heard && at <= f) latch.cue(c.sound, at);
            latch.at(f);
            const int frees = chain ? show.comes() : gives ? int(P::Lands) : end; if (heard < frees && f >= frees) { while (closing && unseen && unseen()) { } if (closing) unseen = nullptr; beat(closing, true); }              // a Close: the row is the player's again
            heard = f; show.now = f; show.tidy(f);
            if (f >= P::Shuts) {
                live.net.reset(); over = !rowClose;
                if (step) reads(f, [] { loadStep(); return step != 0; });
                else if ((gives || chain) && !(live.paints && live.parts)) {
                    if (!held.ready) gives = show.gives = false;
                    if (gives || (chain && target.ready)) { loadedArt(show.art); if (!live.paints) painterStarts(paintPoses); live.parts = true; }
                }
            }
            if (chain && !show.brief) {                          // the game's colour out of the slot, as after a Close
                const int click = end - (S::End - S::Seated);
                if (circle && f > click - (S::Seated - S::Leave)) { homeCircleReady(target.path); circle = false; }
                homeCircleGo(f - click);
            }
            if (chain && f >= (homeAheadAtClick() ? end - (S::End - S::Seated) : show.comes()) - FadeOut && homeAheadRings()) homeSoundFadeOut();   // the launch voice does not ring over the music
            if (f >= end - FadeOut && (chain || (!rowClose && !homeMenuStayed()))) homeSoundFadeOut();   // a Close that stays goes on with its music
            bgOperations(true);
            // The next game's start is read wherever the painter is well ahead, but not beside the throw, which needs its refresh.
            if (more && !step && (f < P::Shuts ? !live.ahead || live.ahead->idle : (f < P::Spits ? !gives || (f <= P::Pushed - 6 && show.limit() >= P::Spits) : f >= Chain::Gone) && (painted || show.limit() >= std::min(end, f + 12)))) {
                const auto piece = [&] { if (!unseen) more = homeAheadStep(); else if (!unseen()) unseen = nullptr; return unseen || more; };
                if (gives && f >= P::Shuts) reads(f, piece); else if (!unseen || f >= P::Shuts) piece();   // beside the slot, once the cartridge is painted, and beside the new one's flight: both go on meanwhile
            }
            if (chain && f >= show.comes()) homeAheadRing(end - f);   // the theme's launch voice comes with the new cartridge
            if (homeMenuLeaving()) { whole = false; break; }
            // The pull goes on without this thread: what is still to be read, and the row behind the sheet, are made meanwhile. (Either is up to six refreshes; the ring holds eleven pictures.)
            if (live.shows && pulls && !stretched && given >= slow && (live.ahead->idle || live.ahead->drawn > f + 6) && ((unseen && f < P::Shuts - 8) || (step && partsFit()))) {
                live.rolls = true; if (unseen && f < P::Shuts - 8 && (closing || !step || !partsFit())) { if (!unseen()) unseen = nullptr; } else if (step && f < P::Shuts - (step == Files ? 8 : 2)) loadStep();
                live.rolls = false; f = std::max(f, int(live.shows)); last = vblankCount - 1;
            }
            if (f >= end && !more) { shutStands = gives && !chain; break; }
            const u32 now = vblankCount; const int by = int(std::min<u32>(3, now - last)), most = chain && !step && !target.ready ? -1 : gives || chain ? show.limit() : end; last = now;   // a shut lid does not eat the scene
            if (most < 0 || ++waited > 600) { if (f > P::Spits || !gives) break; gives = show.gives = false; show.bare = std::max(int(Chain::Bare), f + 1); continue; }                              // no memory to tell the rest: nothing comes out
            if (given < slow && f == given + 1 && !stretched) { stretched = true; continue; }
            if (stretched) { stretched = false; ++given; }
            if (gives && f == P::Pushed && (rock % 10 || most < P::Spits)) { ++rock; continue; }
            f = std::min({end, f + by, gives && f < P::Pushed ? int(P::Pushed) : std::max(f, most)});
        }
    }
    giveStage(false);
    if (step) { stop(); step = 0; }
    asked = false;
    if (!closing) homeAheadRing(0);
    if (given) { if (!rowClose) drop(); given = nullptr; }
    if (!closing && whole) { while (unseen && unseen()) bgOperations(true); while (homeAheadStep()) bgOperations(true); }   // no scene, or one that was cut short
    return whole;
}
// A START AFTER A CLOSE: there is no held game any more. With a clip up, or from its tile, it is the start as the menu has it (navEnding.h, film and tile).
static bool startPlay(void (*beat)(bool, bool), void (*words)(const char *)) {
    constexpr Kind kind = Kind::Switch;
    // A clip is up: it stops, and the scene begins with its last picture. What lies above the stage without it is kept for the scene.
    const bool may = !inDetails && words && !ms().macroMode && ms().showBoxArt && tex().gameCaseBackdropReady();
    std::unique_ptr<u16[]> bar(may && gamePreviewFilmUp() ? new (std::nothrow) u16[NavEnding::Stage::Top * 256] : nullptr);
    clipUp = bar ? gamePreviewFilm(bar.get(), NavEnding::Stage::Top) : nullptr;
    filmed = clipUp; flown = may && !filmed;
    const bool asMenu = filmed || flown;
    // Without one its box goes down at once and its tile gives, on the menu's clock. The label is read meanwhile: it is not seen before the card is up.
    s16 boxLeft[GameCaseRaster::Height], boxRight[GameCaseRaster::Height]; bool stands = false, label = flown;
    if (flown) {
        homeTilePress(); gamePreviewRelease(true, true); gameSfxRelease();
        stands = gameCaseStands(boxLeft, boxRight);
        if (!stands) clearStage();
    }
    bool told = false;                       // the words cost a refresh: a box that goes down goes first
    const auto tell = [&] { if (words && !told) words(asMenu ? "\uE001 Cancel" : "Starting game"); told = true; };
    if (!stands) tell();
    if (words && !asMenu) {                  // with a clip or a tile: while the cartridge stands
        if (gamePreviewFilmUp()) { gamePreviewRelease(true, true); gameSfxRelease(); }
        for (u32 last = vblankCount; homeStartPlanPiece(target.path);) if (vblankCount - last >= 2) { bgOperations(true); last = vblankCount; }
        homeStartReadAhead(target.path);
    }
    if (!asMenu && homeAheadRings()) homeSoundFadeOut();   // from the press on: the scene begins with the new cartridge
    // The new cartridge is in the player's hand already: it stays there, and only its case goes.
    const bool hand = inDetails && stage() && gameCaseHoldSquare(HandScale);
    if (hand) tex().drawGameCaseControls(false);
    for (int i = 0; step && !label && !(asMenu && step == Sounds) && i < 200; ++i) { loadStep(); if (!filmed && i & 1) bgOperations(true); }
    bool sounds = label || step == Sounds, plans = asMenu;
    if (step && !label) { stop(); step = 0; }
    bool whole = true;
    if ((filmed || stage()) && (label || target.ready)) {
        if (hand) for (int i = 0; i < 60 && !gameCaseHeldSquare(); ++i) bgOperations(true);
        else if (inDetails) { tex().drawGameCaseControls(false); gameCaseSetDetails(false); clearStage(); }
        if (!hand && !asMenu) gameCaseLeave();
        for (int i = 0; filmed && i < 30 && gamePreviewRestorePending(); ++i) bgOperations(true);   // the still stands
        for (int i = 0; i < 90 && !hand && !filmed && !stands && (navObjectOnStage() || gameCaseOnStage() || gamePreviewOwnsTopScreen()); ++i) { if (label) labelOn(7000); bgOperations(true); }
        if (takeStage(There::Nothing, hand, filmed || stands)) {
            Scenes *const show = live.show.get(); NavEnding::Stage &st = *live.stand; show->alone = true; show->labelComes = label;
            for (int i = 0; i < (asMenu ? 3 : 1); ++i) show->one();   // the first cartridge, or the card and the clip on it, or its two sides, while what is there still stands: the scene never waits for it
            st.begin(); painted = label;
            if (stands) show->takeBox(st.screen, boxLeft, boxRight);
            if (filmed) memcpy(st.bar, bar.get(), sizeof(st.bar));
            if (!label) painterStarts(paintPoses);
            constexpr int done = S::Alone; const int end = show->ends();
            u32 last = vblankCount; int lost = 0; show->now = show->first();
            bool comes = false, more = plans;                  // still to be read: the last picture stands as long as that takes
            const int first = show->first() - stands;         // called back it ends with the box in its place
            bool leaves = flown;                              // its tile is still to leave the row
            // The launch voice comes with the new cartridge; as the menu starts it, as near to the click as it is still heard whole.
            const auto ringsAt = [&] { return asMenu ? std::clamp(end - homeAheadLasts(), first + LaunchCardMotion::Wipe, int(S::Seated)) : int(S::Come); };
            int rings = ringsAt();
            bool circle = true;                               // the game's colour out of the slot, still to be asked for
            Latch latch;
            for (int f = show->first(), heard = f - 1, waited = 0;;) {
                const int t = f - Scenes::FilmFrom;           // on the menu's own clock
                if (f != heard) {
#ifdef ENDING_TIMES
                    const u32 t0 = lines(); for (u16 &p : endingPart) p = 0;
                    endingMark(0);
#endif
                    sends(show->play(st, f));
#ifdef ENDING_TIMES
                    endingMark(4);
                    if (endingTimeCount < 180) { u16 *e = endingTimes[endingTimeCount++]; e[0] = f; e[1] = lines() - t0; e[2] = vblankCount; e[3] = painted; }
                    for (int i = 0; i < Scenes::Count; ++i) if (show->shot[i].state && !endingReady[i]) endingReady[i] = f + 1;
#endif
                    for (const Cue &c : cuesOf(kind, asMenu)) if (c.frame > heard && c.frame <= f) latch.cue(c.sound, c.frame);
                    latch.at(f);
                    if (heard < done && f >= done) beat(false, true);
                    heard = f; waited = 0; show->tidy(f);
                    over = true;
                    if (asMenu && f > int(S::Leave) && words) { if (filmed) gamePreviewFilmGoes(); words("Starting game"); words = nullptr; }   // it dives: no way back any more
                    if (circle && f > int(S::Leave)) { homeCircleReady(target.path); circle = false; }
                    homeCircleGo(f - S::Seated);
                    if (!show->back && f >= rings - FadeOut && homeAheadRings()) homeSoundFadeOut();   // the launch voice does not ring over the music
                    if (f >= end - FadeOut) homeSoundFadeOut();
                }
                tell();
                const bool busy = leaves && t < LaunchCardMotion::FlyFrom;   // the words' refresh and the tile's own
                if (leaves && !show->back && t >= LaunchCardMotion::FlyFrom - 1) leaves = !homeTileLeaves(show->art.dark, t);
                bgOperations(true);
                if (!painted && !asMenu && vblankCount - last < 2) bgOperations(true);      // an even pace, and time for the painter
                if (show->back) more = false;
                else if (label) {
                    if (!busy && labelOn(waited > 2 ? 13000 : 7000)) { stop(); step = 0; show->art.next = target.ready ? target.card.get() : nullptr; show->art.nextSticker = target.sticker; label = show->labelComes = false; painterStarts(paintPoses); }
                }
                else if (painted || show->limit() >= f + 12) {   // the next game's start is read once the painter is well ahead
                    if (!plans) more = homeAheadStep();
                    else if (t >= LaunchCardMotion::Arrived) {   // the cartridge stands
                        if (sounds) { homeSoundEndings(); sounds = false; }
                        else {                       // as many of its small pieces as a refresh holds: one each took 25 refreshes, and the start waited for them
                            const u32 from = ScreenClock::now(); while ((plans = homeStartPlanPiece(target.path)) && ScreenClock::us(from) < 12000) { }
                            if (!plans) { homeStartReadAhead(target.path); rings = std::max(f, ringsAt()); }
                        }
                    }
                }
                if (!show->back && f >= rings) homeAheadRing(end - f);   // the theme's launch voice comes with the new cartridge
                if (homeMenuLeaving()) { whole = false; break; }
                if (asMenu && words && !show->back && navCancelInputRequested()) { show->back = true; words("Going back"); f = std::min(f, int(Scenes::FilmFrom) + LaunchCardMotion::Arrived); }
                if (f >= end && !more) break;
                const u32 now = vblankCount; const int by = int(std::min<u32>(3, now - last)), most = show->limit(); const u32 before = last; last = now;   // a shut lid does not eat the scene
                if (most < 0 || ++waited > 300) break;                          // not enough memory to tell it: the sheet has said what happens
                if (show->back) { if (f == first) { calledBack = true; break; } f = std::max(first, f - 2 * by); }   // twice as fast, as in the menu
                else {
                    f = std::max(f, std::min({end, f + by, most}));
                    // What the reading held up while the card stands comes off its rest, once the gleam is over: nothing is seen to jump.
                    if (asMenu && f >= int(Scenes::FilmFrom) + LaunchCardMotion::Arrived) lost += int(std::min<u32>(now - before, 60)) - by;
                    if (asMenu && !plans && f >= int(Scenes::FilmFrom) + Scenes::Gleamed && f < int(S::Leave)) { const int skip = std::min(lost, int(S::Leave) - f); f += skip; lost -= skip; }
                }
                show->now = f;
                if (flown && show->back && f <= int(Scenes::FilmFrom) + LaunchCardMotion::FlyHigh && !comes) { homeTileComes(); comes = true; }
            }
        }
        giveStage(false);
    }
    asked = false; clipUp = nullptr;
    if (asMenu && words && !calledBack) { if (filmed) gamePreviewFilmGoes(); words("Starting game"); }   // no scene, or one that was cut short
    if (calledBack) {
        homeStartForget(); homeSoundFadeBack();
        if (filmed) { gamePreviewCancelLaunch(); while (!gamePreviewLaunchRestored()) { gamePreviewAdvanceLaunch(); bgOperations(true); } }
        for (int i = 0; flown && i < 20 && !homeTileLies(); ++i) bgOperations(true);
        homeTileOver(); runs = over = false; drop(); gameCasePausePaint(false);
        if (flown && !stands) { navObjectReset(); boxArtLoaded = false; }     // what was on its way there comes again, as at any rest
        return false;
    }
    if (label) { stop(); step = 0; }
    if (plans && whole) homeStartReadAhead(target.path);
    homeAheadRing(0);
    while (whole && homeAheadStep()) bgOperations(true);   // no scene, or one that was cut short
    return whole;
}
bool homeEndingPlay(void (*beat)(bool, bool), bool (*unseen)(), void (*words)(const char *)) {
    shutStands = false;
    if (!asked) return true;
    runs = true; beat(closing, false);
    return alone ? startPlay(beat, words) : closePlay(beat, unseen);
}
#pragma GCC pop_options
// What stays (ENDING_STAYS, above).
ENDING_STAYS const std::string &homeEndingHeldTitle() { return held.title; }
ENDING_STAYS const std::string &homeEndingTargetTitle() { return target.title; }
ENDING_STAYS bool homeEndingRuns() { return runs; }
ENDING_STAYS bool homeEndingOver() { return over; }
ENDING_STAYS bool homeEndingTurnsBack() { return live.back; }
ENDING_STAYS bool homeEndingMoves() { return live.moves() || (runs && !alone); }
ENDING_STAYS bool homeEndingCalledBack() { return calledBack; }
ENDING_STAYS void homeEndingKnow(const std::string &name) { knownName = name; }
#ifdef COLD_TILES
static bool late; static std::string lateTarget, lateName;
ENDING_STAYS bool homeEndingHolds() { return asked || runs || live.show || live.back || live.paints; }
ENDING_STAYS bool homeEndingLater(const std::string &path, const std::string &name, bool must) {
    const bool stayed = homeMenuStayed();
    if (!must && ((!stayed && knownName.empty()) || (!path.empty() && name.empty()))) return false;
    late = true; lateTarget = path; lateName = name;
    closing = path.empty(); alone = stayed; over = calledBack = false; held.title = knownName; target.title = name;
    return true;
}
ENDING_STAYS bool homeEndingLate(std::string *path, std::string *name) {
    const bool was = late;
    if (was && path) { *path = lateTarget; *name = lateName; late = false; }
    return was;
}
ENDING_STAYS bool homeEndingPlain(void (*beat)(bool, bool), bool (*unseen)(), void (*words)(const char *)) {
    if (late && alone && words) words("Starting game");          // a start after a Close: nothing else would say that the A was heard
    late = asked = shutStands = false;
    beat(closing, false);
    while (unseen && unseen()) bgOperations(true);
    beat(closing, true);
    return true;
}
ENDING_STAYS void homeEndingPlainAfter(bool refused) {
    if (refused) { homeSoundFadeBack(); homeTileOver(); } else { knownName.clear(); ahead = Ahead::No; }
    late = asked = runs = over = false;
    gameCasePausePaint(false); if (!refused || homeMenuStayed()) navHeldDrop();
    navObjectReset(); boxArtLoaded = false;
}
#endif
#endif
