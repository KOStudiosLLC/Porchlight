#pragma once
// Preserve enclosed artwork; remove only the edge-connected flat matte.
#include <stddef.h>
#include <stdint.h>

static inline void nav_outer_matte(const uint16_t *pixels, int w, int h, uint16_t matte, uint8_t *mask, uint16_t *queue) {
    if (!pixels || !mask || !queue) return;
    if (w < 1 || w > 256 || h < 1 || h > 192) return;
    const size_t n = (size_t)w * h;
    unsigned head = 0, tail = 0;
    for (size_t i = 0; i < n; i++) {
        mask[i] = (pixels[i] & 0x8000u) ? 255 : 0;
    }
    for (int x = 0; x < w; x++) {
        const size_t top = (size_t)x;
        if ((pixels[top] == matte) && (mask[top] == 255)) { mask[top] = 128; queue[tail++] = (uint16_t)top; }
        const size_t bot = (size_t)(h - 1) * w + (size_t)x;
        if ((pixels[bot] == matte) && (mask[bot] == 255)) { mask[bot] = 128; queue[tail++] = (uint16_t)bot; }
    }
    for (int y = 0; y < h; y++) {
        const size_t left = (size_t)y * w;
        if ((pixels[left] == matte) && (mask[left] == 255)) { mask[left] = 128; queue[tail++] = (uint16_t)left; }
        const size_t right = (size_t)y * w + (size_t)(w - 1);
        if ((pixels[right] == matte) && (mask[right] == 255)) { mask[right] = 128; queue[tail++] = (uint16_t)right; }
    }
    while (head < tail) {
        const uint16_t idx = queue[head++];
        const int ix = idx % w;
        const int iy = idx / w;
        int dx[4] = { -1, 1, 0, 0 };
        int dy[4] = { 0, 0, -1, 1 };
        for (int k = 0; k < 4; k++) {
            const int nx = ix + dx[k];
            const int ny = iy + dy[k];
            if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
            const size_t ni = (size_t)ny * w + (size_t)nx;
            if ((mask[ni] == 255) && (pixels[ni] == matte)) {
                mask[ni] = 128;
                queue[tail++] = (uint16_t)ni;
            }
        }
    }
    for (size_t i = 0; i < n; i++) {
        if (mask[i] == 128) {
            const int ix = (int)(i % (size_t)w);
            const int iy = (int)(i / (size_t)w);
            int keep = 0;
            const int dx[4] = { -1, 1, 0, 0 };
            const int dy[4] = { 0, 0, -1, 1 };
            for (int k = 0; k < 4; k++) {
                const int nx = ix + dx[k];
                const int ny = iy + dy[k];
                if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                const size_t ni = (size_t)ny * w + (size_t)nx;
                if ((pixels[ni] != matte) && (pixels[ni] & 0x8000u)) {
                    keep = 1;
                    break;
                }
            }
            mask[i] = keep ? 255 : 0;
        }
    }
}
