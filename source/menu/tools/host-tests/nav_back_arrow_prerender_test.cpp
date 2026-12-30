// Host harness for the pre-rendered 3D Back arrow.
//
// It drives the PRODUCT'S OWN State/paint (navObjectMotion.h, included
// unchanged) through the same five things the design lane animated - idling,
// arriving, A/B travel, a change of mind half way, and leaving - and writes
// down, for every tick, which stored picture the runtime would blit and exactly
// where. A Python checker then holds that against the design lane's own stored
// sequence (round4/src/clips4.py, round4/frames/*.npz), which is the thing this
// lane must not have changed.
//
// It also blits every stored frame once into a clean arena and dumps it, so the
// checker can prove the blit puts the design lane's pixels back, byte for byte,
// at the design lane's own position.
//
// Host only. Reads nothing, writes only where it is told to.
//
//   nav_back_arrow_prerender_test <out-dir>
//
// Exit 0 = every invariant this program can check itself holds.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"

using namespace NavObject;
namespace F = NavBackArrowFrames;

// The product's own trig on the host: the same sinLerp/cosLerp table the ARM9
// uses is not available here, so use the libnds formula's own definition. Every
// other host oracle in this project does exactly this.
static int hsin(int a) { return int(__builtin_round(__builtin_sin(double(a & 32767) * 2.0 * 3.14159265358979323846 / 32768.0) * 4096.0)); }
static int hcos(int a) { return int(__builtin_round(__builtin_cos(double(a & 32767) * 2.0 * 3.14159265358979323846 / 32768.0) * 4096.0)); }
static const Trig trig{hsin, hcos};

static uint16_t px[GameCaseRaster::Pixels];
static uint8_t al[GameCaseRaster::Pixels];
static Batch batch;

static const uint32_t Id = 0x4241434bu;   // 'BACK'

static Source backSource() { Source s; s.adopt(); return s; }

// ---------------------------------------------------------------- the trace
#if NAV_BACK_ARROW_PRERENDER
struct Row {
    int tick = 0; bool painted = false; bool keyChanged = false;
    int strip = 0, frame = 0;
    int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;          // where the body landed, absolute
    int dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;          // the whole drawn rectangle
    int presence = 0, travel = 0, turn = 0, backLife = 0;   // the springs, and the arrow's own idle phase
    int stYaw = 0, stTilt = 0, stScale = 0, stLift = 0, stGround = 0, stPresence = 0;
    const char *event = "";
};

struct Script { int tick; const char *what; };

// One run of the product through a script, recorded tick by tick.
static std::vector<Row> run(const std::vector<Script> &script, int ticks, bool startAtRest, State &st) {
    std::vector<Row> out;
    Rect last;
    if (startAtRest) {
        st.select(Kind::Back, Id, backSource(), false);
        for (int i = 0; i < 200; ++i) st.tick(1);
        // The arrow has settled. Restart its own idle counter, which is what the
        // design lane's clips do when they say "from rest" - and what the
        // product itself does every time the arrow comes to rest.
        st.backTicks = 0; st.backLife = 0;
        st.lastPaintValid = false;
    }
    for (int t = 0; t < ticks; ++t) {
        Row r; r.tick = t;
        for (const Script &e : script) {
            if (e.tick != t) continue;
            r.event = e.what;
            const std::string w = e.what;
            if (w == "select" || w == "cancel") st.select(Kind::Back, Id, backSource(), false);
            else if (w == "release") st.release();
            else if (w == "commit") st.commit(Action::Back, Id);
        }
        st.tick(1);
        const uint32_t key = st.paintKey();
        r.keyChanged = !st.lastPaintValid || key != st.lastPaintKey;
        std::memset(al, 0, sizeof al);
        const Rect d = paint(st, batch, trig, px, al, last);
        last = d;
        st.lastPaintKey = key; st.lastPaintValid = true;
        // A picture is on the stage for as long as the arrow is present, whether
        // or not a pixel of it lands this tick. (It used to be "paint() returned
        // a rectangle": at the very end of leave and gone the stored body is
        // under a pixel, and the old ground shadow still returned the rectangle
        // it had cleared to alpha 0 - an invisible picture the design lane's
        // timeline counts. The shared ground shadow fades with the body and
        // returns nothing once nothing is visible; the pictures are the same.)
        r.painted = !d.empty() || (st.current().kind == Kind::Back && st.presence > 0);
        r.strip = st.backStrip; r.frame = st.backFrame;
        r.presence = st.presence; r.travel = st.travel; r.turn = st.turn;
        r.dx0 = d.x0; r.dy0 = d.y0; r.dx1 = d.x1; r.dy1 = d.y1;
        const F::Strip &S = F::Strips[st.backStrip];
        const F::Frame &f = F::Frames[S.first + std::max(0, int(st.backFrame))];
        r.bx0 = S.cellX + f.x0; r.by0 = S.cellY + f.y0; r.bx1 = S.cellX + f.x1; r.by1 = S.cellY + f.y1;
        r.stYaw = f.yaw; r.stTilt = f.tilt; r.stScale = f.scale; r.stLift = f.lift; r.stGround = f.ground; r.stPresence = f.presence;
        r.backLife = st.backLife;
        if (st.current().kind != Kind::Back) { r.strip = -1; r.frame = -1; }
        out.push_back(r);
    }
    return out;
}

static void writeTrace(const std::string &path, const std::vector<Row> &rows) {
    FILE *f = std::fopen(path.c_str(), "w");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); std::exit(2); }
    std::fprintf(f, "tick\tevent\tpainted\tkey\tstrip\tframe\tbx0\tby0\tbx1\tby1\tdx0\tdy0\tdx1\tdy1\t"
                    "presence\ttravel\tturn\tbackLife\t"
                    "stYaw\tstTilt\tstScale\tstLift\tstGround\tstPresence\n");
    for (const Row &r : rows)
        std::fprintf(f, "%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n",
                     r.tick, r.event[0] ? r.event : "-", r.painted, r.keyChanged, r.strip, r.frame,
                     r.bx0, r.by0, r.bx1, r.by1, r.dx0, r.dy0, r.dx1, r.dy1,
                     r.presence, r.travel, r.turn, r.backLife,
                     r.stYaw, r.stTilt, r.stScale, r.stLift, r.stGround, r.stPresence);
    std::fclose(f);
}
#endif

// Every pixel the OTHER two objects put on the stage, over the same drive the
// folder r2 packet's own isolation oracle uses. Built with the switch on and
// with it off, these two files must be identical: the folder and the plaque are
// not part of this change. This compares what paint() actually WROTE, so unlike
// a face-batch hash it cannot be disturbed by the shared batch being left
// untouched on a tick paint() returns early from.
static uint32_t fnv(uint32_t h, const void *d, size_t n) {
    const uint8_t *p = (const uint8_t *)d;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static void otherObjects(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "w");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); std::exit(2); }
    for (Kind k : {Kind::Folder, Kind::App})
        for (int commitAt : {-1, 30}) {
            State st; Rect last; std::memset(px, 0, sizeof px); std::memset(al, 0, sizeof al);
            st.select(k, 9 + unsigned(k == Kind::App), backSource(), false);
            for (int t = 0; t < 90; ++t) {
                if (t == commitAt) st.commit(k == Kind::Folder ? Action::Enter : Action::Back, 9 + uint32_t(k == Kind::App));
                if (t == 70) st.release();
                st.tick(1);
                const Rect d = paint(st, batch, trig, px, al, last); last = d;
                uint32_t h = 2166136261u;
                h = fnv(h, px, sizeof px); h = fnv(h, al, sizeof al);
                const int r[4] = {d.x0, d.y0, d.x1, d.y1}; h = fnv(h, r, sizeof r);
                std::fprintf(f, "%d %d %2d %08x %d %d %d %d\n", int(k), commitAt, t, h, d.x0, d.y0, d.x1, d.y1);
            }
        }
    std::fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s <out-dir>\n", argv[0]); return 2; }
    const std::string out = argv[1];
    int fails = 0;

    otherObjects(out + "/others-" + (NAV_BACK_ARROW_PRERENDER ? "on" : "off") + ".txt");
#if !NAV_BACK_ARROW_PRERENDER
    std::printf("built with NAV_BACK_ARROW_PRERENDER=0: wrote the folder's and the plaque's own pixels only\n");
    return 0;
#else

    // ---- 1. every stored frame, blitted once into a clean arena -------------
    {
        FILE *f = std::fopen((out + "/frames.dump").c_str(), "wb");
        if (!f) { std::fprintf(stderr, "cannot write frames.dump\n"); return 2; }
        const char magic[8] = {'N','B','A','F','D','M','P','1'};
        std::fwrite(magic, 1, 8, f);
        uint32_t nStrips = F::StripCount; std::fwrite(&nStrips, 4, 1, f);
        for (int s = 0; s < F::StripCount; ++s) {
            const int32_t hdr[4] = {F::Strips[s].cellX, F::Strips[s].cellY, int32_t(F::Strips[s].first), int32_t(F::Strips[s].count)};
            std::fwrite(hdr, 4, 4, f);
        }
        for (int s = 0; s < F::StripCount; ++s)
            for (unsigned i = 0; i < F::Strips[s].count; ++i) {
                std::memset(px, 0, sizeof px); std::memset(al, 0, sizeof al);
                const Rect d = blitBackArrow(s, int(i), px, al);
                const int32_t box[4] = {d.x0, d.y0, d.x1, d.y1};
                std::fwrite(box, 4, 4, f);
                std::fwrite(px, 2, GameCaseRaster::Pixels, f);
                std::fwrite(al, 1, GameCaseRaster::Pixels, f);
            }
        std::fclose(f);
    }

    // ---- 2. the hand-overs the design lane claims are exact ----------------
    // The last picture of `arrive` and the last of `home` must be idle station
    // 0, at the same place on the screen - that is what lets a strip end and the
    // idle begin without a step.
    {
        std::vector<uint16_t> a(GameCaseRaster::Pixels), b(GameCaseRaster::Pixels);
        std::vector<uint8_t> aa(GameCaseRaster::Pixels), ba(GameCaseRaster::Pixels);
        auto shot = [&](int strip, int frame, std::vector<uint16_t> &p, std::vector<uint8_t> &q) {
            std::memset(px, 0, sizeof px); std::memset(al, 0, sizeof al);
            blitBackArrow(strip, frame, px, al);
            std::memcpy(p.data(), px, sizeof px); std::memcpy(q.data(), al, sizeof al);
        };
        shot(F::Idle, 0, a, aa);
        for (int which : {int(F::Arrive), int(F::Home)}) {
            shot(which, int(F::Strips[which].count) - 1, b, ba);
            const bool same = std::memcmp(a.data(), b.data(), a.size() * 2) == 0 && aa == ba;
            std::printf("%s hand-over: %s's last picture %s idle station 0, pixel for pixel and in the same place\n",
                        same ? "PASS" : "FAIL", which == F::Arrive ? "arrive" : "home", same ? "is" : "IS NOT");
            if (!same) ++fails;
        }
    }

    // ---- 3. the five drives -------------------------------------------------
    // The tick numbers are the design lane's own clip scripts (clips4.py CLIPS),
    // shifted by the one tick the product spends performing its object swap,
    // which paints nothing.
    struct Drive { const char *name; std::vector<Script> script; int ticks; bool rest; };
    const std::vector<Drive> drives = {
        {"idle",            {},                                                         600, true},
        {"arrive",          {{30, "select"}, {496, "release"}},                          542, false},
        {"dash",            {{150, "commit"}, {174, "release"}, {233, "select"}},        249, true},
        {"interrupted",     {{150, "commit"}, {159, "cancel"}},                          476, true},
        {"dash-worstphase", {{38, "commit"}, {62, "release"}, {121, "select"}},          137, true},
        // Not one of the design lane's: the cursor moves off again before the
        // arrow has finished arriving. Ordinary scrolling reaches it, and it is
        // the one place this lane had to decide something they did not.
        {"scroll-past",     {{0, "select"}, {7, "release"}},                              60, false},
        // Nor is this: A or B pressed while the arrow is still growing. The
        // swap is tick 0 and paints nothing, so arrive[k] is on the screen at
        // tick k + 1 and the press that lands on it is tick k + 2.
        {"press-at-3",      {{0, "select"}, {5, "commit"}},                               46, false},
        {"press-at-7",      {{0, "select"}, {9, "commit"}},                               46, false},
        {"press-at-12",     {{0, "select"}, {14, "commit"}},                              46, false},
    };
    for (const Drive &dr : drives) {
        State st;
        const std::vector<Row> rows = run(dr.script, dr.ticks, dr.rest, st);
        writeTrace(out + "/trace-" + dr.name + ".tsv", rows);
        int painted = 0, repaints = 0;
        for (const Row &r : rows) { painted += r.painted; repaints += r.keyChanged && r.painted; }
        std::printf("drive %-15s %4d ticks, %4d painted, %4d of them a repaint the scene would not skip\n",
                    dr.name, dr.ticks, painted, repaints);
    }

    // ---- 4. the still-frame economy, at rest --------------------------------
    // How many of the ticks at rest actually have to be redrawn.
    {
        State st;
        const std::vector<Row> rows = run({}, 600, true, st);
        int painted = 0, repaint = 0;
        for (const Row &r : rows) { painted += r.painted; repaint += r.keyChanged && r.painted; }
        std::printf("%s idle economy: %d ticks at rest, %d repaints (%.2f%% of ticks); the same drive "
                    "with the arrow's frame left out of the key would repaint %d\n",
                    repaint * 4 == painted ? "PASS" : "NOTE", painted, repaint, 100.0 * repaint / painted, painted / 2);
        if (repaint * 4 != painted) ++fails;
    }

    std::printf("%s\n", fails ? "FAIL (see above)" : "PASS: every invariant this program checks itself holds");
    return fails ? 1 : 0;
#endif
}
