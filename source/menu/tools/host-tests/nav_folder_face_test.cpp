// The 3D folder's face follows its bottom tile - see nav_folder_face_test.py,
// which extracts the product code this file runs (face_extract.inc) and builds
// it under ASan/UBSan. Everything that decides a pixel or a binding here is the
// product's: the banner sequencer (ndsheaderbanner.cpp), the sidecar decision
// (iconTitle.cpp getGameInfo), the page reset (fileBrowse.cpp), the scene's
// sampling (navObjectScene.cpp faceFrame), NavFolderFace and NavObject. What
// the test writes itself is the art, the tile's drawing rule as an oracle
// (iconUpdate/drawIcon), an independent texel converter, and the two scene
// calls the product makes (checked against navObjectScene.cpp by the runner).
#include <nds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <tuple>
#include <vector>
#include "ndsheaderbanner.h"
#include "bannerAnimationPolicy.h"
#include "navFolderFace.h"
using namespace NavObject;
enum { GL_FLIP_NONE = 1 << 0, GL_FLIP_V = 1 << 1, GL_FLIP_H = 1 << 2 };   // gl2d.h's values

// ---- the banner slot tables, defined where ndsheaderbanner.cpp defines them
sNDSBannerSlot bnriconTile[41];
static sNDSBannerExt bannerRead;   // the file's whole record, before keepBanner() (iconTitle.cpp)
static u16 bnriconframeseq[41][64];
int bnriconPalLoaded[41], bnriconPalLine[41], bnriconPalLinePrev[41], bnriconframenumY[41], bnriconframenumYPrev[41];
int bannerFlip[41], bannerFlipPrev[41];
bool bnriconisDSi[41];
static u16 bannerDelayNum[41];
int currentbnriconframeseq[41];
u32 bannerSlotEpoch[41];
bool isDirectory[41], homePageStill = false;
void navGameForget() {}
// iconTitle.cpp: a program without a picture, and the "?" its tile wears then
static bool pictureless[41]; static u8 askTiles[512]; static u16 askPalette[16];
bool iconMissing(int slot) { return pictureless[slot]; }
bool unknownIcon(u16 *palette, u8 *tiles) { for (int i = 0; i < 512; ++i) askTiles[i] = u8(i * 37 | 1); for (int i = 0; i < 16; ++i) askPalette[i] = u16(i * 2047 & 0x7fff); memcpy(tiles, askTiles, 512); memcpy(palette, askPalette, 32); return true; }
// ---- what the extracted product code calls
struct Settings { bool animateDsiIcons = true; } settings;
Settings &ms() { return settings; }
static int masked = 0, maskedSamples = 0;
int enterCriticalSection() { return masked++; }
void leaveCriticalSection(int) { --masked; }
// The DS BIOS CRC16 (poly 0xA001, nibble table), as ds/tools/build_catalogue.py has it.
u16 swiCRC16(u16 crc, const void *data, u32 size) {
    static const u16 tab[16] = {0x0000, 0xCC01, 0xD801, 0x1400, 0xF001, 0x3C00, 0x2800, 0xE401,
                                0xA001, 0x6C00, 0x7800, 0xB401, 0x5000, 0x9C01, 0x8801, 0x4400};
    const u8 *p = (const u8 *)data;
    for (u32 i = 0; i < size; ++i) {
        crc = u16((crc >> 4) ^ tab[crc & 15] ^ tab[p[i] & 15]);
        crc = u16((crc >> 4) ^ tab[crc & 15] ^ tab[p[i] >> 4]);
    }
    return crc;
}
bool navSlotReady[40], navTwoPhaseActive;
u32 navPageGeneration, navSlotsStreamed, navSlotsOnDemand, navSlotsCancelled, navSlotsDeferred;
int navTwoPhaseEntries, navTwoPhaseWindow;
void navTwoPhaseReport(const char *) {}
void navSlotWindow(int &f, int &c) { f = 0; c = 5; }
namespace NavFolderPreview { void resetPage() {} }
void iconNewListing() {}   // the icon slots' new-listing count (iconTitle.cpp); banner_sequence_test.py checks it

#include "face_extract.inc"   // grab/clear/playBannerSequence, sidecarDecision(), faceFrame(), navPageReset()

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); if (++failures > 40) std::exit(1); } } while (0)

// ---- the art: asymmetric, so a missed flip or a swapped nibble shows
static unsigned nib(const u8 *icon, int x, int y) {
    const u8 v = icon[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];
    return (x & 1) ? v >> 4 : v & 15;
}
static void put(u8 *icon, int x, int y, unsigned c) {
    u8 &v = icon[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];
    v = (x & 1) ? u8((v & 0x0F) | (c << 4)) : u8((v & 0xF0) | c);
}
static void drawArt(u8 *icon, int seed) {
    memset(icon, 0, 512);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
        // a diagonal ramp, a seed-placed notch and a transparent corner: no symmetry at all
        unsigned c = unsigned((x * 3 + y * 7 + seed * 5 + (x > 20 && y < 9 ? 6 : 0)) % 15) + 1;
        if ((x - seed * 3) * (x - seed * 3) + (y - 6) * (y - 6) < 10) c = 0;
        if (x < 3 && y > 27) c = 0;
        put(icon, x, y, c);
    }
}
static void drawPalette(u16 *pal, int seed) {
    for (int c = 0; c < 16; ++c) pal[c] = u16(0x8000 | ((c * 97 + seed * 919 + 1) & 0x7FFF));   // entry 0 non-zero on purpose: it must stay transparent
}
// A DSi animated sidecar in `slot`, as icons/<folder>.bin reads into bannerRead and the slot keeps.
static void writeSidecar(int slot, const u16 *seq, int steps, int seed, bool goodCrc = true) {
    sNDSBannerExt &b = bannerRead;
    memset(&b, 0, sizeof b);
    b.version = NDS_BANNER_VER_DSi;
    drawArt(b.icon, seed + 40); drawPalette(b.palette, seed + 40);
    for (int f = 0; f < 8; ++f) { drawArt(b.dsi_icon[f], seed + f); drawPalette(b.dsi_palette[f], seed * 3 + f); }
    for (int i = 0; i < steps && i < 64; ++i) b.dsi_seq[i] = seq[i];
    b.crc[3] = swiCRC16(0xFFFF, b.dsi_icon, 0x1180);
    if (!goodCrc) b.crc[3] ^= 0x5A5A;
    keepBanner(slot, 0);
}
// getGameInfo()'s own start for a slot (the entry clear), then the product's sidecar decision.
static void fillSidecar(int slot, const u16 *seq, int steps, int seed, bool goodCrc = true, size_t read = NDS_BANNER_SIZE_DSi, bool argvPng = false) {
    clearBannerSequence(slot);
    writeSidecar(slot, seq, steps, seed, goodCrc);
    sidecarDecision(slot, argvPng, read);
}
#define STEP(bmp,pal,flip,dur) u16(((flip) << 14) | ((pal) << 11) | ((bmp) << 8) | (dur))
enum { FH = 1, FV = 2 };   // a step's flips
// A genuine animation: bitmaps and palette lines change (one palette-only
// step), with H, V and H+V flips among them, durations 1-6 VBlanks.
static const u16 Genuine[] = {STEP(0,0,0,4), STEP(1,0,0,2), STEP(2,1,0,3), STEP(2,2,0,5), STEP(3,2,FH,1), STEP(4,3,0,6),
                              STEP(4,3,FV,2), STEP(5,4,0,3), STEP(6,5,FH|FV,4), STEP(7,5,0,2), STEP(7,6,FH,1), STEP(0,7,0,5),
                              STEP(1,7,FV,3), STEP(1,0,0,2), STEP(2,1,0,4), STEP(3,2,0,3)};
// The mirrored Peach "Action RPGs.bin" of 09-19: one bitmap, one palette, a flip.
static const u16 FlipOnly[64] = {0x0011, 0x401D};   // a whole dsi_seq, as the policy reads one

// ---- the tile, as iconUpdate() loads it and drawIcon() draws it (the oracle)
struct Picture { const u8 *bytes; const u16 *pal; bool fx, fy; };
static Picture tilePicture(int slot) {
    const sNDSBannerSlot &b = bnriconTile[slot];
    if (bnriconisDSi[slot]) return {b.dsi_icon[bnriconframenumY[slot]], b.dsi_palette[bnriconPalLine[slot]], (bannerFlip[slot] & GL_FLIP_H) != 0, (bannerFlip[slot] & GL_FLIP_V) != 0};
    return {b.icon, b.palette, false, false};
}
// Independent of convertIconRows(): texel by texel, each 5-bit lane * 30/32.
static void reference(const Picture &p, u16 *out) {
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
        const unsigned c = nib(p.bytes, p.fx ? 31 - x : x, p.fy ? 31 - y : y);
        u16 v = 0;
        if (c) { v = 0x8000; for (int sh : {0, 5, 10}) v |= u16((((p.pal[c] >> sh) & 31) * 30 / 32) << sh); }
        out[y * 32 + x] = v;
    }
}
static bool faceIs(const Slot &o, const Picture &p) { u16 want[1024]; reference(p, want); return !memcmp(o.icon, want, sizeof want); }
static bool samePicture(const Picture &a, const Picture &b) { u16 x[1024], y[1024]; reference(a, x); reference(b, y); return !memcmp(x, y, sizeof x); }

// ---- the scene: navObjectSelect()'s face block and navObjectTick()'s refresh,
// exactly as navObjectScene.cpp makes them (the runner checks that text).
static std::unique_ptr<State> stp(new State);
static NavFolderFace::Binding folderFace;
static void sceneSelect(uint32_t id, int slot, bool customIcon, Kind kind = Kind::Folder) {
    Source src;
    if (customIcon) {
        src.icon = bnriconTile[slot].icon; src.iconPalette = bnriconTile[slot].palette;
        const NavFolderFace::Frame f = faceFrame(slot);
        src.icon = f.bytes; src.iconPalette = f.palette; src.iconFlipX = f.flipX; src.iconFlipY = f.flipY;
        folderFace.bind(id, slot, f.epoch);
    } else folderFace.clear();
    stp->select(kind, id, src, false);
}
static void sceneRelease() { folderFace.clear(); stp->release(); }
static void sceneTick(int elapsed) { if (folderFace.bound()) folderFace.refresh(*stp, faceFrame(folderFace.slot)); stp->tick(elapsed); }
static void vblank(int slot) { if (bnriconisDSi[slot]) playBannerSequence(slot); }   // graphics.cpp's per-VBlank pass, one slot
static void settle(int slot) { for (int t = 0; t < 90; ++t) { vblank(slot); sceneTick(1); } }

static int hsin(int a) { return int(std::lround(std::sin((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static const Trig trig{hsin, hcos};
static std::vector<u16> px(Pixels), px2(Pixels); static std::vector<u8> al(Pixels), al2(Pixels);
static Batch batch, batch2;
static void render(const State &st, std::vector<u16> &p, std::vector<u8> &a, Batch &b) {
    std::fill(p.begin(), p.end(), 0); std::fill(a.begin(), a.end(), 0);
    paint(st, b, trig, p.data(), a.data(), Rect{0, 0, Width, Height});
}

// PLACED, NEVER SMEARED: the face drawn from an animated frame is, pixel for
// pixel, the still art path (stage()) drawing that frame's picture - the flip
// baked into the bytes, no flip flags - on the same object in the same pose.
static bool placedLikeStillArt(const State &st, const Picture &p) {
    std::unique_ptr<State> still(new State(st));
    u8 baked[512]; memset(baked, 0, sizeof baked);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) put(baked, x, y, nib(p.bytes, p.fx ? 31 - x : x, p.fy ? 31 - y : y));
    Slot fresh; fresh.kind = Kind::Folder;
    fresh.source.icon = baked; fresh.source.iconPalette = p.pal; fresh.source.adopt();
    stage(fresh, Icon);
    memcpy(still->current().icon, fresh.icon, sizeof fresh.icon);
    render(st, px, al, batch); render(*still, px2, al2, batch2);
    return px == px2 && al == al2;
}
// Nearest texel, rigidly placed: with a texture whose every texel is its own
// (u, v), every pixel the art face writes decodes to one texel and u, v never
// run backwards along a row or a column - no blending, no fold, no stretch
// that differs by frame. Returns the texel columns and rows it shows, how many
// of the icon's 1,024 texels are drawn at all, and the narrowest and widest a
// texel is drawn, across (a run along a row) and down (a run along a column).
struct Coverage { int cols = 0, rows = 0, texels = 0, minW = 99, maxW = 0, minH = 99, maxH = 0; };
static Coverage lastCoverage;
static bool artMissing = false;   // rigid(): the art face was not drawn at all
static void rigid(const State &st, int &cols, int &rows, bool &ok) {
    std::unique_ptr<State> probe(new State(st));
    Slot &o = probe->current();
    for (int v = 0; v < 32; ++v) for (int u = 0; u < 32; ++u) o.icon[v * 32 + u] = u16(0x8000 | u | v << 5);
    render(*probe, px, al, batch);
    const Face *art = nullptr;
    for (int i = 0; i < batch.count; ++i) if (batch.faces[i].tex == o.icon) art = &batch.faces[i];
    ok = art != nullptr; cols = rows = 0; artMissing = !art;
    if (!art) return;
    std::vector<u16> only(Pixels, 0); std::vector<u8> oa(Pixels, 0); Rect dirty;
    fill(*art, only.data(), oa.data(), dirty);
    std::set<int> us, vs, uvs;
    Coverage cv;
    // A run is counted only where it is closed on both sides by other texels,
    // so the art's own outline (cut by the quad's edge) never reads as narrow.
    auto run = [&](int &lo, int &hi, int n) { lo = std::min(lo, n); hi = std::max(hi, n); };
    for (int y = 0; y < Height; ++y) {
        int lastU = -1, n = 0; bool opened = false;
        for (int x = 0; x < Width; ++x) {
            if (!oa[y * Width + x]) continue;
            const u16 c = only[y * Width + x];
            const int u = c & 31, v = (c >> 5) & 31;
            if ((c & 0x7C00) || !(c & 0x8000)) ok = false;   // not a texel: blended or garbage
            if (u < lastU) ok = false;
            if (u == lastU) ++n; else { if (opened) run(cv.minW, cv.maxW, n); opened = lastU >= 0; n = 1; }
            lastU = u; us.insert(u); vs.insert(v); uvs.insert(v * 32 + u);
        }
    }
    for (int x = 0; x < Width; ++x) {
        int lastV = -1, n = 0; bool opened = false;
        for (int y = 0; y < Height; ++y) {
            if (!oa[y * Width + x]) continue;
            const int v = (only[y * Width + x] >> 5) & 31;
            if (v < lastV) ok = false;
            if (v == lastV) ++n; else { if (opened) run(cv.minH, cv.maxH, n); opened = lastV >= 0; n = 1; }
            lastV = v;
        }
    }
    cols = int(us.size()); rows = int(vs.size());
    cv.cols = cols; cv.rows = rows; cv.texels = int(uvs.size()); lastCoverage = cv;
}
// WHERE THE ART SITS, IN THE LEAF'S OWN UNITS. The front leaf's outer face is
// the one quad drawn in m.front, corners (-HalfW, FrontTopY), (HalfW, FrontTopY),
// (HalfW, CreaseY), (-HalfW, CreaseY) in folderBody's order. Its four projected
// corners fix the plane's projection (a homography), which carries the art
// quad's projected corners back into leaf units: the art's centre and its size
// as they are on the leaf, whatever the pose. (Exact for art printed on the
// leaf; a decal standing off the surface reads shifted by parallax.)
struct ArtPlace { bool ok = false; double cx = 0, cy = 0, w = 0, h = 0; };
static void solve8(double A[8][9]) {
    for (int c = 0; c < 8; ++c) {
        int p = c; for (int r = c + 1; r < 8; ++r) if (std::fabs(A[r][c]) > std::fabs(A[p][c])) p = r;
        for (int k = 0; k < 9; ++k) std::swap(A[c][k], A[p][k]);
        for (int r = 0; r < 8; ++r) if (r != c) { const double f = A[r][c] / A[c][c]; for (int k = c; k < 9; ++k) A[r][k] -= f * A[c][k]; }
    }
}
static ArtPlace placement(const State &st) {
    ArtPlace pl;
    render(st, px, al, batch);
    const Face *art = nullptr, *leaf = nullptr;
    for (int i = 0; i < batch.count; ++i) {
        if (batch.faces[i].tex == st.current().icon) art = &batch.faces[i];
        if (!batch.faces[i].tex && batch.faces[i].solid == st.current().m.front && batch.faces[i].n == 4) leaf = &batch.faces[i];
    }
    if (!art || !leaf) return pl;
    // screen -> leaf units, from the leaf's four corners
    const double S[4][2] = {{double(-HalfW), double(FrontTopY)}, {double(HalfW), double(FrontTopY)}, {double(HalfW), double(CreaseY)}, {double(-HalfW), double(CreaseY)}};
    double A[8][9] = {};
    for (int i = 0; i < 4; ++i) {
        const double x = leaf->p[i].x / 256.0, y = leaf->p[i].y / 256.0, u = S[i][0], v = S[i][1];
        const double r0[9] = {x, y, 1, 0, 0, 0, -u * x, -u * y, u}, r1[9] = {0, 0, 0, x, y, 1, -v * x, -v * y, v};
        memcpy(A[2 * i], r0, sizeof r0); memcpy(A[2 * i + 1], r1, sizeof r1);
    }
    solve8(A);
    double h[9]; for (int i = 0; i < 8; ++i) h[i] = A[i][8] / A[i][i]; h[8] = 1;
    double u[4], v[4];
    for (int i = 0; i < 4; ++i) {
        const double x = art->p[i].x / 256.0, y = art->p[i].y / 256.0, w = h[6] * x + h[7] * y + h[8];
        u[i] = (h[0] * x + h[1] * y + h[2]) / w; v[i] = (h[3] * x + h[4] * y + h[5]) / w;
    }
    pl.ok = true;
    pl.cx = (u[0] + u[1] + u[2] + u[3]) / 4; pl.cy = (v[0] + v[1] + v[2] + v[3]) / 4;
    pl.w = ((u[1] - u[0]) + (u[2] - u[3])) / 2; pl.h = ((v[3] - v[0]) + (v[2] - v[1])) / 2;
    return pl;
}
// The POWER-tap look (lane/power-huh, navObjectLook.h), where this tree has it:
// found by what State offers, so this file builds with or without that lane.
template <class S> static auto lookPress(S &s, int hold, int) -> decltype(s.look.press(s.lookCanAct(), hold)) { return s.look.press(s.lookCanAct(), hold); }
template <class S> static bool lookPress(S &, int, long) { return false; }
template <class S> static auto lookIdle(const S &s, int) -> decltype(s.look.idle()) { return s.look.idle(); }
template <class S> static bool lookIdle(const S &, long) { return true; }
static auto motion(const State &s) {
    return std::make_tuple(s.presence, s.presenceVel, s.flap, s.flapVel, s.flapTarget, s.travel, s.travelVel, s.travelTarget,
        s.turn, s.turnVel, s.nod, s.nodVel, s.antic, s.anticVel, s.react, s.reactVel, s.land, s.landVel, s.peek, s.ticks, s.life,
        s.leaving, s.crouch, s.hop, s.charge, s.currentSlot, s.generation, s.current().committed, s.current().paperTick,
        std::vector<int>(s.current().sheetLift, s.current().sheetLift + 3), std::vector<int>(s.current().sheetSpin, s.current().sheetSpin + 3),
        std::vector<int>(s.current().sheetShift, s.current().sheetShift + 3));
}

int main() {
    State &st = *stp;
    // ------------------------------------------------ A. the converter itself
    {
        int bad = 0;
        for (int seed = 0; seed < 6; ++seed) for (int flip = 0; flip < 4; ++flip) {
            u8 bytes[512]; u16 pal[16]; drawArt(bytes, seed); drawPalette(pal, seed);
            Slot s; s.kind = Kind::Folder; s.source.icon = bytes; s.source.iconPalette = pal; s.source.adopt();
            s.source.iconFlipX = flip & 1; s.source.iconFlipY = flip & 2;
            convertIconRows(s, 0, 11); convertIconRows(s, 11, 32);            // in two parts, as a partial stage leaves it
            if (!faceIs(s, {bytes, pal, bool(flip & 1), bool(flip & 2)})) ++bad;
        }
        CHECK(bad == 0, "convertIconRows differs from texel-by-texel lighting in %d of 24 cases", bad);
        Slot none; none.kind = Kind::Folder; for (u16 &v : none.icon) v = 0x7777; convertIconRows(none, 0, 32);
        bool clear = true; for (u16 v : none.icon) clear &= v == 0;
        CHECK(clear, "a slot with no art did not convert to all-transparent");
        // A frame landing on a face only part staged (stage() is resumable): the
        // rows already lit are re-lit, the rest are lit from the new frame.
        for (int flip = 0; flip < 4; ++flip) {
            u8 a[512], b[512]; u16 pa[16], pb[16]; drawArt(a, 3); drawArt(b, 4); drawPalette(pa, 3); drawPalette(pb, 5);
            std::unique_ptr<State> s(new State);
            Source src; src.icon = a; src.iconPalette = pa; s->select(Kind::Folder, 0x77, src, false);
            stage(s->staging(), 8);
            CHECK(s->staging().rows == 8 && s->updateIcon(0x77, b, pb, flip & 1, flip & 2), "a part-staged face did not take a new frame");
            stage(s->staging(), Icon);
            CHECK(faceIs(s->staging(), {b, pb, bool(flip & 1), bool(flip & 2)}), "a part-staged face mixes two frames (flips %d)", flip);
        }
    }

    // ------------------------------------------------ B. in step with the tile
    const int nGenuine = int(sizeof Genuine / sizeof *Genuine);
    fillSidecar(3, Genuine, nGenuine, 1);
    CHECK(bnriconisDSi[3], "a genuine animated sidecar did not start its sequence");
    std::set<int> seenBitmaps, seenLines, seenFlips;
    int changes = 0, faceChanges = 0, outOfStep = 0;
    for (int cadence : {1, 2, 3}) {
        stp.reset(new State); folderFace.clear();
        sceneSelect(0xF0, 3, true); settle(3);
        CHECK(stp->visible() && stp->current().id == 0xF0, "the animated folder never reached the stage");
        Picture last = tilePicture(3); uint32_t rev = stp->current().iconRevision;
        for (int t = 0; t < 1800; t += cadence) {
            for (int k = 0; k < cadence; ++k) vblank(3);
            sceneTick(cadence);
            const Picture now = tilePicture(3);
            if (!faceIs(stp->current(), now)) ++outOfStep;
            if (!samePicture(now, last)) ++changes;
            if (stp->current().iconRevision != rev) ++faceChanges;
            last = now; rev = stp->current().iconRevision;
            seenBitmaps.insert(bnriconframenumY[3]); seenLines.insert(bnriconPalLine[3]); seenFlips.insert(bannerFlip[3]);
        }
    }
    CHECK(outOfStep == 0, "the face showed something other than the tile's frame on %d ticks", outOfStep);
    CHECK(changes > 300 && faceChanges == changes, "the tile changed picture %d times and the face %d times", changes, faceChanges);
    CHECK(seenBitmaps.size() == 8 && seenLines.size() == 8 && seenFlips.size() == 4, "the sequence did not exercise every bitmap, palette line and flip (%zu/%zu/%zu)",
          seenBitmaps.size(), seenLines.size(), seenFlips.size());
    CHECK(masked == 0, "the scene's sample left the VBlank IRQ masked");
    std::printf("  in step: %d tile changes at 1-3 VBlanks a tick, face on the tile's frame every tick\n", changes);

    // A second animated folder selected while the first is still on stage: it is
    // staged, swapped in, and on its tile's frame the moment it is visible.
    {
        const u16 other[] = {STEP(5,1,0,3), STEP(6,2,FH,2), STEP(7,3,0,4), STEP(2,4,FV,2)};
        fillSidecar(5, other, 4, 7);
        sceneSelect(0xF1, 5, true);
        int seen = 0, wrong = 0;
        for (int t = 0; t < 200; ++t) {
            vblank(3); vblank(5); sceneTick(1);
            if (stp->visible() && stp->current().id == 0xF1) { ++seen; if (!faceIs(stp->current(), tilePicture(5))) ++wrong; }
        }
        CHECK(seen > 100 && wrong == 0, "the next folder's face was off its tile on %d of %d visible ticks", wrong, seen);
    }

    // ------------------------------------------------ C. placed like the still art, never smeared
    {
        stp.reset(new State); folderFace.clear();
        sceneSelect(0xF0, 3, true); settle(3);
        int poses = 0, differ = 0, notRigid = 0, leftOut = 0, minCols = 99, minRows = 99, maxCols = 0, maxRows = 0;
        auto check = [&](const char *what, const Picture &shown) {
            ++poses;
            if (!placedLikeStillArt(*stp, shown)) { ++differ; std::printf("  placed differently from the still art: %s\n", what); }
            int c, r; bool ok; rigid(*stp, c, r, ok);
            // 2026-12-17: while the leaf is nearly edge on (Enter) its picture is left
            // out - a strip a few pixels high read as a fault. Only there.
            if (artMissing && !std::strcmp(what, "enter")) { ++leftOut; ok = true; }
            if (!ok) { ++notRigid; std::printf("  art face not a rigid nearest-texel copy: %s\n", what); }
            minCols = std::min(minCols, c); minRows = std::min(minRows, r); maxCols = std::max(maxCols, c); maxRows = std::max(maxRows, r);
        };
        for (int t = 0; t < 600; ++t) { vblank(3); sceneTick(1); if (t % 37 == 0) check("idle", tilePicture(3)); }
        stp->commit(Action::Enter, 0xF0);
        for (int t = 0; t < 30; ++t) { vblank(3); sceneTick(1); if (t % 3 == 0) check("enter", tilePicture(3)); }
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        // Back holds the frame the face had when B was pressed (section F).
        const Picture held = tilePicture(3);
        stp->commit(Action::Back, 0);
        for (int t = 0; t < 12; ++t) { vblank(3); sceneTick(1); check("back crouch", held); }
        CHECK(differ == 0 && notRigid == 0, "of %d poses, %d placed the face differently from the still art and %d were not rigid", poses, differ, notRigid);
        CHECK(leftOut > 0 && leftOut < 10, "the face was left out on %d of the 10 Enter poses (want some: the open leaf is edge on; not all: it folds away first)", leftOut);
        std::printf("  placed: %d of %d poses identical to the still-art path, %d rigid; the art face shows %d-%d texel columns and %d-%d rows of 32\n",
                    poses - differ, poses, poses - notRigid, minCols, maxCols, minRows, maxRows);
        std::printf("TEXELS %d %d %d %d\n", minCols, maxCols, minRows, maxRows);

        // THE WHOLE ICON AT REST: through a whole idle cycle (600 VBlanks: the
        // sway's lean one way, the other, and back) every one of the 32 x 32
        // texels is drawn, and each one exactly 1 pixel across and down - never
        // dropped or unevenly doubled. Restoring the old projected UV grid
        // gives alternating 1/2-pixel runs and must fail this check.
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        int whole = 0, ticks = 0, worst = 1024, narrow = 99, wide = 0, low = 99, high = 0, poseBad = 0;
        uint32_t lifeLo = 32768, lifeHi = 0;
        for (int t = 0; t < 600; ++t) {
            vblank(3); sceneTick(1);
            int c, r; bool ok; rigid(*stp, c, r, ok);
            const Coverage &cv = lastCoverage; ++ticks;
            if (!ok) ++poseBad;
            if (cv.texels == 1024) ++whole;
            worst = std::min(worst, cv.texels);
            narrow = std::min(narrow, std::min(cv.minW, cv.minH)); wide = std::max(wide, std::max(cv.maxW, cv.maxH));
            low = std::min(low, cv.minH); high = std::max(high, cv.maxH);
            lifeLo = std::min(lifeLo, stp->life); lifeHi = std::max(lifeHi, stp->life);
        }
        // 2026-12-17: the face is printed ON the leaf (the owner: the pictures were not
        // on their papers, nor aligned with them), so at rest it is turned with the
        // leaf - about 31 degrees - and narrower by that much: most texels are drawn,
        // none wider than a pixel and a half would make it (2), none smeared.
        (void)whole;
        CHECK(worst >= 680 && poseBad == 0, "at rest the face drew as few as %d of its 1024 texels (want at least 680: turned with the leaf, not cut)", worst);
        CHECK(narrow >= 1 && wide <= 2, "at rest a texel was drawn %d..%d pixels across or down (want 1..2: one to one on the leaf)", narrow, wide);
        CHECK(lifeLo < 1000 && lifeHi > 31000, "the rest check did not cover the idle sway's whole cycle (life %u..%u)", lifeLo, lifeHi);
        std::printf("  icon on the leaf: at least %d of 1,024 texels on every one of %d idle ticks, each %d..%d px across and down\n", worst, ticks, narrow, wide);
        std::printf("WHOLE %d %d %d\n", worst, narrow, wide);

        // CENTRED ON THE LEAF (owner, 2026-09-22: "top aligned ... can we make
        // all of them center aligned, vertically and horizontally?"). At rest,
        // through the same idle cycle, the art's centre in the leaf's own units
        // is the leaf face's centre to within one texel (one unit), and the art
        // is 32 x 32 units there: placed, not stretched. Every folder art -
        // animated, still, category picture - is this one quad. The old place,
        // two units high and one right, is the negative control.
        const double leafX = 0, leafY = (FrontTopY + CreaseY) / 2.0;
        double worstX = 0, worstY = 0, sizeOff = 0; int centred = 0, measured = 0;
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        for (int t = 0; t < 600; t += 4) {
            for (int k = 0; k < 4; ++k) { vblank(3); sceneTick(1); }
            const ArtPlace pl = placement(*stp); if (!pl.ok) continue;
            ++measured;
            const double dx = pl.cx - leafX, dy = pl.cy - leafY;
            worstX = std::max(worstX, std::fabs(dx)); worstY = std::max(worstY, std::fabs(dy));
            // 32 screen pixels at the rest size: the leaf's units are RestScale / Max = 1.5 px there.
            const double artUnits = 2.0 * IconArtHalf * Max / RestScale;
            sizeOff = std::max(sizeOff, std::max(std::fabs(pl.w - artUnits), std::fabs(pl.h - artUnits)));
            if (std::fabs(dx) <= 1.0 && std::fabs(dy) <= 1.0) ++centred;
        }
        CHECK(measured == 150 && centred == measured, "at rest the art was centred on the leaf within one texel on %d of %d ticks (worst %.2f across, %.2f down)",
              centred, measured, worstX, worstY);
        CHECK(sizeOff <= 0.25, "at rest the art measured %.2f units off 32 x 32 pixels on the leaf", sizeOff);
        // And it goes wherever the leaf goes: arriving, opening, crouching, hopping.
        double moveX = 0, moveY = 0; int moved = 0;
        for (int pass = 0; pass < 2; ++pass) {
            stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true);
            for (int t = 0; t < 140; ++t) {
                if (t == 100) stp->commit(pass ? Action::Back : Action::Enter, pass ? 0 : 0xF0);
                if (pass && t == 118) stp->release();
                vblank(3); sceneTick(1);
                const ArtPlace pl = placement(*stp); if (!pl.ok) continue;
                ++moved; moveX = std::max(moveX, std::fabs(pl.cx - leafX)); moveY = std::max(moveY, std::fabs(pl.cy - leafY));
            }
        }
        CHECK(moved > 150 && moveX <= 1.0 && moveY <= 1.0, "through arrival, Enter and Back the art strayed %.2f across and %.2f down from the leaf's centre", moveX, moveY);
        std::printf("  centred: within %.2f across and %.2f down of the leaf's centre at rest (%.2f, %.2f through arrival, Enter and Back), 32 x 32 units to %.2f\n",
                    worstX, worstY, moveX, moveY, sizeOff);
    }

    // ------------------------------------------------ D. flip-only (and every other still case) stays still
    {
        struct Case { const char *what; const u16 *seq; int steps; bool crc; size_t read; bool png; bool setting; };
        const Case cases[] = {
            {"a flip-only sidecar", FlipOnly, 2, true, NDS_BANNER_SIZE_DSi, false, true},
            {"a sidecar with a bad CRC", Genuine, nGenuine, false, NDS_BANNER_SIZE_DSi, false, true},
            {"a short sidecar", Genuine, nGenuine, true, NDS_BANNER_SIZE_ORIGINAL, false, true},
            {"a sidecar under an .argv PNG", Genuine, nGenuine, true, NDS_BANNER_SIZE_DSi, true, true},
            {"animated icons switched off", Genuine, nGenuine, true, NDS_BANNER_SIZE_DSi, false, false},
        };
        for (const Case &c : cases) {
            settings.animateDsiIcons = c.setting;
            fillSidecar(7, c.seq, c.steps, 9, c.crc, c.read, c.png);
            settings.animateDsiIcons = true;
            // the still icon differs from dsi frame 0, so a face that played anyway would show
            CHECK(!bnriconisDSi[7], "%s started a sequence", c.what);
            stp.reset(new State); folderFace.clear(); sceneSelect(0xE7, 7, true); settle(7);
            const uint32_t rev = stp->current().iconRevision; int moved = 0;
            for (int t = 0; t < 600; ++t) { vblank(7); sceneTick(1); if (!faceIs(stp->current(), {bnriconTile[7].icon, bnriconTile[7].palette, false, false})) ++moved; }
            CHECK(moved == 0 && stp->current().iconRevision == rev, "%s: the face left the still icon on %d ticks (revision %u -> %u)",
                  c.what, moved, rev, stp->current().iconRevision);
        }
        CHECK(!sidecarBannerChangesImage(FlipOnly), "the policy calls a flip an animation");
        // A genuine ROM banner's own flip-only sequence still plays on its tile (games never get a 3D face).
        grabBannerSequence(9); memcpy(bnriconframeseq[9], FlipOnly, sizeof FlipOnly);
        bool flipped = false; for (int t = 0; t < 60; ++t) { playBannerSequence(9); flipped |= bannerFlip[9] == GL_FLIP_H; }
        CHECK(flipped, "a genuine ROM flip no longer plays on its tile");
        std::printf("  still: flip-only, bad CRC, short file, .argv PNG and animation-off faces never moved in 600 VBlanks\n");
    }

    // ------------------------------------------------ E. a reused slot never paints another entry's art
    {
        const char *paths[] = {"getGameInfo/navFillGameInfo entry clear", "navPageReset", "a new sequence grabbed into the slot"};
        for (int path = 0; path < 3; ++path) {
            fillSidecar(3, Genuine, nGenuine, 1);
            stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
            const std::vector<u16> before(stp->current().icon, stp->current().icon + IconPixels);
            const Source wanted = stp->wantedSource;
            // The slot is refilled with another entry's art while this folder is still the selection.
            if (path == 0) { clearBannerSequence(3); writeSidecar(3, Genuine, nGenuine, 23); }
            else if (path == 1) { navPageReset(2); writeSidecar(3, Genuine, nGenuine, 23); }
            else { writeSidecar(3, Genuine, nGenuine, 23); grabBannerSequence(3); }
            if (path < 2) { bnriconisDSi[3] = false; }        // e.g. the new entry is still art: the IRQ leaves it alone
            for (int t = 0; t < 120; ++t) { vblank(3); sceneTick(1); }
            CHECK(!folderFace.bound(), "%s: the face kept its binding to a refilled slot", paths[path]);
            CHECK(std::equal(before.begin(), before.end(), stp->current().icon), "%s: another entry's art reached the folder's face", paths[path]);
            CHECK(!memcmp(wanted.iconBytes, stp->wantedSource.iconBytes, 512) && !memcmp(wanted.iconPal, stp->wantedSource.iconPal, 32),
                  "%s: another entry's art reached the folder's staged source", paths[path]);
            // Announced again (the same folder refilled into the slot): it follows the new content.
            if (path == 2) {
                sceneSelect(0xF0, 3, true);
                for (int t = 0; t < 10; ++t) { vblank(3); sceneTick(1); }
                CHECK(folderFace.bound() && faceIs(stp->current(), tilePicture(3)), "a re-announced folder did not follow its refilled slot");
            }
        }
        std::printf("  slot reuse: entry clear, page reset and a new sequence each let go; nothing crossed over\n");
    }

    // ------------------------------------------------ F. Back: the face holds while the folder is taken away
    {
        fillSidecar(3, Genuine, nGenuine, 1);
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        stp->commit(Action::Back, 0);
        uint32_t lastKey = 0; int keyMoves = 0, tileMoves = 0; const uint32_t rev = stp->current().iconRevision;
        Picture last = tilePicture(3);
        for (int t = 0; t < 90; ++t) {
            vblank(3); sceneTick(1);
            if (!samePicture(tilePicture(3), last)) ++tileMoves; last = tilePicture(3);
            if (stp->crouch == CrouchTicks && t > CrouchTicks + 1) { const uint32_t k = stp->paintKey(); if (lastKey && k != lastKey) ++keyMoves; lastKey = k; }
        }
        CHECK(tileMoves > 10, "the tile barely animated during the charge (%d changes)", tileMoves);
        CHECK(keyMoves == 0 && stp->current().iconRevision == rev, "the charge was re-rendered %d times for the face (revision %u -> %u): it must only be placed",
              keyMoves, rev, stp->current().iconRevision);
        // B at the root: the same folder is the selection again and stands back up; the face catches up at once.
        sceneSelect(0xF0, 3, true); vblank(3); sceneTick(1);
        CHECK(!stp->leaving && faceIs(stp->current(), tilePicture(3)), "standing back up, the face did not return to the tile's frame");
        // A folder arriving behind a Back is staged while the old one hops: its face follows even then.
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        stp->commit(Action::Back, 0);
        for (int t = 0; t < 20; ++t) { vblank(3); sceneTick(1); }
        const u16 other[] = {STEP(5,1,0,1), STEP(6,2,FH,1), STEP(7,3,0,1), STEP(2,4,FV,1)};
        fillSidecar(5, other, 4, 7);
        sceneSelect(0xF1, 5, true);
        int stagedOff = 0;
        for (int t = 0; t < 40; ++t) {
            vblank(3); vblank(5); sceneTick(1);
            const Slot &sl = stp->staging().id == 0xF1 ? stp->staging() : stp->current();
            if (sl.id == 0xF1 && sl.rows == Icon && !faceIs(sl, tilePicture(5))) ++stagedOff;
        }
        CHECK(stagedOff == 0 && stp->current().id == 0xF1, "the folder arriving behind a Back was off its tile on %d ticks", stagedOff);
        std::printf("  back: %d tile frames during the charge, none rendered; the arriving folder followed its tile throughout\n", tileMoves);
    }

    // ------------------------------------------------ G. a new frame restarts nothing
    {
        fillSidecar(3, Genuine, nGenuine, 1);
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        stp->commit(Action::Enter, 0xF0);
        for (int t = 0; t < 5; ++t) { vblank(3); sceneTick(1); }
        // Step the tile to its next picture without ticking the object.
        const Picture was = tilePicture(3); int guard = 0;
        while (samePicture(tilePicture(3), was) && ++guard < 100) vblank(3);
        const auto before = motion(*stp); const uint32_t key = stp->paintKey();
        const bool took = folderFace.refresh(*stp, faceFrame(folderFace.slot));
        CHECK(took && faceIs(stp->current(), tilePicture(3)), "the face did not take the tile's new frame mid-Enter");
        CHECK(motion(*stp) == before, "taking a new frame changed the folder's motion or its papers");
        CHECK(stp->paintKey() != key, "a new frame did not ask for a repaint");
        // The same picture offered again (another frame index, identical bytes) costs no repaint.
        const uint32_t key2 = stp->paintKey(); folderFace.bitmap = -2; folderFace.refresh(*stp, faceFrame(folderFace.slot));
        CHECK(stp->paintKey() == key2, "an identical picture asked for a repaint");
    }

    // ------------------------------------------------ H. another owner takes the top screen and gives it back
    {
        // At every point of the tile's loop, so no step of it can happen to rescue a stale face.
        int off = 0, seen = 0, unbound = 0;
        for (int phase = 0; phase < 50; ++phase) {
            fillSidecar(3, Genuine, nGenuine, 1);
            stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
            for (int t = 0; t < phase; ++t) { vblank(3); sceneTick(1); }
            stp->reset();                               // navObjectReset(): the object is gone, the folder still wanted
            for (int t = 0; t < 40; ++t) { vblank(3); sceneTick(1); if (stp->visible()) { ++seen; if (!faceIs(stp->current(), tilePicture(3))) ++off; } }
            if (!folderFace.bound()) ++unbound;
        }
        CHECK(unbound == 0 && seen > 1500 && off == 0, "after the stage came back the face was off its tile on %d of %d ticks (%d bindings lost)", off, seen, unbound);
        sceneRelease();
        CHECK(!folderFace.bound(), "releasing the selection kept the face bound");
    }

    // ------------------------------------------------ I. repaints the face adds
    {
        auto run = [&](bool animated, int cadence) {
            if (animated) fillSidecar(3, Genuine, nGenuine, 1);
            else fillSidecar(3, Genuine, nGenuine, 1, false);      // the same file with a bad CRC: still art
            stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
            uint32_t last = stp->paintKey(); int paints = 0;
            for (int t = 0; t < 3600; t += cadence) {
                for (int k = 0; k < cadence; ++k) vblank(3);
                sceneTick(cadence);
                const uint32_t key = stp->paintKey(); if (key != last) ++paints; last = key;
            }
            return paints / 60.0;
        };
        const double s1 = run(false, 1), a1 = run(true, 1), s2 = run(false, 2), a2 = run(true, 2);
        std::printf("  repaints a second: every VBlank %.1f still / %.1f animated; every 2nd VBlank (the DSi's 25-30 fps) %.1f / %.1f\n", s1, a1, s2, a2);
        CHECK(a2 - s2 < 0.5, "at the DSi's cadence the animated face added %.1f repaints a second", a2 - s2);
        std::printf("REPAINTS %.2f %.2f %.2f %.2f\n", s1, a1, s2, a2);
    }

    // ------------------------------------------------ K. the App plaque's icon: the same whole-icon rule
    // An app's icon on its plaque is icon art on the same rule as the folder's
    // (the carrier square centred on the plaque, the ink on its native grid):
    // at rest, through a whole idle cycle, all 1,024 texels are drawn, exactly 1
    // px across and down. The old projected UV grid is the negative control.
    {
        u8 bytes[512]; u16 pal[16]; drawArt(bytes, 5); drawPalette(pal, 5);
        std::unique_ptr<State> plaque(new State);
        Source src; src.icon = bytes; src.iconPalette = pal;
        plaque->select(Kind::App, 0xA1, src, false);
        for (int t = 0; t < 120; ++t) plaque->tick(1);
        CHECK(plaque->visible() && plaque->current().kind == Kind::App, "the App plaque never reached the stage");
        int whole = 0, ticks = 0, worst = 1024, narrow = 99, wide = 0, bad = 0;
        uint32_t lifeLo = 32768, lifeHi = 0;
        for (int t = 0; t < 600; ++t) {
            plaque->tick(1);
            int c, r; bool ok; rigid(*plaque, c, r, ok);
            const Coverage &cv = lastCoverage; ++ticks;
            if (!ok) ++bad;
            if (cv.texels == 1024) ++whole;
            worst = std::min(worst, cv.texels);
            narrow = std::min(narrow, std::min(cv.minW, cv.minH)); wide = std::max(wide, std::max(cv.maxW, cv.maxH));
            lifeLo = std::min(lifeLo, plaque->life); lifeHi = std::max(lifeHi, plaque->life);
        }
        CHECK(whole == ticks && bad == 0, "at rest the App plaque drew all 32 x 32 texels on %d of %d ticks (fewest %d of 1024)", whole, ticks, worst);
        CHECK(narrow == 1 && wide == 1, "at rest a plaque texel was drawn %d..%d pixels across or down (want exactly 1)", narrow, wide);
        CHECK(lifeLo < 1000 && lifeHi > 31000, "the plaque check did not cover the idle sway's whole cycle (life %u..%u)", lifeLo, lifeHi);
        std::printf("  plaque: all 1,024 texels of the app's icon on every one of %d idle ticks, each exactly 1 px across and down\n", ticks);
    }

    // ------------------------------------------------ K1. a program without a picture: the plaque wears its tile's "?", a folder never
    {
        pictureless[11] = true; bnriconisDSi[11] = false;
        stp.reset(new State); folderFace.clear(); sceneSelect(0xA3, 11, true, Kind::App); settle(11);
        CHECK(faceIs(stp->current(), {askTiles, askPalette, false, false}), "the plaque of a program without a picture is not its tile's \"?\"");
        isDirectory[11] = true; stp.reset(new State); folderFace.clear(); sceneSelect(0xA4, 11, true); settle(11);
        CHECK(!faceIs(stp->current(), {askTiles, askPalette, false, false}), "a folder wears the \"?\" of a program");
        isDirectory[11] = false; pictureless[11] = false;
    }
    // ------------------------------------------------ K2. the App plaque follows its tile, by the folder's rule
    {
        const u16 seq[] = {STEP(0,0,0,5), STEP(5,1,0,3), STEP(6,2,FH,2), STEP(7,3,FV,4), STEP(2,4,FH|FV,2)};
        fillSidecar(9, seq, 5, 11);
        stp.reset(new State); folderFace.clear(); sceneSelect(0xA2, 9, true, Kind::App);
        int seen = 0, wrong = 0, changes = 0; uint32_t rev = stp->current().iconRevision;
        for (int t = 0; t < 600; ++t) {
            const int each = 1 + t % 3; for (int v = 0; v < each; ++v) vblank(9);
            sceneTick(each);
            if (!stp->visible() || stp->current().kind != Kind::App) continue;
            ++seen; if (!faceIs(stp->current(), tilePicture(9))) ++wrong;
            if (stp->current().iconRevision != rev) { ++changes; rev = stp->current().iconRevision; }
        }
        CHECK(seen > 500 && wrong == 0 && changes > 200, "the plaque was off its tile on %d of %d ticks (%d changes)", wrong, seen, changes);
        std::printf("  plaque in step: its tile's picture on every one of %d ticks, %d changes\n", seen, changes);
    }

    // ------------------------------------------------ J. the POWER-tap look (lane/power-huh), where this tree has it
    // The look re-renders a folder on every tick it moves (its yaw and perk are in
    // paintKey), so a new tile frame during it costs no render of its own and
    // the face keeps following the tile: nothing here holds it. Only Back looks
    // by placement, and Back has no face. Checked: the face stays on the tile
    // through a whole look; at the DSi's cadence it adds no repaint; and the
    // looked folder comes back pixel for pixel to one that was never tapped.
    {
        fillSidecar(3, Genuine, nGenuine, 1);
        stp.reset(new State); folderFace.clear(); sceneSelect(0xF0, 3, true); settle(3);
        std::unique_ptr<State> twin(new State(*stp)); NavFolderFace::Binding twinFace = folderFace;
        const bool looked = lookPress(*stp, 70, 0);
#ifdef FACE_EXPECT_LOOK
        CHECK(looked, "this tree has the POWER-tap look (navObjectLook.h) but the folder at rest would not look");
#endif
        if (!looked) std::printf("  look: this tree has no POWER-tap look (lane/power-huh adds it); section skipped\n");
        else {
            int off = 0, ticks = 0, keyed = 0, twinKeyed = 0; uint32_t k0 = stp->paintKey(), t0 = twin->paintKey();
            for (int t = 0; t < 400 && (!lookIdle(*stp, 0) || t < 80); t += 2) {
                vblank(3); vblank(3);
                folderFace.refresh(*stp, faceFrame(3)); stp->tick(2);
                twinFace.refresh(*twin, faceFrame(3)); twin->tick(2);
                ++ticks;
                if (!faceIs(stp->current(), tilePicture(3))) ++off;
                const uint32_t k = stp->paintKey(), tk = twin->paintKey();
                if (k != k0) ++keyed; if (tk != t0) ++twinKeyed; k0 = k; t0 = tk;
            }
            CHECK(off == 0, "during the look the face left the tile's frame on %d of %d ticks", off, ticks);
            CHECK(keyed == twinKeyed, "at the DSi's cadence the look painted %d times and the untapped folder %d: the face must add none", keyed, twinKeyed);
            render(*stp, px, al, batch); render(*twin, px2, al2, batch2);
            CHECK(lookIdle(*stp, 0) && px == px2 && al == al2, "after the look the folder did not come back pixel for pixel to one never tapped");
            std::printf("  look: face on the tile through the whole look (%d ticks), %d paints either way, back pixel for pixel\n", ticks, keyed);
        }
    }

    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("face checks pass\n");
    return 0;
}
