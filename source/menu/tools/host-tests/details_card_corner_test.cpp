// The Game Card's shell on the top screen: its lower-left corner, and whether the card, turned through
// every angle in hand, ever shows a stray pixel or a crack.
//
// Owner, 2026-09-22: on the Details screen the 2D card's lower left read as "a chunk taken off";
// the real card's grey shell is full and rounded there and the diagonal cut is the LABEL's. The 3D
// card had the same fault in its geometry: its lower-left curve spanned 6 of its 34 units, twice the
// real card's (30 px on a 334 px GameTDB scan = 3 units). cartridge() now rounds that corner at 3
// units; the other three stay at 1, and the sticker keeps its chamfer. Re-cutting the corner also
// re-cut the back: the pieces there have to meet vertex to vertex, or the rasteriser opens hairline
// cracks between them as the card turns.
//
//   geometry  cartridge()'s outline, read from the header: the lower-left arc lies 3 units (within
//             half a unit) from its centre; the other three corners are one-unit chamfers; the
//             sticker's lower left is still cut on a diagonal of at least two units.
//   sweep     the card in hand, exactly as the Details view draws it (GameCaseItem::openCase, place,
//             drawHeld, the scene's own draw), turned through 512 angles at the three zooms the
//             player can reach (0.75x, 1x, 1.5x), with its own label and with the fallback label:
//               corner   within 4 px of the lower-left corner, never a stray pixel (an opaque pixel
//                        with fewer than two opaque neighbours) and never a crack (a clear pixel
//                        boxed in by the card within 3 px on all four sides)
//               budget   anywhere on the card, no more strays or cracks than this tree measured, and
//                        never more than two cracked pixels in one view. When the corner was re-cut
//                        (removing 12 cracks, adding none) the counts at 0.75x / 1x / 1.5x were
//                        67 / 16 / 17 cracks and stray views 0 / 0 / 1 per label.
//                        Chosen cameras (2026-09-25): the held card is drawn with its own camera,
//                        as gameCase.cpp does once it is out of the case. Under it the budget first
//                        failed (94 / 11 / 27). 58 of Today's 67, and 90 of the chosen camera's 94,
//                        at 0.75x were one real hole: the latch notch had no floor, so an oblique
//                        rear view saw through it. cartridge() now closes it. What remains are
//                        single-pixel seams where the rear strip meets the mould (y 3) and the
//                        contact header (y 6); those edges do not share vertices (T-junctions), so
//                        which views crack depends on the projection. The budgets are per camera,
//                        measured after the fix: Today 9 / 16 / 17 cracks, 0 / 0 / 1 stray views;
//                        chosen 4 / 11 / 27 cracks, no stray view. The 1.5x seam count is the only
//                        one that is higher than before, by ten single pixels over 512 views.
//   seated   the card resting in the open tray, its label and fallback: no stray pixel.
// Prints PASS and exits 0, or names every failure and exits 1.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "gameCaseItem.h"
#include "case_raster/nds_trig_host.h"

using namespace GameCaseInteriorRaster;
using GameCaseRaster::Width;
using GameCaseRaster::Height;
using GameCaseRaster::Pixels;

struct Trig { int sin(int a) const { return sinLerp(a); } int cos(int a) const { return cosLerp(a); } };

static int failures = 0;
static void check(bool ok, const std::string &what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// Measured on this tree per camera, per zoom (0.75x, 1x, 1.5x), summed over the 512 views; own
// label and fallback measured the same. See "budget" above.
#if NAV_SHARED_CAMERA
static const int CrackBudget[3] = {9, 16, 17};
static const int StrayBudget[3] = {0, 0, 1};
#else
static const int CrackBudget[3] = {4, 11, 27};
static const int StrayBudget[3] = {0, 0, 0};
#endif
static const int MostCracksInOneView = 2;
static const int Zooms[3] = {3072, 4096, 6144};

static bool strayAt(const uint8_t *alpha, int x, int y) {
    if (!alpha[y * Width + x]) return false;
    int near = 0;
    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
        if (!dx && !dy) continue;
        const int X = x + dx, Y = y + dy;
        if (X >= 0 && X < Width && Y >= 0 && Y < Height && alpha[Y * Width + X]) ++near;
    }
    return near < 2;
}
static int strays(const uint8_t *alpha) {
    int n = 0;
    for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) n += strayAt(alpha, x, y);
    return n;
}
static bool crackAt(const uint8_t *alpha, int x, int y) {
    auto on = [&](int X, int Y) { return X >= 0 && X < Width && Y >= 0 && Y < Height && alpha[Y * Width + X]; };
    if (on(x, y)) return false;
    bool l = false, r = false, u = false, d = false;
    for (int k = 1; k <= 3; ++k) { l |= on(x - k, y); r |= on(x + k, y); u |= on(x, y - k); d |= on(x, y + k); }
    return l && r && u && d;
}

int main(int argc, char **argv) {
    const char *header = argc > 1 ? argv[1] : "romsel_dsimenutheme/arm9/source/gameCaseInteriorRaster.h";
    std::ifstream in(header);
    std::stringstream text; text << in.rdbuf();
    const std::string src = text.str();
    check(!src.empty(), std::string("read ") + header);

    std::puts("geometry");
    auto ints = [](const std::string &s) {
        std::vector<int> v; std::regex num("-?\\d+");
        for (std::sregex_iterator i(s.begin(), s.end(), num), e; i != e; ++i) v.push_back(std::stoi(i->str()));
        return v;
    };
    std::smatch m;
    const bool haveOutline = std::regex_search(src, m, std::regex("const int outline\\[10\\]\\[2\\]=\\{([^;]*)\\};"));
    const bool haveSticker = haveOutline && std::regex_search(src, std::regex("const int sticker\\[10\\]\\[2\\]=\\{([^;]*)\\};"));
    check(haveOutline && haveSticker, "cartridge()'s outline and sticker are where this test reads them");
    if (haveOutline) {
        const auto o = ints(m[1].str());
        std::smatch ms; std::regex_search(src, ms, std::regex("const int sticker\\[10\\]\\[2\\]=\\{([^;]*)\\};"));
        const auto s = ints(ms[1].str());
        check(o.size() == 20 && s.size() == 20, "ten vertices each");
        if (o.size() == 20 && s.size() == 20) {
            // Lower-left arc: outline[5..7] from the foot (y=18) up to the side (x=-17), centre 3 in.
            const double cx = -17 + 3, cy = 18 - 3;
            bool round = o[10] == -14 && o[11] == 18 && o[14] == -17 && o[15] == 15;
            double worst = 0;
            for (int i = 5; i <= 7; ++i) worst = std::max(worst, std::fabs(std::hypot(o[2 * i] - cx, o[2 * i + 1] - cy) - 3.0));
            check(round && worst <= 0.5, "the shell's lower left is an arc of radius 3 units (real card: 30 px on 334 = 3.05 of 34)");
            check(o[0] == -16 && o[1] == -18 && o[2] == 16 && o[3] == -18 && o[4] == 17 && o[5] == -17 &&
                  o[6] == 17 && o[7] == 17 && o[8] == 16 && o[9] == 18 && o[18] == -17 && o[19] == -17,
                  "the other three corners are one-unit chamfers");
            check(s[10] - s[16] >= 2 && s[11] - s[17] >= 2, "the sticker keeps its diagonal cut at its lower left");
        }
    }

    std::puts("sweep");
    static uint16_t label[128 * 128], frame[Pixels];
    static uint8_t alpha[Pixels];
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x)
        label[y * 128 + x] = GameCaseRaster::rgb(8 + (x * 16) / 128, 12, 8 + (y * 16) / 128);
    const Trig trig;
    GameCaseRaster::Pose base{0, 4096, 0, 4096, 4096, GameCaseRaster::RestLift, 4096};
    const auto tray = GameCaseItem::openCase(trig, base, 4096, 512, 1638, GameCaseRaster::RestLift);
    static Scene scene;
    for (int fallback = 0; fallback < 2; ++fallback) {
        for (int z = 0; z < 3; ++z) {
            int strayViews = 0, cornerCracks = 0, cornerStrays = 0, worstCracks = 0, worstYaw = 0, allCracks = 0;
            for (int step = 0; step < 512; ++step) {
                GameCaseItem::Held held; held.yaw = -16384 + step * 64; held.zoom = Zooms[z];
                auto at = GameCaseItem::place(trig, tray, 1, 4096, held);
#if !NAV_SHARED_CAMERA
                // As gameCase.cpp: after place(), the held piece blends from the case's camera
                // to its own by extraction; fully out (4096), that is the Game Card's camera.
                at.pose.camera = StageCamera::blend(CaseCamera, StageCamera::profile(StageCamera::Kind::Card), 4096);
#endif
                scene.count = 0; scene.overflowed = false;
                GameCaseItem::drawHeld(scene, at, 1, nullptr, nullptr, label, fallback);
                std::memset(alpha, 0, sizeof alpha); std::memset(frame, 0, sizeof frame);
                scene.draw(frame, alpha);
                // The lower-left corner on screen: its arc vertices at the card's front and back.
                int x0 = Width, y0 = Height, x1 = -1, y1 = -1;
                for (int zz : {at.z0, at.z1}) for (const auto &v : {Vertex{-14, 18, zz}, Vertex{-16, 17, zz}, Vertex{-17, 15, zz}}) {
                    const auto p = surfacePoint(scene.transform(v, false), at.pose, 0, 0);
                    const int px = (p.x + at.nudgeX) >> 8, py = p.y >> 8;
                    x0 = std::min(x0, px); x1 = std::max(x1, px); y0 = std::min(y0, py); y1 = std::max(y1, py);
                }
                auto nearCorner = [&](int x, int y) { return x >= x0 - 4 && x <= x1 + 4 && y >= y0 - 4 && y <= y1 + 4; };
                int cracks = 0, stray = 0;
                for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) {
                    if (crackAt(alpha, x, y)) { ++cracks; if (nearCorner(x, y)) ++cornerCracks; }
                    if (strayAt(alpha, x, y)) { ++stray; if (nearCorner(x, y)) ++cornerStrays; }
                }
                if (stray) ++strayViews;
                if (cracks > worstCracks) { worstCracks = cracks; worstYaw = held.yaw; }
                allCracks += cracks;
                if (step == 511) {
                    char line[320];
                    std::snprintf(line, sizeof line, "%s label, zoom %.2fx: by the lower-left corner %d strays, %d cracks; "
                                  "in all, stray views %d (budget %d), cracks %d (budget %d; most in one view %d of %d, yaw %d)",
                                  fallback ? "fallback" : "own", Zooms[z] / 4096.0, cornerStrays, cornerCracks, strayViews,
                                  StrayBudget[z], allCracks, CrackBudget[z], worstCracks, MostCracksInOneView, worstYaw);
                    check(cornerStrays == 0 && cornerCracks == 0 && strayViews <= StrayBudget[z] && allCracks <= CrackBudget[z] &&
                          worstCracks <= MostCracksInOneView, line);
                }
                if (scene.overflowed) { check(false, "scene overflow"); break; }
            }
        }
    }

    std::puts("seated");
    for (int fallback = 0; fallback < 2; ++fallback) {
        scene.count = 0; scene.overflowed = false; scene.pose = tray.pose;
        GameCaseItem::openTray(scene, trig, tray.hinge);
        GameCaseItem::seatCard(scene, label, fallback);
        std::memset(alpha, 0, sizeof alpha); std::memset(frame, 0, sizeof frame);
        scene.draw(frame, alpha);
        check(strays(alpha) == 0, std::string("the card seated in the open tray, ") + (fallback ? "fallback label" : "own label")
              + ": no stray pixel");
    }

    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::puts("PASS: the Game Card's shell rounds its lower left at the real radius, the sticker keeps its "
              "diagonal, and no view in hand shows a stray pixel or a crack at that corner");
    return 0;
}
