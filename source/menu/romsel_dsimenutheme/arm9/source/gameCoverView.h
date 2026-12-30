#pragma once
#include <algorithm>

namespace GameCover {
// Source position and scale are Q8. At 256 each original scan pixel occupies
// exactly one display pixel. Clamp the viewport, not just its centre.
struct View {
    int width = 1, height = 1, scale = 256, x = 0, y = 0;
    int fitScale() const { return std::clamp(std::min(256 * 256 / width, 192 * 256 / height), 1, 256); }
    int halfWidth() const { return 128 * 65536 / scale; }
    int halfHeight() const { return 96 * 65536 / scale; }
    // An odd-sized page is centred on half a source pixel. At integer zoom
    // the manual raster must instead put each original pixel on a whole grid;
    // keep the logical pan position so fractional zoom still moves smoothly.
    int rasterOrigin(int p) const {
        if (scale % 256) return p;
        return p >= 0 ? ((p + 128) / 256) * 256 : -((-p + 127) / 256) * 256;
    }
    int rasterLeft() const { return rasterOrigin(x - halfWidth()); }
    int rasterTop() const { return rasterOrigin(y - halfHeight()); }
    void clamp() {
        scale = std::clamp(scale, fitScale(), 768);
        auto axis = [](int p, int size, int half) {
            return size * 256 <= 2 * half ? size * 128 : std::clamp(p, half, size * 256 - half);
        };
        x = axis(x, width, halfWidth()); y = axis(y, height, halfHeight());
    }
    void fit() { scale = fitScale(); x = width * 128; y = height * 128; clamp(); }
    void reset(int w, int h) { width = w; height = h; scale = 256; x = w * 128; y = 96 * 256; clamp(); }
};
}
