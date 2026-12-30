// (A part of topBox.cpp.) THE BOX'S LAYER IN HOME. The second engine has no layer free beside a game that waits, and the case was drawn anew for every picture of its way, by the menu's own loop: that takes two
// thirds of a refresh, and none came at all while the loop put the row's next tile down. Here the layer is 32 KB of memory. The interrupt moves it exactly as it moves the menu's (topBox.cpp), and a thread that
// wakes with it lays it over the stage, on the screen itself and ahead of the line that is drawn: some twenty lines' time a picture. The kept picture of the stage never has it (nothing of that goes out meanwhile:
// topBoxHolds), so what it leaves is laid down from there, and the menu's loop finds everything as if there were a layer.
#include "nearLine.h"
#include "topSprites.h"
#include "../stageRuns.h"
#include "ThemeTextures.h"
#include <malloc.h>
#include <new>
#define SOFT_ROWS __attribute__((target("arm"), optimize("O2")))
extern volatile u32 vblankCount;
namespace {
constexpr int SoftSide = 128, SoftTop = 20, SoftLeft = 32, SoftRows = 192;
struct Soft {
    alignas(32) u16 dots[SoftSide * SoftSide];
    u8 l[SoftSide], r[SoftSide];                       // from where to where a row of it has dots; 128, 0: none
    u16 from[SoftRows], to[SoftRows]; int y0, y1;      // what of it, or of the picture it was taken from, is on the screen: columns, row by row
    alignas(8) u8 stack[3072]; Thread thread;
} *soft = nullptr;
struct { int pa = 256, pd = 256, x = 0, y = 0; volatile bool on = false; } softAt;
const u16 *volatile softNew = nullptr;                 // the next one's picture, still where it waited
volatile bool softRuns = false, softMeasured = false, softLies = false;   // Lies: some of it is on the screen
u32 softTold = 0;                                      // what was laid last, so that a layer that stands is not laid again
vu16 *layerDots() { return soft->dots; }
void layerForm() {}
void layerAt(int pa, int pd, int x, int y) { softAt.pa = std::max(pa, 1); softAt.pd = std::max(pd, 1); softAt.x = x; softAt.y = y; }
bool layerIs() { return softAt.on; }
void layerOn() { softAt.on = true; }
void layerOff() { softAt.on = false; }
void layerNew(const u16 *from) { softNew = from; softMeasured = false; }
void softReach(int y0, int y1, int a, int b) {         // so much of the screen is another's picture of it: gone with its first own
    for (int y = 0; y < SoftRows; ++y) { const bool in = y >= y0 && y < y1; soft->from[y] = in ? a : 256; soft->to[y] = in ? b : 0; }
    soft->y0 = y0; soft->y1 = y1; softLies = true;
}
// Whose rows are solid from where to where.
SOFT_ROWS void softMeasure() {
    if (const u16 *const from = softNew) { armCopyMem32(soft->dots, from, sizeof soft->dots); softNew = nullptr; }
    for (int y = 0; y < SoftSide; ++y) {
        const u32 *const w = reinterpret_cast<const u32 *>(soft->dots + y * SoftSide); int l = 0, r = SoftSide / 2;
        while (l < r && !w[l]) ++l;
        while (r > l && !w[r - 1]) --r;
        l *= 2; r *= 2; const u16 *const d = soft->dots + y * SoftSide;
        if (l < r) { if (!d[l]) ++l; if (!d[r - 1]) --r; } else l = SoftSide, r = 0;
        soft->l[y] = l; soft->r[y] = r;
    }
    softMeasured = true;
}
SOFT_ROWS void softRow(u16 *to, const u16 *dots, int at, int by, int n) { for (; n > 0; --n, at += by, ++to) if (const u16 c = dots[at >> 8]; c) *to = c; }
// One picture of it. False: the line has passed its first row already.
SOFT_ROWS bool softLay() {
    const auto at = softAt; const bool on = at.on;
    if (on && !softMeasured) softMeasure();
    // Row y of the screen shows row (at.y + y * pd) >> 8 of it, and column x its dot (at.x + x * pa) >> 8.
    int y0 = SoftRows, y1 = 0;
    if (on) { y0 = std::clamp((-at.y + at.pd - 1) / at.pd, 0, SoftRows); y1 = std::clamp((SoftSide * 256 - 1 - at.y) / at.pd + 1, y0, SoftRows); }
    const int first = softLies ? std::min(y0, soft->y0) : y0, last = softLies ? std::max(y1, soft->y1) : y1;
    if (first >= last) { softLies = false; return true; }
    if (const int line = REG_VCOUNT; line < 192 && line + 3 > first) return false;
    const u16 *const kept = ThemeTextures::bgSubStands(), *const bare = outline[shown].stage.below; const bool stage = !on && !ThemeTextures::_stageUnseen;
    u16 *const line = FolderToss::nearLine(); alignas(4) u16 was[256]; memcpy(was, line, sizeof was);      // the menu may be in the middle of a row there
    int n0 = SoftRows, n1 = 0;
    for (int y = first; y < last; ++y) {
        int a = 256, b = 0, u = 0; const u16 *row = nullptr;
        if (on && y >= y0 && y < y1) {
            const int v = (at.y + y * at.pd) >> 8;
            if (unsigned(v) < unsigned(SoftSide) && soft->l[v] < soft->r[v]) {
                const int l = soft->l[v] * 256 - at.x, r = soft->r[v] * 256 - at.x;                       // dots x with l <= x * pa < r
                a = l <= 0 ? 0 : (l + at.pa - 1) / at.pa; b = r <= 0 ? 0 : std::min((r + at.pa - 1) / at.pa, 256);
                if (a < b) row = soft->dots + v * SoftSide, u = at.x + a * at.pa; else a = 256, b = 0;
            }
        }
        int lo = a & ~1, hi = (b + 1) & ~1;
        if (softLies) lo = std::min<int>(lo, soft->from[y]), hi = std::max<int>(hi, soft->to[y]);
        soft->from[y] = row ? a & ~1 : 256; soft->to[y] = row ? (b + 1) & ~1 : 0; if (row) n0 = std::min(n0, y), n1 = y + 1;
        if (lo >= hi) continue;
        const bool within = y >= SoftTop && y < SoftTop + GameCaseRaster::Height; const u16 *const under = within && !stage && bare ? bare + (y - SoftTop) * 256 : kept + y * 256;
        StageRuns::copy(reinterpret_cast<StageRuns::Word *>(line + lo), reinterpret_cast<const StageRuns::Word *>(under + lo), (hi - lo) / 2);
        if (row) softRow(line + a, row, u, at.pa, b - a);
        topRow(line + lo, y, lo, hi);
    }
    memcpy(line, was, sizeof was);
    soft->y0 = n0; soft->y1 = n1; softLies = n0 < n1;
    return true;
}
void softBegins();                                     // below: the box that a press sends away is taken off the stage
bool softBusy();                                       // something is still to come of it
int softRun(void *) {
    while (softBusy()) {
        threadWaitForVBlank();
        softBegins();
        const u32 is = softAt.on ? u32(softAt.pa) * 31 ^ u32(softAt.pd) * 1021 ^ u32(softAt.x) * 65599 ^ u32(softAt.y) * 257 ^ 1 : 0;
        if (is == softTold && softMeasured && !(softLies && !softAt.on)) continue;      // it stands
        if (softLay()) softTold = is; else softTold = ~is;
    }
    softRuns = false; return 0;
}
// By the menu's own thread, before anything of it can be asked for.
bool layerRoom() {
    if (!soft) { static bool refused = false; if (refused) return false; void *const at = memalign(32, sizeof(Soft)); if (!at) { refused = true; return false; } soft = new (at) Soft; softReach(0, 0, 0, 0); softLies = false; }
    return true;
}
// Once there is something for it: with nothing to come it ends by itself, in its first moment.
void softWakes() {
    if (softRuns || !soft) return;
    softRuns = true; threadPrepare(&soft->thread, softRun, nullptr, soft->stack + sizeof soft->stack, MAIN_THREAD_PRIO - 2); threadAttachLocalStorage(&soft->thread, nullptr); threadStart(&soft->thread);
}
}
