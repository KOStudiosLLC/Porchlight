#include "navBurst.h"
#if NAV_BURST
#include "navBurstDraw.h"   // before nds.h: the console library has a type called rgb
#include <nds.h>
#include "coldFiles.h"
#include "navFileOpsMenu.h"
#include "navInput.h"
#include "navUndo.h"
#include "gameCase.h"
#include "gamePreview.h"
#include "fileBrowse.h"
#include "navFolderShell.h"
#include "navObjectScene.h"
#include "navSelectSheetView.h"
#include "navSpriteBudget.h"
#include "navThings.h"
#include "sound.h"
#include "graphics/ThemeTextures.h"
#include "graphics/graphics.h"
#include "graphics/launchCard.h"
#include "graphics/navRowTile.h"
#include "graphics/topBox.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include <cstring>
#include <memory>
#include <new>

extern volatile u32 vblankCount;
extern bool isDirectory[40];
extern int titleboxYpos, iconYposOnTitleBox;

namespace {
using namespace NavBurst;
struct Trig { int sin(int a) const { return sinLerp(a); } int cos(int a) const { return cosLerp(a); } } trig;
// The tile's pieces have SELECT's place on the lower screen, as a folder's games do (navFolderFall.h): 24 sprites, 4 KB.
constexpr int At = NAV_SPRITE_MAIN_SELECT_BYTE, Oam = NAV_SPRITE_MAIN_SELECT_OAM, Colours = NAV_SPRITE_MAIN_SELECT_PALETTE, Group = Oam / 4;
constexpr int Bodies = Below::Cells * Below::Cells, Icons = 6, Puffs = 2, PieceBytes = 128, PuffBytes = 512, PuffAt = At + (Bodies + Icons) * PieceBytes;
static_assert(Puffs + Icons + Bodies <= NAV_SPRITE_MAIN_SELECT_OAMS && PuffAt + Puffs * PuffBytes <= At + NAV_SPRITE_MAIN_SELECT_BYTES && Oam % 4 == 0 && Below::Turns < NAV_SPRITE_MAIN_SELECT_OAMS / 4 + 1);
constexpr int LastAge = BurstLife - 1, MidX = 128;
struct Thing {
    Shot shot; std::unique_ptr<u16[]> dots; Stage stage; int drawn = -1;           // above; no dots: nothing stood there
    int cx0 = 0, cx1 = 0, cy0 = 0, cy1 = 0;                                        // what of the arena it covered with its shadow
    bool flat = false; s16 side[2][GameCaseRaster::Height];                        // a plain cover, on the theme's picture as it is: from where to where
    alignas(4) u8 piece[Bodies + Icons][PieceBytes]; u8 cell[Icons]; int icons = 0; u16 colours[2][16]; int midY = 0;   // below
};
std::unique_ptr<Thing> thing;
enum Way : u8 { None, Waits, Flies, Comes, Holds }; volatile Way way = None;   // Holds: it is whole again, and stands there as a picture until the menu's own thing has come to rest behind it, unseen
constexpr u32 HoldMost = 90; bool said = false;
bool back = false; volatile bool below = false, last = false; u32 since = 0, sentAs = 0, sentAt = 0; int from = 0, slotAt = -1;   // last: whole again below, seen once more while the row draws its tile. sentAs: the last picture above

// The drawing stays where it is from the picture that is taken until the last piece is gone (Home: coldFiles.h; in the menu it always is).
#if defined(HOME_GUEST)
bool held = false;
bool hold() { return held || (held = coldFilesTake()); }
void let() { if (held) { held = false; coldFilesLeave(); } }
#else
constexpr bool hold() { return true; }
constexpr void let() {}
#endif

bool unsent() { return thing->dots && s32(ThemeTextures::bgSubCommitSeqDone() - sentAs) < 0 && vblankCount - sentAt < 4; }   // the last picture above has not been on the screen yet: no other is drawn over it
int ageAt(u32 vb) { const int n = std::max<int>(0, s32(vb - since)); return way == Comes ? std::max(0, from - n) : std::min(BurstLife, from + n); }
bool over(int age) { return way == Comes ? age <= 0 : age > LastAge; }
bool taken() { return navSelectViewActive() || launchCardOn(); }
void hide() { if (!taken()) for (int i = 0; i < NAV_SPRITE_MAIN_SELECT_OAMS; ++i) OAM[(Oam + i) * 4] = ATTR0_DISABLED; }

// One of the tile's pictures, 64 dots wide and 4 bits each, or an icon's 8 x 8 tiles, at a place of the tile: its dots in a cell of 16 x 16.
template <class Dot> bool cut(u8 *to, int row, int col, const Dot &dot) {
    bool any = false; memset(to, 0, PieceBytes);
    for (int y = 0; y < Below::Cell; ++y) for (int x = 0; x < Below::Cell; ++x)
        if (const int c = dot(col * Below::Cell + x, row * Below::Cell + y)) { any = true; to[((y >> 3) * 2 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] |= c << (x & 1) * 4; }
    return any;
}
FILES_COLD bool takeTile(Thing &t, int slot) {
    const Texture *box = tex().boxTexture(); if (!box || !box->bytes() || box->texWidth() != 64 || !box->paletteLength() || box->paletteLength() > 16) return false;
    std::unique_ptr<u8[]> shell; const u8 *body = box->bytes(); const bool folder = isDirectory[slot];
    if (folder && tex().folderShellSeated()) {
        shell.reset(new (std::nothrow) u8[2048]()); if (!shell) return false;
        nav_folder_from_tile(shell.get(), box->bytes()); nav_folder_depth(shell.get(), box->palette(), box->paletteLength()); body = shell.get();
    }
    for (int i = 0; i < Bodies; ++i) cut(t.piece[i], i / Below::Cells, i % Below::Cells, [&](int x, int y) { return body[(y * 64 + x) >> 1] >> (x & 1) * 4 & 15; });
    memset(t.colours, 0, sizeof(t.colours)); memcpy(t.colours[0], box->palette(), box->paletteLength() * 2);
    NavObjectFace face; t.icons = 0;
    if (navObjectTileFace(slot, face)) {
        memcpy(t.colours[1], face.palette, 32); const int top = iconYposOnTitleBox + (folder ? 4 : 0);
        for (int i = 0; i < Bodies && t.icons < Icons; ++i) if (cut(t.piece[Bodies + t.icons], i / Below::Cells, i % Below::Cells, [&](int x, int y) {
            x -= 16; y -= top; if (unsigned(x) >= 32 || unsigned(y) >= 32) return 0; if (face.flipX) x = 31 - x; if (face.flipY) y = 31 - y;
            return face.tiles[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] >> (x & 1) * 4 & 15; })) t.cell[t.icons++] = u8(i);
    }
    t.midY = titleboxYpos + 32; return true;
}
// Where a cover lies flat above, no case around it (whoever chose that, and has no clips).
FILES_COLD bool flatShape(Thing &t, TopBoxShape &s) {
    int w, h; if (!tex().flatArt(w, h) || w > GameCaseRaster::Width || h > GameCaseRaster::Height || gamePreviewOwnsTopScreen()) return false;
    s = {t.side[0], t.side[1], (GameCaseRaster::Width - w) / 2, (GameCaseRaster::Width + w) / 2, (192 - h) / 2 - Stage::Top, (192 - h) / 2 - Stage::Top + h, 0, 0, 0, 0};
    if (s.y0 < 0 || s.y1 > GameCaseRaster::Height) return false;
    s.cx0 = s.x0; s.cx1 = s.x1; s.cy0 = s.y0; s.cy1 = s.y1;
    for (int y = 0; y < GameCaseRaster::Height; ++y) { const bool in = y >= s.y0 && y < s.y1; t.side[0][y] = in ? s.x0 : 0; t.side[1][y] = in ? s.x1 : 0; }
    return t.flat = true;
}
// What stands above, out of the picture on the screen: a case, a cartridge, a program or a folder, as its outline was kept when it came to rest.
FILES_COLD void takeAbove(Thing &t) {
    TopBoxShape s; u16 *screen; const u16 *stage, *bare;
    if ((!topBoxShape(s) && !gameCaseShape(s) && !navObjectFolderShape(s) && !flatShape(t, s)) || !tex().stageOpen(screen, stage, bare, t.flat)) return;
    Shot &p = t.shot; p.x0 = s.x0; p.y0 = s.y0; p.w = s.x1 - s.x0; p.h = s.y1 - s.y0; p.cx = (s.x0 + s.x1) * 128; p.cy = (s.y0 + s.y1) * 128;
    t.dots.reset(new (std::nothrow) u16[size_t(p.w) * p.h]()); p.dots = t.dots.get(); if (!p.dots) return;
    for (int y = 0; y < p.h; ++y) { const int l = std::max<int>(s.l[p.y0 + y], p.x0), r = std::min<int>(s.r[p.y0 + y], s.x1);
        if (l < r) memcpy(p.dots + y * p.w + l - p.x0, screen + (Stage::Top + p.y0 + y) * 256 + Stage::Left + l, (r - l) * 2); }
    t.cx0 = std::max(0, s.cx0 - 8); t.cx1 = std::min<int>(GameCaseRaster::Width, s.cx1 + 8); t.cy0 = std::max(0, s.cy0 - 6); t.cy1 = std::min<int>(GameCaseRaster::Height, s.cy1 + 6);
}
FILES_COLD void draw(Thing &t, int age, bool only = false) {     // only: what lay there goes, nothing comes
    u16 *screen; const u16 *stage, *bare; if (!tex().stageOpen(screen, stage, bare, t.flat)) return;
    const u32 waits = ThemeTextures::beginCompose();   // a picture still to be sent waits for this one: sent now, it would be half of either
    t.stage.screen = screen; Sent sent; wipe(t.stage, sent, stage + Stage::Top * 256);
    if (way == Comes && age <= 0) stand(t.stage, sent, t.shot);
    else if (!only) burst(t.stage, sent, trig, t.shot, age, One);
    ThemeTextures::stageMoved(); if (sent.x0 >= sent.x1 || sent.y0 >= sent.y1) sent = {Stage::Left, Stage::Top, Stage::Left + 2, Stage::Top + 1};   // (what waited goes on)
    ThemeTextures::endComposeRect(waits, sent.y0, sent.y1 - sent.y0, sent.x0, sent.x1, false); t.drawn = age; sentAs = ThemeTextures::bgSubCommitSeqPending(); sentAt = vblankCount;
}
FILES_COLD void send(const Thing &t) {
    u8 *const to = reinterpret_cast<u8 *>(SPRITE_GFX); tonccpy(to + At, t.piece, sizeof(t.piece));
    // The cloud: two halves of five round puffs each, the front ones over the ones behind, each lit from above. 15 tones of the third palette.
    static constexpr struct { s8 x, y, r; } Round[Puffs][5] = {{{21, 11, 9}, {9, 17, 8}, {22, 22, 9}, {13, 9, 6}, {15, 25, 6}}, {{11, 10, 9}, {22, 14, 8}, {10, 22, 9}, {20, 24, 7}, {17, 6, 5}}};
    for (int k = 0; k < Puffs; ++k) {
        u32 cloud[PuffBytes / 4] = {};
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) { int c = 0;
            for (const auto &p : Round[k]) { const int dx = x - p.x, dy = y - p.y, r = p.r * p.r; if (dx * dx + dy * dy < r) c = 1 + std::min(14, (dx * dx + (dy + p.r / 2) * (dy + p.r / 2)) * 9 / r); }
            cloud[((y >> 3) * 4 + (x >> 3)) * 8 + (y & 7)] |= u32(c) << (x & 7) * 4; }
        tonccpy(to + PuffAt + k * PuffBytes, cloud, PuffBytes);
    }
    u16 white[16] = {}; for (int i = 1; i < 16; ++i) white[i] = CloudShade.of[(i - 1) * 2];
    tonccpy(SPRITE_PALETTE + Colours * 16, t.colours, 64); tonccpy(SPRITE_PALETTE + (Colours + 2) * 16, white, 32);
}
void put(int entry, int group, int x, int y, int half, u16 size, int at, int colours) {   // about its middle, on twice its room
    vu16 *const o = OAM + entry * 4; y -= 2 * half; x -= 2 * half; if (y >= 192 || y + 4 * half <= 0 || x >= 256 || x + 4 * half <= 0) { o[0] = ATTR0_DISABLED; return; }
    o[1] = u16((x & 0x1FF) | group << 9 | size); o[2] = u16(at / NAV_SPRITE_UNIT | ATTR2_PRIORITY(0) | ATTR2_PALETTE(colours)); o[0] = u16((y & 0xFF) | ATTR0_ROTSCALE_DOUBLE | ATTR0_COLOR_16 | ATTR0_SQUARE);
}
void turnTo(int group, const s16 *m) { vu16 *const t = OAM + group * 16; for (int i = 0; i < 4; ++i) t[3 + 4 * i] = u16(m[i]); }
}

// One sound for one thing: the click the owner chose for a folder's cards, as its last card has it, beside the theme's step. From the main loop: in the menu
// no sound may start from an interrupt.
static bool heard = true;
static void click() { if (!heard) { heard = true; snd().playThing(NavThings::FolderClick, 995, folderClickLoud); } }

bool navBurstRuns() { return way != None && way != Holds; }
bool navBurstOnStage() { return way > Waits && thing && thing->dots; }
bool navBurstSaid() { return said; }
static bool deletes(NavFileOps::Op op) { using NavFileOps::Op; return op == Op::PutAway || op == Op::DeleteGame || op == Op::DeleteFolder || op == Op::RemoveDeleted; }
bool navBurstShows(const NavFileOps::Plan &plan) { return ms().theme == TWLSettings::EThemeDSi && (deletes(plan.op) || (plan.op == NavFileOps::Op::PutBack && thing)); }
FILES_GATE static void stop(bool keeps) {   // keeps: it is wanted again at once
    const int irq = enterCriticalSection(); const bool came = way == Comes; if (below) { below = false; hide(); } way = None; leaveCriticalSection(irq);
    if (came) navRowTileGone(slotAt, false);
    else if (thing && thing->dots) draw(*thing, BurstLife, true);
    if (!came && !keeps) thing.reset();
    if (!keeps) let();
}
FILES_GATE void navBurstEnd() {
    if (way == None) { thing.reset(); return; }
    if (way == Holds) { way = None; thing.reset(); tex().stageShow(); return; }
    stop(false);
}
// A key while it comes together: it is whole with the next refresh, and the key has it as it stands. What flies apart flies on, nobody needs it.
void navBurstHurry() { const int irq = enterCriticalSection(); if (way == Comes && ageAt(vblankCount + 1) > 0) since = vblankCount + 1 - from; leaveCriticalSection(irq); }
FILES_GATE void navBurstTake(const NavFileOps::Plan *done, int slot) {
    using NavFileOps::Op;
    if (way == Flies && done && done->op == Op::PutBack) stop(true); else if (way != None) navBurstEnd();   // Undo before the last piece was gone
    said = false;
    if (!done || NavUndo::quietly() || ms().theme != TWLSettings::EThemeDSi || ms().macroMode || slot < 0 || slot >= 40) { thing.reset(); let(); return; }
    if (done->op == Op::PutBack && thing && hold()) { back = true; way = Waits; return; }
    thing.reset();
    if (!deletes(done->op) || !hold()) { let(); return; }
    std::unique_ptr<Thing> t(new (std::nothrow) Thing); if (!t || !takeTile(*t, slot)) { let(); return; }
    takeAbove(*t); if (t->dots) topBoxUnready();   // it bursts and does not leave: its layer would show it going, pale, for the refresh before
    thing = std::move(t); back = false; way = Waits;
}
bool navBurstAbove() { return way == Waits && !back && thing && thing->dots; }
FILES_GATE void navBurstGo(int slot) {
    if (way != Waits || !thing) return;
    said = true;
    Thing &t = *thing; if (navBurstAbove()) gameCaseGone(); else { gameCaseLeave(); gameCaseLeaveNow(); }
    navObjectReset(); slotAt = slot; if (t.dots) tex().flatArtGone();
    if (!taken()) { send(t); }
    from = back ? 26 : 2;   // (the first picture has its first cracks: whole and white it would stand for two refreshes)
    since = vblankCount + 1; heard = false; t.stage.clean();
    if (t.dots) {
        if (back) for (int y = Stage::Top; y < Stage::Top + Stage::High; ++y) t.stage.bits[y] = {0, 256};   // whatever stands there now
        else for (int y = t.cy0; y < t.cy1; ++y) t.stage.bits[Stage::Top + y] = {s16((Stage::Left + t.cx0) & ~1), s16((Stage::Left + t.cx1 + 1) & ~1)};
        draw(t, from);
    }
    if (back) navRowTileGone(slot, true);
    const int irq = enterCriticalSection(); below = !taken(); last = false; since = vblankCount + 1; way = back ? Comes : Flies; leaveCriticalSection(irq);
}
// The last one went for good and the folder is left: no row comes that closes behind it. Its place stays empty until the next row is there (navBurstLeft).
static int emptied = -1;
bool navBurstGoes(int slot) {
    if (way != Waits || !thing || back) return false;
    navBurstGo(slot); navRowTileGone(slot, true); emptied = slot; return true;
}
void navBurstLeft() { if (emptied >= 0) { navRowTileGone(emptied, false); emptied = -1; } }
FILES_GATE bool navBurstTick() {
    if (way == None) { if (thing && !NavUndo::offered()) thing.reset(); return false; }   // it can no longer come back
    if (way == Waits) return true;
    if (way == Holds) {   // the thing itself is there, or it is not wanted any more, or it does not come
        if (gameCaseStandsWhole() || navObjectStands() || tex().flatArtWritten() || navInputPending() || CURPOS != slotAt || ThemeTextures::bgSubLocked() || vblankCount - since > HoldMost) navBurstEnd();
        return false;
    }
    if (unsent()) return true;
    Thing &t = *thing; const int age = ageAt(vblankCount + 1);
    if (way == Flies && int32_t(vblankCount - since) >= 0) click();   // the first pieces are seen
    if (t.dots && age != t.drawn) draw(t, age, way == Flies && over(age));
    if (!over(age) || !over(ageAt(vblankCount))) return true;
    const bool came = way == Comes;
    if (came && unsent()) return true;   // the thing itself has not been on the screen yet: shut now, the stage kept the cracks from before (a clip that is read holds the loop up)
    if (came && vblankCount - since < u32(from) + 12 && below) return true;   // whole on both screens, and seen so, before anything else
    const int irq = enterCriticalSection(); if (below) { below = false; hide(); } way = None; leaveCriticalSection(irq); let();
    if (came) {
        navRowTileGone(slotAt, false); click();   // whole again
        if (t.dots) { ThemeTextures::stageShuts(); since = vblankCount; way = Holds; } else thing.reset();
    }
    return false;
}
void navBurstVBlank() {
    if (!below || way < Flies) return;
    if (taken()) { below = false; if (way == Comes) navRowTileGone(slotAt, false); return; }   // SELECT or a start has the place now
    const Thing &t = *thing; const int age = ageAt(vblankCount); int e = Oam;
    if (over(age)) { const bool stays = way == Comes && !last; if (stays) { navRowTileGone(slotAt, false); last = true; } else { below = false; hide(); return; } }
    Below::Turn turn[Below::Turns]; for (int k = 0; k < Below::Turns; ++k) { turn[k] = Below::turn(trig, k, age); turnTo(Group + k, turn[k].m); }
    const int puff = Below::puff(age); if (puff > 200) { const s16 m = s16(256 * One / puff); const s16 round[4] = {m, 0, 0, m}; turnTo(Group + Below::Turns, round); }
    for (int i = 0; i < Puffs; ++i, ++e) if (puff > 200) put(e, Group + Below::Turns, MidX + (i ? 1 : -1) * (12 + age / 2), t.midY + (i ? -3 : 4) - age / 2, 16, ATTR1_SIZE_32, PuffAt + i * PuffBytes, Colours + 2); else OAM[e * 4] = ATTR0_DISABLED;
    auto piece = [&](int cell, int picture, int colours) {
        const int row = cell / Below::Cells, col = cell % Below::Cells, k = Below::turnOf(row, col); if (!turn[k].seen) { OAM[e++ * 4] = ATTR0_DISABLED; return; }
        const Below::Place p = Below::place(row, col, age); put(e++, Group + k, MidX + p.x, t.midY + p.y, 8, ATTR1_SIZE_16, At + picture * PieceBytes, colours);
    };
    for (int i = 0; i < Icons; ++i) if (i < t.icons) piece(t.cell[i], Bodies + i, Colours + 1); else OAM[e++ * 4] = ATTR0_DISABLED;
    for (int i = 0; i < Bodies; ++i) piece(i, i, Colours);
}
#endif
