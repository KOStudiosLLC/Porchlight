#!/usr/bin/env python3
"""The two scenes that end the game waiting behind Home (navEnding.h), every frame of both, with the parts a game
may lack (no picture, no box art, no booklet) and from both sides.

  poses     told with every pose painted, with only those the scene waits for, and with a pose now and then: the clock
            never stands for ever; with too little memory it says so and gives everything back
  sent      each frame is the picture it would be from nothing (no trail), and no changed dot lies outside what is sent
  picture   no part of the held picture is ever seen in the scene: it became the cartridge, or it is not there; nothing goes to pieces
  games     every game is its own colour: in a Switch the old one's cartridge is thrown out and is past the edge before the new one
            is in the middle, and only the new one goes into the slot; in a Close the new colour is never seen and
            the box is shut over the cartridge at the end; the cartridge in the player's hand never leaves the screen
  start     a Switch ends as every game starts from the hand: the new cartridge stands for half a second at the start's own size and place,
            to the dot as the start's card, and at the end only its edge looks out of the slot between the screens
  film      a start with a clip up: its first picture is the clip as large as it was, then the label is whole, the card stands as
            the start's; called back at any refresh before it dives it ends with that same first picture, and no gleam stays on it
  tile      a start without a clip: the stage is empty, or its box goes down from the first refresh on and is gone, shadow and all, before
            the card comes up turned away with its dark side showing, then as above; a label that comes late is waited for with
            nothing on the stage; called back at any refresh the stage is empty again, or the box is back in its place
  smooth    nothing jumps: between two frames no more dots change than a moving thing explains, except at the click
  whole     nothing stands cut by the screen's sides or the bar above (what comes and goes passes the sides); no drawing list overflows
  sounds    each cue lies inside its scene, in order
  close     the slot (navPull.h): a no puts back the picture as it was taken; the picture and the cartridge are never seen together; from the A until
            it lies in its case no refresh stands still; what the slot swallows is gone; without a cartridge to give, nothing comes out and the
            stage is left bare; no trail, nothing changes outside what is sent
  poof      kept for what is deleted (navPoof.h): many pieces, nothing left afterwards; no source of a Close or a Switch may name it
  sanitised address and undefined behaviour

Mutants that must fail: the two cartridges' labels swapped; what the last frame covered left standing, a thing or a
tile; the new cartridge there while the old one still is; the light gone on without its card written again; the gleam left on a card called back; the turning card without its side; the box gone at the press; a late label waited for with the box standing; the card's edge taken for its shadow; the shadow left where it lay.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"
PROGRAM = r"""
#define NAV_HELD_CARD 1
#define OBJECT_UNDER 1
#include "render_model.h"
#include "navEnding.h"
#include "pausedPrint.h"
#include "navPull.h"
#include "navPoof.h"
#include <cstdio>
#include <memory>
#include <vector>
#include <algorithm>
namespace NavEnding {
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++failures < 14) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); } } } while (0)
constexpr int Dots = 256 * 192; constexpr u16 Grey = 0x8000 | 27 | 27 << 5 | 27 << 10;   // light, as most themes: on a dark one a wrong shadow hides
static u16 clip[Dots], begun[Dots], photo[Dots], oldCard[FacePixels], newCard[FacePixels], sleeve[FacePixels * 2 + 16 * 128], booklet[FacePixels * 2], plastic[FacePixels];
static u16 arena[Pixels], cover[Pixels], back[Dots], screen[Dots], was[Dots], whole[Dots]; static u8 al[Pixels], coverAl[Pixels];
constexpr u16 Red = 0x8000 | 31, Blue = 0x8000 | 31 << 10, Green = 0x8000 | 31 << 5, Shade = 0x8000 | 21 | 21 << 5 | 21 << 10;
static size_t room, taken, most; static std::vector<std::pair<void *, size_t>> blocks;
static void *take(size_t n) { if (n > room) return nullptr; void *p = std::malloc(n); room -= n; taken += n; most = std::max(most, taken); blocks.push_back({p, n}); return p; }
static void give(void *p) { for (auto &b : blocks) if (b.first == p) { room += b.second; taken -= b.second; b = blocks.back(); blocks.pop_back(); std::free(p); return; } CHECK(false, "a block given back twice"); }
// Dots of a colour, however it is lit: one channel stands far over the other two.
static int dots(u16 of) {
    int n = 0;
    for (int i = 0; i < Dots; ++i) {
        const int r = screen[i] & 31, g = screen[i] >> 5 & 31, b = screen[i] >> 10 & 31;
        n += of == Red ? r > 9 && r > 3 * g && r > 3 * b : of == Blue ? b > 9 && b > 3 * g && b > 3 * r : g > 9 && g > 3 * r && g > 3 * b;
    }
    return n;
}
static int changed() {   // dots whose light moved by more than a quarter of the scale
    int n = 0;
    for (int i = 0; i < Dots; ++i) for (int k = 0; k < 15; k += 5) if (std::abs((screen[i] >> k & 31) - (was[i] >> k & 31)) > 8) { ++n; break; }
    return n;
}
static void picture(const char *to, int f) {
    char path[300]; std::snprintf(path, sizeof(path), "%s-%03d.ppm", to, f); FILE *o = std::fopen(path, "wb"); if (!o) return;
    std::fprintf(o, "P6 256 192 255\n"); for (int i = 0; i < Dots; ++i) for (int k = 0; k < 15; k += 5) std::fputc((screen[i] >> k & 31) * 255 / 31, o);
    std::fclose(o);
}
using Scene3 = Show<decltype(trig)>;
static void onScreen() { for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) if (const int a = al[y * Width + x]) screen[(y + 20) * 256 + x + 32] = StageCompose::over(arena[y * Width + x], a, Grey); }
// The paused game's framed picture on the screen as navPrintRow.h lays it on the stage: the photo's every second dot in its white, with a soft shadow.
static void heldCard() {
    constexpr int X = PausedPrint::X - 32, Y = PausedPrint::Y - 20, L = X - PausedPrint::Rim, T = Y - PausedPrint::Rim, R = X + PausedPrint::Width + PausedPrint::Rim, B = Y + PausedPrint::Height + PausedPrint::Foot + PausedPrint::Rim;
    std::fill(arena, arena + Pixels, 0); std::fill(al, al + Pixels, 0);
    for (int y = T; y < std::min(int(Height), B + 8); ++y) for (int x = L - 7; x < R + 2; ++x) { arena[y * Width + x] = 0x8000; al[y * Width + x] = u8(std::min({7, x - L + 7, R + 1 - x, y - T, B + 7 - y})); }
    for (int y = T; y < B; ++y) for (int x = L; x < R; ++x) { const bool in = x >= X && x < X + PausedPrint::Width && y >= Y && y < Y + PausedPrint::Height; arena[y * Width + x] = in ? photo[(y - Y) * 512 + (x - X) * 2] : 0xFFFF; al[y * Width + x] = 31; }
    onScreen();
}
int run(const char *films) {
    makeArt();
    for (int i = 0; i < Dots; ++i) photo[i] = u16(0x8000 | (i % 256 / 8 & 31) << 5 | 9 | 9 << 10), back[i] = Grey, clip[i] = u16(0x8000 | 20 | (i % 256 / 16 + 8) << 5 | (i / 256 / 12) << 10);
    std::fill(oldCard, oldCard + FacePixels, Red); std::fill(newCard, newCard + FacePixels, Blue); std::fill(sleeve, sleeve + FacePixels * 2 + 16 * 128, Green);
    std::fill(booklet, booklet + FacePixels * 2, u16(0xFFFF)); GameCaseInteriorRaster::casePlastic(plastic);
    auto scene = std::make_unique<Scene>();
    // `poor`: 0 every pose is there from the start, 1 only what the scene waits for, 2 a pose every third frame
    for (int poor = 0; poor < 3; ++poor) for (int has = 0; has < 8; ++has) for (int side = -1; side <= 1; side += 2) for (int play = 3; play < 7; ++play) {
        const Kind kind = Kind::Switch; const bool alone = true, hand = play == 4; if ((poor && has % 3) || ((hand || alone) && !(has & 1))) continue;
        const bool film = play == 5, tile = play == 6, asMenu = film || tile; Art art; art.tile = tile; art.card = oldCard; art.next = newCard; art.plastic = plastic; if (film) art.clip = clip;
        if (!(has & 1)) art.photo = photo; if (!(has & 2)) art.sleeve = sleeve; if (!(has & 4)) art.booklet = booklet;
        const char *name = film ? "Start with a clip" : tile ? "Start of a tile" : hand ? "Start from the hand" : "Start"; const int end = S::End; int worst = 0, at = 0;
        room = 4 << 20; taken = most = 0;
        std::fill(arena, arena + Pixels, 0); std::fill(al, al + Pixels, 0); std::copy(back, back + Dots, screen);
        auto show = std::make_unique<Scene3>(Scene3{trig, *scene, arena, al, take, give, kind, art, side, hand}); Scene3 &p = *show; p.alone = alone;
        if (art.photo) {
            heldCard(); Pose held = p.turned(0, 0, One, NavObject::HeldLift, StageCamera::Kind::Card); held.camera = NavObject::cameraFor(NavObject::Kind::Held);
            p.takePhoto(One, Scene3::seen(held));
            int left = 0; for (int i = 0; i < Pixels; ++i) left += al[i] != 0; CHECK(p.shot[Scene3::Photo].state == 1, "the held card is not taken"); std::fill(al, al + Pixels, 0); (void)left;
        }
        const bool boxed = tile && side > 0; int16_t boxL[Height], boxR[Height];
        if (boxed) {   // a box that leans, with its shadow; `begun`: without it
            for (int y = 0; y < Height; ++y) { const bool in = y >= 22 && y < 132; boxL[y] = in ? 44 + (y - 22) / 12 : 0; boxR[y] = in ? 146 + (y - 22) / 40 : 0;
                for (int x = boxL[y]; x < boxR[y]; ++x) screen[(y + Stage::Top) * 256 + Stage::Left + x] = Green; }
            std::copy(screen, screen + Dots, begun);
            for (int y = 30; y < 140; ++y) for (int x = 40; x < 156; ++x) if (u16 &c = screen[(y + Stage::Top) * 256 + Stage::Left + x]; c == Grey) c = Shade;
        }
        std::copy(screen, screen + Dots, was); Stage st; st.screen = screen; st.back = st.rest = back; st.begin();
        if (boxed) { p.takeBox(screen, boxL, boxR); CHECK(p.shot[Scene3::Box].state == 1, "%s: its box is not taken", name); }
        if (tile && poor == 1) p.labelComes = true;
        if (!poor) p.work();
        std::vector<int> old(end + 1), fresh(end + 1), moved(end + 1), busy(end + 1), still(end + 1); int held = 0, other = 0, boxTop = 0; if (hand) p.one(); const int from = p.first();
        for (int f = from; f <= end;) {
            p.now = f; if (poor == 2 && f % 3 == 0) p.one();
            while (p.limit() < f && p.limit() >= 0) { ++held; if (p.one()) continue; if (!p.labelComes) break;
                int seen = 0; for (int i = 0; i < Dots; ++i) seen += screen[i] != Grey; CHECK(!seen && f == Scene3::FilmFrom + LaunchCardMotion::FlyLow, "%s frame %d: it waits for its label with %d dots on the stage", name, f, seen); p.labelComes = false; }
            CHECK(p.limit() >= f, "%s frame %d: the clock stands for ever", name, f); if (p.limit() < f) break;
            std::copy(screen, screen + Dots, was);
            const Sent sent = p.play(st, f);
            CHECK(!p.scene.overflowed, "%s frame %d: a drawing list overflows", name, f);
            // The same picture from nothing: what the last frame left must not show, and nothing outside what is sent may differ.
            { Stage full = st; full.screen = whole; std::copy(back, back + Dots, whole); full.begin(); p.play(full, f);
              int bad = 0, unsent = 0; for (int i = 0; i < Dots; ++i) { bad += whole[i] != screen[i]; const int x = i & 255, y = i >> 8; if (screen[i] != was[i]) unsent += x < sent.x0 || x >= sent.x1 || y < sent.y0 || y >= sent.y1; }
              CHECK(!bad && !unsent, "%s frame %d: %d dots are left over from the frame before, %d changed and not sent", name, f, bad, unsent); }
            { int left = 0; for (int i = 0; i < Dots; ++i) left += (screen[i] & 0x7C1F) == (9 | 9 << 10); CHECK(left < 60, "%s frame %d: %d dots of the held picture are in the scene", name, f, left); }
            if (films && !poor && has == (alone ? 1 : 0) && side > 0) picture((std::string(films) + "/" + name).c_str(), f);
            { int n = 0; for (int i = 0; i < Dots; ++i) n += screen[i] != was[i]; still[f] = n || f == from ? 0 : still[f - 1] + 1; }
            if (f == S::Leave && kind == Kind::Switch) for (int y = 0; y < 128; ++y) { u16 line[128]; LaunchCardFace::row(newCard, line, y, false); for (int x = 0; x < 128; ++x) if (line[x]) other += line[x] != screen[(y + 1408 / 16 - 64) * 256 + x + 64]; }
            if (f == from && film) { int far = 0; for (int i = 0; i < Dots; ++i) { for (int k = 0; k < 15 && (i & 255) >= 16 && (i & 255) < 240; k += 5) far = std::max(far, std::abs((screen[i] >> k & 31) - (clip[i] >> k & 31))); }   // the card's own edge comes in at the sides
              CHECK(!far, "%s: its first picture is not the clip as large as it was (%d)", name, far); std::copy(screen, screen + Dots, begun); }
            if (tile && f < Scene3::FilmFrom + LaunchCardMotion::FlyHigh) { int box = 0, top = 192, shade = 0; for (int i = 0; i < Dots; ++i) if (box += screen[i] == Green, shade += screen[i] == Shade; screen[i] == Green && top == 192) top = i >> 8;
                const int t = f - Scene3::FilmFrom; CHECK(!shade && (boxed && t < 6 ? box > 1000 && top > boxTop : t < 8 || !box), "%s frame %d: %d dots of its box from row %d on, %d of its shadow", name, f, box, top, shade); boxTop = top; }
            if (f == from && tile && !boxed) { int seen = 0; for (int i = 0; i < Dots; ++i) seen += screen[i] != Grey; CHECK(!seen, "%s: %d dots stand on the empty stage as it begins", name, seen); std::copy(screen, screen + Dots, begun); }
            if (tile && f >= Scene3::FilmFrom + LaunchCardMotion::FlyHigh && f < Scene3::FilmFrom + LaunchCardMotion::FlyHigh + 3 && p.shot[Scene3::SideLit].state == 1) {
                int dark = 0; for (int i = 0; i < Dots; ++i) dark += (screen[i] & 31) < 15 && (screen[i] >> 5 & 31) < 15 && (screen[i] >> 10 & 31) < 15; CHECK(dark > 300, "%s frame %d: its side is not seen (%d)", name, f, dark); }
            old[f] = dots(Red); fresh[f] = dots(Blue); moved[f] = changed(); for (int i = 0; i < Dots; ++i) busy[f] += screen[i] != Grey; if (moved[f] > worst) worst = moved[f], at = f;
            int cut = 0; for (int y = 20; y < 188; ++y) cut += (screen[y * 256 + 2] != Grey) + (screen[y * 256 + 253] != Grey); for (int x = 0; x < 256; ++x) cut += screen[x] != Grey;
            const bool passes = (film && f < Scene3::FilmFrom + LaunchCardMotion::StageIn) || (f >= S::Come && f < S::Beside) || (f > S::Go && f < S::Alone);
            CHECK(passes || !cut, "%s frame %d (parts %d, side %d): %d dots at the edge", name, f, has, side, cut);
            ++f;
        }
        if (failures) { p.dropAll(); continue; }
        if (poor == 0) std::printf("%s parts %d side %d: %zu bytes of poses, most change %d dots at %d\n", name, has, side, most, worst, at);
        const int up = asMenu ? Scene3::FilmFrom + LaunchCardMotion::Whole : int(S::Go); CHECK(*std::max_element(old.begin(), old.end()) == 0, "%s shows an old cartridge", name); CHECK(fresh[up] > 2000, "%s: the cartridge does not stand in the middle (%d)", name, fresh[up]);
        if (hand) for (int f = from; f < S::Seated - 8; ++f) CHECK(fresh[f] > 700, "Hand frame %d: the cartridge in the hand is gone (%d)", f, fresh[f]);
        if (kind == Kind::Switch) {
            CHECK(old[S::Alone + 2] == 0 && fresh[S::Alone + 2] > 2000, "Switch: the new one is not alone (%d, %d)", old[S::Alone + 2], fresh[S::Alone + 2]);
            CHECK(!fresh[S::Seated] && fresh[end] > 300 && fresh[end] < 900, "Switch: it is not in the slot, or its edge is not seen (%d, %d)", fresh[S::Seated], fresh[end]);
            CHECK(old[end] == 0, "Switch: the old one is still seen at the end");
            constexpr int Gleams = 6 + sizeof(LaunchCardMotion::GleamAt) / sizeof(LaunchCardMotion::GleamAt[0]);
            CHECK(still[S::Leave] == (asMenu ? LaunchCardMotion::Rest - Gleams : LaunchCardMotion::Go - LaunchCardMotion::Arrived + 1), "Switch: it stands for %d refreshes", still[S::Leave]);
            CHECK(!other, "Switch: %d dots of the standing card are not the start's", other);
        }
        // A jump: a frame that changes far more than both its neighbours do.
        if (!poor) for (int f = from + (film ? int(LaunchCardMotion::StageIn) : 2); f < end; ++f)
            CHECK(moved[f] < 1500 + 5 * std::max({moved[f - 1], moved[f + 1], moved[f - 2], f + 2 <= end ? moved[f + 2] : 0}) / 2, "%s frame %d (parts %d): jumps (%d, %d, %d)", name, f, has, moved[f - 1], moved[f], moved[f + 1]);
        // Called back at every refresh before it dives: two refreshes a step from where it is, and it ends as it began.
        if (asMenu) for (int from2 = from + 1; from2 <= S::Leave; ++from2) {
            Stage again; again.screen = screen; again.back = again.rest = back; std::copy(back, back + Dots, screen); again.begin(); p.back = false;
            for (int f = from; f <= from2; ++f) p.play(again, f);
            const int home = from - boxed; int lit = 0; p.back = true; for (int f = std::min(from2, Scene3::FilmFrom + LaunchCardMotion::Arrived); f > home; f = std::max(home, f - 2)) { p.play(again, f); lit += p.printed.gleam >= 0; }
            p.play(again, home); int bad = 0; for (int i = 0; i < Dots; ++i) bad += screen[i] != begun[i];
            CHECK(!bad, "%s called back at %d: %d dots are not as it began", name, from2, bad); CHECK(!lit, "%s called back at %d: the gleam is on it", name, from2); p.back = false;
        }
        p.dropAll(); CHECK(blocks.empty() && !taken, "%s: %zu blocks are not given back", name, blocks.size());
    }
    // The Close: the slot comes up under what stands, takes it, and gives the cartridge.
    for (int poor = 0; poor < 3; ++poor) for (int what = 0; what < 3; ++what) for (int has = 0; has < 4; ++has) for (int gives = 1; gives >= 0; --gives) for (int chain = -1; chain <= 2; ++chain) {   // chain: a Switch, from this side; 2: the short form, nothing comes
        if ((poor && (has || what != 1)) || ((!gives || chain) && has)) continue; const bool pic = what == 1, box = what == 2;       // on the stage: nothing, the held picture, a box
        Art art; art.card = oldCard; art.next = newCard; art.plastic = plastic; art.photo = photo; if (!(has & 1)) art.sleeve = sleeve; if (!(has & 2)) art.booklet = booklet; room = 4 << 20; taken = most = 0;
        std::fill(arena, arena + Pixels, 0); std::fill(al, al + Pixels, 0); std::copy(back, back + Dots, screen);
        auto show = std::make_unique<Scene3>(Scene3{trig, *scene, arena, al, take, give, chain ? Kind::Switch : Kind::Close, art, chain < 0 ? -1 : 1, false}); Scene3 &p = *show; p.gives = gives; p.brief = chain == 2; auto net = std::make_unique<NavPull::Net>(); NavPull::Slot slot;
        if (pic) { heldCard(); Pose held = p.turned(0, 0, One, NavObject::HeldLift, StageCamera::Kind::Card); held.camera = NavObject::cameraFor(NavObject::Kind::Held); p.takePhoto(One, Scene3::seen(held)); std::fill(al, al + Pixels, 0); CHECK(p.shot[Scene3::Photo].state == 1, "close: the held card is not taken"); net->take(p.shot[Scene3::Photo]); }
        if (box) { for (int y = 30; y < 160; ++y) for (int x = 70; x < 200; ++x) { const bool in = x >= 80 && x < 190 && y < 145; if (in || (x < 185 && y > 40)) screen[y * 256 + x] = in ? u16(0x8000 | 12 | 20 << 5 | 3 << 10) : u16(0x8000 | 20 | 20 << 5 | 20 << 10); }
            for (int y = 30; y < 145; ++y) std::fill(al + (y - 20) * Width + 48, al + (y - 20) * Width + 158, 31);
            NavPull::shadeOf(arena, al, screen, back); NavPull::takeStood(p); std::fill(al, al + Pixels, 0); const Shot &b = p.shot[Scene3::Stood]; CHECK(b.state == 1 && b.w == 110 && b.h == 115, "close: the box is not taken"); std::copy(back, back + Dots, screen); }
        Stage st; st.screen = screen; st.back = st.rest = back; st.begin(); static u16 zero[Dots]; const char *name = pic ? "picture" : box ? "box" : "nothing";
        auto tell = [&](int f, int of8) { const int up = of8 * NavPull::High / NavPull::Up;
            std::copy(screen, screen + Dots, was); const Sent sent = NavPull::close(p, st, pic ? net.get() : nullptr, slot, trig, f, up, gives);
            Stage full; full.screen = whole; full.back = full.rest = back; std::copy(back, back + Dots, whole); full.begin(); NavPull::close(p, full, pic ? net.get() : nullptr, slot, trig, f, up, gives);
            int bad = 0, unsent = 0; for (int k = 0; k < Dots; ++k) { bad += whole[k] != screen[k]; const int x = k & 255, y = k >> 8; if (screen[k] != was[k]) unsent += x < sent.x0 || x >= sent.x1 || y < sent.y0 || y >= sent.y1; }
            CHECK(!bad && !unsent, "close, %s, refresh %d, slot %d: %d dots are left over from the picture before, %d changed and not sent", name, f, of8, bad, unsent);
            CHECK(!p.scene.overflowed, "close %d: a drawing list overflows", f); int n = 0; for (int k = 0; k < Dots; ++k) n += screen[k] != was[k]; return n; };
        // As Home does it: painted ahead into the ring, the rows laid from there. `by`: the screen that gets only those.
        std::vector<uint32_t> ring(1 << 20); auto ahead = std::make_unique<NavPull::Ahead>(); std::vector<u16> by;
        if (pic) CHECK(!ahead->begin(ring.data(), u32(ring.size() * 4), *net, st), "close: the painter begins before the stage knows what stands on it");
        tell(0, 0); std::copy(screen, screen + Dots, zero);
            if (pic) { int dark = 0, bare = 0, soft = 0;
              for (int y = 21; y < 171; ++y) for (int x = 33; x < 223; ++x) { int least = 31; for (int v = y - 1; v <= y + 1; ++v) for (int q = x - 1; q <= x + 1; ++q) least = std::min(least, was[v * 256 + q] >> 5 & 31); dark += least - (screen[y * 256 + x] >> 5 & 31) > 3; }
              for (int x = 80; x < 176; ++x) for (int y = 171, under = Grey; y > 60; --y) { const int q = screen[y * 256 + x], g = q >> 5 & 31; if (q != Grey && (g > 26 || (q & 31) != g || (q >> 10 & 31) != g)) { bare += under == Grey; break; } soft += q != Grey; under = q; }
              CHECK(!dark, "close: %d dots of a black line round the card as it begins", dark); CHECK(!bare && soft > 96, "close: under %d columns of the card the stage is bare (%d dots of shadow)", bare, soft); }
        CHECK(box == (screen[100 * 256 + 130] == u16(0x8000 | 12 | 20 << 5 | 3 << 10)), "close: what stands there is not the box");
        for (int turn = 1; turn <= NavPull::Up; ++turn) { for (int u = 1; u <= turn; ++u) CHECK(tell(0, u) > 0, "question: the slot stands at %d", u); for (int u = turn - 1; u >= 0; --u) tell(0, u); CHECK(std::equal(zero, zero + Dots, screen), "a no at %d: the picture is not as it was", turn); }
        if (pic) CHECK(ahead->begin(ring.data(), u32(ring.size() * 4), *net, st), "close: the painter does not begin");
        for (int u = 1; u <= NavPull::Up; ++u) tell(0, u);
        if (pic) { by.assign(screen, screen + Dots); ahead->paint(st, trig, [] {}); CHECK(ahead->idle && ahead->drawn == P::Shuts - 1, "close: the painter ends at %d", int(ahead->drawn)); }
        if (!poor) p.work();
        const int end = chain ? p.ends() : gives ? int(P::End) : int(NavPull::NothingEnds); std::vector<int> moved(end + 1), body(end + 1), fresh(end + 1); int stood = 0, other = 0; const int lands = p.brief ? end : chain ? p.goes() - 1 : gives ? int(P::Lands) : end;
        for (int f = 1; f <= end; ++f) {
            p.now = f; if (poor == 2 && f % 3 == 0) p.one();
            if (gives || chain) { int waits = 0; while (p.limit() < f && p.limit() >= 0 && waits < 100) { ++waits; if (!p.one()) break; } CHECK(p.limit() >= f, "close %d: the clock stands for ever", f); CHECK(!waits || f == P::Spits || f == P::Shut || f == P::Still || (chain && (f == p.comes() || f == p.goes())), "close: it waits at %d", f); if (p.limit() < f) break; }
            const int n = tell(f, NavPull::Up); moved[f] = changed();
            if (pic && f < P::Shuts) { ahead->show(f, [&](const u16 *line, int y, int lo, int hi) { std::copy(line, line + hi - lo, by.begin() + y * 256 + lo); }); int bad = 0; for (int k = 0; k < Dots; ++k) bad += by[k] != screen[k]; CHECK(!bad, "close, refresh %d: %d dots from the ring are not the picture", f, bad); }
            body[f] = dots(Red); if (f < lands) CHECK(n > 0 || (f < P::Shuts && !pic && !box), "close, %s: refresh %d stands still", name, f); else if (!n) ++stood;
            int left = 0; for (int k = 0; k < Dots; ++k) left += (screen[k] & 0x7C1F) == (9 | 9 << 10); if (f >= P::Shuts || !pic) CHECK(left < 60, "close %d: %d dots of the held picture", f, left);
            CHECK(f >= P::Spits || !body[f], "close %d: %d dots of the cartridge before it is thrown", f, body[f]); fresh[f] = dots(Blue); CHECK((chain && !p.brief && f >= p.comes()) || !fresh[f], "close shows another game's cartridge at %d", f); CHECK(fresh[f] < 1500 || body[f] < 100, "switch %d: both cartridges (%d, %d)", f, body[f], fresh[f]);
            if (gives && f >= P::Spits + 3 && f < (chain ? P::Top + 10 : P::Lands)) CHECK(body[f] > 200, "close %d: where is the cartridge (%d)", f, body[f]);
            if (chain && f == p.goes() + S::Leave - S::Go - p.sooner()) for (int y = 0; y < 128; ++y) { u16 line[128]; LaunchCardFace::row(newCard, line, y, false); for (int x = 0; x < 128; ++x) if (line[x]) other += line[x] != screen[(y + 1408 / 16 - 64) * 256 + x + 64]; }
            if (films && !poor && !has) picture((std::string(films) + (chain ? chain == 2 ? "/Short-" : chain > 0 ? "/Switch-" : "/Switch-left-" : "/Close-") + name + (gives ? "" : "-none")).c_str(), f); p.tidy(f);
        }
        if (failures) { p.dropAll(); continue; }
        if (chain) {
            CHECK(!gives || body[P::Top] > 2000, "switch: %d dots of the old cartridge at the top", body[P::Top]); CHECK(gives || *std::max_element(body.begin(), body.end()) == 0, "switch: a cartridge that is not there comes out");
            if (p.brief) { int left = 0; for (int k = 0; k < Dots; ++k) left += screen[k] != Grey; CHECK(!left, "short: %d dots are left on the stage", left); }
            else CHECK(fresh[p.goes()] > 2000 && !fresh[end - 8] && fresh[end] > 300 && fresh[end] < 900 && !body[end], "switch: %d dots of the new one in the middle, %d in the slot, its edge %d", fresh[p.goes()], fresh[end - 8], fresh[end]);
            CHECK(!other, "switch: %d dots of the standing card are not the start's", other);
        } else if (gives) { CHECK(body[P::Top] > 2000 && body[P::Lands] > 200 && !body[end], "close: %d dots at the top, %d in its seat, %d at the end", body[P::Top], body[P::Lands], body[end]); if (art.sleeve) CHECK(dots(Green) > 4000, "close: the shut box shows %d dots of its cover", dots(Green)); }
        else { CHECK(*std::max_element(body.begin(), body.end()) == 0, "close: a cartridge that is not there comes out"); int left = 0; for (int k = 0; k < Dots; ++k) left += screen[k] != Grey; CHECK(!left, "close: %d dots are left on the stage", left); }
        if (!poor && gives) for (int f = 3; f < end; ++f) if (f < P::Shuts - 3 || f > P::Spits + 1) CHECK(moved[f] < 1500 + 5 * std::max({moved[f - 1], moved[f + 1], moved[f - 2], f + 2 <= end ? moved[f + 2] : 0}) / 2, "close, %s, refresh %d: jumps (%d, %d, %d)", name, f, moved[f - 1], moved[f], moved[f + 1]);
        if (!poor) std::printf("%s, %s, parts %d%s: %zu bytes of poses, %d refreshes stand after it lies\n", chain ? "Switch" : "Close", name, has, gives ? "" : ", nothing to give", most, stood); p.dropAll(); CHECK(blocks.empty() && !taken, "close: %zu blocks are not given back", blocks.size());
    }
    // The poof (navPoof.h), kept for what is deleted: many pieces in the air, over the bar too, and nothing of them left afterwards.
    { std::copy(back, back + Dots, screen); std::vector<u16> dot(116 * 90, u16(0x8000 | 9 | 9 << 10)); std::vector<Shot::Row> row(90, {0, 116, 0, 0}); Shot s; s.dots = dot.data(); s.row = row.data(); s.w = 116; s.h = 90; s.x0 = (Width - 116) / 2; s.y0 = (Height - 90) / 2; s.cx = Width * 128; s.cy = Height * 128; s.size = One;
      Stage st; st.screen = screen; st.back = st.rest = back; st.begin(); int over = 0;
      for (int f = 0; f <= BurstLife; ++f) { Sent sent = compose(st, nullptr, 0); if (f < BurstLife) burst(st, sent, trig, s, f, Swell); int busy = 0; for (int i = 0; i < Dots; ++i) busy += screen[i] != Grey, over += i < 20 * 256 && screen[i] != Grey;
        CHECK(f < 3 || f > 13 || busy > 5000, "poof %d: %d dots in the air", f, busy); CHECK(f < BurstLife || !busy, "poof: %d dots are left", busy); }
      CHECK(over > 200, "poof: it stays under the bar (%d)", over); CHECK(swell(0) == One && swell(Pop) == Swell, "poof: it does not swell"); }
    // No memory: the scene says so and gives everything back, wherever it runs out.
    for (Kind kind : {Kind::Close, Kind::Switch}) for (size_t least = 0; least < 500000; least += 23000) {
        Art art; art.card = oldCard; art.next = newCard; art.plastic = plastic; art.sleeve = sleeve; art.booklet = booklet; room = least; taken = 0;
        std::fill(al, al + Pixels, 0); auto p = std::make_unique<Scene3>(Scene3{trig, *scene, arena, al, take, give, kind, art, 1, false}); p->work();
        const int l = p->limit(); CHECK(l == -1 || l == p->ends(), "%zu bytes: the clock would stand at %d", least, l);
        Stage st; st.screen = screen; st.back = st.rest = back; st.begin(); if (l > 0) for (int f = 0; f <= l; f += 2) p->play(st, f);
        p->dropAll(); CHECK(blocks.empty(), "%zu bytes: blocks are not given back", least);
    }
    { int last = 0; for (const Cue &c : cuesOf(Kind::Close)) { CHECK(c.frame >= last && c.frame < P::End, "a sound lies outside the Close (%d)", c.frame); last = c.frame; }
      for (int how = 0; how < 3; ++how) { auto p = std::make_unique<Scene3>(Scene3{trig, *scene, arena, al, take, give, Kind::Switch, Art{}, 1, false}); p->alone = !how; p->gives = how == 1; int at = p->comes();
          for (const Cue &c : cuesOf(Kind::Switch)) { CHECK(p->cueAt(c) >= at && p->cueAt(c) < p->ends(), "a sound lies outside the Switch (%d)", p->cueAt(c)); at = p->cueAt(c); } } }
    std::printf(failures ? "%d failures\n" : "ok\n", failures);
    return failures != 0;
}
}
int main(int argc, char **argv) { return NavEnding::run(argc > 1 ? argv[1] : nullptr); }
"""
def build(d, name, header=None):
    at = pathlib.Path(d) / name; at.mkdir(); (at / "t.cpp").write_text(PROGRAM)
    if header:   # (each header finds its neighbours beside itself first: the two that know each other stand together)
        for h in ("navEnding.h", "navPull.h", "navPoof.h"): (at / h).write_text((ARM9 / "source" / h).read_text())
        (at / header[0]).write_text(header[1])
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-w", "-I", str(at),
                    "-I", str(HERE), "-I", str(HERE / "shim"), "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"), str(at / "t.cpp"), "-o", str(at / "t")], check=True)
    return subprocess.run([str(at / "t")] + (sys.argv[1:2] if name == "real" else []), capture_output=True, text=True)
def mutant(old, new, file="navEnding.h"):
    whole = (ARM9 / "source" / file).read_text()
    if whole.count(old) != 1: sys.exit("nav_ending_test: FAIL: the source has moved: " + old)
    return file, whole.replace(old, new)
MUTANTS = {"swapped": mutant("card(l, n, true, placed(0, p.y, p.zoom), p.lift);", "card(l, n, false, placed(0, p.y, p.zoom), p.lift);"),
           "trail": mutant("if (!stands) gone[left++]", "if (!stands && k) gone[left++]"),
           "early": mutant("Comes = P::Top + 15", "Comes = P::Top + 3"),
           "smear": mutant("int lo = st.bits[y].from, hi = st.bits[y].to; const bool slots", "int lo = 256, hi = 0; const bool slots", "navPull.h"),
           "both": mutant("if (f >= P::Shuts && f < (gives || show.kind == NavEnding::Kind::Close ? int(P::Spits) : std::min(int(P::Spits), show.comes()))) return swallow(st, slot);", "if (f >= P::Shuts && f < P::Spits) { Layer l[Stage::Most]; const int n = show.layers(P::Spits, l); return NavEnding::compose(st, l, n); }", "navPull.h"),
           "ahead": mutant("std::memcpy(bits, st.bits, sizeof bits); standing(st, bits); return true;", "std::memcpy(bits, st.bits, sizeof bits); return true;", "navPull.h"),
           "stands": mutant("SlotAt at = Slot::at(gives ? f : std::min(f, Nothing));", "SlotAt at = Slot::at(gives ? f == 40 ? 39 : f : std::min(f, Nothing));", "navPull.h"),
           "lingers": mutant("const int left = std::max(0, NothingEnds - f);", "const int left = std::max(1, NothingEnds - f);", "navPull.h"),
           "light": mutant("printed = now; ++prints;", "printed = now;"),
           "gleam": mutant("!back && g >= 0", "g >= 0"), "side": mutant("x + (w.wall > 0 ? edge : -edge) * 256, y,", "x, y,"),
           "box": mutant("if (t < TopBoxMotion::Steps && shot[Box]", "if (t < 1 && shot[Box]"), "face": mutant("film() ? 1 : FilmFrom + LaunchCardMotion::FlyLow;", "1;"),
           "tiles": mutant("int lo = st.bits[Y].from, hi = st.bits[Y].to;", "int lo = 256, hi = 0;")}
# The scene's sounds: the loader takes a bank only with the number of sounds it is told.
import re, struct
bank = struct.unpack("<I", (ARM9.parent / "nitrofiles/sound/endings.bin").read_bytes()[:4])[0]; told = re.search(r'/endings\.bin",14,(\d+),(\d+)\)', (ARM9 / "source/homeGuest/menuHome.cpp").read_text())
if not told or {int(told[1]), int(told[2])} != {bank}: sys.exit("nav_ending_test: FAIL: endings.bin has %d sounds, Home asks for %s: all of them stay silent" % (bank, told and told.groups()))
for f in ("navEnding.h", "navPull.h", "homeEnding.cpp"):   # a Close or a Switch never goes to pieces
    if "navPoof" in (ARM9 / "source" / f).read_text() or "burst(" in (ARM9 / "source" / f).read_text(): sys.exit("nav_ending_test: FAIL: " + f + " has the poof again")
for f in ("homeEnding.cpp", "menuPrintClose.twl.cpp"):     # both that play a Close bring all the case is painted from: without the tray one sees through it (1 Jan 2027, on a DSi)
    lacks = [p for p in ("card", "sleeve", "booklet", "plastic") if not re.search(r"\bart\.%s = " % p, (ARM9 / "source" / f).read_text())]
    if lacks: sys.exit("nav_ending_test: FAIL: %s closes a case without its %s" % (f, ", ".join(lacks)))
with tempfile.TemporaryDirectory() as d, ThreadPoolExecutor(3) as pool:
    real = pool.submit(build, d, "real"); bad = {n: pool.submit(build, d, n, h) for n, h in MUTANTS.items()}
    r = real.result(); print(r.stdout + r.stderr[-2000:], end="")
    if r.returncode: sys.exit("nav_ending_test: FAIL")
    passed = [n for n, b in bad.items() if b.result().returncode == 0]
    if passed: sys.exit("nav_ending_test: FAIL: mutants pass: " + ", ".join(passed))
print("nav_ending_test: PASS")
