// The way into a game (quickSwapZoom.h): the card it begins on, the whole picture it ends as, and that nothing jumps on the way.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef int64_t s64;
#define QS_ARM
constexpr int LargeW = 168, LargeH = 126, LargeX = 44, LargeY = 25, D2CrossSteps = 1, New = 8, Ours = 8;
enum { Go = 3 };
struct State { int mode = 0, sel = 0, t = 99; };
#include "cameraInto.h"
struct Whole { u16 *dots; int id = 0; bool ready = true, none = false; };
struct { struct { State s; } rules; ZoomMap zoom; u16 line[256]; u16 *shown; Whole top, low; } store, *all = &store;
struct { int ink = 0; } ring; struct { int dy = 0; } next;
struct MemoryFirst { MemoryFirst() {} ~MemoryFirst() {} };
namespace FolderToss { u16 near[256]; u16 *nearLine() { return near; } }      // the row's place next to the processor: what lies there belongs to the flying folder, too
struct Near { u16 kept[256]; Near() { std::copy(FolderToss::near, FolderToss::near + 256, kept); } ~Near() { std::copy(kept, kept + 256, FolderToss::near); } };
int zoomT, zoomWas, homeward, above, topInk = 16, restT = 9, crossT = 1, topJob, jobNext; bool full, outDue, goesBack; u32 lastVb, __hg_vblank_count; const u16 *wholeFrom, *hgKeepRows; u16 *putTo;
std::vector<u16> screen(49152), pageDots(49152), whole(49152); int raced;
void put(int y, int a, int e, const u16 *from) { std::copy(from, from + (e - a), (putTo ? putTo : screen.data()) + y * 256 + a); }
void upRow(int y, int a, int e) { std::copy(&pageDots[y * 256 + a], &pageDots[y * 256 + e], FolderToss::nearLine() + a); }
template <class F> void race(int a, int e, F row) { ++raced; for (int y = a; y < e; ++y) row(y); }
int wallLevel = 16, mouth = 0, pullF = -1;
bool pullBusy = false, inFlight = false;
bool flying() { return inFlight; }
void d2LeafBelow(const u16 *) {}
#include "quickSwapZoom.h"

// Home's two ways (homeGuest/homeWayBack.cpp): out of the card at rest, and out of the hinge. The picture only grows, by small steps, and every dot of it and around it is one that exists.
void homeWay(int x, int w, int y, int h, bool below) {
    static ZoomMap m; int left = 256, right = 0, top = 192, bottom = 0;
    for (int step = 0; step <= Zooms; ++step) {
        cameraMaps(m, zoomWay(step), x, w, y, h);
        if (step == 0 && !below) assert(m.left == x && m.right == x + w && m.top == y && m.bottom == y + h);
        if (step == Zooms) assert(!m.left && m.right == 256 && !m.top && m.bottom == 192);
        if (m.top < m.bottom) {
            assert(m.left <= left && m.right >= right && m.top <= top && (below || m.bottom >= bottom));
            if (right) assert(left - m.left <= 10 && m.right - right <= 10 && top - m.top <= (below ? 24 : 7));
            left = m.left; right = m.right; top = m.top; bottom = m.bottom;
            for (int i = m.top + 1; i < m.bottom; ++i) assert(m.row[i] >= m.row[i - 1] && m.row[i] < 192);
        }
        for (int i = 1; i < 192; ++i) assert(m.aroundRow[i] >= m.aroundRow[i - 1] && m.aroundRow[i] < 192);
        for (int i = 1; i < 256; ++i) assert(m.around[i] >= m.around[i - 1]);
        if (!step && !below) for (int i = 0; i < 256; ++i) assert(m.around[i] == i);      // where it begins nothing has moved
    }
}

int main() {
    homeWay(64, 128, 40, 96, false); homeWay(80, 96, 200, 72, true);
    static u16 shown[49152], low[49152]; all->shown = shown; all->top.dots = whole.data(); all->low.dots = low;
    // The whole picture says in each dot where it lies: 32 columns and 32 rows; around it, on the page, there is one colour that is not in it.
    for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) { whole[y * 256 + x] = u16(0x8000 | (x >> 3) | (y / 6) << 5); pageDots[y * 256 + x] = 0xFC00; }
    for (int y = 0; y < LargeH; ++y) for (int x = 0; x < LargeW; ++x) pageDots[(y + LargeY) * 256 + x + LargeX] = whole[(y * 192 / LargeH) * 256 + x * 256 / LargeW];
    all->rules.s.mode = Go; int left = LargeX, right = LargeX + LargeW, top = LargeY, bottom = LargeY + LargeH, dy = 0, steps = 0; assert(zoomWay(0) == 0 && zoomWay(Zooms) == 4096);
    screen = pageDots;
    for (int refresh = 0; refresh < 40 && !jobNext; ++refresh) {
        camera(); assert(next.dy >= dy); dy = next.dy; zoomOut(); if (zoomT == steps) continue; steps = zoomT;
        const ZoomMap &m = all->zoom;
        assert(m.left <= left && m.right >= right && m.top <= top && m.bottom >= bottom);                       // it only grows
        assert(left - m.left <= 5 && right <= m.right && m.right - right <= 5 && top - m.top <= 4 && m.bottom - bottom <= 6);      // and never by a jump
        left = m.left; right = m.right; top = m.top; bottom = m.bottom;
        for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {
            const u16 is = screen[y * 256 + x]; const bool in = x >= left && x < right && y >= top && y < bottom; assert(is & 0x8000);
            if (!in) { const int px = m.around[x], py = m.aroundRow[y]; assert(is == pageDots[py * 256 + px]); if (px >= LargeX + 1 && px < LargeX + LargeW - 1 && py >= LargeY + 1 && py < LargeY + LargeH - 1) { printf("the card's own picture is seen beside the whole one: %d %d at step %d\n", x, y, zoomT); return 1; } continue; }
            const int c = (x - left) * 256 / (right - left), r = (y - top) * 192 / (bottom - top); if (abs((is & 31) - (c >> 3)) > 1 || abs((is >> 5 & 31) - r / 6) > 1) { printf("step %d, dot %d %d shows %d %d, not %d %d\n", zoomT, x, y, is & 31, is >> 5 & 31, c >> 3, r / 6); return 1; }
        }
    }
    assert(steps == Zooms && jobNext == 1 && wholeFrom == whole.data() && dy == 192 && left == 0 && right == 256 && top == 0 && bottom == 192);
    int apart = 0; for (int i = 0; i < 49152; ++i) apart += screen[i] != whole[i]; if (apart) { printf("%d dots of the last step are not the picture's own\n", apart); return 1; }
    // Taken back on the way: down to the page as it was. And with its lower screen not known the page below stays.
    jobNext = 0; all->rules.s.mode = 0; for (int i = 0; i < 40; ++i) { camera(); next.dy = zoomT ? next.dy : 0; zoomOut(); } assert(!zoomT && !next.dy);
    all->rules.s.mode = Go; all->low.none = true; for (int i = 0; i < 40 && !jobNext; ++i) { camera(); assert(!next.dy); zoomOut(); } assert(jobNext == 1);
    // Return to the held game from a partially lowered page. Every close animation must be clear first.
    jobNext = 0; zoomWas = zoomT = 0; next.dy = 43; goesBack = true;
    all->rules.s.mode = 0; all->low.id = New; all->low.none = false;
    std::vector<u16> held(49152, 0x8ACE); hgKeepRows = held.data(); wholeFrom = nullptr;
    auto blocked = [] { camera(); assert(!zoomT && !jobNext && next.dy == 43 && !wholeFrom); };
    wallLevel = 15; blocked(); wallLevel = 16;
    inFlight = true; blocked(); inFlight = false;
    mouth = 1; blocked(); mouth = 0;
    pullF = 0; blocked(); pullF = -1;
    pullBusy = true; blocked(); pullBusy = false;
    all->low.ready = false; blocked(); all->low.ready = true;
    for (int step = 1; step <= Zooms; ++step) {
        const int prior = next.dy; camera(); zoomOut();
        assert(zoomFrom == 43 && next.dy >= prior && zoomT == step && !jobNext);
    }
    assert(next.dy == 192 && screen == held);
    camera(); assert(jobNext == 1 && wholeFrom == held.data());
    printf("PASS return waits for the close to finish and restores the held frame from a partial slide\n");
    printf("PASS %d steps from the card to the whole picture, the last one dot for dot; back; the page below stays without its picture\n", steps);
}
