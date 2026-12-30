// X16: exercise the actual object builder and span raster with coordinate art.
// The App plaque (role 4) is on the screen's own grid: every adjacent covered
// screen pixel must advance exactly one source pixel, in the same axis.
// Clipped/occluded pixels do not constitute resampling.
// The folder's pictures (role 0 its face, 1-3 its cards) are printed ON their
// leaf and cards since 2026-12-17 (the owner: "the pictures are not even
// actually on the papers ... nor are they aligned with the papers"), so they
// turn and lean with them. For those the check is that the mapping never
// tears: one pixel to the right is 0-2 source columns on and at most one row
// away; one pixel down is 0-2 rows on and at most one column away.
#include "render_model.h"
#include <memory>
#include <cstdio>
#include <vector>

int main() {
    makeArt();
    long pairs = 0; int failures = 0, faces[5] = {};
    for (Kind kind : {Kind::Folder, Kind::App}) {
        auto st = std::make_unique<State>();
        st->select(kind, 1, sourceFor(kind), false);
        if (kind == Kind::Folder) attach3(*st);
        for (int t = 0; t < 120; ++t) st->tick(1);
        Slot &slot = st->current();
        for (int i = 0; i < 1024; ++i) {
            slot.icon[i] = uint16_t(0x8000 | i);
            for (int c = 0; c < 3; ++c) slot.childIcon[c][i] = uint16_t(0x8000 | i);
        }
        auto batch = std::make_unique<Batch>();
        std::vector<uint16_t> px(Pixels); std::vector<uint8_t> al(Pixels);
        // Closed idle, including all three papers' autonomous pops, then the
        // settled open-folder pose. A resting object includes its idle sway.
        for (int t = 0; t < 1200; ++t) {
            if (t == 600 && kind == Kind::Folder) st->commit(Action::Enter, 1);
            st->tick(1);
            paint(*st, *batch, trig, frame, alpha, Rect{}, PaintBody);
            if (t >= 600 && t < 720) continue; // intentional enter transition
            for (int i = 0; i < batch->count; ++i) {
                Face f = batch->faces[i];
                if (!f.tex) continue;
                int role = kind == Kind::App ? 4 : 0;
                for (int c = 0; c < 3; ++c) if (f.tex == slot.childIcon[c]) role = c + 1;
                f.shadow = nullptr; // inspect coordinates before lighting
                std::fill(px.begin(), px.end(), 0); std::fill(al.begin(), al.end(), 0);
                Rect dirty; fill(f, px.data(), al.data(), dirty);
                int seen = 0;
                for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) {
                    const int at = y * Width + x;
                    if (!al[at]) continue;
                    ++seen;
                    auto check = [&](int next, int delta) {
                        if (!al[next]) return;
                        ++pairs;
                        bool bad = int(px[next]) - int(px[at]) != delta;
                        if (role != 4) {
                            const int su = px[at] & 31, sv = (px[at] >> 5) & 31, nu = px[next] & 31, nv = (px[next] >> 5) & 31;
                            const int along = delta == 1 ? nu - su : nv - sv, across = delta == 1 ? nv - sv : nu - su;
                            bad = along < 0 || along > 2 || across < -1 || across > 1;
                        }
                        if (bad) {
                            if (failures++ < 8) std::printf("FAIL role=%d tick=%d at=%d,%d source=%04x next=%04x expected-delta=%d\n", role, t, x, y, px[at], px[next], delta);
                        }
                    };
                    if (x + 1 < Width) check(at + 1, 1);
                    if (y + 1 < Height) check(at + Width, 32);
                }
                if (seen) ++faces[role];
                if (role == 4 && t < 600 && seen != 1024) {
                    if (failures++ < 8) std::printf("FAIL role=%d tick=%d only %d/1024 source pixels survive\n", role, t, seen);
                }
            }
        }
    }
    for (int i = 0; i < 5; ++i) {
        std::printf("role %d: %d visible faces\n", i, faces[i]);
        if (faces[i] < 100) ++failures;
    }
    std::printf("%s pixel_scaling: %ld horizontal/vertical pixel pairs, %d failures\n", failures ? "FAIL" : "PASS", pairs, failures);
    return failures ? 1 : 0;
}
