// Does the Back arrow ever STEP, and does it step worse than the rest of the
// family does in the same situation?
//
// The question this answers is the one the owner actually asks: "did anything
// jump?". So it measures what is on the screen, not what the springs hold - it
// drives the PRODUCT'S OWN State and paint() into a clean arena and, tick by
// tick, takes the bounding box and the centroid of the pixels paint() wrote.
// The number reported for a drive is the WORST change between two consecutive
// ticks: the furthest any edge of the drawn box moved, and how far the centroid
// moved.
//
// The bound is not invented here. The folder and the App plaque are driven
// through exactly the same drives, and whatever the arrow does has to be inside
// what they do - they are continuous solids rebuilt every frame, so their
// numbers ARE "what this family looks like when a press lands mid-arrival".
//
// Built four times by run-back-arrow-prerender.sh - two pictures x two arrows:
//   NAV_OBJECT_SHADOW=1  body and ground shadow together: the DRAWN picture,
//                        what paint() writes and the scene composites. This is
//                        the one that is ASSERTED, and it is what the bound was
//                        asked for.
//   NAV_OBJECT_SHADOW=0  every non-zero alpha is the body, so this is the body
//                        alone. Printed, not asserted: a thin curved arrow's
//                        body centroid genuinely swings further than a folder
//                        slab's, so the folder is not a bound for it - the
//                        continuous polygon arrow is, and it is carried in as
//                        --ref and every drive that exceeds it is named.
//   NAV_BACK_ARROW_PRERENDER=0  the continuous polygon arrow this one replaces,
//                        same springs, same paint path: the like-for-like
//                        reference, written out as the --ref table.
//
//   nav_back_arrow_jump_test <out-dir> [drive-to-dump] [--ref <tsv>]
//
// Exit 0 = the arrow is inside the family's own envelope on every drive.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"

using namespace NavObject;

static int hsin(int a) { return int(__builtin_round(__builtin_sin(double(a & 32767) * 2.0 * 3.14159265358979323846 / 32768.0) * 4096.0)); }
static int hcos(int a) { return int(__builtin_round(__builtin_cos(double(a & 32767) * 2.0 * 3.14159265358979323846 / 32768.0) * 4096.0)); }
static const Trig trig{hsin, hcos};

static uint16_t px[GameCaseRaster::Pixels];
static uint8_t al[GameCaseRaster::Pixels];
static Batch batch;
static const uint32_t Id = 7;

static Source mkSource() { Source s; s.adopt(); return s; }

// What is on the screen this tick.
struct Shot {
    bool on = false;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    double cx = 0, cy = 0;
};

static Shot shotOfArena() {
    Shot s;
    long n = 0; double sx = 0, sy = 0;
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    for (int y = 0; y < GameCaseRaster::Height; ++y)
        for (int x = 0; x < GameCaseRaster::Width; ++x)
            if (al[y * GameCaseRaster::Width + x]) {
                ++n; sx += x; sy += y;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (!n) return s;
    s.on = true; s.x0 = x0; s.y0 = y0; s.x1 = x1 + 1; s.y1 = y1 + 1;
    s.cx = sx / double(n); s.cy = sy / double(n);
    return s;
}

// ------------------------------------------------------------------- drives
//
// One drive is a list of (tick, what). `select` is the cursor landing on the
// object (and, on the object already current, the re-affirm that TAKES A
// COMMIT BACK - the product's own change of mind); `release` is the cursor
// moving off it; `commit` is A or B.
struct Ev { int tick; const char *what; };
struct Drive { std::string name; std::vector<Ev> ev; int ticks; };

// Tick 0 is the swap, which paints nothing; arrive[m] is shown at tick m + 1.
// A commit only takes effect once the object is visible, so the earliest press
// anyone can make lands at tick 2, with arrive[0] on the screen: that is k = 0.
static int pressTick(int k) { return k + 2; }

static std::vector<Drive> drives() {
    std::vector<Drive> d;
    char buf[64];
    // The defect itself: a press at every tick of the 15-tick arrival.
    for (int k = 0; k <= 14; ++k) {
        std::snprintf(buf, sizeof buf, "press-at-%d", k);
        d.push_back({buf, {{0, "select"}, {pressTick(k), "commit"}}, 46});
    }
    // Mirror 1: the press taken back again, at every distance from the press,
    // while the arrow is still growing.
    for (int k : {0, 2, 4, 6})
        for (int gap = 1; gap <= 4; ++gap) {
            std::snprintf(buf, sizeof buf, "cancel-k%d-after%d", k, gap);
            d.push_back({buf, {{0, "select"}, {pressTick(k), "commit"}, {pressTick(k) + gap, "select"}}, 60});
        }
    // Mirror 2: the cursor moves off again before the arrow has finished
    // arriving - ordinary scrolling past a `..` row.
    for (int r = 1; r <= 15; ++r) {
        std::snprintf(buf, sizeof buf, "scroll-past-%d", r);
        d.push_back({buf, {{0, "select"}, {r + 1, "release"}}, 46});
    }
    // Mirror 3: a press while it is LEAVING.
    for (int r : {2, 4, 6})
        for (int gap = 1; gap <= 3; ++gap) {
            std::snprintf(buf, sizeof buf, "press-in-leave-r%d-after%d", r, gap);
            d.push_back({buf, {{0, "select"}, {r + 1, "release"}, {r + 1 + gap, "commit"}}, 46});
        }
    // Mirror 4: it starts to leave, the cursor comes back, and then a press -
    // the other way into a part-grown travel.
    for (int r : {2, 4, 6}) {
        std::snprintf(buf, sizeof buf, "leave-return-press-r%d", r);
        d.push_back({buf, {{0, "select"}, {r + 1, "release"}, {r + 3, "select"}, {r + 5, "commit"}}, 60});
    }
    // Mirror 5: the cursor moves off DURING a part-grown travel.
    for (int k : {0, 2, 4, 6})
        for (int gap = 1; gap <= 3; ++gap) {
            std::snprintf(buf, sizeof buf, "leave-in-travel-k%d-after%d", k, gap);
            d.push_back({buf, {{0, "select"}, {pressTick(k), "commit"}, {pressTick(k) + gap, "release"}}, 46});
        }
    return d;
}

struct Worst { double edge = 0, cent = 0; int tick = -1, centTick = -1; };

static const char *dumpName = nullptr;

static Worst runDrive(Kind kind, Action act, const Drive &dr) {
    State st; Rect last;
    std::vector<Shot> shots;
    const bool dump = dumpName && dr.name == dumpName && kind == Kind::Back;
    if (dump) std::printf("\ntick %-9s presence travel |  x0  y0  x1  y1    cx    cy | dEdge dCent\n", dr.name.c_str());
    for (int t = 0; t < dr.ticks; ++t) {
        for (const Ev &e : dr.ev) {
            if (e.tick != t) continue;
            const std::string w = e.what;
            if (w == "select") st.select(kind, Id, mkSource(), false);
            else if (w == "release") st.release();
            else if (w == "commit") st.commit(act, Id);
        }
        st.tick(1);
        std::memset(px, 0, sizeof px);
        std::memset(al, 0, sizeof al);
        last = paint(st, batch, trig, px, al, last);
        shots.push_back(shotOfArena());
        if (dump && shots.back().on) {
            const Shot &s = shots.back();
            double de = 0, dc = 0;
            if (shots.size() > 1 && shots[shots.size() - 2].on) {
                const Shot &p = shots[shots.size() - 2];
                de = std::max(std::max(std::abs(double(s.x0 - p.x0)), std::abs(double(s.x1 - p.x1))),
                              std::max(std::abs(double(s.y0 - p.y0)), std::abs(double(s.y1 - p.y1))));
                dc = std::hypot(s.cx - p.cx, s.cy - p.cy);
            }
#if NAV_BACK_ARROW_PRERENDER
            std::printf("%4d strip %d/%-3d %8d %6d | %3d %3d %3d %3d %5.1f %5.1f | %5.1f %5.2f\n",
                        t, st.backStrip, st.backFrame, st.presence, st.travel,
                        s.x0, s.y0, s.x1, s.y1, s.cx, s.cy, de, dc);
#else
            std::printf("%4d %-9s %8d %6d | %3d %3d %3d %3d %5.1f %5.1f | %5.1f %5.2f\n",
                        t, "(polygon)", st.presence, st.travel, s.x0, s.y0, s.x1, s.y1, s.cx, s.cy, de, dc);
#endif
        }
    }
    Worst w;
    for (size_t i = 1; i < shots.size(); ++i) {
        // Only compare two ticks that BOTH have something on the screen: an
        // object appearing or finally gone is not a step of anything.
        if (!shots[i].on || !shots[i - 1].on) continue;
        const double e = std::max(std::max(std::abs(double(shots[i].x0 - shots[i - 1].x0)),
                                           std::abs(double(shots[i].x1 - shots[i - 1].x1))),
                                  std::max(std::abs(double(shots[i].y0 - shots[i - 1].y0)),
                                           std::abs(double(shots[i].y1 - shots[i - 1].y1))));
        const double c = std::hypot(shots[i].cx - shots[i - 1].cx, shots[i].cy - shots[i - 1].cy);
        if (e > w.edge) { w.edge = e; w.tick = int(i); }
        if (c > w.cent) { w.cent = c; w.centTick = int(i); }
    }
    return w;
}

// The continuous polygon arrow's own table, when one was produced first.
static std::vector<std::pair<double, double>> readRef(const std::string &path, const std::vector<Drive> &ds) {
    std::vector<std::pair<double, double>> out;
    FILE *f = std::fopen(path.c_str(), "r");
    if (!f) { std::fprintf(stderr, "cannot read the reference table %s\n", path.c_str()); std::exit(2); }
    char line[512];
    if (!std::fgets(line, sizeof line, f)) { std::fclose(f); std::exit(2); }
    while (std::fgets(line, sizeof line, f)) {
        char name[128]; double e = 0, c = 0; int t = 0, ct = 0;
        if (std::sscanf(line, "%127s\t%lf\t%d\t%lf\t%d", name, &e, &t, &c, &ct) >= 4) out.push_back({e, c});
    }
    std::fclose(f);
    if (out.size() != ds.size()) { std::fprintf(stderr, "the reference table has %d rows, the drives are %d\n", int(out.size()), int(ds.size())); std::exit(2); }
    return out;
}

int main(int argc, char **argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    std::string refPath;
    for (int i = 2; i < argc; ++i) {
        if (std::string(argv[i]) == "--ref" && i + 1 < argc) refPath = argv[++i];
        else dumpName = argv[i];               // tick by tick for one named drive
    }
    const std::vector<Drive> ds = drives();
    const char *what = NAV_OBJECT_SHADOW ? "body and ground shadow together - the DRAWN picture" : "the body alone";
    const std::vector<std::pair<double, double>> ref = refPath.empty()
        ? std::vector<std::pair<double, double>>() : readRef(refPath, ds);

    std::printf("the drawn picture's worst change between two consecutive ticks, %s\n", what);
    std::printf("(edge = the furthest any edge of the drawn box moved, px; centroid = how far the centroid moved, px)\n\n");

    // The family's own envelope over exactly these drives.
    double boundEdge = 0, boundCent = 0;
    std::string boundEdgeAt, boundCentAt;
    for (size_t di = 0; di < ds.size(); ++di) {
        const Drive &dr = ds[di];
        for (int which = 0; which < 3; ++which) {
            const Kind k = which == 2 ? Kind::App : Kind::Folder;
            const Action a = which == 0 ? Action::Enter : Action::Back;
            const Worst w = runDrive(k, a, dr);
            if (w.edge > boundEdge) { boundEdge = w.edge; boundEdgeAt = dr.name + (which == 2 ? " (plaque)" : which ? " (folder, B)" : " (folder, A)"); }
            if (w.cent > boundCent) { boundCent = w.cent; boundCentAt = dr.name + (which == 2 ? " (plaque)" : which ? " (folder, B)" : " (folder, A)"); }
        }
        if (!ref.empty()) {
            if (ref[di].first > boundEdge) { boundEdge = ref[di].first; boundEdgeAt = dr.name + " (the polygon arrow)"; }
            if (ref[di].second > boundCent) { boundCent = ref[di].second; boundCentAt = dr.name + " (the polygon arrow)"; }
        }
    }
    std::printf("the family's own envelope over these same %d drives%s: edge %.2f px (%s), centroid %.2f px (%s)\n\n",
                int(ds.size()), ref.empty() ? "" : ", the polygon arrow it replaces included",
                boundEdge, boundEdgeAt.c_str(), boundCent, boundCentAt.c_str());

    FILE *f = std::fopen((out + "/jumps-shadow" + (NAV_OBJECT_SHADOW ? "on" : "off") + ".tsv").c_str(), "w");
    if (!f) { std::fprintf(stderr, "cannot write the jump table\n"); return 2; }
    std::fprintf(f, "drive\tarrow_edge\tarrow_edge_tick\tarrow_centroid\tarrow_centroid_tick\t"
                    "folderA_edge\tfolderA_centroid\tfolderB_edge\tfolderB_centroid\tplaque_edge\tplaque_centroid\n");

    int over = 0;
    double worstEdge = 0, worstCent = 0, worstOver = 0;
    std::string worstEdgeAt, worstCentAt;
    std::printf("%-26s %14s | %13s %13s %13s %13s\n", "drive", "ARROW", "polygon arrow", "folder A", "folder B", "plaque");
    for (size_t di = 0; di < ds.size(); ++di) {
        const Drive &dr = ds[di];
        const Worst a = runDrive(Kind::Back, Action::Back, dr);
        const Worst fA = runDrive(Kind::Folder, Action::Enter, dr);
        const Worst fB = runDrive(Kind::Folder, Action::Back, dr);
        const Worst p = runDrive(Kind::App, Action::Back, dr);
        std::fprintf(f, "%s\t%.2f\t%d\t%.2f\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\n",
                     dr.name.c_str(), a.edge, a.tick, a.cent, a.centTick, fA.edge, fA.cent, fB.edge, fB.cent, p.edge, p.cent);
        const bool bad = a.edge > boundEdge || a.cent > boundCent;
        if (bad) {
            ++over;
            worstOver = std::max(worstOver, std::max(a.edge - boundEdge, a.cent - boundCent));
        }
        if (a.edge > worstEdge) { worstEdge = a.edge; worstEdgeAt = dr.name; }
        if (a.cent > worstCent) { worstCent = a.cent; worstCentAt = dr.name; }
        if (ref.empty())
            std::printf("%-26s %6.2f %6.2f%s|  %5s %5s   %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f\n",
                        dr.name.c_str(), a.edge, a.cent, bad ? " OVER " : " ", "-", "-",
                        fA.edge, fA.cent, fB.edge, fB.cent, p.edge, p.cent);
        else
            std::printf("%-26s %6.2f %6.2f%s| %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f %6.2f\n",
                        dr.name.c_str(), a.edge, a.cent, bad ? " OVER " : " ", ref[di].first, ref[di].second,
                        fA.edge, fA.cent, fB.edge, fB.cent, p.edge, p.cent);
    }
    std::fclose(f);

    // Asserted on the DRAWN picture (body and ground shadow together), which is
    // what paint() writes, what the scene composites and what the owner is
    // looking at. With the shadow compiled out this is the body's own outline,
    // which is a stricter and USEFUL view but not one the folder can bound: the
    // arrow is a thin curved mark and its body centroid genuinely swings
    // further. There it reports instead, and names what it found.
    const bool assertHere = NAV_OBJECT_SHADOW != 0;
    std::printf("\n%s the arrow's worst over %d drives: edge %.2f px (%s), centroid %.2f px (%s);\n"
                "     the envelope over the same drives is edge %.2f px, centroid %.2f px. %d drives outside it",
                over == 0 ? "PASS" : assertHere ? "FAIL" : "NOTE", int(ds.size()),
                worstEdge, worstEdgeAt.c_str(), worstCent, worstCentAt.c_str(), boundEdge, boundCent, over);
    if (over) std::printf(", by at most %.2f px", worstOver);
    std::printf(".\n");
    return (assertHere && over) ? 1 : 0;
}
