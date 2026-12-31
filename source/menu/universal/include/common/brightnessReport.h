#pragma once
#include <stdint.h>
// FIFO_USER_04: valid live MCU 0x41 level, and whether it changed since the
// previous sample. The 0..4 value is never fabricated from a volume delta.
#define BRIGHTNESS_REPORT_VALID 0x100u
#define BRIGHTNESS_REPORT_CHANGED 0x200u
// Or, with no level: the volume button went down. What it moved comes when the chip has moved it.
#define BRIGHTNESS_REPORT_PRESSED 0x400u
static inline uint32_t brightnessReportWord(unsigned level,int changed) {
    return level<=4 ? BRIGHTNESS_REPORT_VALID | (changed?BRIGHTNESS_REPORT_CHANGED:0) | level : 0;
}
// The other way, from the ARM9: 1 watch, 2 stop, or a level to be set.
#define BRIGHTNESS_SET 0x100u
static inline uint32_t brightnessSetWord(unsigned level) { return BRIGHTNESS_SET | (level<=4 ? level : 4); }
static inline int brightnessSetLevel(uint32_t word) { return (word&~7u)==BRIGHTNESS_SET && (word&7)<=4 ? (int)(word&7) : -1; }
static inline int brightnessReportLevel(uint32_t word) {
    return (word&BRIGHTNESS_REPORT_VALID) && (word&255)<=4 ? (int)(word&255) : -1;
}
