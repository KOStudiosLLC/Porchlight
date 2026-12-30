#pragma once
#include "stageCamera.h"
#include "stageOverhaul.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <type_traits>

// Host-only cost instrumentation. The ROM build never defines GAME_CASE_COST,
// so every hook expands to nothing and the shipped code is unchanged -
// proved by objdump in this packet's RESULT.md. The host cost tool uses them
// to count span work and to record a real frame's memory-access trace;
// tools/host-tests/case_raster uses GC_TRI and GC_SAMPLE to compare the
// texel every textured pixel reads with exact perspective.
#ifdef GAME_CASE_COST
#include "gameCaseCost.h"
#else
#define GC_COST(c, n)      ((void)0)
#define GC_READ(p, bytes)  ((void)0)
#define GC_WRITE(p, bytes) ((void)0)
#define GC_REGION(p, bytes, dsBase, name) ((void)0)
#define GC_TRI(...) ((void)0)
#define GC_SAMPLE(px, u, v) ((void)0)
#define GC_BLEND(px, shareU, shareV) ((void)0)
#endif

// Small fixed-point textured box renderer. No GPU ownership, allocation or I/O.
// The DS 3D engine stays on the bottom screen for the carousel.
namespace GameCaseRaster {
#ifdef __arm__
#define GAME_CASE_ARM __attribute__((target("arm")))
#else
#define GAME_CASE_ARM
#endif
// The span work lives in instruction tightly-coupled memory.
//
// The model for the 2x2 area blend said the frame would get 2.0% cheaper. The
// emulator then measured the renderer 7.3 to 10.6% MORE expensive than the
// build on the console. The model counts instructions and does not count the
// instruction cache, and that is where the difference is: specialising the span
// into four bodies took the raster code from 6,316 to 12,392 bytes, which no
// longer sits quietly in an 8 KB I-cache alongside everything else a frame
// touches. ITCM is 1 cycle, never misses, and had 17,616 bytes free against
// those 12,392 - measured from this project's own link map, not assumed.
//
// Moved: triangle() and shadow(), and the three lambdas GCC outlines out of
// triangle() (the two depth-width span bodies and their blend body). Those six
// symbols are the whole 12,392 bytes; blendRun() is inlined into them and comes
// along. Nothing else in the file moves.
//
// To put it back, build with -DGAME_CASE_NO_ITCM and the raster returns to
// ordinary main-RAM .text with no other change.
#if defined(__arm__) && !defined(GAME_CASE_NO_ITCM)
#define GAME_CASE_HOT __attribute__((target("arm"), section(".itcm"), noinline))
#else
#define GAME_CASE_HOT GAME_CASE_ARM
#endif
// What the overhaul's own way seldom needs (stageOverhaul.h): out of the 32 KB, which its rows take instead. Switched off, in it.
#if STAGE_OVERHAUL && defined(__arm__)
#define GAME_CASE_SELDOM __attribute__((target("arm"), noinline))
#else
#define GAME_CASE_SELDOM GAME_CASE_HOT
#endif
// Textured spans take the area-correct 2x2 texel blend (see triangle()), not a
// single nearest texel. Host tooling keys its sampler mirror off this.
#define GAME_CASE_AREA_SAMPLING 1
// Cost lever, in case a hardware measurement says the frame cannot afford the
// full fix: 2 filters both axes (removes the travelling vertical AND horizontal
// cuts), 1 filters u only (halves the added work, leaves the horizontal cuts),
// 0 restores the original single-nearest-texel read. Anything below 2 is a
// measured regression in quality - see this packet's RESULT.md.
#ifndef GAME_CASE_FILTER_AXES
#define GAME_CASE_FILTER_AXES 2
#endif
constexpr int Width = 192, Height = 152, Pixels = Width * Height;

// ------------------------------------------------------------ exact division
// The raster, the projection and the shadows divide 64-bit numbers several
// thousand times a frame (a Details frame with the tray opening: 5,131, 58% of
// them the three divisions of every projected vertex). The ARM9 has no divide
// instruction, and libgcc's __aeabi_ldivmod costs about 300-360 cycles a call
// on it (a C long division calling out for its leading-zero counts) - 1.5
// million cycles of that frame. divide() is the same division, the same result
// for every input - the quotient rounded toward zero, as C++'s / - in about
// 140 cycles, and a Divisor shared by three numerators (a projected vertex)
// takes about 250 for all three against about 1,060 (armsim, projection-shaped
// inputs):
//   1. |d| < 2^32 and the quotient fits 32 bits (every call in these files
//      that matters; anything else takes the compiler's own division);
//   2. the divisor normalised (CLZ) and its reciprocal 2^63/dn from a 256-entry
//      table and two Newton steps, always an under-estimate;
//   3. the quotient estimated from it - never above the true quotient, and at
//      most a few below - and then made exact: the remainder n - q*d is
//      computed and q stepped up while the remainder is still >= d. A
//      remainder out of range (never, by the bounds above) takes the
//      compiler's division instead.
// tools/host-tests/exact_divide_test.cpp checks it against / over edge cases,
// quotient boundaries, shared divisors and random divisions (121 million, all
// equal; run-exact-divide); the renderer's pictures are checked against the
// base, frame by frame, with it in place (run-render-identity).
// One copy of the division code, in ITCM, called from everywhere (inlined
// into every call site it took 4.4 KB of ITCM and 24 KB of main RAM).
#if defined(__arm__)
#define GAME_CASE_DIVIDE __attribute__((target("arm"), section(".itcm"), noinline))
#else
#define GAME_CASE_DIVIDE
#endif
struct ReciprocalTable {
    uint32_t y[256];   // floor(2^40 / (t + 1)) for t = 256..511: 2^63/dn from below, dn's top 9 bits = t
    constexpr ReciprocalTable() : y() { for (int t = 256; t < 512; ++t) y[t - 256] = uint32_t((uint64_t(1) << 40) / uint64_t(t + 1)); }
};
inline constexpr ReciprocalTable reciprocalTable{};
// A divisor, ready for divisions by it: for 1 <= |d| < 2^32 its reciprocal
// y ~ 2^63/dn (dn = |d| << s normalised into [2^31, 2^32)), always from below.
// Every result of operator() is n / d exactly, as C++ computes it.
struct Divisor {
    int64_t d; uint64_t y; uint32_t ud; int shift; bool fast;   // quotient estimate = (|n| * y) >> shift, shift = 63 - s - 32
    GAME_CASE_ARM explicit Divisor(int64_t divisor) { set(divisor); }
    GAME_CASE_DIVIDE void set(int64_t divisor) {
        d = divisor;
        const uint64_t u = divisor < 0 ? 0 - uint64_t(divisor) : uint64_t(divisor);
        fast = divisor != 0 && !(u >> 32);
        ud = uint32_t(u); y = 0; shift = 0;
        if (!fast) return;
        const int s = __builtin_clz(ud);
        const uint32_t dn = ud << s;                                  // 2^31 <= dn < 2^32
        uint64_t r = reciprocalTable.y[(dn >> 23) - 256];             // <= 2^63/dn, relative error < 2^-8
        for (int step = 0; step < 2; ++step) {                        // Newton, from below: r += r*(2^63 - dn*r)/2^63
            const uint64_t e = (uint64_t(1) << 63) - uint64_t(dn) * r;   // >= 0 (r from below); < 2^55, then < 2^40
            r += (r * (e >> 23)) >> 40;
        }
        y = r; shift = 31 - s;
    }
    // floor(n / |d|) for n < 2^63, if it fits 32 bits.
    GAME_CASE_ARM bool quotient(uint64_t n, uint32_t &q) const {
        if (!fast || (n >> 63) || (n >> 32) >= ud) return false;
        // n*y/2^(63-s) ~ n*2^s/dn = n/|d|, never above it. n*y is up to 96 bits: in two halves.
        const uint64_t hi = (n >> 32) * y, lo = (uint64_t(uint32_t(n)) * y) >> 32;
        const uint64_t est = (hi + lo) >> shift;
        if (est >> 32) return false;
        uint32_t qq = uint32_t(est);
        uint64_t rem = n - uint64_t(qq) * ud;
#ifndef GAME_CASE_MUTANT_NO_CORRECTION   // a deliberate mutant: the estimate taken as it is
        for (int k = 0; k < 8 && rem >= ud; ++k) { rem -= ud; ++qq; }   // at most 6 below, by the error bound
#else
        rem = 0;
#endif
        if (rem >= ud) return false;
        q = qq; return true;
    }
    GAME_CASE_DIVIDE int64_t operator()(int64_t n) const {
        const uint64_t un = n < 0 ? 0 - uint64_t(n) : uint64_t(n);
        uint32_t q;
        if (quotient(un, q)) return (n < 0) != (d < 0) ? -int64_t(q) : int64_t(q);
        return n / d;
    }
};
// floor(n / d) for 1 <= d < 2^32, n < 2^63: false if the quotient does not fit 32 bits.
GAME_CASE_ARM inline bool divideU32(uint64_t n, uint32_t d, uint32_t &q) { return Divisor(int64_t(d)).quotient(n, q); }
// n / d as C++ computes it for 64-bit n and d (d != 0): truncated toward zero.
GAME_CASE_ARM inline int64_t divide(int64_t n, int64_t d) { return Divisor(d)(n); }

// A longer product-view lens keeps near/far corners balanced without reducing
// the face's pixel size. The same camera is used for the case and its ground.
constexpr int CameraDistance = 1024, ProjectionScale = CameraDistance / 16;
constexpr int CenterY = 80, FloorY = 64;
constexpr int RestLift = 8 * 256;
struct Point { int x, y, u, v; int depth = 0; };
struct Pose { int sinYaw, cosYaw, sinTilt, cosTilt, scale; int lift = 0; int presence = 4096;
#if !NAV_SHARED_CAMERA
    StageCamera::Camera camera = StageCamera::profile(StageCamera::Kind::Case);
#endif
}; // Q12; lift is Q8 pixels
inline uint16_t rgb(int r, int g, int b) { return 0x8000 | r | g << 5 | b << 10; }
GAME_CASE_ARM inline uint16_t light(uint16_t c, int shade, int shine) {
    // Three separated 5-bit lanes: one multiply shades RGB together. Shine
    // blends toward white without overflowing a channel into its neighbour.
    constexpr uint32_t mask = 0x03E07C1F;
    const uint32_t lanes = (c | (uint32_t(c) << 16)) & mask;
    const unsigned factor = shade * (32 - shine) >> 5;
    const uint32_t lit = ((lanes * factor + mask * shine) >> 5) & mask;
    return 0x8000 | uint16_t(lit | (lit >> 16));
}
GAME_CASE_ARM inline Point project(int x, int y, int z, const Pose &p, int u, int v) {
    int rx = (x * p.cosYaw + z * p.sinYaw) >> 12;
    int rz = (-x * p.sinYaw + z * p.cosYaw) >> 12;
    int ry = (y * p.cosTilt - rz * p.sinTilt) >> 12;
    rz = (y * p.sinTilt + rz * p.cosTilt) >> 12;
    const int perspective = CameraDistance + rz;
    return {96 * 256 + (rx * p.scale * ProjectionScale / perspective),
            CenterY * 256 + int(int64_t(ry * 256 - p.lift) * p.scale * ProjectionScale / (perspective * 256)), u << 16, v << 16};
}

struct GroundPoint { int x, y; };
GAME_CASE_ARM inline int64_t turn(GroundPoint a, GroundPoint b, GroundPoint c) {
    return int64_t(b.x - a.x) * (c.y - a.y) - int64_t(b.y - a.y) * (c.x - a.x);
}

// A fixed light above and to the left casts the eight transformed corners onto
// a grounded plane. A soft convex footprint follows yaw, tilt, scale and hover
// for every control path; there is no separate looping shadow animation.
// `floorY` is how far below the corners' own origin the ground sits, in the
// same object-unit space as the corners; it defaults to the case's own FloorY
// so every existing call (the case, unchanged) is byte-for-byte identical. A
// caller whose corners live at a different scale from the case's (the top-
// screen objects render 1.5x larger, on a smaller silhouette) passes its own
// value so the projected floor lands on the visible canvas instead of past
// its bottom edge - see navObjectMotion.h's ShadowFloorY.
GAME_CASE_HOT inline void shadow(const Pose &p, uint16_t *pixels, uint8_t *alpha, const int (*corners)[3] = nullptr, int cornerCount = 8, int floorY = FloorY) {
    if (p.scale <= 0) return;
    GroundPoint points[16], hull[32];
    int count = 0, heightSum = 0;
    for (int corner=0;corner<std::clamp(cornerCount,0,16);++corner) {
        const int x=corners?corners[corner][0]:(corner&4?64:-64);
        const int y=corners?corners[corner][1]:(corner&2?57:-57);
        const int z=corners?corners[corner][2]:(corner&1?7:-7);
        const int rx = (x * p.cosYaw + z * p.sinYaw) >> 12;
        const int rz = (-x * p.sinYaw + z * p.cosYaw) >> 12;
        const int ry = (y * p.cosTilt - rz * p.sinTilt) >> 12;
        const int depth = (y * p.sinTilt + rz * p.cosTilt) >> 12;
        // Cast in object space, then use the case's own camera and scale.
        // Scaling a separately positioned screen-space shadow left it behind
        // on entrance/zoom and shifted its centre away from the case.
        const int floor = floorY * 256;
        const int aboveFloor = std::max(0, floor - (ry * 256 - p.lift));
        heightSum += aboveFloor;
        const int wx = rx * 256 + aboveFloor / 128;
        const int wz = depth * 256 + aboveFloor / 4;
        const int perspective = CameraDistance * 256 + wz;
        points[count++] = {96 * 256 + int(int64_t(wx) * p.scale * ProjectionScale / perspective),
                           CenterY * 256 + int(int64_t(floor) * p.scale * ProjectionScale / perspective)};
    }
    // Eight points: insertion sort and monotone hull avoid allocation.
    for (int i = 1; i < count; ++i) {
        const auto a = points[i]; int j = i;
        while (j && (points[j-1].x > a.x || (points[j-1].x == a.x && points[j-1].y > a.y))) {
            points[j] = points[j-1]; --j;
        }
        points[j] = a;
    }
    int n = 0;
    for (int i = 0; i < count; ++i) {
        while (n >= 2 && turn(hull[n-2], hull[n-1], points[i]) <= 0) --n;
        hull[n++] = points[i];
    }
    const int lower = n + 1;
    for (int i = count - 2; i >= 0; --i) {
        while (n >= lower && turn(hull[n-2], hull[n-1], points[i]) <= 0) --n;
        hull[n++] = points[i];
    }
    if (--n < 3) return;
    int left = Width * 256, right = 0, top = Height * 256, bottom = 0;
    int64_t twiceArea=0;
    struct Edge { int a, b, c; } edges[16];
    for (int i = 0; i < n; ++i) {
        const auto a = hull[i], b = hull[(i + 1) % n];
        left = std::min(left, a.x); right = std::max(right, a.x);
        top = std::min(top, a.y); bottom = std::max(bottom, a.y);
        twiceArea+=int64_t(a.x)*b.y-int64_t(a.y)*b.x;
        const int dx = b.x - a.x, dy = b.y - a.y;
        const int length = std::max(1, std::max(std::abs(dx), std::abs(dy)) + std::min(std::abs(dx), std::abs(dy)) / 2);
        // Approximate unit edge normals in Q8, divided only once per edge.
        edges[i] = {-dy * 256 / length, dx * 256 / length, 0};
        edges[i].c = -int((int64_t(edges[i].a) * a.x + int64_t(edges[i].b) * a.y) / 256);
    }
    // A tilted panel can align with the light and project to a subpixel-thin
    // footprint. Give that footprint continuous finite penumbra support before
    // filtering, otherwise its far half disappears between integer scanlines.
    // Broad closed-case footprints retain their original contour unchanged.
    const int thickness=int(twiceArea/(2*std::max(1,right-left)));
    const int support=p.scale*std::clamp(p.sinTilt,0,1280)/5120; // Q8 pixels
    const int penumbra=std::max(0,support-thickness)/2;
    top-=penumbra;bottom+=penumbra;
    for(int i=0;i<n;++i)edges[i].c+=std::abs(edges[i].b)*penumbra/256;
    // Camera zoom changes the footprint, not the light's strength. Multiplying
    // opacity by projected scale made frontal shadows round to zero when small.
    // Entrance/exit visibility is a separate value from the user's zoom.
    const int opacity = std::clamp(9 * 256 - p.lift / 2, 0, 9 * 256)
                      * std::clamp(p.presence, 0, 4096) / 4096;
    // A finite light softens the projected panel footprint in both axes.
    // Broad footprints need longer end falloff; height broadens both axes.
    // Blend adjacent triangular kernels in Q8 so zoom/height never switch
    // abruptly between integer blur radii.
    const int projectedHeight = int(int64_t(heightSum / count) * p.scale / 4096);
    const int radiusX = std::clamp(2*256 + (right-left)/32 + projectedHeight/16, 3*256, 12*256);
    const int radiusY = std::clamp(2*256 + projectedHeight/24, 3*256, 7*256);
    const int rx = radiusX/256, fx = radiusX%256;
    const int ry = radiusY/256, fy = radiusY%256;
    constexpr int maxX=13, padY=9;
    int integral[2*maxX+2] = {};
    int accumulatedA=0, accumulatedB=0;
    for(int i=-maxX;i<=maxX;++i) {
        accumulatedA += std::max(0,rx+1-std::abs(i));
        accumulatedB += std::max(0,rx+2-std::abs(i));
        integral[i+maxX+1] = 16*((256-fx)*accumulatedA/((rx+1)*(rx+1))
                                      +fx*accumulatedB/((rx+2)*(rx+2)));
    }
    const int x0=std::max(0,(left>>8)-rx-1), x1=std::min(Width,(right>>8)+rx+3);
    const int y0=std::max(0,(top>>8)-ry-1), y1=std::min(Height,(bottom>>8)+ry+3);
    if(x0>=x1 || y0>=y1)return;
    // Pixels are scratch coverage until this shadow is published below. The
    // caller draws opaque case geometry afterward. No extra image or row ring.
    for(int y=y0;y<y1;++y) {
        int spanLeft=-maxX, spanRight=Width+maxX;
        for(int e=0;e<n;++e) {
            const int a=edges[e].a, d=edges[e].b*y+edges[e].c;
            if(a>0)spanLeft=std::max(spanLeft,d<0?(-d+a-1)/a:-d/a);
            else if(a<0)spanRight=std::min(spanRight,d<0?-((-d-a-1)/-a):d/-a);
            else if(d<0)spanRight=spanLeft-1;
        }
        GC_COST(ShadowEdgeSetup, n);
        for(int x=x0;x<x1;++x) {
            GC_COST(ShadowRowPixels, 1); GC_WRITE(&pixels[y*Width+x], 2);
            pixels[y*Width+x]=spanLeft<=spanRight ?
                integral[std::clamp(spanRight-x+maxX+1,0,2*maxX+1)]
               -integral[std::clamp(spanLeft-x+maxX,0,2*maxX+1)] : 0;
        }
    }
    const int coefficientA=(256-fy)*256/((ry+1)*(ry+1));
    const int coefficientB=fy*256/((ry+2)*(ry+2));
    int prefix[Height+2*padY+1];
    for(int x=x0;x<x1;++x) {
        // The running sum is zero for the first padY entries (those k are above
        // the band) and constant for the last padY (below it), so only the
        // middle stretch has to touch the image at all. Splitting the three
        // stretches out of the loop leaves the same values in prefix[] and
        // halves this pass: the bounds test was being evaluated, and the loop
        // re-entered, for every padding entry of every column.
        memset(prefix,0,sizeof(int)*(padY+1));
        int running=0;
        for(int k=padY;k<padY+y1-y0;++k) {
            GC_COST(ShadowColPrefix, 1);
            GC_READ(&pixels[(k-padY+y0)*Width+x],2);
            running+=pixels[(k-padY+y0)*Width+x];
            prefix[k+1]=prefix[k]+running;
        }
        for(int k=padY+y1-y0;k<y1-y0+2*padY;++k) {
            GC_COST(ShadowColPrefix, 1);
            prefix[k+1]=prefix[k]+running;
        }
        for(int y=y0;y<y1;++y) {
            GC_COST(ShadowColPixels, 1);
            GC_WRITE(&pixels[y*Width+x],2); GC_WRITE(&alpha[y*Width+x],1);
            const int i=y-y0+padY;
            const int a=prefix[i+ry+1]-2*prefix[i]+prefix[i-ry-1];
            const int b=prefix[i+ry+2]-2*prefix[i]+prefix[i-ry-2];
            const int coverage=(a*coefficientA+b*coefficientB)>>16;
            pixels[y*Width+x]=rgb(0,0,0);
            alpha[y*Width+x]=(coverage*opacity+262144)>>20;
        }
    }
}

// The textured interior run: every pixel here is strictly inside the moulded
// 1-texel ring AND has already passed the depth test, so the loop carries
// neither a border test nor a depth test. Both removals are about registers,
// not about the instructions themselves: on ARM the 2x2 blend alone needs more
// live values than the register file holds, and each one that does not fit
// costs an extra load off the (DTCM, so 1-cycle) stack on every pixel. Taking
// the depth interpolator, its increment and the depth pointer out of this loop
// frees three registers and takes the spilled pixel pointer back into one.
// It is a free function rather than a lambda inside triangle() so that it gets
// the register file to itself, and so that the two things which vary can be
// template parameters instead of two more live registers:
//   TW    128 for a cover face, 0 for "read it from the argument" (the spine).
//   Mode  0 when shade is 32 and shine is 0 - which is exactly what the cover
//         art face is built with (gameCaseInteriorRaster.h casePanel passes
//         shade 32, and no caller passes any shine). The whole lighting step
//         is then the identity: (blended*32 + 0) >> 5 is blended, and blended
//         is already inside the lane mask. So one multiply, one mask and one
//         more live register leave the loop for free, for 98% of the textured
//         pixels in a frame. 1 keeps the shade multiply, 2 keeps shine too.
template <int TW, int Mode>
GAME_CASE_ARM inline void blendRun(int count, int u, int du, int v, int dv,
                                   const uint16_t *texture, int twArg,
                                   const unsigned char *weight, unsigned factor,
                                   uint32_t ambient, uint16_t *px) {
    constexpr uint32_t lanes = 0x03E07C1F;
    const int tw = TW ? TW : twArg;
    if (count <= 0) return;
    do {
        GC_COST(TexBlend, 1); GC_WRITE(px, 2); GC_SAMPLE(px, u, v);
        const uint16_t *texel = texture + (v >> 16) * tw + (u >> 16);
        GC_READ(&texel[0], 2); GC_READ(&texel[1], 2);
#if GAME_CASE_FILTER_AXES >= 2
        GC_READ(&texel[tw], 2); GC_READ(&texel[tw + 1], 2);
#endif
        // 5-bit weights that sum to exactly 32, so the three separated colour
        // lanes stay inside their own 10 bits during the blend. One 64-entry
        // table, not two 32-entry ones: two tables meant two base registers.
        // u and v are both strictly positive inside the ring, so a pair of
        // shifts reaches the table index in one addressing mode instead of
        // a shift, a mask and a separate add.
        const int shareU = weight[unsigned(u) << 16 >> 27];
#if GAME_CASE_FILTER_AXES >= 2
        const int shareV = weight[32 + (unsigned(v) << 16 >> 27)];
        GC_BLEND(px, shareU, shareV);
        const int lowRight = shareU * shareV >> 5, lowLeft = shareV - lowRight;
        const int topRight = shareU - lowRight, topLeft = 32 - shareU - lowLeft;
        const uint32_t topLeftLane = (texel[0] | uint32_t(texel[0]) << 16) & lanes;
        const uint32_t topRightLane = (texel[1] | uint32_t(texel[1]) << 16) & lanes;
        const uint32_t lowLeftLane = (texel[tw] | uint32_t(texel[tw]) << 16) & lanes;
        const uint32_t lowRightLane = (texel[tw + 1] | uint32_t(texel[tw + 1]) << 16) & lanes;
        const uint32_t blended = ((topLeftLane * unsigned(topLeft)
                                 + topRightLane * unsigned(topRight)
                                 + lowLeftLane * unsigned(lowLeft)
                                 + lowRightLane * unsigned(lowRight)) >> 5) & lanes;
#else
        const uint32_t topLeftLane = (texel[0] | uint32_t(texel[0]) << 16) & lanes;
        const uint32_t topRightLane = (texel[1] | uint32_t(texel[1]) << 16) & lanes;
        const uint32_t blended = ((topLeftLane * unsigned(32 - shareU)
                                 + topRightLane * unsigned(shareU)) >> 5) & lanes;
#endif
        const uint32_t lit = Mode == 0 ? blended
                           : Mode == 1 ? ((blended * factor) >> 5) & lanes
                                       : ((blended * factor + ambient) >> 5) & lanes;
        // The store keeps the low 16 bits, so the opaque bit goes in with the
        // lanes rather than after a separate 16-bit truncation.
        *px++ = uint16_t(0x8000u | lit | (lit >> 16));
        u += du; v += dv;
    } while (--count);
}
// ------------------------------------------------------------ ready-made lanes
// The blend above spends two instructions of every texel it reads (four a
// pixel) spreading the texel's 5-bit channels into the three lanes it
// multiplies, and the registers that takes cost it three reloads from the
// stack a pixel. A texture whose owner keeps a copy already spread -
// lanes[i] == (t[i] | t[i] << 16) & 0x03E07C1F, word for word - is read from
// that copy instead (blendRunLanes): the same four products of the same
// numbers, so the same pixel, in about two thirds of the time. One texture
// at a time registers here (gameCase.cpp: the case's cover art, front and
// back); a texture that is not registered is read as before.
#define GAME_CASE_LANES 1   // registerLanes()/lanesFor() exist (the host tools key off it)
struct LanesTexture { const uint16_t *pixels; const uint32_t *lanes; int count; };
// A function-local static for the reason spanTexture() gives below.
GAME_CASE_ARM inline LanesTexture &lanesRegistry() { static LanesTexture r; return r; }
GAME_CASE_ARM inline void registerLanes(const uint16_t *pixels, const uint32_t *lanes, int count) {
    LanesTexture &r = lanesRegistry(); r.pixels = lanes ? pixels : nullptr; r.lanes = lanes; r.count = lanes ? count : 0;
}
// The lanes copy of `texture`'s texels from `texture` on, or null.
GAME_CASE_ARM inline const uint32_t *lanesFor(const uint16_t *texture) {
    const LanesTexture &r = lanesRegistry();
    if (!texture || !r.lanes || texture < r.pixels || texture >= r.pixels + r.count) return nullptr;
    return r.lanes + (texture - r.pixels);
}
// A cover turned well away has several of its texels under each pixel, and two of them read of five is what makes it
// crawl: the picks change with every picture. So a cover carries copies of itself already narrowed to a half, a
// quarter, an eighth and a sixteenth (its height kept), side by side in one more 128 x 128 picture, each with its last
// column doubled so a blend at its end reads itself. draw() picks the one with about a texel to a pixel.
#ifndef GAME_CASE_NARROW
#define GAME_CASE_NARROW STAGE_OVERHAUL
#endif
constexpr int NarrowLevels = 4;
constexpr int narrowColumn(int level) { return level == 1 ? 0 : level == 2 ? 65 : level == 3 ? 98 : 115; }
struct NarrowTexture { const uint16_t *pixels[2]; const uint16_t *copy[2]; };
GAME_CASE_ARM inline NarrowTexture &narrowRegistry() { static NarrowTexture r; return r; }
GAME_CASE_ARM inline const uint16_t *narrowFor(const uint16_t *texture) {
    const NarrowTexture &r = narrowRegistry();
    for (int i = 0; i < 2; ++i) if (texture && r.pixels[i] == texture) return r.copy[i];
    return nullptr;
}
// Rows [y0, y1) of a cover's narrowed copies.
GAME_CASE_ARM inline void buildNarrow(const uint16_t *from, uint16_t *to, int y0 = 0, int y1 = 128) {
    for (int y = y0; y < y1; ++y) {
        const uint16_t *s = from + y * 128; uint16_t *d = to + y * 128;
        uint32_t row[128];   // three channels ten bits apart: sums of up to sixteen texels, exact
        for (int x = 0; x < 128; ++x) row[x] = (s[x] & 31u) | (s[x] >> 5 & 31u) << 10 | (s[x] >> 10 & 31u) << 20;
        for (int level = 1, n = 64; level <= NarrowLevels; ++level, n >>= 1) {
            uint16_t *out = d + narrowColumn(level); const uint32_t half = 0x00100401u * (1u << (level - 1));
            for (int x = 0; x < n; ++x) {
                row[x] = row[2 * x] + row[2 * x + 1]; const uint32_t v = row[x] + half;
                out[x] = uint16_t(0x8000 | (v >> level & 31) | (v >> (10 + level) & 31) << 5 | (v >> (20 + level) & 31) << 10);
            }
            out[n] = out[n - 1];
        }
    }
}
GAME_CASE_ARM inline uint32_t textureLanes(uint16_t c) { return (c | uint32_t(c) << 16) & 0x03E07C1Fu; }
#if GAME_CASE_FILTER_AXES >= 2
// blendRun<TW, 0>, reading the lanes copy: every texel's lanes are the ones
// blendRun computes from it, so every pixel is the one blendRun writes.
template <int TW>
GAME_CASE_ARM inline void blendRunLanes(int count, int u, int du, int v, int dv, const uint32_t *lanesTexture,
                                        const unsigned char *weight, uint16_t *px) {
    constexpr uint32_t lanes = 0x03E07C1F;
    if (count <= 0) return;
    do {
        GC_COST(TexBlend, 1); GC_WRITE(px, 2); GC_SAMPLE(px, u, v);
        const uint32_t *texel = lanesTexture + (v >> 16) * TW + (u >> 16);
        GC_READ(&texel[0], 4); GC_READ(&texel[1], 4); GC_READ(&texel[TW], 4); GC_READ(&texel[TW + 1], 4);
        const int shareU = weight[unsigned(u) << 16 >> 27];
        const int shareV = weight[32 + (unsigned(v) << 16 >> 27)];
        GC_BLEND(px, shareU, shareV);
        const int lowRight = shareU * shareV >> 5, lowLeft = shareV - lowRight;
        const int topRight = shareU - lowRight, topLeft = 32 - shareU - lowLeft;
        const uint32_t blended = ((texel[0] * unsigned(topLeft) + texel[1] * unsigned(topRight)
                                 + texel[TW] * unsigned(lowLeft) + texel[TW + 1] * unsigned(lowRight)) >> 5) & lanes;
        const uint32_t out = blended | (blended >> 16) | 0x8000u;   // the store keeps the low 16 bits
        *px++ = uint16_t(out);
        u += du; v += dv;
    } while (--count);
}
#endif
// ------------------------------------------------------ perspective-correct art
// Why the cover art warped. u and v used to be interpolated linearly in screen
// space across each of a face's two triangles. Under perspective they are not
// linear: a turned cover is nearer at one side than the other, so equal screen
// steps cover unequal distances on the card. Each triangle's straight-line
// guess is right at its own three corners and wrong in between, by a different
// amount on each side of the face's diagonal, so the art kinked along that
// diagonal - up to 6.5 texels, 3 px, in tools/host-tests/case_raster - and the
// kink slid up and down as the case turned. Both coordinates were affected;
// correcting only one would have left the other bending.
//
// What IS linear in screen space is u*q, v*q and q, where q is the reciprocal
// depth every vertex already carries (Point::depth, the value the depth buffer
// interpolates). u = (u*q)/q is exact. A divide per pixel would be exact and
// slow, so each textured span divides only at a few knots - its first pixel,
// every N-th screen column, and one past its last pixel - and the blend loop
// walks straight between them exactly as it always has. The straight walk is
// then off by at most N*N/4 * (dq/dx)/q pixels, and N (a power of two, 1..64)
// is chosen per triangle so that stays under 1/32 px: 16 or 32 for the cover
// at the resting three-quarter view, 8 at 45 degrees, 1-4 only on a face that
// is nearly edge-on and a few pixels wide. The knots sit on screen columns
// that are the same for every row, not relative to each span's own start, so
// what error is left is the same on every row and a straight line stays
// straight rather than jittering.
//
// 1/q is not a divide either. Every surface the case draws has q between
// about 14,700 and 18,600 (2^36 over a camera distance of 904..1144 units in
// Q12), so q is read straight from a table over the window 8192..32768 -
// 385 entries, interpolated linearly, good to 8 parts in a million - with
// no normalising step and every shift a constant. There is nothing to wait
// for and nothing shared with interrupts (the DS divider would be both), and
// a host build computes exactly what the console computes. A triangle that
// could put a knot outside the window keeps the affine walk (see
// perspectivePlanes); none of the case's does.
//
// Everything else is untouched: coverage, depth, the moulded ring, lighting,
// and the 2x2 area blend (whose per-triangle footprint is still the right
// size to within the few percent perspective changes it across a face; the
// host oracle counts the cut lines, and a per-pixel footprint measures no
// better).
struct PerspectiveTables {
    uint32_t reciprocal[385];   // round(2^31 / i), i = 128..512: 1/z for z = 2^21..2^23
    constexpr PerspectiveTables() : reciprocal() {
        for (int i = 128; i <= 512; ++i)
            reciprocal[i - 128] = uint32_t(((uint64_t(1) << 32) / uint64_t(i) + 1) >> 1);
    }
};
inline constexpr PerspectiveTables perspectiveTables{};
// u, v (Q16 texels) from z = Q8-scaled q in [2^21, 2^23) and U = (u>>8)*q,
// V = (v>>8)*q: z's top bits pick the table entry, its low 14 interpolate.
// A span's inner knots lie on pixels it covers, where z is the face's own;
// its first and last may lie past its ends, and on a sliver that is steep in
// depth that can leave the window, so those two are clamped into it.
GAME_CASE_ARM inline uint32_t knotDepth(uint32_t z) {
    return z < (1u << 21) ? (1u << 21) : z >= (1u << 23) ? (1u << 23) - 1 : z;
}
GAME_CASE_ARM inline void exactTexel(uint32_t z, int32_t U, int32_t V, int &u, int &v) {
    const uint32_t *t = perspectiveTables.reciprocal + ((z >> 14) - 128);
    const uint32_t f = z & 0x3FFF;
    const int32_t m = int32_t(t[0] - (((t[0] - t[1]) * f) >> 14));   // 2^54 / (z << 9)
    u = int((int64_t(U) * m) >> 29);
    v = int((int64_t(V) * m) >> 29);
}
// One textured span's texture coordinates, as straight pieces between knots:
// piece j starts at pixel base + j*len with the exact (u, v) there and steps
// (du, dv) per pixel. A perspective span's knots are the screen columns that
// are multiples of len (so the first may lie up to len-1 pixels left of the
// span, the last up to len pixels right of it); an affine span is one piece.
struct TexPiece { int u, du, v, dv; };
struct TexSpan {
    static constexpr int MaxPieces = Width + 2;
    int base, shift, len, count;   // trivially constructible: see spanTexture()
    TexPiece piece[MaxPieces];
    GAME_CASE_ARM int index(int x) const { return (x - base) >> shift; }
    GAME_CASE_ARM int start(int j) const { return base + j * len; }
    GAME_CASE_ARM int uAt(int x) const { const int j = index(x); return piece[j].u + piece[j].du * (x - start(j)); }
    GAME_CASE_ARM int vAt(int x) const { const int j = index(x); return piece[j].v + piece[j].dv * (x - start(j)); }
};
// One span at a time, in main RAM rather than on the small DTCM stack. A
// function-local static, not an inline variable: GCC refuses to place ITCM
// code that references an inline variable next to the rest of the raster
// ("section type conflict"). Trivially constructible, so no init guard.
GAME_CASE_ARM inline TexSpan &spanTexture() { static TexSpan span; return span; }
// Per textured triangle, once: u*q and v*q as planes over the screen - their
// values at pixel (0, top) and steps per whole pixel, wrapped to 32 bits (the
// sums are exact wherever the true value fits, which perspectivePlanes makes
// sure of at every knot) - and the knot spacing 2^shift. Runs a few dozen
// times a frame, so it stays in ordinary memory; only per-span and per-pixel
// work lives in ITCM. Returns false - keep the affine walk - for anything
// outside what the case ever draws: q outside 11000..24000, or coordinates
// that would not fit u*q in 31 bits.
struct PerspectivePlanes { uint32_t u, v; int32_t uX, uY, vX, vY; int shift; };
__attribute__((noinline)) GAME_CASE_ARM inline bool perspectivePlanes(const Point &a, const Point &b, const Point &c,
        int64_t area, int64_t depthX, int top, PerspectivePlanes &p) {
    const int qMin = std::min({a.depth, b.depth, c.depth}), qMax = std::max({a.depth, b.depth, c.depth});
    const int uvMax = std::max({std::abs(a.u), std::abs(b.u), std::abs(c.u), std::abs(a.v), std::abs(b.v), std::abs(c.v)}) >> 8;
    if (qMin < (STAGE_OVERHAUL ? 9000 : 11000) || qMax > 24000 || uvMax >= 32768 || !area) return false;
    const int64_t bx=int64_t(b.x)-a.x, by=int64_t(b.y)-a.y;
    const int64_t cx=int64_t(c.x)-a.x, cy=int64_t(c.y)-a.y;
    const int64_t ua=int64_t(a.u>>8)*a.depth, ub=int64_t(b.u>>8)*b.depth, uc=int64_t(c.u>>8)*c.depth;
    const int64_t va=int64_t(a.v>>8)*a.depth, vb=int64_t(b.v>>8)*b.depth, vc=int64_t(c.v>>8)*c.depth;
    // per whole pixel, like depthX/256
    const Divisor byArea(area);
    const int64_t uX=byArea(((ub-ua)*cy-(uc-ua)*by)*256), uY=byArea((bx*(uc-ua)-cx*(ub-ua))*256);
    const int64_t vX=byArea(((vb-va)*cy-(vc-va)*by)*256), vY=byArea((bx*(vc-va)-cx*(vb-va))*256);
    // A knot may sit up to 2^shift pixels along the row past a span's end,
    // and the edge walk's rounding can cover a pixel a fraction of one
    // outside the face, so u*q and v*q may run (2^shift + 1) steps along the
    // row past their largest values at the corners: keep that inside 31
    // bits. q's run over the same pixels stays within a quarter of the
    // face's nearest, so no knot's q leaves 8192..32768, the reciprocal
    // table's window. A sliver that breaks either at a knot every pixel
    // keeps the affine walk: the whole texture crosses it in under a pixel.
    const int64_t uMost = std::max({ua < 0 ? -ua : ua, ub < 0 ? -ub : ub, uc < 0 ? -uc : uc});
    const int64_t vMost = std::max({va < 0 ? -va : va, vb < 0 ? -vb : vb, vc < 0 ? -vc : vc});
    const int64_t uSteep = uX < 0 ? -uX : uX, vSteep = vX < 0 ? -vX : vX;
    const int64_t slope = depthX < 0 ? -depthX : depthX;
    constexpr int64_t Int32 = int64_t(1) << 31;
    auto fits = [&](int shift) {
        const int64_t reach = (int64_t(1) << shift) + 1;
        return uMost + uSteep * reach < Int32 && vMost + vSteep * reach < Int32 && slope * reach * 4 < int64_t(qMin) * 256;
    };
    if (!fits(0) || uY <= -Int32 || uY >= Int32 || vY <= -Int32 || vY >= Int32) return false;
    const int64_t dx = 128 - a.x, dy = int64_t(top) * 256 + 128 - a.y;
    p.u = uint32_t(ua + ((uX * dx + uY * dy) >> 8)); p.v = uint32_t(va + ((vX * dx + vY * dy) >> 8));
    p.uX = int32_t(uX); p.uY = int32_t(uY); p.vX = int32_t(vX); p.vY = int32_t(vY);
    // N*N/4 * |dq/dx|/q <= 1/32 px, i.e. N*N * 8|depthX| <= 256*qMin
    p.shift = 6;
    while (p.shift > 0 && ((int64_t(8) << (2 * p.shift)) * slope > int64_t(qMin) * 256 || !fits(p.shift))) --p.shift;
    return true;
}
// A triangle's constants and the span being drawn, for drawSpan() and
// blendPieces(): one pointer instead of a lambda closure rebuilt per span.
struct SpanJob {
    uint16_t *pixels; uint8_t *alpha; uint16_t *depthBuffer;
    const uint16_t *texture; const unsigned char *weight; const TexSpan *uv;
    const uint32_t *lanes;            // the texture's registered lanes copy, or null (lanesFor)
    int tw, mode; unsigned factor; uint32_t ambient;
    uint16_t solidColor, edgeColor;
    int row, x0, x1, xa, xb;          // this span: row offset, pixels, blended part
};
GAME_CASE_ARM inline void touchLines(const uint16_t *px, int count) {
#if defined(__arm__) && !defined(GAME_CASE_NO_TOUCH)
    const uint16_t *const end = px + count;
    for (const uint16_t *p = reinterpret_cast<const uint16_t *>(uintptr_t(px) & ~uintptr_t(31)); p < end; p += 16) { uint32_t got; asm volatile("ldr %0, [%1]" : "=r"(got) : "r"(p)); }
#else
    (void)px; (void)count;
#endif
}
// The same 2 x 2 blend, by the picture's columns. A flat face's row runs along a straight line in its picture (that is what
// perspective keeps), so v is known at every column from the run's two ends, and two neighbours on the screen share a
// column: each is blended downwards once, two at a time, and the run then only blends along it. The channels of two texels
// in one word come apart with one mask each, the greens swapped between them, and swap back after the blend.
#ifndef GAME_CASE_COLUMNS
#define GAME_CASE_COLUMNS STAGE_OVERHAUL   // 0: every pixel reads its four texels itself
#endif
GAME_CASE_HOT inline void columnsDown(const uint32_t *top, int v, int dv, const unsigned char *weightV, int pairs, uint32_t *out) {
    typedef uint32_t __attribute__((may_alias)) Pair;
    constexpr uint32_t lanes = 0x03E07C1F, half = 0x02004010, green = 0x03E00000;
    do {
        const Pair *const at = reinterpret_cast<const Pair *>(top + (v >> 16) * 64);   // 128 texels a row
        const uint32_t up = at[0], low = at[64];
        const uint32_t share = weightV[unsigned(v) << 16 >> 27];
        const uint32_t a = up & lanes, b = (up >> 16 | up << 16) & lanes;
        const uint32_t x = ((((low & lanes) - a) * share + (a << 5) + half) >> 5) & lanes;
        const uint32_t y = ((((low >> 16 | low << 16) & lanes) - b) * share + (b << 5) + half) >> 5 & lanes;
        const uint32_t swap = (x ^ y) & green;
        out[0] = x ^ swap; out[1] = y ^ swap;
        out += 2; ++top; v += dv;
    } while (--pairs);
}
// u: from the first column on. The face's shade (32ths) is in the weights: `right` holds the right column's share times it.
GAME_CASE_HOT inline void columnsAlong(uint16_t *px, int count, unsigned u, unsigned du, const uint32_t *columns, const unsigned char *right, unsigned shade) {
    constexpr uint32_t lanes = 0x03E07C1F, half = 0x02004010;
    const auto one = [&]() __attribute__((always_inline)) {
        const uint32_t *const c = columns + (u >> 16); const uint32_t a = c[0], b = c[1];
        const uint32_t m = ((b - a) * right[u << 16 >> 27] + (a * shade + half)) >> 5 & lanes;
        *px++ = uint16_t(m | m >> 16 | 0x8000u); u += du;
    };
    if (count & 1) one();
    for (count >>= 1; count; --count) { one(); one(); }
}
GAME_CASE_ARM inline void shadedWeights(unsigned char *weight, unsigned shade) { for (int i = 0; i < 32; ++i) weight[64 + i] = (unsigned char)((weight[i] * shade + 16) >> 5); }   // of the 96: along, down, along in this shade
// Pixels [xs, xe) that way; false: they lie too steeply in the picture, or read too few of its columns for it to pay.
GAME_CASE_HOT inline bool blendColumns(const SpanJob &s, int xs, int xe) {
    const TexSpan &ts = *s.uv; const int ua = ts.uAt(xs), va = ts.vAt(xs), ub = ts.uAt(xe - 1), vb = ts.vAt(xe - 1), wide = ub - ua, down = vb - va;
    const int first = (ua >> 16) & ~1, pairs = (((ub >> 16) + 1 - first) >> 1) + 1;
    constexpr int Most = 132;
    if (xe - xs < 8 || wide <= 0 || pairs > xe - xs + 4 || pairs * 2 > Most || std::abs(down) > wide >> 3 || uintptr_t(s.texture) & 2 || s.tw != 128) return false;
    const int slope = down * 256 / (wide >> 8);                         // Q16 rows a column (an eighth of a row at most: |down| < 2^21)
    int v = va + int(int64_t(slope) * (((first + 1) << 16) - ua) >> 16); // halfway between a pair's two columns
    const int last = v + slope * 2 * (pairs - 1), lowest = std::min(va, vb) >> 16, highest = std::max(va, vb) >> 16;
    if ((v >> 16) < lowest || (v >> 16) > highest || (last >> 16) < lowest || (last >> 16) > highest) return false;   // (it reads no row that the run itself does not)
    // On the stack: in the regular menu that is the 16 KB data memory, which costs no waiting and pushes nothing out of the
    // cache (528 bytes where 5.6 KB were free; the edges' own walk goes deeper: lanes/OE, 24 Dec 2026); in Home it is main memory.
    uint32_t lane[Most]; touchLines(reinterpret_cast<const uint16_t *>(lane), pairs * 4);
    columnsDown(reinterpret_cast<const uint32_t *>(s.texture + first), v, slope * 2, s.weight + 32, pairs, lane);
    const int j = ts.index(xs), k = xs - ts.start(j); const TexPiece *p = &ts.piece[j]; uint16_t *px = s.pixels + s.row + xs;
    int n = std::min(xe - xs, ts.len - k), u = p->u + p->du * k;
    touchLines(px, xe - xs);   // (after the picture's rows, which would push them out again)
    for (;;) {
        GC_COST(SubSpans, 1); GC_COST(TexBlend, n);
        columnsAlong(px, n, unsigned(u - (first << 16)), unsigned(p->du), lane, s.weight + 64, s.mode ? s.factor : 32);
        px += n; xs += n; if (xs >= xe) return true;
        ++p; u = p->u; n = std::min(xe - xs, ts.len);
    }
}
// Pixels [xs, xe) of the current span, one knot piece at a time, each through
// the unchanged blend loop.
GAME_CASE_SELDOM inline void blendPieces(const SpanJob &s, int xs, int xe) {
    if (xs >= xe) return;
    const TexSpan &ts = *s.uv;
    uint16_t *px = s.pixels + s.row + xs;
    // The data cache takes a line in only when it is read. Written unread, every pixel goes to main RAM on its own (36
    // cycles behind the write buffer), and each texel line the blend needs next waits for those writes to finish. One
    // read a line first, and sixteen pixels go back as one burst.
    touchLines(px, xe - xs);
    const uint16_t *const texture = s.texture;
    const unsigned char *const weight = s.weight;
    const int tw = s.tw, mode = s.mode, len = ts.len;
    const unsigned factor = s.factor; const uint32_t ambient = s.ambient;
    // Only the first piece starts part-way in; every later one starts at its
    // own knot, so moving on is four loads.
    const int j = ts.index(xs), k = xs - ts.start(j);
    const TexPiece *p = &ts.piece[j];
    int n = std::min(xe - xs, len - k), u = p->u + p->du * k, v = p->v + p->dv * k;
#if GAME_CASE_FILTER_AXES >= 2
    if (s.lanes && tw == 128 && mode == 0) {
        // The cover art with its lanes copy registered (lanesFor).
        const uint32_t *const lanesTexture = s.lanes;
        for (;;) {
            GC_COST(SubSpans, 1);
            blendRunLanes<128>(n, u, p->du, v, p->dv, lanesTexture, weight, px);
            px += n; xs += n;
            if (xs >= xe) return;
            ++p; u = p->u; v = p->v; n = std::min(xe - xs, len);
        }
    }
#endif
    if (tw == 128 && mode == 0) {
        // The cover art, which is nearly every textured pixel: its own piece
        // loop, so the blend below keeps the register file it had before
        // there were pieces (the texture pointer stays out of the stack).
        for (;;) {
            GC_COST(SubSpans, 1);
            blendRun<128,0>(n, u, p->du, v, p->dv, texture, 128, weight, 32, 0, px);
            px += n; xs += n;
            if (xs >= xe) return;
            ++p; u = p->u; v = p->v; n = std::min(xe - xs, len);
        }
    }
    for (;;) {
        const int du = p->du, dv = p->dv;
        GC_COST(SubSpans, 1);
        if (tw == 128) {
            if (mode == 1)      blendRun<128,1>(n, u, du, v, dv, texture, tw, weight, factor, ambient, px);
            else                blendRun<128,2>(n, u, du, v, dv, texture, tw, weight, factor, ambient, px);
        } else {
            if (mode == 0)      blendRun<0,0>(n, u, du, v, dv, texture, tw, weight, factor, ambient, px);
            else if (mode == 1) blendRun<0,1>(n, u, du, v, dv, texture, tw, weight, factor, ambient, px);
            else                blendRun<0,2>(n, u, du, v, dv, texture, tw, weight, factor, ambient, px);
        }
        px += n; xs += n;
        if (xs >= xe) return;
        ++p; u = p->u; v = p->v; n = std::min(xe - xs, len);
    }
}
GAME_CASE_ARM inline __attribute__((always_inline)) void blendSpan(const SpanJob &s, int xs, int xe) {
    if (xs >= xe) return;
    // (With a depth buffer, the open case, the four texels are cheaper: its halves of faces give many short runs. lanes/OE, 24 Dec 2026: 0.7 ms a picture.)
    if constexpr (GAME_CASE_COLUMNS) if (s.mode < 2 && !s.depthBuffer && blendColumns(s, xs, xe)) return;
    blendPieces(s, xs, xe);
}
// One span: coverage, then a solid run, or the moulded ring at both ends,
// the depth pass and the blend. Specialised on the depth ramp's width rather
// than branching on it per pixel.
template <class Depth>
GAME_CASE_ARM inline __attribute__((always_inline)) void drawSpanOf(const SpanJob &s, Depth z, Depth dz) {
    const int row = s.row, x0 = s.x0, x1 = s.x1;
    uint16_t *const pixels = s.pixels, *const depthBuffer = s.depthBuffer;
    // Every pixel of this span ends up fully covered, so the coverage
    // byte is a run, not a per-pixel store. The pixels the depth test
    // rejects are already 31: the depth buffer is cleared to zero each
    // frame and only ever written together with alpha=31, so a
    // non-zero depth at a pixel means some earlier triangle covered
    // it. That turns two instructions and a live pointer per pixel
    // into one short memset per span.
    // Most spans of the case's thin faces (its shoulders, edges and spine) are
    // one to a few pixels: stored here rather than through a call to memset,
    // which costs more than the run itself at that size.
    // (The empty asm keeps GCC from turning the loop back into that call.)
    if (x1 - x0 < 16) {
        uint8_t *a = s.alpha + row + x0;
        for (int n = x1 - x0; n > 0; --n) { *a++ = 31;
#ifdef __arm__
            asm("" : "+r"(a));
#endif
        }
    } else memset(s.alpha + row + x0, 31, size_t(x1 - x0));
    GC_COST(AlphaRunBytes, x1 - x0);
    if (!s.texture) {
        // Plain moulded surfaces need the same coverage, but no UV work.
        // Light once per triangle; preserve opaque coverage over the shadow.
        const uint16_t solidColor = s.solidColor;
        uint16_t *px = pixels + row + x0;
        if (!depthBuffer) {   // the closed case: a plain run, two pixels a word
            typedef uint32_t __attribute__((may_alias)) Pair;
            int n = x1 - x0;
            GC_COST(SolidPixels, n); GC_COST(SolidDrawn, n);
#ifdef GAME_CASE_COST
            for (int k = 0; k < n; ++k) GC_WRITE(px + k, 2);
#endif
            if (uintptr_t(px) & 2) { *px++ = solidColor; --n; }
            const uint32_t colorPair = solidColor | uint32_t(solidColor) << 16;
            for (; n >= 2; n -= 2, px += 2) *reinterpret_cast<Pair *>(px) = colorPair;
            if (n) *px = solidColor;
            return;
        }
        if constexpr (std::is_same_v<Depth,int32_t>) {
            // Two pixels a word where the pixel and the depth line up alike:
            // both depths read at once and, when both pass (every pair but
            // the rare rejection), both depths and both pixels written at
            // once - the values one at a time writes (lane/renderer-speed).
            // A pair with a rejection, and an odd pixel at either end, go one
            // at a time.
            uint16_t *db = depthBuffer + row + x0, *const dbEnd = depthBuffer + row + x1;
            if (depthBuffer && !((uintptr_t(px) ^ uintptr_t(db)) & 2)) {
                typedef uint32_t __attribute__((may_alias)) Pair;
                const uint32_t colorPair = solidColor | uint32_t(solidColor) << 16;
                auto one = [&]() {
                    GC_COST(SolidPixels, 1);
                    const unsigned d = unsigned(z) >> 8;
                    GC_READ(db, 2);
                    if (d < *db) { GC_COST(SolidDepthFail, 1); }
                    else { GC_WRITE(db, 2); *db = uint16_t(d); GC_COST(SolidDrawn, 1); GC_WRITE(px, 2); *px = solidColor; }
                    ++db; ++px; z += dz;
                };
                if ((uintptr_t(db) & 2) && db < dbEnd) one();
                while (db + 2 <= dbEnd) {
                    const unsigned d0 = unsigned(z) >> 8, d1 = unsigned(z + dz) >> 8;
                    const uint32_t pair = *reinterpret_cast<const Pair *>(db);
                    if (d0 >= (pair & 0xFFFFu) && d1 >= (pair >> 16)) {
                        GC_COST(SolidPixels, 2); GC_COST(SolidDrawn, 2);
                        GC_READ(db, 4); GC_WRITE(db, 4); GC_WRITE(px, 4);
                        *reinterpret_cast<Pair *>(db) = d0 | (d1 << 16);
                        *reinterpret_cast<Pair *>(px) = colorPair;
                        db += 2; px += 2; z += dz + dz;
                        continue;
                    }
                    one(); one();
                }
                if (db < dbEnd) one();
                return;
            }
        }
        for (int x = x0; x < x1; ++x, ++px, z += dz) {
            GC_COST(SolidPixels, 1);
            if (depthBuffer) {
                unsigned d;
                if constexpr (std::is_same_v<Depth,int32_t>) d=unsigned(z) >> 8;
                else d=unsigned(std::clamp<int64_t>(z >> 8,0,65535));
                GC_READ(&depthBuffer[row + x], 2);
                if (d < depthBuffer[row + x]) { GC_COST(SolidDepthFail, 1); continue; }
                GC_WRITE(&depthBuffer[row + x], 2);
                depthBuffer[row + x] = uint16_t(d);
            }
            GC_COST(SolidDrawn, 1);
            GC_WRITE(px, 2);
            *px = solidColor;
        }
        return;
    }
    // Area-correct 2x2 sampling (see blendRun). `weight` is the share of a
    // pixel that falls in the NEXT texel, so a pixel lying wholly inside one
    // texel still reads that one texel exactly and only the pixels straddling
    // a texel boundary are blended - and those are exactly the columns and
    // rows where taking the single nearest texel used to drop a line of the
    // art and slide the rest of it by one texel. The cover is 128 texels
    // across about 116 screen pixels and 128 down about 110, so both axes
    // resample and both produced travelling cuts; filtering one axis only
    // would leave the other's.
    const int xa = s.xa, xb = s.xb;
    // Both ends: moulded edge colour, depth-tested exactly as before.
    const uint16_t edgeColor = s.edgeColor;
    auto edgeRun = [&](int xs, int xe) {
        Depth zz = Depth(z + dz * (xs - x0));
        uint16_t *px = pixels + row + xs;
        for (int x = xs; x < xe; ++x, ++px, zz += dz) {
            GC_COST(TexPixels, 1);
            if (depthBuffer) {
                unsigned d;
                if constexpr (std::is_same_v<Depth,int32_t>) d=unsigned(zz) >> 8;
                else d=unsigned(std::clamp<int64_t>(zz >> 8,0,65535));
                GC_READ(&depthBuffer[row + x], 2);
                if (d < depthBuffer[row + x]) { GC_COST(TexDepthFail, 1); continue; }
                GC_WRITE(&depthBuffer[row + x], 2);
                depthBuffer[row + x] = uint16_t(d);
            }
            GC_COST(TexEdge, 1); GC_WRITE(px, 2);
            GC_SAMPLE(px, s.uv->uAt(x), s.uv->vAt(x));
            *px = edgeColor;
        }
    };
    edgeRun(x0, xa);
    edgeRun(xb, x1);
    // The depth test and the blend are two passes over the same run,
    // not one. Almost nothing ever fails this test on the closed case -
    // the faces are drawn back to front and measured rejections are
    // 0.00 per frame at the presentation poses, 0.18 over the whole
    // rotation - so the depth pass is a short, register-light walk that
    // writes the buffer and hands the blend loop maximal runs of pixels
    // it may draw without asking again. The split is what lets the
    // blend loop keep its pixel pointer in a register.
    if (!depthBuffer) { GC_COST(TexPixels, xb - xa); blendSpan(s, xa, xb); return; }
    Depth zz = Depth(z + dz * (xa - x0));
    // Walk pointers, not an x index: x is only needed to close a
    // run, and a run only ever closes when the depth test rejects
    // a pixel, which is measured at 0.00 per frame at the
    // presentation poses. Keeping the index out of the loop takes
    // two instructions off every textured pixel in the frame.
    uint16_t *const base = depthBuffer + row;
    uint16_t *db = base + xa, *const dbEnd = base + xb, *runStart = db;
    if constexpr (std::is_same_v<Depth,int32_t>) {
        // Two pixels a word: both depths read, and when both pass (every pair
        // but the rare rejection) both written, in one load and one store -
        // the same values as one at a time (lane/renderer-speed). A pair with
        // a rejection, and an odd pixel at either end, go one at a time.
        typedef uint32_t __attribute__((may_alias)) DepthPair;
        auto one = [&]() {
            GC_COST(TexPixels, 1);
            const unsigned d = unsigned(zz) >> 8;
            GC_READ(db, 2);
            if (d < *db) {
                GC_COST(TexDepthFail, 1);
                blendSpan(s, int(runStart - base), int(db - base)); runStart = db + 1;
            } else { GC_WRITE(db, 2); *db = uint16_t(d); }
            ++db; zz += dz;
        };
        if ((uintptr_t(db) & 2) && db < dbEnd) one();
        while (db + 2 <= dbEnd) {
            const unsigned d0 = unsigned(zz) >> 8, d1 = unsigned(zz + dz) >> 8;
            const uint32_t pair = *reinterpret_cast<const DepthPair *>(db);
            if (d0 >= (pair & 0xFFFFu) && d1 >= (pair >> 16)) {
                GC_COST(TexPixels, 2); GC_READ(db, 4); GC_WRITE(db, 4);
                *reinterpret_cast<DepthPair *>(db) = d0 | (d1 << 16);
                db += 2; zz += dz + dz;
                continue;
            }
            one(); one();
        }
        if (db < dbEnd) one();
    } else {
        for (; db < dbEnd; ++db, zz += dz) {
            GC_COST(TexPixels, 1);
            const unsigned d = unsigned(std::clamp<int64_t>(zz >> 8, 0, 65535));
            GC_READ(db, 2);
            if (d < *db) {
                GC_COST(TexDepthFail, 1);
                blendSpan(s, int(runStart - base), int(db - base)); runStart = db + 1; continue;
            }
            GC_WRITE(db, 2);
            *db = uint16_t(d);
        }
    }
    blendSpan(s, int(runStart - base), xb);
}
GAME_CASE_HOT inline void drawSpanNarrow(const SpanJob &s, int32_t z, int32_t dz) { drawSpanOf<int32_t>(s, z, dz); }
GAME_CASE_SELDOM inline void drawSpanWide(const SpanJob &s, int64_t z, int64_t dz) { drawSpanOf<int64_t>(s, z, dz); }   // a face nearly edge on: its depths pass 32 bits
template <class Depth> GAME_CASE_ARM inline __attribute__((always_inline)) void drawSpan(const SpanJob &s, Depth z, Depth dz) {
    if constexpr (std::is_same_v<Depth, int32_t>) drawSpanNarrow(s, z, dz); else drawSpanWide(s, z, dz);
}
// Where an edge from its upper end p to q crosses the rows, in 1/65536 px: its step a row, its place on a row, and the
// first pixel whose centre lies at or past that place.
// (Switched off, the step is cut to 1/256 px, as it was.)
GAME_CASE_ARM inline int64_t edgeSlope(const Point &p, const Point &q) {
    if constexpr (!STAGE_OVERHAUL) return divide(int64_t(q.x - p.x) * 256, q.y - p.y) * 256;
    return divide(int64_t(q.x - p.x) * 65536, q.y - p.y);
}
GAME_CASE_ARM inline int edgeStep(int64_t slope) { return int(std::clamp<int64_t>(slope, -(int64_t(1) << 30), int64_t(1) << 30)); }   // (steeper than that: it is over within its first row)
GAME_CASE_ARM inline int edgeAt(const Point &p, int64_t slope, int row) {
    if constexpr (!STAGE_OVERHAUL) return (p.x + int((slope / 256) * (row * 256 + 128 - p.y) >> 8)) * 256;
    return int(std::clamp<int64_t>(int64_t(p.x) * 256 + slope * (row * 256 + 128 - p.y) / 256, -(int64_t(1) << 29), int64_t(1) << 29));
}
GAME_CASE_ARM inline int edgePixel(int at) { return (at + 0x7FFF) >> 16; }
GAME_CASE_HOT inline void triangle(Point a, Point b, Point c, const uint16_t *texture, int tw, int th,
                     int shade, int shine, uint16_t *pixels, uint8_t *alpha, uint16_t solid=rgb(5,5,6), uint16_t *depthBuffer=nullptr, int narrow=0) {   // narrow: which of the copies (texture is theirs, u still the cover's)
    // Reciprocal depth is affine in screen space. Derive Q8 depth per pixel
    // once; the scanline loop only adds it. Larger values are nearer.
    int64_t depthX=0, depthY=0;
    GC_COST(TriCalls, 1);
    GC_TRI(a, b, c, texture, tw, th, shade, shine);
    // Samples are at pixel centres, just like the x span below. Ceil(vertex)
    // skipped a covered scanline at shared horizontal edges and opened cracks.
    const int top = std::max(0, (std::min({a.y, b.y, c.y}) + 127) >> 8);
    const int bottom = std::min(Height, (std::max({a.y, b.y, c.y}) + 127) >> 8);
    // No row centre inside it: nothing below can draw a pixel, so none of the
    // set-up is needed (the open case's small parts: most never reach a row).
    if (top >= bottom) return;
    // Blend weights for the textured span: 32 per axis, indexed by the top five
    // fractional bits of u or v, holding the share of a pixel that falls in the
    // NEXT texel. The texel footprint of a pixel is nearly constant across a
    // triangle, so these are built once here rather than per pixel, which also
    // keeps the span loop free of a clamp and a multiply. A pixel's footprint
    // is its extent along BOTH screen axes: the cover's rows carry most of v,
    // but v still drifts about five texels across one scanline because the
    // panel is tilted, so neither axis may be read from its own step alone.
    // Under magnification the weights saturate to 0 or 32, so a zoomed face
    // still reads one texel at a time instead of turning soft.
    if (narrow) for (Point *q : {&a, &b, &c}) q->u = (q->u >> narrow) + (narrowColumn(narrow) << 16);
    unsigned char weight[96];
    // Perspective: u*q and v*q as planes over the screen (see the comment
    // above PerspectiveTables).
    bool perspective = false;
    PerspectivePlanes plane;
    // Without a depth buffer (the closed case) a picture still follows its depths, for its perspective.
    const bool deep = depthBuffer || (STAGE_OVERHAUL && texture && a.depth);
    if (deep || texture) {
        const int64_t bx=int64_t(b.x)-a.x, by=int64_t(b.y)-a.y;
        const int64_t cx=int64_t(c.x)-a.x, cy=int64_t(c.y)-a.y;
        const int64_t area=bx*cy-by*cx;
        if (!area) return;
        const Divisor byArea(area);   // every plane over the triangle divides by it: one reciprocal
        if (deep) {
            depthX=byArea(((int64_t(b.depth)-a.depth)*cy-(int64_t(c.depth)-a.depth)*by)*65536);
            depthY=byArea((bx*(int64_t(c.depth)-a.depth)-cx*(int64_t(b.depth)-a.depth))*65536);
        }
        if (texture) {
            const int64_t bu=int64_t(b.u)-a.u, cu=int64_t(c.u)-a.u;
            const int64_t bv=int64_t(b.v)-a.v, cv=int64_t(c.v)-a.v;
            // Q16 texels per whole screen pixel; screen coordinates are Q8.
            const int64_t ux=byArea((bu*cy-cu*by)*256), uy=byArea((bx*cu-cx*bu)*256);
            const int64_t vx=byArea((bv*cy-cv*by)*256), vy=byArea((bx*cv-cx*bv)*256);
            const int64_t footU=(ux<0?-ux:ux)+(uy<0?-uy:uy), footV=(vx<0?-vx:vx)+(vy<0?-vy:vy);
            // A wider footprint spreads the transition over more of the pixel;
            // a narrower one collapses it, which is what keeps magnified art
            // reading one texel at a time instead of a blur.
            const int64_t scaleU = footU ? std::min<int64_t>(int64_t(1)<<20, divide(int64_t(32)<<20, footU)) : (int64_t(1)<<20);
            const int64_t scaleV = footV ? std::min<int64_t>(int64_t(1)<<20, divide(int64_t(32)<<20, footV)) : (int64_t(1)<<20);
            for (int i = 0; i < 32; ++i) {
                const int64_t centre = int64_t(i) * 2048 + 1024 - 32768;   // Q16 offset from the texel centre
                weight[i] = (unsigned char)std::clamp<int64_t>(16 + (centre * scaleU >> 20), 0, 32);
                weight[32 + i] = (unsigned char)std::clamp<int64_t>(16 + (centre * scaleV >> 20), 0, 32);
            }
            if constexpr (GAME_CASE_COLUMNS) shadedWeights(weight, unsigned(shade));
            // Every surface the case draws carries q = 2^36/camera, about
            // 2^14, and a depth buffer; perspectivePlanes() says when not.
            perspective = deep && perspectivePlanes(a, b, c, area, depthX, top, plane);
            if (perspective) GC_COST(TexTriangles, 1);
        }
    }
    const bool affine = texture && !perspective;
    TexSpan &spanUV = spanTexture();
    const unsigned factor = shade * (32 - shine) >> 5;
    SpanJob job{pixels, alpha, depthBuffer, texture, weight, &spanUV, texture ? lanesFor(texture) : nullptr, tw,
                shine ? 2 : factor == 32 ? 0 : 1, factor, 0x03E07C1Fu * unsigned(shine),
                uint16_t(texture ? 0 : light(solid, shade, shine)), light(rgb(4, 4, 5), shade, shine), 0, 0, 0, 0, 0};
    // The moulded 1-texel ring, as the Q16 range of u and v that is art. A
    // perspective span tests it 1/256 texel inside its true edge: rounding
    // can make a knot's u a few 1/65536 texel non-monotonic where u barely
    // changes along a row, and this margin keeps every pixel between the two
    // ends inside the art regardless. An affine span is exactly linear and
    // keeps the exact edge.
    const int margin = perspective ? 256 : 0, low = 65536 + margin;
    const unsigned uInner = unsigned(std::max(0, ((tw - 2) << 16 >> narrow) - 2 * margin));   // 0: no art inside
    const int lowU = narrow ? (narrowColumn(narrow) << 16) + (65536 >> narrow) + margin : low;
    const unsigned vInner = unsigned(std::max(0, ((th - 2) << 16) - 2 * margin));
    const Point points[] = {a, b, c};
    struct Edge { Point p, q; int64_t dx; int du, dv; } edges[3];
    for (int e = 0; e < 3; ++e) {
        Point p = points[e], q = points[(e + 1) % 3];
        if (p.y > q.y) std::swap(p, q);
        const int dy = q.y - p.y;
        // Set up each edge once, rather than doing long division for every
        // scanline. x is walked in 1/65536 px, by the very numbers the edge pass
        // walks (edgeSlope, edgeAt): a slope cut to 1/256 px a row ended a long
        // upright edge up to 0.4 px from its own corner.
        const Divisor byDy(dy ? dy : 1);
        edges[e] = {p, q, dy ? edgeSlope(p, q) : 0,
            affine && dy ? int(byDy(int64_t(q.u - p.u) * 256)) : 0,
            affine && dy ? int(byDy(int64_t(q.v - p.v) * 256)) : 0};
    }
    // Each edge's rows, once (lane/renderer-speed): the rows whose centre py
    // has p.y <= py < q.y - the test the loop used to make per row and per
    // edge - as [edgeFirst, edgeEnd), ceilings taken exactly in integers.
    int edgeFirst[3], edgeEnd[3];
    for (int e = 0; e < 3; ++e) { edgeFirst[e] = (edges[e].p.y - 128 + 255) >> 8; edgeEnd[e] = (edges[e].q.y - 128 + 255) >> 8; }
    // Whether every span can take drawSpan<int32_t>. The depth a span walks
    // stays within one of the plane through the triangle's depths, and over
    // the rows and the columns its spans can reach (one past the last, which
    // the walk's final step lands on) that plane is largest and smallest at
    // the corners; a margin of two covers the rounding. Then the per-span test
    // below would say "narrow" for every span, and it is skipped. When this
    // cannot be shown, each span is tested as before. Both paths draw the same
    // pixels whenever the narrow one may be taken.
    //
    // smallPlanes: the depth steps within 2^30 and the first corner within
    // 2^24 of the origin, so that every depth product below - a step times
    // a pixel centre's offset from that corner, under 2^25 - is one
    // 32 x 32 -> 64-bit multiply: the same number the 64-bit product gives
    // (lane/renderer-speed). allNarrow is only worked out for these.
    const bool smallPlanes = deep && depthX >= -(int64_t(1) << 30) && depthX <= (int64_t(1) << 30)
        && depthY >= -(int64_t(1) << 30) && depthY <= (int64_t(1) << 30)
        && a.x >= -(1 << 24) && a.x <= (1 << 24) && a.y >= -(1 << 24) && a.y <= (1 << 24);
    const int32_t depthX32 = int32_t(depthX), depthY32 = int32_t(depthY);   // exact when smallPlanes
    bool allNarrow = false;
    if (smallPlanes) {
        // A crossing can round a unit past its edge's ends: a column of slack
        // each side.
        const int colMin = std::max(0, ((std::min({a.x, b.x, c.x}) + 127) >> 8) - 1);
        const int colMax = std::min(Width, ((std::max({a.x, b.x, c.x}) + 127) >> 8) + 1);
        int64_t lo = INT64_MAX, hi = INT64_MIN;
        for (int corner = 0; corner < 4; ++corner) {
            const int cx = corner & 1 ? colMax : colMin, cy = corner & 2 ? bottom - 1 : top;
            const int64_t d = int64_t(a.depth) * 256 + (int64_t(depthX32) * (cx * 256 + 128 - a.x) + int64_t(depthY32) * (cy * 256 + 128 - a.y)) / 256;
            lo = std::min(lo, d); hi = std::max(hi, d);
        }
        allNarrow = lo >= 2 && hi <= 0xFFFFFF - 2;
    }
    // The rows come in bands, split where an edge starts or ends; over a band
    // the same edges are active, and the first two of them in edge order give
    // every row its two crossings from the same formula as when each row
    // tested all three edges. A band's first row takes that formula,
    // p.x + (dx * (py - p.y) >> 8); each row after it is dx further on,
    // exactly: py grows by 256, so the product grows by dx * 256, and adding
    // a multiple of 256 before the shift by 8 adds that multiple over 256
    // after it (lane/renderer-speed).
    const Edge *edgeA = nullptr, *edgeB = nullptr;
    int xA = 0, xB = 0, dxA = 0, dxB = 0;
    int nextChange = top;
    for (int y = top; y < bottom; ++y, xA += dxA, xB += dxB) {
        GC_COST(Scanlines, 1);
        const int py = y * 256 + 128;
        if (y == nextChange) {
            nextChange = bottom; edgeA = edgeB = nullptr;
            for (int e = 0; e < 3; ++e) {
                if (edgeFirst[e] <= y && y < edgeEnd[e]) { if (!edgeA) edgeA = &edges[e]; else if (!edgeB) edgeB = &edges[e]; }
                if (edgeFirst[e] > y) nextChange = std::min(nextChange, edgeFirst[e]);
                if (edgeEnd[e] > y) nextChange = std::min(nextChange, edgeEnd[e]);
            }
            if (edgeB) {
                xA = edgeAt(edgeA->p, edgeA->dx, y); dxA = edgeStep(edgeA->dx);
                xB = edgeAt(edgeB->p, edgeB->dx, y); dxB = edgeStep(edgeB->dx);
            }
        }
        if (!edgeB) continue;   // fewer than two edges on this row: no span
        // The span's two ends, left then right: x, and u and v for the affine walk.
        int lx = xA, rx = xB, lu = 0, lv = 0, ru = 0, rv = 0;
        if (affine) {
            const int dyA = py - edgeA->p.y, dyB = py - edgeB->p.y;
            lu = edgeA->p.u + int(int64_t(edgeA->du) * dyA >> 8); lv = edgeA->p.v + int(int64_t(edgeA->dv) * dyA >> 8);
            ru = edgeB->p.u + int(int64_t(edgeB->du) * dyB >> 8); rv = edgeB->p.v + int(int64_t(edgeB->dv) * dyB >> 8);
        }
        if (lx > rx) { std::swap(lx, rx); std::swap(lu, ru); std::swap(lv, rv); }
        if (rx == lx) continue;
        const int x0 = std::max(0, edgePixel(lx)), x1 = std::min(Width, edgePixel(rx));
        if (x0 >= x1) continue;
        const int64_t depth = smallPlanes
            ? int64_t(a.depth) * 256 + (int64_t(depthX32) * (x0 * 256 + 128 - a.x) + int64_t(depthY32) * (py - a.y)) / 256
            : deep ? int64_t(a.depth)*256
            +(depthX*(int64_t(x0)*256+128-a.x)+depthY*(int64_t(py)-a.y))/256 : 0;
        GC_COST(Spans, 1);
        job.row = y * Width; job.x0 = x0; job.x1 = x1; job.xa = x0; job.xb = x1;
        if (texture) {
            GC_COST(TexSpans, 1);
            TexSpan &ts = spanUV;
            if (perspective) {
                // Knots: exact (u, v) at every multiple of 2^shift from the
                // last one at or before x0 to the first one at or after x1.
                // z, u*q and v*q are exact planes, walked in wrapped 32-bit
                // sums from the triangle's origin (perspectivePlanes).
                const int shift = plane.shift, k0 = x0 >> shift, n = ((x1 - 1) >> shift) + 1 - k0, xk = k0 << shift;
                uint32_t zk = uint32_t(int32_t(depth)) + uint32_t(int32_t(depthX)) * uint32_t(xk - x0);
                uint32_t uk = plane.u + uint32_t(plane.uY) * uint32_t(y - top) + uint32_t(plane.uX) * uint32_t(xk);
                uint32_t vk = plane.v + uint32_t(plane.vY) * uint32_t(y - top) + uint32_t(plane.vX) * uint32_t(xk);
                const uint32_t zStep = uint32_t(int32_t(depthX)) << shift;
                const uint32_t uStep = uint32_t(plane.uX) << shift, vStep = uint32_t(plane.vX) << shift;
                ts.base = xk; ts.shift = shift; ts.len = 1 << shift; ts.count = n;
                int u, v, u1, v1;
                exactTexel(knotDepth(zk), int32_t(uk), int32_t(vk), u, v);
                GC_COST(Knots, 1);
                TexPiece *piece = ts.piece;
                for (int k = n - 1; k; --k, ++piece) {
                    zk += zStep; uk += uStep; vk += vStep;
                    exactTexel(zk, int32_t(uk), int32_t(vk), u1, v1);
                    GC_COST(Knots, 1);
                    piece->u = u; piece->du = (u1 - u) >> shift; piece->v = v; piece->dv = (v1 - v) >> shift;
                    u = u1; v = v1;
                }
                zk += zStep; uk += uStep; vk += vStep;
                exactTexel(knotDepth(zk), int32_t(uk), int32_t(vk), u1, v1);
                GC_COST(Knots, 1);
                piece->u = u; piece->du = (u1 - u) >> shift; piece->v = v; piece->dv = (v1 - v) >> shift;
            } else {
                const int left = lx >> 8, wide = std::max(1, (rx >> 8) - left);
                const int du = (ru - lu) * 256 / wide;
                const int dv = (rv - lv) * 256 / wide;
                ts.base = x0; ts.shift = 31; ts.len = Width; ts.count = 1;
                ts.piece[0] = {lu + (int)((int64_t)du * (x0 * 256 + 128 - left) >> 8), du,
                               lv + (int)((int64_t)dv * (x0 * 256 + 128 - left) >> 8), dv};
            }
            // The moulded ring is a prefix and a suffix of the span, never a
            // hole in the middle: u and v are monotonic along it (exactly so
            // for the affine piece; for the knots, to within the margin), so
            // the pixels inside the ring on one axis are an interval and the
            // pixels inside it on both are the intersection of two
            // intervals. Walk in from each end once - a handful of steps per
            // span - and the blend loop carries no border test at all, which
            // is two compares, two spilled bounds and a branch off every one
            // of the ten thousand textured pixels in a frame.
            int xa = x0;
            {
                const int j = ts.index(x0), k = x0 - ts.start(j);
                const TexPiece *p = &ts.piece[j];
                int u = p->u + p->du * k, v = p->v + p->dv * k, left = ts.len - k;
                while (xa < x1 && (unsigned(u - lowU) >= uInner || unsigned(v - low) >= vInner)) {
                    ++xa;
                    if (--left) { u += p->du; v += p->dv; } else { ++p; u = p->u; v = p->v; left = ts.len; }
                }
            }
            int xb = x1;
            while (xb > xa && (unsigned(ts.uAt(xb - 1) - lowU) >= uInner || unsigned(ts.vAt(xb - 1) - low) >= vInner)) --xb;
            job.xa = xa; job.xb = xb;
        }
        if (allNarrow) { drawSpan<int32_t>(job, int32_t(depth), int32_t(depthX)); continue; }
        const int64_t lastDepth=depth+depthX*(x1-x0-1);
        // First/last samples bound this affine span. Also prove the increment
        // after its final sample representable, including one-pixel slivers.
        const bool narrow=depthBuffer && depth>=0 && depth<=0xFFFFFF
            && lastDepth>=0 && lastDepth<=0xFFFFFF
            && depthX>=INT32_MIN && depthX<=INT32_MAX
            && lastDepth+depthX>=INT32_MIN && lastDepth+depthX<=INT32_MAX;
        if(narrow)drawSpan<int32_t>(job, int32_t(depth), int32_t(depthX));
        else drawSpan<int64_t>(job, depth, depthX);
    }
}
GAME_CASE_ARM inline void render(const Pose &pose, const uint16_t *front, const uint16_t *back, const uint16_t *spine,
                   uint16_t *pixels, uint8_t *alpha) {
    memset(alpha, 0, Pixels);
    if (pose.scale <= 0) return;
    shadow(pose, pixels, alpha);
    const int xyz[6][4][3] = {
        {{-64,-57,-7},{64,-57,-7},{64,57,-7},{-64,57,-7}},
        {{64,-57,7},{-64,-57,7},{-64,57,7},{64,57,7}},
        {{-64,-57,7},{-64,-57,-7},{-64,57,-7},{-64,57,7}},
        {{64,-57,-7},{64,-57,7},{64,57,7},{64,57,-7}},
        {{-64,-57,7},{64,-57,7},{64,-57,-7},{-64,-57,-7}},
        {{-64,57,-7},{64,57,-7},{64,57,7},{-64,57,7}}
    };
    const uint16_t *textures[] = {front, back, spine, nullptr, nullptr, nullptr};
    for (int face = 0; face < 6; ++face) {
        const int tw = face == 2 ? 16 : 128, th = 128;
        Point p[4];
        for (int i = 0; i < 4; ++i) p[i] = project(xyz[face][i][0],xyz[face][i][1],xyz[face][i][2],pose,
                                                   i == 1 || i == 2 ? tw - 1 : 0, i >= 2 ? th - 1 : 0);
        const int64_t area = (int64_t)(p[1].x-p[0].x)*(p[2].y-p[0].y)-(int64_t)(p[1].y-p[0].y)*(p[2].x-p[0].x);
        if (area <= 0) continue;
        const int lightness = face < 2 ? 26 + std::abs(pose.cosYaw) * 6 / 4096 : 24;
        const int shine = 0;
        triangle(p[0],p[1],p[2],textures[face],tw,th,lightness,shine,pixels,alpha);
        triangle(p[0],p[2],p[3],textures[face],tw,th,lightness,shine,pixels,alpha);
    }
    // The theme reads as a matte surface. A screen-space flipped strip used a
    // different floor from the projected shadow and produced a detached line.
}
}
