#pragma once
// Host reproduction of libnds sinLerp/cosLerp (devkitPro libnds9 trig.o):
// the same 129-entry quarter-wave table and the same lerp, so every pose the
// harness builds is the pose the console builds. Never compiled into the ROM.
#include <cstdint>
static const unsigned short NDS_SIN_LUT[129] = {
    0,402,804,1206,1607,2009,2410,2811,
    3211,3611,4011,4409,4808,5205,5602,5997,
    6392,6786,7179,7571,7961,8351,8739,9126,
    9512,9896,10278,10659,11039,11416,11793,12167,
    12539,12910,13278,13645,14010,14372,14732,15090,
    15446,15800,16151,16499,16846,17189,17530,17869,
    18204,18537,18868,19195,19519,19841,20159,20475,
    20787,21097,21403,21706,22005,22301,22594,22884,
    23170,23453,23732,24007,24279,24547,24812,25073,
    25330,25583,25832,26077,26319,26557,26790,27020,
    27245,27466,27684,27897,28106,28310,28511,28707,
    28898,29086,29269,29447,29621,29791,29956,30117,
    30273,30425,30572,30714,30852,30985,31114,31237,
    31357,31471,31581,31685,31785,31881,31971,32057,
    32138,32214,32285,32351,32413,32469,32521,32568,
    32610,32647,32679,32706,32728,32745,32758,32765,
    32768
};
inline int ndsSinLut(int index) {
    const int i = index >> 6;
    const int i7 = i & 0x7F, q = i & 0x1FF;
    if ((i & 0x180) == 0) return NDS_SIN_LUT[i7];
    if (!(i & 0x100)) return NDS_SIN_LUT[128 - i7];
    if (q < 384) return -NDS_SIN_LUT[i7];
    return -NDS_SIN_LUT[128 - i7];
}
inline int ndsLerpSin(int a) {
    const int lo = ndsSinLut(a), hi = ndsSinLut(a + 64);
    return (int16_t)((lo + (((hi - lo) * (a & 63)) >> 6)) >> 3);
}
// The real prototypes take s16: truncate exactly as the call site does.
inline int sinLerp(int angle) { return ndsLerpSin(int16_t(angle) & 0x7FFF); }
inline int cosLerp(int angle) { return ndsLerpSin(((int16_t(angle) & 0x7FFF) + 8192) & 0x7FFF); }
