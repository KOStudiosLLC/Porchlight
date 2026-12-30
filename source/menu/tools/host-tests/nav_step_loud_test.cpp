// The folder's click beside the theme's step (navStepLoud.h): prints, for each bank named, the step's loudest 20 ms and the volume.
#include "navStepLoud.h"
#include <cstdio>
#include <cstring>
#include <vector>
int main(int argc, char **argv) {
    for (int a = 1; a < argc; ++a) {
        std::vector<uint8_t> b; if (FILE *f = fopen(argv[a], "rb")) { int c; while ((c = fgetc(f)) != EOF) b.push_back(uint8_t(c)); fclose(f); }
        uint32_t at, h[6]; if (b.size() < 40) return 1; memcpy(&at, &b[12 + 4 * 5], 4); if (at + 24 > b.size()) return 1; memcpy(h, &b[at], 24);
        uint32_t bytes = (h[2] + h[3]) * 4; if (bytes > h[0] - 16) bytes = h[0] - 16; if (bytes > b.size() - at - 24) bytes = uint32_t(b.size() - at - 24);
        const std::vector<uint8_t> own(b.begin() + at + 24, b.begin() + at + 24 + bytes);   // its end is watched
        const float step = NavStepLoud::loudest(own.data(), bytes, h[4] & 255, (h[4] >> 16) * 32);
        printf("%.5f %d %d\n", step, NavStepLoud::click(step), int(h[4] & 255));
    }
    if (NavStepLoud::loudest(nullptr, 0, 0, 16000) || NavStepLoud::loudest(nullptr, 0, 2, 32736) || NavStepLoud::loudest(nullptr, 0, 1, 0)) return 2;
    if (NavStepLoud::click(0) != 160 || NavStepLoud::click(.025f) != 160 || NavStepLoud::click(.2f) != 255 || NavStepLoud::click(1) != 255) return 3;
}
