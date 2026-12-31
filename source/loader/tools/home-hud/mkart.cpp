/* mkart.cpp: the level pill of the menu (hudPillArt.h) as 16-colour sprite tiles for a running game's top screen.
 *   c++ -std=c++17 -I <menu>/universal/include mkart.cpp -o mkart && ./mkart > retail/homehud/source/hud_art.h
 *   ./mkart rows > retail/homehud/source/hud_rows.h: the same dots as rows of 24, each different row once, for who puts them in anew each picture (hud.c)
 * tools/home_hud_test.py builds it again and compares, then checks every picture against compose() dot by dot. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "common/hudPillArt.h"
using namespace hudPill;
static uint16_t f[W * H], g[W * H];
/* what a dot is. The numbers are far from each other's bit patterns on purpose (hud.c looks whether the game has written). */
enum { WAVE1 = 1, WAVE2, WAVE3, FILL = 5, FILLHI, PART, PARTHI, INK, TROUGH = 11, BODY = 13, RIM = 14 };
constexpr int X0 = 4, WIDE = 24, TY = 7, TH = 37;                       /* columns 4-27 of the picture; the track's rows */
static const uint16_t bg = 0x0421 * 5, ink = 0x8000 | 0x0421 * 28, accent = 0x001F;
static uint8_t dots[H][W];
static void put(const char *name, const uint8_t d[H][W]) {
    printf("static const uint32_t %s[192] = {   /* 16x32, 16x32, 8x32, 8x32; 4 bits a dot */\n", name);
    static const int px[4] = {0, 0, 16, 16}, py[4] = {0, 32, 0, 32}, pw[4] = {2, 2, 1, 1};
    int n = 0;
    for (int p = 0; p < 4; p++) for (int r = 0; r < 4; r++) for (int c = 0; c < pw[p]; c++) for (int y = 0; y < 8; y++) {
        uint32_t w = 0;
        for (int x = 0; x < 8; x++) w |= (uint32_t)d[py[p] + r * 8 + y][X0 + px[p] + c * 8 + x] << (4 * x);
        printf("0x%08X,%s", w, ++n % 8 ? " " : "\n");
    }
    printf("};\n");
}
static void track(const char *name, const uint8_t d[H][W]) {
    printf("static const uint32_t %s[%d][3] = {\n", name, TH);
    for (int y = TY; y < TY + TH; y++) {
        printf("{");
        for (int c = 0; c < 3; c++) {
            uint32_t w = 0;
            for (int x = 0; x < 8; x++) w |= (uint32_t)d[y][X0 + c * 8 + x] << (4 * x);
            printf("0x%08X%s", w, c < 2 ? ", " : "");
        }
        printf("},%s", (y - TY) % 3 == 2 ? "\n" : " ");
    }
    printf("};\n");
}
static void look(int kind, bool mute, int fill) {                         /* dots: what each one is */
    compose(f, fill, mute, kind, 0, 1, bg, ink, accent, true, 31);
    const uint16_t rim = blend(ink, bg, 70), trough = blend(ink, bg, 36), hi = blend(0x7FFF, accent, 90);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const uint16_t v = f[y * W + x];
        dots[y][x] = !v ? 0 : v == (bg | 0x8000) ? BODY : v == rim ? RIM : v == trough ? TROUGH : v == ink ? INK : v == hi ? FILLHI : v == (accent | 0x8000) ? FILL : 255;
        if (dots[y][x] == 255) { fprintf(stderr, "mkart: a dot of no kind at %d,%d\n", x, y); exit(1); }
        if (dots[y][x] && (x < X0 || x >= X0 + WIDE)) { fprintf(stderr, "mkart: a dot outside the sprites\n"); exit(1); }
    }
    if (kind == HUD_LEVEL_VOLUME && !mute) for (int k = 0; k < 3; k++) {
        compose(g, fill, mute, kind, 1 + 4 * k, 1, bg, ink, accent, true, 31);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (g[y * W + x] != f[y * W + x]) dots[y][x] = WAVE1 + k;
    }
}
static uint32_t row[64][3]; static int rowCount;
static int rowOf(const uint8_t d[W]) {                                   /* its number among the different ones */
    uint32_t w[3] = {0, 0, 0};
    for (int x = 0; x < WIDE; x++) w[x >> 3] |= (uint32_t)d[X0 + x] << (4 * (x & 7));
    for (int n = 0; n < rowCount; n++) if (!memcmp(row[n], w, sizeof w)) return n;
    if (rowCount == 64) { fprintf(stderr, "mkart: too many rows\n"); exit(1); }
    memcpy(row[rowCount], w, sizeof w);
    return rowCount++;
}
static void index(const char *name, const uint8_t d[H][W], int first, int count) {
    printf("static const uint8_t %s[%d] = {", name, count);
    for (int y = first; y < first + count; y++) printf("%s%d", y == first ? "" : ", ", rowOf(d[y]));
    printf("};\n");
}
static int rows() {
    printf("/* Made by tools/home-hud/mkart.cpp rows, from the menu's hudPillArt.h: do not edit. What the dots mean: hud_art.h. Rows by their numbers in haRow. */\n#pragma once\n#include <stdint.h>\n#define HA_ROWS %d\n", H);
    look(HUD_LEVEL_VOLUME, false, 0); index("haRowsVolume", dots, 0, H);
    look(HUD_LEVEL_VOLUME, true, 0); index("haRowsMute", dots, 0, H);
    look(HUD_LEVEL_BRIGHTNESS, false, 0); index("haRowsSun", dots, 0, H); index("haRowsEmpty", dots, TY, TH);
    look(HUD_LEVEL_BRIGHTNESS, false, 31 * 256); index("haRowsFull", dots, TY, TH);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (dots[y][x] == FILL || dots[y][x] == FILLHI) dots[y][x] += PART - FILL;
    index("haRowsPart", dots, TY, TH);
    printf("static const uint32_t haRow[%d][3] = {   /* 24 dots, 4 bits each */\n", rowCount);
    for (int n = 0; n < rowCount; n++) printf("{0x%08X, 0x%08X, 0x%08X},%s", row[n][0], row[n][1], row[n][2], n % 4 == 3 ? "\n" : " ");
    printf("};\n");
    return 0;
}
int main(int argc, char **) {
    if (argc > 1) return rows();
    printf("/* Made by tools/home-hud/mkart.cpp from the menu's hudPillArt.h: do not edit. */\n#pragma once\n#include <stdint.h>\n"
           "enum { HA_WAVE1 = 1, HA_WAVE2, HA_WAVE3, HA_FILL = 5, HA_FILLHI, HA_PART, HA_PARTHI, HA_INK, HA_TROUGH = 11, HA_BODY = 13, HA_RIM = 14 };\n"
           "#define HA_TRACK_Y %d\n#define HA_TRACK_H %d\n", TY, TH);
    look(HUD_LEVEL_VOLUME, false, 0); put("haVolume", dots);
    look(HUD_LEVEL_VOLUME, true, 0); put("haMute", dots);
    look(HUD_LEVEL_BRIGHTNESS, false, 0); put("haSun", dots); track("haEmpty", dots);
    look(HUD_LEVEL_BRIGHTNESS, false, 31 * 256); track("haFull", dots);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (dots[y][x] == FILL || dots[y][x] == FILLHI) dots[y][x] += PART - FILL;
    track("haPart", dots);
}
