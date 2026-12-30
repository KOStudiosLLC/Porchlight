/* Exercise the supervisor's own checks. No emulator, game or card. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sv_closed.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "closed room, line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static unsigned accessAt(const uint32_t *t, uint32_t at)
{
    for (int n = 7; n >= 0; --n) {
        if (!(t[n] & 1u)) continue;
        const uint32_t mask = ~((2u << ((t[n] >> 1) & 31u)) - 1u);
        if ((at & mask) == (t[n] & mask)) {
            unsigned attrs = 0;
            for (int i = 8; i <= 10; ++i) attrs = (attrs << 1) | ((t[i] >> n) & 1u);
            return (attrs << 8) | (((t[12] >> (4*n)) & 15u) << 4) | ((t[11] >> (4*n)) & 15u);
        }
    }
    return false;
}

static bool writeAllowed(const uint32_t *t, uint32_t at)
{
    return (accessAt(t, at) & 15u) == 1u;
}

/* The upper heap at 02C00000 shares its region with the former game's memory, which holds a page of code
 * (sv_closed.h): it may differ by "can run" and the instruction cache and by nothing else. All else is the same. */
static bool keptAbove(const uint32_t *now, const uint32_t *before, uint32_t p)
{
    const unsigned a = accessAt(now, p), b = accessAt(before, p);
    if (a == b) return true;
    return p >= SV_WIN_HI2_BASE && (b & 0xFFu) == 1u && a == (b | 0x210u);
}

static void tables(void)
{
    uint32_t before[13], now[13];
    HomeGuestHeader g = {0};
    g.abiMinor = 9;
    SvWindow w = {0};
    w.win[0].start = HGA_SV_RESERVE_BASE;
    w.hi2Log2 = 22;
#ifdef HSV_KEPT
    w.loLog2 = 21;
    w.topLog2 = 20;
#else
    w.loLog2 = 20;
    w.topLog2 = 17;
#endif
    svGuestMpu(before, &w, &g);
    memcpy(now, before, sizeof now);
    CHECK(svClosedMpu(now));
    CHECK(!svClosedMpu(now));    /* no second loan */
    for (uint32_t p = 0x02000000u; p < 0x03000000u; p += 0x1000) {
        if (p >= HGA_CLOSED_BASE && p < HGA_CLOSED_END) {
            CHECK(!writeAllowed(before, p));
            CHECK(writeAllowed(now, p) && writeAllowed(now, p + 4095));
        }
        if (p >= 0x02600000u) CHECK(keptAbove(now, before, p));
        else {
            CHECK((accessAt(now, p) & 0xFFu) == 0x11u);   /* data, and the page of the menu's code */
            /* the former game's memory could run before, read-only; the first heap above it could not: it is one region with it now */
            if (p < HGA_CLOSED_END) CHECK((accessAt(before, p) & 0xF0u) == 0x10u);
        }
        if (p >= 0x02A00000u && p < 0x02B00000u) CHECK(!writeAllowed(now, p));
    }
    CHECK(!writeAllowed(now, 0x02FFC000u));
    CHECK(writeAllowed(now, SV_BIOS_PAGE + 0xD80));
#ifdef HSV_KEPT
    CHECK(!writeAllowed(now, 0x02F68000u));
#else
    CHECK(!writeAllowed(now, 0x027C0000u) && !writeAllowed(now, 0x027DFFFFu));
#endif
    for (unsigned log = 14; log <= 21; ++log) {
        w.topLog2 = log;
        svGuestMpu(before, &w, &g);
        memcpy(now, before, sizeof now);
        CHECK(svClosedMpu(now));
        for (uint32_t p = 0x02600000u; p < 0x03000000u; p += 0x1000)
            CHECK(keptAbove(now, before, p));
    }
    w.hi2Log2 = 21;
    svGuestMpu(now, &w, &g);
    CHECK(!svClosedMpu(now));
    memcpy(now, before, sizeof now); now[3] = 0;
    CHECK(!svClosedMpu(now) && now[3] == 0);
    for (uint32_t p = 0x01FF0000u; p <= 0x03000000u; p += 0x1000) {
        uint32_t end = svClosedEnd(p | 0x1bu);
        if (p >= HGA_CLOSED_END || p + 0x4000 <= HGA_CLOSED_BASE) CHECK(end == HGA_CLOSED_END);
        else if (p < HGA_CLOSED_BASE + HGA_CLOSED_LEAST) CHECK(!end);
        else CHECK(end == p);
        CHECK(!end || end <= HGA_CLOSED_END);
    }
}

static void records(void)
{
    HomeGuestExit good = {0}, bad;
    good.magic = HGA_EXIT_MAGIC;
    good.code = HGA_EXIT_CLOSE;
    good.holdTop = good.holdBottom = 0x7FFF;
    good.fsClean = 1;
    good.reserved[0] = 3;
    good.check = hsvExitCheck(&good);
    CHECK(svClosedAccept(&good, false, 1, UINT32_MAX, 3));
    CHECK(!svClosedAccept(NULL, false, 1, UINT32_MAX, 3));
    CHECK(!svClosedAccept(&good, true, 1, UINT32_MAX, 3));
    CHECK(!svClosedAccept(&good, false, 0, UINT32_MAX, 3));
    CHECK(!svClosedAccept(&good, false, 1, 60, 3));
    CHECK(!svClosedAccept(&good, false, 1, UINT32_MAX, 4));
    for (size_t i = 0; i < sizeof good; ++i) {
        /* The real slot starts clear. A missing last byte which already
         * equals the last byte of the seal is a complete record. */
        memset(&bad, 0, sizeof bad); memcpy(&bad, &good, i);
        if (!memcmp(&bad, &good, sizeof bad)) ((unsigned char *)&bad)[i] ^= 1;
        CHECK(!svClosedAccept(&bad, false, 1, UINT32_MAX, 3));
        bad = good; ((unsigned char *)&bad)[i] ^= 1;
        CHECK(!svClosedAccept(&bad, false, 1, UINT32_MAX, 3));
    }
#define REJECT(field, val) do { bad = good; bad.field = val; bad.check = hsvExitCheck(&bad); CHECK(!svClosedAccept(&bad, false, 1, UINT32_MAX, 3)); } while (0)
    REJECT(fsClean, 0); REJECT(holdTop, 0); REJECT(reserved[8], 0x01000000u); /* last byte must terminate the optional name */
    REJECT(code, HGA_EXIT_SWITCH); REJECT(code, HGA_EXIT_RESUME); REJECT(flags, HGA_XF_MAIN_SCREEN);
}

int main(void)
{
    records();
    tables();
#ifdef HSV_KEPT
    puts("PASS keeper Close, partial records, protected high memory and DTCM");
#else
    puts("PASS DS Close, partial records, protected high memory and DTCM");
#endif
    return 0;
}
