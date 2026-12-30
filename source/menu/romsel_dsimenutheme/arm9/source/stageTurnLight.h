#pragma once
// The light on a turning object: the one light of stageLight.h, met by each face as it turns.
//
// Colours here were chosen face by face for an object seen square on, and stayed what they were at any angle. Now a
// face keeps its colour when seen square on and takes more or less light as it turns toward or away from the light;
// moulded plastic also answers with a glint when it faces halfway between the light and the eye; and the clear sleeve
// over a cover carries a soft streak that crosses it with the turn (sheen()).
#include "gameCaseRaster.h"
#include "stageLight.h"
#ifndef STAGE_TURN_LIGHT
#define STAGE_TURN_LIGHT STAGE_OVERHAUL
#endif
namespace StageTurnLight {
#ifdef STAGE_EDGES_SWITCH
inline bool on = true;
#else
constexpr bool on = STAGE_TURN_LIGHT;
#endif
using GameCaseRaster::Point; using GameCaseRaster::Pose; using GameCaseRaster::Width; using GameCaseRaster::Height;
constexpr int Ambient = 3748, Diffuse = 348;       // Q12: 0.92 of the light comes from everywhere, 0.08 from the light: more of it from there, and white turns grey
constexpr int HalfX = 1532, HalfY = -512, HalfZ = -3764;   // halfway between the light and the eye, Q12
// The light and the glint's direction in the object's own axes, for one pose.
struct Met { int lx, ly, lz, hx, hy, hz; };
GAME_CASE_ARM inline void back(const Pose &p, int x, int y, int z, int &ox, int &oy, int &oz) {   // the pose undone: tilt, then yaw
    const int yy = (y * p.cosTilt + z * p.sinTilt) >> 12, zz = (-y * p.sinTilt + z * p.cosTilt) >> 12;
    ox = (x * p.cosYaw - zz * p.sinYaw) >> 12; oy = yy; oz = (x * p.sinYaw + zz * p.cosYaw) >> 12;
}
GAME_CASE_ARM inline Met meet(const Pose &p) {
    Met m; back(p, -StageLight::X, -StageLight::Y, -StageLight::Z, m.lx, m.ly, m.lz); back(p, HalfX, HalfY, HalfZ, m.hx, m.hy, m.hz); return m;
}
// A normal of any length as a unit one, Q12. False for a face with no area.
GAME_CASE_ARM inline bool unit(const int64_t (&n)[3], int (&u)[3]) {
    int64_t m = 0; for (int64_t v : n) m |= v < 0 ? -v : v;
    if (!m) return false;
    int down = 0; while (m >> down > 0x3FFF) ++down;
    int up = 0; while (!down && m << up < 0x2000) ++up;
    uint32_t sum = 0; int part[3]; for (int i = 0; i < 3; ++i) { part[i] = int(down ? n[i] >> down : n[i] * (int64_t(1) << up)); sum += uint32_t(part[i] * part[i]); }
    uint32_t root = 0; for (uint32_t bit = 0x8000; bit; bit >>= 1) if (uint64_t(root | bit) * (root | bit) <= sum) root |= bit;
    for (int i = 0; i < 3; ++i) u[i] = int(GameCaseRaster::divide(int64_t(part[i]) * 4096, root));
    return true;
}
// How much light a face with this unit normal (Q12) takes, Q12: 4096 = as much as a cover seen square on.
GAME_CASE_ARM inline int taken(const Met &m, int nx, int ny, int nz) {
    const int d = std::max(0, (nx * m.lx + ny * m.ly + nz * m.lz) >> 12);
    return Ambient + (Diffuse * d) / 2819;
}
GAME_CASE_ARM inline int glint(const Met &m, int nx, int ny, int nz) {   // Q12, narrow: the 16th power
    int g = std::max(0, (nx * m.hx + ny * m.hy + nz * m.hz) >> 12);
    for (int i = 0; i < 4; ++i) g = g * g >> 12;
    return g;
}
// A plain face's colour in this pose: `colour` is its colour square on.
GAME_CASE_ARM inline uint16_t plastic(uint16_t colour, const Met &m, int nx, int ny, int nz, int gloss) {
    const int k = taken(m, nx, ny, nz), g = glint(m, nx, ny, nz) * gloss >> 12;
    auto part = [=](int at) { return std::clamp(((int(colour >> at & 31) * k + 2048) >> 12) + g, 0, 31); };
    return uint16_t(0x8000 | part(0) | part(5) << 5 | part(10) << 10);
}
// The soft streak on a clear sleeve: over the face p (corners clockwise from its top left, a picture of 128 x 128), a
// band leaning by `lean` texels, `half` texels to each side, white at most `peak`/32 in its middle.
GAME_CASE_ARM inline void sheen(const Point (&p)[4], int centre, int lean, int half, int peak, uint16_t *pixels, const uint8_t *alpha) {
    if (peak <= 0 || centre + half + std::abs(lean) < 0 || centre - half - std::abs(lean) > 127) return;
    auto along = [](const Point &a, const Point &b, int u, int &x, int &y) {   // the point u texels on from a, in perspective (u may lie past the ends)
        const int64_t w = int64_t(a.depth) * (127 - u) + int64_t(b.depth) * u;
        x = a.x + int(GameCaseRaster::divide(int64_t(b.x - a.x) * b.depth * u, w)); y = a.y + int(GameCaseRaster::divide(int64_t(b.y - a.y) * b.depth * u, w));
    };
    int tx, ty, bx, by, ex, ey;
    along(p[0], p[1], centre + lean, tx, ty); along(p[3], p[2], centre - lean, bx, by); along(p[0], p[1], centre + lean + half, ex, ey);
    const int wide = std::abs(ex - tx); if (wide < 128 || by - ty < 256) return;
    const int slope = int(GameCaseRaster::divide(int64_t(bx - tx) * 65536, by - ty));   // Q16 px a row
    const int fall = int(GameCaseRaster::divide(int64_t(4096) * 65536, wide));          // Q12 of the half width a pixel, Q8 over
    int minY = p[0].y, maxY = p[0].y; for (const auto &q : p) { minY = std::min(minY, q.y); maxY = std::max(maxY, q.y); }
    const int y0 = std::max(0, (minY + 127) >> 8), y1 = std::min(Height, (maxY + 127) >> 8);
    for (int y = y0; y < y1; ++y) {
        const int py = y * 256 + 128; int l = INT32_MAX, r = INT32_MIN;
        for (int e = 0; e < 4; ++e) {
            Point a = p[e], b = p[(e + 1) & 3]; if (a.y > b.y) std::swap(a, b);
            if (py < a.y || py >= b.y) continue;
            const int x = a.x + int(int64_t(b.x - a.x) * (py - a.y) / (b.y - a.y)); l = std::min(l, x); r = std::max(r, x);
        }
        if (l >= r) continue;
        const int mid = tx + int(int64_t(slope) * (py - ty) >> 16);
        const int x0 = std::max({0, (l + 127) >> 8, (mid - wide + 127) >> 8}), x1 = std::min({Width, (r + 127) >> 8, (mid + wide + 127) >> 8});
        for (int x = x0; x < x1; ++x) {
            if (alpha[y * Width + x] != 31) continue;
            const int t = 4096 - int(int64_t(std::abs(x * 256 + 128 - mid)) * fall >> 16);
            if (t <= 0) continue;
            const int soft = (t * t >> 12) * (3 * 4096 - 2 * t) >> 12;
            const int a = (soft * peak + 2048) >> 12; if (!a) continue;
            uint16_t &c = pixels[y * Width + x];
            const uint32_t m = (((c | uint32_t(c) << 16) & 0x03E07C1F) * uint32_t(32 - a) + 0x03E07C1Fu * uint32_t(a)) >> 5 & 0x03E07C1F;
            c = uint16_t(0x8000 | m | m >> 16);
        }
    }
}
}
