#ifndef HOME_CAROUSEL_H
#define HOME_CAROUSEL_H
#include <stdint.h>
#define HOME_CAROUSEL_MAGIC 0x31434348u /* HCC1 */
#define HOME_CAROUSEL_VERSION 1u
#define HOME_CAROUSEL_GAMES 3u
// Loader-owned, versioned IGM asset block. Game zero is the paused game.
// Identity/launch paths remain separately owned by the caller, never titles.
typedef struct {
    char title[48];
    uint16_t icon[256]; // Native DS 32x32, 4bpp, sixteen 8x8 tiles.
    uint16_t palette[16];
} HomeCarouselGame;
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t count, reserved;
    HomeCarouselGame games[HOME_CAROUSEL_GAMES];
} HomeCarouselAssets;
#endif
