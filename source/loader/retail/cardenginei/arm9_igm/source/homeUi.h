#ifndef HOME_UI_H
#define HOME_UI_H
#include <stdint.h>
#include <stdbool.h>
#include "../../../common/include/home_carousel.h"

enum { HOME_TILE_FIRST=256, HOME_TILE_COUNT=88, HOME_MAP_WORDS=32*24 };
enum { HOME_RESUME, HOME_RECENT, HOME_BROWSE, HOME_OPTIONS, HOME_CLOSE, HOME_COUNT };
enum { HOME_A=1, HOME_B=2, HOME_RIGHT=16, HOME_LEFT=32, HOME_UP=64, HOME_DOWN=128, HOME_X=1024, HOME_SELECT=4 };
typedef struct { uint16_t previous, direction; uint8_t repeat; bool armed; } HomeInput;

void homeUiSetAssets(const HomeCarouselAssets *assets);
unsigned homeUiItemCount(void);
bool homeUiIsBrowse(unsigned selected);
bool homeUiCarouselDraw(volatile uint16_t *map, volatile uint16_t *tiles,
    volatile uint16_t *palette, const char *fallbackTitle, unsigned selected, int positionQ8);

// Hardware-free renderer and input sampler, shared by the target and host oracle.
void homeUiTiles(volatile uint16_t *tiles, const uint8_t *font);
void homeUiPalette(volatile uint16_t *palette);
// Retained compatibility hook; carousel motion uses positionQ8 directly.
void homeUiFocusTick(volatile uint16_t *palette, unsigned age);
void homeUiDraw(volatile uint16_t *map, const char *title, unsigned selected);
void homeUiDialog(volatile uint16_t *map, const char *title, bool close);
uint16_t homeUiInput(HomeInput *state, uint16_t held);
unsigned homeUiMove(unsigned selected, uint16_t pressed);
#endif
