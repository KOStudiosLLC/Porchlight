#pragma once
// porchLamp.h - the lit porch lamp in the status bar, left of the date: Porchlight has something new to say. It moves nothing else in the bar.
#include <stdint.h>
void porchLamp(bool lit);
bool porchLampIs(void);
extern "C" {
void porchLampPrepare(int dateLeft, int profileRight, int itemX, int shown);
uint32_t porchLampKey(void);
void porchLampDraw(uint16_t *rows, int height);
}
