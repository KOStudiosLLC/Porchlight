#include "homeCircle.h"
#ifdef HOME_GUEST_HW
#include "menuHome.h"
#include "../graphics/draw2d.h"
#include "../graphics/launchCardMotion.h"
#include "../graphics/launchFlood.h"
#include <malloc.h>
extern "C" bool menuFadesDark();                       // graphics.cpp

namespace {
using LaunchCardMotion::Open; using LaunchCardMotion::Flood; using LaunchCardMotion::Radius;
constexpr int Rows = LaunchFlood::Rows;
// What a channel sends at each line's end, one to be shown and one in the making. The last line's end sends one more: that lies behind each.
struct Tables { u32 lines[2][2][Rows][3], behind[3]; u32 lights[2][2][Rows], last; u8 fall[Rows]; } *tables;
enum : u8 { Off, Ready, Runs, Stopped, Whole };
volatile u8 phase = Off;
int at; u8 which, channel[2]; u16 ends[2]; bool coloured;
struct { u32 display; u16 mix, first; } was[2];
constexpr u32 word(int e) { return 0x04000000 + 0x1000 * e; }
#define ENGINE16(e, at) (*reinterpret_cast<vu16 *>(word(e) + (at)))
#define ENGINE32(e, at) (*reinterpret_cast<vu32 *>(word(e) + (at)))
enum { WinH = 0x40, Mix = 0x50, Light = 0x54 };
constexpr u32 Windows = DISPLAY_WIN0_ON | DISPLAY_WIN1_ON, Shown = 0x1F00 | Windows;      // the layers, the sprites
vu32 *channelAt(int n) { return reinterpret_cast<vu32 *>(0x040000B0 + 12 * n); }
vu16 *firstColour(int e) { return e ? BG_PALETTE_SUB : BG_PALETTE; }

void prepare() {
    which ^= 1;
    if (at <= Open) LaunchFlood::hingeLines(tables->lights[which], tables->fall, at);
    else if (at <= Open + Flood) LaunchFlood::circle(tables->lines[which], Radius[std::min(at - Open - 1, int(sizeof(Radius) / 2) - 1)]);
}
// The first line by hand, the others at each line's end; late in the blank, from the line that is on.
void linesStart(int e, int to, const u32 *table, int words) {
    vu32 *const n = channelAt(channel[e]); const int seen = REG_VCOUNT, line = seen < Rows ? seen : 0;
    n[2] = 0;
    for (int i = 0; i < words; ++i) ENGINE32(e, to + 4 * i) = table[line * words + i];
    n[0] = u32(table + (line + 1) * words); n[1] = word(e) + to;
    n[2] = BIT(31) | 2 << 27 | BIT(26) | BIT(25) | 3 << 21 | words;                       // on; at a line's end; whole words; again and again; the target begins anew
}
void linesStop() { for (int e = 0; e < 2; ++e) channelAt(channel[e])[2] = 0; }
void lightBack() {
    linesStop();
    for (int e = 0; e < 2; ++e) { ENGINE32(e, 0) &= ~Windows; ENGINE16(e, Mix) = was[e].mix; ENGINE16(e, Light) = 0; }
}
}

void homeCircleReady(const std::string &path) {
    if (phase != Off || !homeMenuStayed() || !homeMenuStartPaper(path, ends) || !d2MeltReady(ends[0], ends[1])) return;
    int found = 0;
    for (int n = 1; n < 4 && found < 2; ++n) if (!(channelAt(n)[2] & BIT(31))) channel[found++] = n;
    if (found < 2 || !(tables = static_cast<Tables *>(memalign(32, sizeof(Tables))))) return;
    LaunchFlood::fallOff(tables->fall);
    phase = Ready;
}
void homeCircleGo(int c) {
    if (phase != Ready || c < 0) return;
    for (int e = 0; e < 2; ++e) was[e] = {ENGINE32(e, 0) & Shown, ENGINE16(e, Mix), *firstColour(e)};
    at = std::min(c, int(Open)); coloured = false; prepare();
    phase = Runs;
}
void homeCircleVBlank() {
    if (phase == Whole) d2Melt(16);                     // whatever else is drawn meanwhile
    if (phase != Runs) return;
    if (at > Open + Flood) { lightBack(); d2Melt(16); phase = Whole; return; }
    for (int e = 0; e < 2; ++e) {
        ENGINE16(e, Mix) = BLEND_FADE_WHITE | 0x3F;
        if (at <= Open) { linesStart(e, Light, tables->lights[which][e], 1); continue; }
        if (!coloured) { channelAt(channel[e])[2] = 0; ENGINE16(e, Light) = menuFadesDark() ? 6 : 10; *firstColour(e) = ends[e ? 0 : 1]; }
        linesStart(e, WinH, tables->lines[which][e][0], 3);
        ENGINE32(e, 0) |= Windows;
    }
    coloured = at > Open;
    ++at; prepare();
}
int homeCircleTakes() { return phase == Off ? 0 : Open + Flood + 1; }
bool homeCircleStands() {
    while (phase == Runs && at <= Open + Flood && !homeMenuLeaving()) swiWaitForVBlank();
    return phase == Whole || (phase == Runs && at > Open + Flood);          // its last step is on: the colours, in the blank in which Home begins to leave
}
void homeCircleHolds() { if (phase == Runs) { lightBack(); if (at > Open + Flood) d2Melt(16); phase = at > Open + Flood ? Whole : Stopped; } }
void homeCircleOff() {
    const auto ime = REG_IME; REG_IME = 0;
    if (phase >= Runs) {
        if (phase == Runs) lightBack();
        for (int e = 0; e < 2; ++e) { ENGINE32(e, 0) = (ENGINE32(e, 0) & ~Shown) | was[e].display; *firstColour(e) = was[e].first; }
    }
    phase = Off;
    REG_IME = ime;
    free(tables); tables = nullptr;
}
#endif
