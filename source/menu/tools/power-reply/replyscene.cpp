// replyscene - the POWER-tap reply on the top screen, drawn by the product's own
// code, for the review clip and sheets (tools/power-reply/review.py).
//
// Everything that decides a pixel is a product header included unchanged from
// this worktree:
//   the folder, Back, app plaque   NavObject::State, paint() and Look
//                                  (navObjectMotion.h, navObjectLook.h), driven
//                                  as navObjectScene.cpp navObjectTick() drives
//                                  them (tick, the paintKey() skip, Back's look
//                                  by placement)
//   the closed case                GameCaseInteriorRaster::Scene, posed and
//                                  turned as gameCase.cpp gameCaseTick() and
//                                  drawExterior() do (transcribed: that file
//                                  needs libnds), the Look on its yaw and lift
//   the reply                      PowerReply::Reply, anchorFor, palette,
//                                  oamFor, cloudTiles and the tiles
//                                  (navPowerReply.h, navPowerReplyArt.h); the
//                                  sprite layer is drawn from the OAM words and
//                                  the 1D tiles in a 16 KB OBJ memory, as the
//                                  sub engine reads them
// One tick is one pass of the menu's bgOperations(): navPowerReply.cpp's
// powerReplyService() (the reply's tick, a tap, the look press, the view),
// then gameCaseTick() (the object's tick and paint).
//
// usage: replyscene <out-prefix> <theme-dir> <art-dirs a:b:c> <stage r16,g16,b16> <backdrop hex> <script>
// script: comma separated "tick:cmd":
//   folder=<icon>[/<paper icon>...]  a folder; papers attached a tick later
//   back | app=<icon> | case=<caseart.bin>
//   enter | release                  as fileBrowse does
//   tap                              a POWER tap reaches the ARM9 this tick
//   first                            the first-press flag is not set yet
//   end
// Writes <out>.cells (NVCL: the arena as placed on screen, on change),
// <out>.obj (per tick: u8 changed, then 256x192 colour indices when changed),
// <out>.pal (the 16 colours) and <out>.tsv (per tick: the look, the view, sound).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "navigationShade.h"
#include "gameCaseBackdrop.h"
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out
#include "navObjectMotion.h"
#include "gameCaseInteriorRaster.h"
#include "gameCaseAutoMotion.h"
#include "navPowerReply.h"
#include "navSpriteBudget.h"

using namespace NavObject;
typedef uint16_t u16; typedef uint32_t u32; typedef uint8_t u8;
static const int W = GameCaseRaster::Width, H = GameCaseRaster::Height;
static int hsin(int a) { return int(std::lround(std::sin(double(a & 32767) * 2 * M_PI / 32768) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos(double(a & 32767) * 2 * M_PI / 32768) * 4096)); }
static const Trig trig{hsin, hcos};

// ------------------------------------------------------------- loaders (shadow-floor sfscan.cpp)
struct Tile { std::vector<u8> bytes; std::vector<u16> palette; unsigned w = 0, h = 0; bool ok = false; };
static std::vector<u8> readAll(const std::string &p) {
    FILE *f = fopen(p.c_str(), "rb"); if (!f) return {};
    std::vector<u8> d; u8 b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) d.insert(d.end(), b, b + n);
    fclose(f); return d;
}
static u32 u32at(const std::vector<u8> &d, size_t at) { return d[at] | d[at+1] << 8 | d[at+2] << 16 | u32(d[at+3]) << 24; }
static Tile loadGrf(const std::string &p) {
    Tile t; auto d = readAll(p); if (d.size() < 0x40 || memcmp(&d[0], "RIFF", 4) || memcmp(&d[8], "GRF ", 4)) return t;
    t.w = u32at(d, 0x14 + 8); t.h = u32at(d, 0x14 + 12);
    size_t at = 0x14 + 16; if (memcmp(&d[at], "GFX ", 4)) return t;
    const size_t gfxLen = (u32at(d, at + 8) >> 8);
    t.bytes.assign(d.begin() + at + 12, d.begin() + at + 12 + gfxLen);
    at += 8 + u32at(d, at + 4); if (memcmp(&d[at], "PAL ", 4)) return t;
    const size_t palLen = (u32at(d, at + 8) >> 8) / 2;
    for (size_t i = 0; i < palLen; ++i) t.palette.push_back(d[at + 12 + 2*i] | d[at + 13 + 2*i] << 8);
    t.ok = t.bytes.size() >= t.w * t.h / 2 && !t.palette.empty(); return t;
}
static Tile loadBmp4(const std::string &p) {
    Tile t; auto d = readAll(p); if (d.size() < 0x76 || d[0] != 'B' || d[1] != 'M') return t;
    const u32 off = u32at(d, 0x0A); const int w = int(u32at(d, 0x12)), h = int(u32at(d, 0x16));
    const unsigned bpp = d[0x1C] | d[0x1D] << 8;
    if (bpp != 4 || w <= 0 || h == 0) return t;
    t.w = w; t.h = std::abs(h); const size_t stride = ((w * 4 + 31) / 32) * 4;
    for (int i = 0; i < 16; ++i) { const u8 b = d[0x36 + i*4], g = d[0x37 + i*4], r = d[0x38 + i*4];
        t.palette.push_back((r == 0xFF && g == 0 && b == 0xFF) ? 0 : (0x8000 | (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10)); }
    t.bytes.assign(t.w * t.h / 2, 0);
    for (unsigned y = 0; y < t.h; ++y) { const unsigned sr = h > 0 ? t.h - 1 - y : y;
        for (unsigned x = 0; x < t.w; ++x) { const u8 v = d[off + sr * stride + x / 2]; const unsigned c = (x & 1) ? v & 15 : v >> 4;
            nav_folder_write(&t.bytes[0], t.w / 2, x, y, c); } }
    t.ok = true; return t;
}
static Tile loadTile(const std::string &base) { Tile t = loadGrf(base + ".grf"); if (!t.ok) t = loadBmp4(base + ".bmp"); return t; }
struct IconArt { u8 bytes[512]; u16 pal[16]; };
static std::vector<std::string> split(const std::string &s, char c) {
    std::vector<std::string> out; std::string cur;
    for (char ch : s) { if (ch == c) { out.push_back(cur); cur.clear(); } else cur += ch; }
    out.push_back(cur); return out;
}
static std::vector<std::string> artDirs;
static IconArt *loadIcon(const std::string &name) {
    for (const std::string &dir : artDirs) {
        auto i = readAll(dir + "/" + name + ".icon"), p = readAll(dir + "/" + name + ".pal");
        if (i.size() != 512 || p.size() != 32) continue;
        IconArt *ic = new IconArt; memcpy(ic->bytes, &i[0], 512); for (int k = 0; k < 16; ++k) ic->pal[k] = p[2*k] | p[2*k+1] << 8;
        return ic;
    }
    fprintf(stderr, "icon %s not found\n", name.c_str()); exit(1);
}

// ------------------------------------------------------------- output
struct CellsOut {
    FILE *f = nullptr; u32 count = 0;
    void open(const std::string &p) { f = fopen(p.c_str(), "wb"); if (!f) { fprintf(stderr, "cannot write %s\n", p.c_str()); exit(1); } fwrite("NVCL", 1, 4, f); fwrite(&count, 4, 1, f); }
    void add(const std::string &name, const u16 *px, const u8 *al) {
        u16 len = u16(name.size()); fwrite(&len, 2, 1, f); fwrite(name.data(), 1, len, f);
        u16 w = u16(W), h = u16(H); fwrite(&w, 2, 1, f); fwrite(&h, 2, 1, f);
        fwrite(px, 2, W * H, f); fwrite(al, 1, W * H, f); ++count;
    }
    void close() { fseek(f, 4, SEEK_SET); fwrite(&count, 4, 1, f); fclose(f); }
};

// ------------------------------------------------------------- the sprite layer (as the sub engine reads it)
static u8 objMem[16384];
static const int WindowUnit = NAV_SPRITE_REPLY_BYTE / NAV_SPRITE_UNIT;   // navSpriteBudget.h
static const int SizeW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
static const int SizeH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
static void spriteLayer(const PowerReply::View &v, u8 *screen) {
    using namespace NavReplyArt;
    uint32_t block[64 * 8];
    if (v.main) {
        if (v.main == &Cloud) PowerReply::cloudTiles(v.glint, block);
        else memcpy(block, Tiles + v.main->firstTile * 8, v.main->tileCount * 32);
        memcpy(objMem + (WindowUnit + PowerReply::MainUnit) * 128, block, v.main->tileCount * 32);
    }
    if (v.marks) memcpy(objMem + (WindowUnit + PowerReply::MarksUnit) * 128, Tiles + v.marks->firstTile * 8, v.marks->tileCount * 32);
    PowerReply::Oam o[PowerReply::OamCount];
    PowerReply::oamFor(v, WindowUnit, 0, NAV_SPRITE_REPLY_PALETTE, o);
    memset(screen, 0, 256 * 192);
    for (int i = PowerReply::OamCount - 1; i >= 0; --i) {
        if (o[i].attr0 & 0x0200) continue;
        const int shape = o[i].attr0 >> 14, size = o[i].attr1 >> 14;
        const int w = SizeW[shape][size], h = SizeH[shape][size];
        int y = o[i].attr0 & 255; if (y >= 192) y -= 256;
        int x = o[i].attr1 & 511; if (x >= 256) x -= 512;
        const int base = (o[i].attr2 & 1023) * 128;
        for (int py = 0; py < h; ++py) for (int px = 0; px < w; ++px) {
            const int tile = (py >> 3) * (w >> 3) + (px >> 3);
            const u8 b = objMem[base + tile * 32 + (py & 7) * 4 + (px & 7) / 2];
            const int c = (px & 1) ? b >> 4 : b & 15;
            const int sx = x + px, sy = y + py;
            if (c && sx >= 0 && sx < 256 && sy >= 0 && sy < 192) screen[sy * 256 + sx] = u8(c);
        }
    }
}

// ------------------------------------------------------------- the closed case (gameCase.cpp, transcribed)
constexpr int FacePixels = 128 * 128, TexturePixels = FacePixels * 2 + 16 * 128;
static u16 caseArt[TexturePixels]; static int caseFlags = 0;
struct CaseSim {
    bool on = false, automatic = true; int yaw = -2000, scale = 4096, zoom = 4096; u32 motionAge = 0;
    Look look;
    // gameCase.cpp caseCanLook(): the closed case, fully on stage, nothing moving it.
    bool canLook() const { return on && scale == 4096; }
    void tick() {
        look.tick(canLook());                               // gameCase.cpp: first in the per-frame loop
        if (automatic) {                                    // the idle turntable
            ++motionAge;
            int targetYaw = -2000;
            if (caseFlags & 2) { const int phase = int(motionAge % GameCaseAutoMotion::Period);
                targetYaw = GameCaseAutoMotion::targetYaw(phase, hsin(GameCaseAutoMotion::waveAngle(phase))); }
            else targetYaw += hsin(int(motionAge * 48)) / 12;
            const int delta = ((targetYaw - yaw + 16384) & 32767) - 16384;
            yaw += delta / 4;
        }
        yaw &= 32767;
    }
    GameCaseRaster::Pose pose() const {                     // gameCase.cpp gameCaseTick(): the pose, the look added
        const int tilt = -420 + (automatic ? hsin(int(motionAge * 36)) / 56 : 0);
        const int shownYaw = (yaw + look.yaw) & 32767;
        const int lift = GameCaseRaster::RestLift + (automatic ? hsin(int(motionAge * 36)) / 8 : 0) + look.liftQ8();
        return GameCaseRaster::Pose{hsin(shownYaw), hcos(shownYaw), hsin(tilt), hcos(tilt), scale * zoom / 4096, lift, scale};
    }
    void draw(u16 *frame, u8 *alpha) {                      // drawExterior() (v59e31: the ground from stageGround.h)
        static GameCaseInteriorRaster::Scene scene;
        memset(alpha, 0, W * H);
        const GameCaseRaster::Pose p = pose();
        scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = p;
        scene.hingeSin = 0; scene.hingeCos = 4096; scene.shift = 0; scene.offsetZ = 0;
        // gameCase.cpp caseGround(): the one ground model (stageGround.h), from rest.
        int corners[16][3]; scene.caseCorners(corners);
        scene.groundShadow(frame, alpha, corners, 16,
            StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, zoom, GameCaseInteriorRaster::CaseCamera), zoom, GameCaseRaster::RestLift);
        const u16 *spine = caseFlags & 4 ? caseArt + FacePixels * 2 : nullptr;
        scene.casePanel(false, caseFlags & 2 ? caseArt + FacePixels : nullptr, nullptr, spine);
        scene.casePanel(true, caseArt, nullptr, spine);
        scene.draw(frame, alpha);
    }
};

int main(int argc, char **argv) {
    if (argc < 7) { fprintf(stderr, "usage: replyscene <out> <theme-dir> <art-dirs> <stage r16,g16,b16> <backdrop hex> <script>\n"); return 2; }
    const std::string out = argv[1];
    artDirs = split(argv[3], ':');
    Tile box = loadTile(std::string(argv[2]) + "/box");
    if (!box.ok) { fprintf(stderr, "theme box tile not loadable from %s\n", argv[2]); return 1; }
    PowerReply::Theme theme;
    { const auto t = split(argv[4], ','); theme.stage.r = u16(atoi(t[0].c_str())); theme.stage.g = u16(atoi(t[1].c_str())); theme.stage.b = u16(atoi(t[2].c_str())); }
    theme.homeBackdrop = u16(strtoul(argv[5], nullptr, 16));
    u16 pal[16]; PowerReply::palette(theme, pal);
    { FILE *f = fopen((out + ".pal").c_str(), "wb"); fwrite(pal, 2, 16, f); fclose(f); }

    struct Ev { int tick; std::string cmd; };
    std::vector<Ev> script; int endTick = 0; bool firstEver = false;
    for (const std::string &item : split(argv[6], ',')) {
        if (item.empty()) continue;
        const size_t c = item.find(':'); Ev e{atoi(item.substr(0, c).c_str()), item.substr(c + 1)};
        if (e.cmd == "end") endTick = e.tick; else if (e.cmd == "first") firstEver = true; else script.push_back(e);
    }

    State *stp = new State; State &st = *stp;
    Batch *batch = new Batch;
    CaseSim cs;
    static u16 px[GameCaseRaster::Pixels], shownPx[GameCaseRaster::Pixels]; static u8 al[GameCaseRaster::Pixels], shownAl[GameCaseRaster::Pixels];
    memset(px, 0, sizeof px); memset(al, 0, sizeof al);
    CellsOut cells; cells.open(out + ".cells");
    FILE *obj = fopen((out + ".obj").c_str(), "wb");
    FILE *log = fopen((out + ".tsv").c_str(), "w");
    fprintf(log, "tick\tpainted\tlookYaw\tlookPerk\tcanAct\tactive\tmain\tmx\tmy\tmarks\tkx\tky\tglint\tsound\trate\tlooked\tbox\n");
    PowerReply::Reply reply;
    Rect last; bool lastValid = false; u32 lastKey = 0;
    std::vector<IconArt *> papers; IconArt *mainIcon = nullptr; int pendingAttach = -1;
    int lastDx = 0, lastDy = 0;
    PowerReply::View lastView; bool lastViewValid = false;
    static u8 screen[256 * 192];
    auto sourceFor = [&](Kind k, IconArt *ic) {
        Source s; s.material = &box.bytes[0]; s.materialPalette = &box.palette[0]; s.materialColours = unsigned(box.palette.size());
        if (ic && k != Kind::Back) { s.icon = ic->bytes; s.iconPalette = ic->pal; }
        return s;
    };
    for (int t = 0; t <= endTick; ++t) {
        bool tapNow = false;
        for (const Ev &e : script) if (e.tick == t) {
            const auto kv = split(e.cmd, '='); const std::string &k = kv[0];
            if (k == "folder") {   // "none" = no category icon; "dir" = a folder child (no icon)
                const auto a = split(kv[1], '/'); mainIcon = a[0] == "none" ? nullptr : loadIcon(a[0]); papers.clear();
                for (size_t i = 1; i < a.size(); ++i) papers.push_back(a[i] == "dir" ? nullptr : loadIcon(a[i]));
                st.select(Kind::Folder, 7, sourceFor(Kind::Folder, mainIcon), false); pendingAttach = t + 1;
            } else if (k == "back") st.select(Kind::Back, 9, sourceFor(Kind::Back, nullptr), false);
            else if (k == "app") { mainIcon = loadIcon(kv[1]); st.select(Kind::App, 11, sourceFor(Kind::App, mainIcon), false); }
            else if (k == "case") {
                auto d = readAll(kv[1]);
                if (d.size() != 32 + sizeof(caseArt) || memcmp(&d[0], "TWCB", 4)) { fprintf(stderr, "case art %s not loadable\n", kv[1].c_str()); return 1; }
                caseFlags = d[5]; memcpy(caseArt, &d[32], sizeof(caseArt)); cs.on = true; st.release();
            } else if (k == "enter") st.commit(Action::Enter, st.current().id);
            else if (k == "release") st.release();
            else if (k == "tap") tapNow = true;
            else { fprintf(stderr, "unknown command %s\n", e.cmd.c_str()); return 2; }
        }
        if (pendingAttach == t) {
            NavFolderContents::Sample s; s.ready = true; s.count = int(std::min<size_t>(papers.size(), 3)); s.empty = s.count == 0; s.unknown = false;
            for (int i = 0; i < s.count; ++i) {
                if (!papers[i]) { s.children[i].kind = NavFolderContents::Kind::Folder; s.children[i].hasIcon = false; continue; }
                s.children[i].kind = NavFolderContents::Kind::File; s.children[i].hasIcon = true;
                memcpy(s.children[i].icon, papers[i]->bytes, 512); memcpy(s.children[i].palette, papers[i]->pal, 32); }
            for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder && st.attachChildren(slot->id, slot->generation, s)) break;
        }
        // ---- powerReplyService()
        reply.tick();
        int looked = -1; std::string boxNote = "-";
        if (tapNow) {
            const int hold = reply.holdFor(firstEver);
            bool took = st.look.press(st.lookCanAct(), hold);                       // navObjectLook()
            if (!took && cs.on) took = cs.look.press(cs.canLook(), hold);          // gameCaseLook()
            looked = took ? 1 : 0;
            PowerReply::Anchor at = reply.at;
            if (!reply.active) {                                                   // gameCaseStageBounds() over what is shown
                int ax0 = W, ay0 = H, ax1 = 0, ay1 = 0;
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (shownAl[y * W + x]) { ax0 = std::min(ax0, x); ax1 = std::max(ax1, x + 1); ay0 = std::min(ay0, y); ay1 = y + 1; }
                int bx1 = ax1 + 32, by0 = ay0 + 20;
                if (cs.on && ax1 > ax0) PowerReply::caseTurnBox(ax0 + 32, ax1 + 32, cs.scale * cs.zoom / 4096, bx1, by0);   // gameCaseStageBounds()
                at = ax1 > ax0 ? PowerReply::anchorFor(bx1, by0) : PowerReply::anchorFor(PowerReply::DefaultX1, PowerReply::DefaultY0);
                char b[64]; snprintf(b, sizeof b, "%d,%d,%d,%d", ax0 + 32, ay0 + 20, ax1 + 32, ay1 + 20); boxNote = b;
            }
            if (reply.tap(firstEver, took, at)) firstEver = false;
        }
        int rate = 0; const PowerReply::Sound snd = reply.takeSound(rate);
        const PowerReply::View v = reply.view();
        // ---- gameCaseTick()
        bool painted = false;
        if (cs.on) {
            cs.tick(); cs.draw(px, al); painted = true;
        } else {
            st.tick(1);
            if (!st.active()) { if (lastValid) { memset(al, 0, sizeof al); lastValid = false; last = Rect{}; painted = true; } }
            else {
                const uint32_t key = st.paintKey();
                if (!(lastValid && key == lastKey)) {
                    if (!lastValid) memset(al, 0, sizeof al);
                    last = paint(st, *batch, trig, px, al, last); lastKey = key; lastValid = true; painted = true;
                }
            }
        }
        // what lands on screen: Back's picture placed over by its look (navObjectScene.cpp)
        const Placement place = chargePlacement(st.leaving, st.crouch, st.hop, st.charge);
        const bool backLook = !cs.on && st.current().kind == Kind::Back;
        const int dx = place.dx + (backLook ? st.look.placeX() : 0), dy = place.dy + (backLook ? st.look.placeY() : 0);
        if (painted || dx != lastDx || dy != lastDy) {
            memset(shownAl, 0, sizeof shownAl);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const int sx = x - dx, sy = y - dy;
                if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
                shownPx[y * W + x] = px[sy * W + sx]; shownAl[y * W + x] = al[sy * W + sx];
            }
            char nm[16]; snprintf(nm, sizeof nm, "t%04d", t); cells.add(nm, shownPx, shownAl);
            lastDx = dx; lastDy = dy;
        }
        // ---- the VBlank: the sprite layer
        const bool changed = !lastViewValid || v != lastView;
        const u8 flag = changed ? 1 : 0; fwrite(&flag, 1, 1, obj);
        if (changed) { spriteLayer(v, screen); fwrite(screen, 1, sizeof screen, obj); lastView = v; lastViewValid = true; }
        auto name = [](const NavReplyArt::Frame *f) -> const char * {
            using namespace NavReplyArt;
            return !f ? "-" : f == &QRest ? "QRest" : f == &QSmall ? "QSmall" : f == &TicksPop ? "TicksPop" : f == &TicksShake ? "TicksShake" : f == &Cloud ? "Cloud" : "CloudSmall";
        };
        const Look &lk = cs.on ? cs.look : st.look;
        fprintf(log, "%d\t%d\t%d\t%d\t%d\t%d\t%s\t%d\t%d\t%s\t%d\t%d\t%d\t%s\t%d\t%d\t%s\n", t, painted ? 1 : 0, lk.yaw, lk.perk,
                cs.on ? int(cs.canLook()) : int(st.lookCanAct()), reply.active ? 1 : 0, name(v.main), v.mainX, v.mainY, name(v.marks), v.marksX, v.marksY, v.glint,
                snd == PowerReply::Sound::Question ? "Question" : snd == PowerReply::Sound::Hm ? "Hm" : snd == PowerReply::Sound::Plip ? "Plip" : "-",
                snd == PowerReply::Sound::None ? 0 : rate, looked, boxNote.c_str());
    }
    cells.close(); fclose(obj); fclose(log);
    printf("%s: %d ticks, %u cells\n", out.c_str(), endTick + 1, cells.count);
    return 0;
}
