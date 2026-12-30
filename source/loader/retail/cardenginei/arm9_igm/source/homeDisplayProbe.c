/* Native two-screen Home display transaction (diagnostic milestone).
 *
 * Runs inside the ARM9 in-game menu before any legacy sub-screen write. It
 * borrows one safe A/B/C VRAM bank plus bank D and the sub OAM through the
 * verified HdOwner transaction, holds a diagnostic surface on both screens
 * until the player releases every key and presses B/A (Resume) or X (legacy
 * menu), restores everything, and on Resume completes the existing ARM7 EXIT
 * handshake itself. Evidence lives in the reserved arena, not the game.
 *
 * The copy adapters below re-read every halfword after storing it, so the
 * restored-hash/mismatch evidence comes from what the hardware returned. */
#if defined(HOME_DISPLAY_PROOF) && defined(HOME_RESIDENT_PROOF) && !defined(B4DS)

#include "home_display_probe.h"
#include "home_diag.h"
#include "home_display_native.h"
#ifdef HOME_THEMED
#include "home_pack.h"
#endif
#ifdef HOME_SWITCH
#include "home_switch.h"
#endif
#ifdef HOME_SERVED_READ
#include "home_catalogue_io.h"
#endif

#ifdef HOME_DISPLAY_HOST_TEST
#define HDP_SHARED homeDisplayHostShared
#define HDP_FLUSH(p, n) homeDisplayHostFlush((const void *)(p), (n))
#define HDP_FRAME() homeDisplayHostFrame()
#define HDP_DELAY() homeDisplayHostDelay()
#else
#include <nds/ndstypes.h>
#include <nds/bios.h>
extern vu32* volatile sharedAddr;
void DC_FlushRange(const void *base, u32 size);
#define HDP_SHARED sharedAddr
#define HDP_FLUSH(p, n) DC_FlushRange((const void *)(p), (n))
/* Same frame gate as the legacy menu: wait for the VBlank line edge. */
static void hdpFrame(void) {
    while (hdn_r16(NULL, 0x04000006) != 191) swiDelay(100);
    while (hdn_r16(NULL, 0x04000006) == 191) swiDelay(100);
}
#define HDP_FRAME() hdpFrame()
#define HDP_DELAY() swiDelay(100)
#endif

#define HDP_PTR(type, address) ((type *)HD_NATIVE_ADDRESS(address))
#ifdef HOME_THEMED
#ifdef HOME_DISPLAY_HOST_TEST
#define HDP_LAUNCH_ADDRESS 0x02F88000u + HOME_LAUNCH_OFFSET
extern uint32_t homeDisplayHostMailboxAddress;
#define HDP_MAILBOX_ADDRESS homeDisplayHostMailboxAddress
#else
#define HDP_MAILBOX_ADDRESS ((uint32_t)(uintptr_t)&sharedAddr[5])
#include "locations.h"
#define HDP_LAUNCH_ADDRESS (INGAME_MENU_LOCATION + HOME_LAUNCH_OFFSET)
#endif
#endif

#define HDP_MENU 0x554E454Du /* MENU */
#define HDP_REDY 0x59444552u /* REDY */
#define HDP_EXIT 0x54495845u /* EXIT */
#define HDP_QUIT 0x54495551u /* QUIT */
#define HDP_KEY_A 0x001u
#define HDP_KEY_B 0x002u
#define HDP_KEY_X 0x400u
#define HDP_KEY_MASK 0xFFFu
#define HDP_REDY_FRAMES 120u /* ARM7 itself gives up after two seconds */

typedef struct {
    uint32_t fromHash;   /* hash of every halfword copied out of VRAM/OAM */
    uint32_t toHash;     /* hash of every halfword read back after a store */
    uint32_t mismatches; /* read-back halfwords that differ from the source */
    bool leaving;        /* restore phase: VBlank wait is advisory, never fatal */
    bool blankTimeout;   /* a VBlank wait gave up during this phase */
    bool deferChecks;    /* entry only: queue the checks and run them after the reveal */
} HdpIoContext;

/* Every VRAM/OAM store has been read back, but the last stores may still sit
 * in the ARM9 write buffer when the owner re-points a VRAM bank. Drain it. */
static void hdpDrainWriteBuffer(void) {
#if defined(ARM9) && !defined(HOME_DISPLAY_HOST_TEST)
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
#endif
}

/* Entry must start inside VBlank or not start at all. Leave must restore no
 * matter what: an unrestored display is worse than a torn frame. */
static bool hdpBlank(void *ctx) {
    HdpIoContext *c = ctx;
    if (hdn_blank(NULL)) return true;
    c->blankTimeout = true;
    return c->leaving;
}

/* Each VRAM transfer is two kinds of work. The MOVE makes VRAM undefined while it
 * runs, so the screen has to be dark for it. The CHECK hashes what was saved, or
 * reads back what was written, and only ever reads bytes that have already
 * settled. On entry the checks are queued and run after hd_enter has revealed
 * the first Home frame, so the visible blank covers the moves alone. Nothing is
 * dropped: every check still runs, over the same bytes, in the same order, into
 * the same hashes and mismatch count, and before anything consumes them.
 *
 * Measured in the themed native run before this change: of hd_enter's 2367
 * lines, the checks were 1360 and the moves 946.
 *
 * Leave keeps its checks inline. By the time hd_leave reveals the game it has
 * handed the banks back to the game's own mapping, so their LCDC addresses are
 * no longer readable. */
__attribute__((noinline)) static void hdpHashSaved(HdpIoContext *c, const void *dst, size_t bytes) {
#ifdef HOME_DIAG_ENTRY_TIMING
    const unsigned t = hdiagNow();
    const uint16_t *h = dst;
    for (size_t i = 0; i < bytes / 2; i += 512u) {
        const size_t n = (bytes / 2 - i) > 512u ? 512u : (bytes / 2 - i);
        c->fromHash = homeDisplayHash16(c->fromHash, h + i, n);   /* chunked: identical hash, wrap-safe clock */
        hdiagTick();
    }
    hdiagAdd(HDIAG_W_IO_CHECK_LINES, t);
#else
    c->fromHash = homeDisplayHash16(c->fromHash, dst, bytes / 2);
#endif
}

__attribute__((noinline)) static void hdpReadBack(HdpIoContext *c, uintptr_t readAt, const void *src, size_t bytes) {
#ifdef HOME_DIAG_ENTRY_TIMING
    const unsigned t = hdiagNow();
#endif
    const uint16_t *in = src;
    volatile const uint16_t *out = (volatile const uint16_t *)HD_NATIVE_ADDRESS(readAt);
    for (size_t i = 0; i < bytes / 2; ++i) {
        if (!(i & 0x1FFu)) hdiagTick();   /* every 512 halfwords: far more than once a frame */
        const uint16_t value = out[i];
        if (value != in[i]) ++c->mismatches;
        c->toHash = (c->toHash ^ value) * 16777619u;
    }
#ifdef HOME_DIAG_ENTRY_TIMING
    hdiagAdd(HDIAG_W_IO_CHECK_LINES, t);   /* read-back verify + hash only */
#endif
}

#define HDP_CHECK_SAVED   1u
#define HDP_CHECK_WRITTEN 2u
#define HDP_MAX_DEFERRED  6u   /* hd_enter makes exactly three saves and three writes */
typedef struct { uintptr_t addr, src; uint32_t kind, bytes; } HdpDeferredCheck;   /* pointer-width: also runs on 64-bit hosts */
/* Static, not on the stack: this runs on the game's IRQ stack. */
static HdpDeferredCheck hdpDeferred[HDP_MAX_DEFERRED];
static unsigned hdpDeferredCount;

#ifndef HDP_TEST_INLINE_ENTRY_CHECKS
#define HDP_TEST_INLINE_ENTRY_CHECKS 0   /* host A/B only: 1 runs the entry checks inline, exactly as before */
#endif
#ifdef HOME_DISPLAY_HOST_TEST
/* Host observation point: sees each queued check, and the hashes it starts
 * from, at the moment the deferred checks are about to run. */
__attribute__((weak)) void homeDisplayHostDeferredCheck(uint32_t index, uint32_t count, uint32_t kind,
        uintptr_t addr, uintptr_t src, uint32_t bytes, uint32_t fromStart, uint32_t toStart) {
    (void)index; (void)count; (void)kind; (void)addr; (void)src; (void)bytes; (void)fromStart; (void)toStart;
}
#endif

static bool hdpDefer(HdpIoContext *c, uint32_t kind, uintptr_t addr, const void *src, size_t bytes) {
    if (!c->deferChecks || hdpDeferredCount >= HDP_MAX_DEFERRED) return false;   /* full: check now, never skip */
    HdpDeferredCheck *d = &hdpDeferred[hdpDeferredCount++];
    d->kind = kind; d->addr = addr; d->src = (uintptr_t)src; d->bytes = (uint32_t)bytes;
    return true;
}

/* Runs the queued checks in their original order, so both hashes accumulate
 * exactly as they did inline. hd_enter leaves the main bank in LCDC mode and
 * re-points bank D as sub OBJ at 0x06600000, where the hold then publishes the
 * bottom screen, so D's written bytes are read back through that mapping: the
 * same memory. A bank left in any other mapping cannot be read back; its bytes
 * are then counted as mismatches, so the evidence fails loudly instead of
 * passing unread. */
#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static void hdpRunDeferredChecks(HdpIoContext *c) {
#ifdef HOME_DISPLAY_HOST_TEST
    for (unsigned i = 0; i < hdpDeferredCount; ++i)
        homeDisplayHostDeferredCheck(i, hdpDeferredCount, hdpDeferred[i].kind, hdpDeferred[i].addr,
                                     hdpDeferred[i].src, hdpDeferred[i].bytes, c->fromHash, c->toHash);
#endif
    for (unsigned i = 0; i < hdpDeferredCount; ++i) {
        const HdpDeferredCheck *d = &hdpDeferred[i];
        if (d->kind == HDP_CHECK_SAVED) { hdpHashSaved(c, (const void *)d->addr, d->bytes); continue; }
        uintptr_t readAt = d->addr;
        bool readable = true;
        if (d->addr >= 0x06860000u && d->addr + d->bytes <= 0x06880000u) {
            const uint8_t mapping = hdn_r8(NULL, 0x04000243);
            if (mapping == 0x84) readAt = 0x06600000u + (d->addr - 0x06860000u);
            else if (mapping != 0x80) readable = false;
        } else if (d->addr >= 0x06800000u && d->addr < 0x06860000u) {
            const unsigned bank = (d->addr - 0x06800000u) / 0x20000u;
            const uint8_t mapping = hdn_r8(NULL, 0x04000240 + bank);
            if (bank < 2 && mapping == 0x82)
                readAt = 0x06400000u + ((d->addr - 0x06800000u) & 0x1ffffu);
            else if (mapping != 0x80) readable = false;
        }
        if (readable) hdpReadBack(c, readAt, (const void *)d->src, d->bytes);
        else c->mismatches += d->bytes / 2u;
    }
    hdpDeferredCount = 0;
}

static uint32_t hdpHashRegion(uint32_t base, uint32_t bytes);

static void hdpFrom(void *ctx, void *dst, uintptr_t src, size_t bytes) {
    HdpIoContext *c = ctx;
#ifdef HOME_DIAG_ENTRY_TIMING
    /* EMULATOR-ONLY: chunked so the clock is read far more often than once a
     * frame; it is the same contiguous copy. */
    {
        const unsigned t = hdiagNow();
        uint8_t *d = dst; uintptr_t sp = src; size_t left = bytes;
        while (left) {
            const size_t n = left > 4096u ? 4096u : left;
            hdn_from(NULL, d, sp, n);
            hdiagTick();
            d += n; sp += n; left -= n;
        }
        hdiagAdd(HDIAG_W_IO_MOVE_LINES, t);
    }
#else
    hdiagTick();
    hdn_from(NULL, dst, src, bytes);
    hdiagTick();
#endif
    /* Only the two bank saves have this length; OAM is 1024 bytes. Scratch
     * retains its old 128 KiB bank stride, leaving space for this tail seal. */
    if (bytes == 98304u)
        *(uint32_t *)((uint8_t *)dst + bytes) = hdpHashRegion((uint32_t)src + bytes, 32768u);
    if (!hdpDefer(c, HDP_CHECK_SAVED, (uintptr_t)dst, NULL, bytes)) hdpHashSaved(c, dst, bytes);
}

static void hdpTo(void *ctx, uintptr_t dst, const void *src, size_t bytes) {
    HdpIoContext *c = ctx;
    /* The bank is back in LCDC mapping. Check its untouched tail before
     * returning it to the game; still complete the restore on a mismatch. */
    if (c->leaving && bytes == 98304u &&
        hdpHashRegion((uint32_t)dst + bytes, 32768u) != *(const uint32_t *)((const uint8_t *)src + bytes))
        ++c->mismatches;
#ifdef HOME_DIAG_ENTRY_TIMING
    /* EMULATOR-ONLY, same chunking argument as hdpFrom. */
    {
        const unsigned t = hdiagNow();
        const uint8_t *sp = src; uintptr_t d = dst; size_t left = bytes;
        while (left) {
            const size_t n = left > 4096u ? 4096u : left;
            hdn_to(NULL, d, sp, n);
            hdiagTick();
            d += n; sp += n; left -= n;
        }
        hdiagAdd(HDIAG_W_IO_MOVE_LINES, t);
    }
#else
    hdn_to(NULL, dst, src, bytes);
#endif
    if (hdpDefer(c, HDP_CHECK_WRITTEN, dst, src, bytes)) {
        /* The stores must still reach VRAM before the owner re-points the bank.
         * Only the read-back that used to precede this drain has moved. */
        hdpDrainWriteBuffer();
        return;
    }
    hdpReadBack(c, dst, src, bytes);
    hdpDrainWriteBuffer();
}

/* The same checked intervals as the resident pre-call scan. The combined
 * path retains this later check: it covers payload execution and the entire
 * REDY/evidence/stale-owner handoff, before any new reveal. */
#ifdef HOME_DISPLAY_HOST_TEST
#define HOME_ARENA_ADDRESS(a) HD_NATIVE_ADDRESS(a)
#include "home_arena_scan.h"
#else
extern bool homeArenaGuardsIntact(void);
#endif

static bool hdpRegionIsCanary(uint32_t base, uint32_t bytes) {
    for (uint32_t a = base; a < base + bytes; a += 4)
        if (*HDP_PTR(volatile uint32_t, a) != HOME_RESIDENT_CANARY) return false;
    return true;
}

/* Same wrap-safe scanline clock as the hold, but owned by the probe so the
 * entry stages can be timed before the themed context exists. */
#ifndef HOME_DIAG_ENTRY_TIMING
static uint32_t hdpEntryClock(HomeDisplayEvidence *e) {
    const uint32_t v = hdn_r16(NULL, 0x04000006);
    e->entryClockLines += (v + 263u - e->entryClockLast) % 263u;
    e->entryClockLast = v;
    return e->entryClockLines;
}
#endif
/* Checkpoints, not durations: one call and one store each, and the validator
 * differences them. The in-game menu has only a few hundred bytes of headroom
 * left in its 39 KiB region, so the arithmetic lives on the host. */
#ifdef HOME_DIAG_ENTRY_TIMING
/* The timing diagnostic replaces these unsound scanline checkpoints with frame
 * counters that cannot lose wraps, and the region has no room for both. */
#define hdpMark(e, i) ((void)0)
#else
__attribute__((noinline)) static void hdpMark(HomeDisplayEvidence *e, unsigned i) {
    e->entryStages[i] = hdpEntryClock(e);
}
#endif

static uint32_t hdpHashRegion(uint32_t base, uint32_t bytes) {
    return homeDisplayHash16(HOME_DISPLAY_HASH_SEED, HDP_PTR(const uint16_t, base), bytes / 2);
}

/* Mirrors the hdp_plan admission rules only to name the reason; hd_enter
 * still makes the decision on its own snapshot. */
static uint32_t hdpPrecheck(HomeDisplayEvidence *e, int *mainBank) {
    hdp_snapshot s;
    uint32_t deny = 0;
    for (int i = 0; i < 4; i++) s.dma[i] = hdn_r32(NULL, 0x040000B8 + 12 * i);
    s.capture = hdn_r32(NULL, 0x04000064);
    s.power = hdn_r16(NULL, 0x04000304);
    for (int i = 0; i < 7; i++) s.bank[i] = hdn_r8(NULL, 0x04000240 + i);
    s.bank[7] = hdn_r8(NULL, 0x04000248);
    s.bank[8] = hdn_r8(NULL, 0x04000249);
    for (int i = 0; i < 4; i++) e->snapDma[i] = s.dma[i];
    e->snapCapture = s.capture;
    e->snapBanksLow = s.bank[0] | (s.bank[1] << 8) | (s.bank[2] << 16) | ((uint32_t)s.bank[3] << 24);
    e->snapBanksHigh = s.bank[4] | (s.bank[5] << 8) | (s.bank[6] << 16) | ((uint32_t)s.bank[7] << 24);
    e->snapBankI = s.bank[8];
    for (int i = 0; i < 4; i++) if (s.dma[i] & 0x80000000u) deny |= HOME_DISPLAY_DENY_DMA;
    if (s.capture & 0x80000000u) deny |= HOME_DISPLAY_DENY_CAPTURE;
    /* Stricter than hdp_plan: both engines powered and the LCDs enabled, so
     * the player can see the surface and VCOUNT is known to be running. */
    if ((s.power & 1) == 0 || ((s.power >> 1) & 1) == 0 || ((s.power >> 9) & 1) == 0) deny |= HOME_DISPLAY_DENY_POWER;
    if (!hdp_d_valid(&s)) deny |= HOME_DISPLAY_DENY_BANK_D;
    int bank = -1;
    for (int i = 0; i < 3 && bank < 0; i++) {
        const uint8_t b = s.bank[i];
        const uint8_t m = b & 0x07;
        if (!(b & 0x80) || (i < 2 ? (m <= 2) : (m == 0 || m == 1 || m == 4))) bank = i;
    }
    if (bank < 0) deny |= HOME_DISPLAY_DENY_MAIN_BANK;
    *mainBank = bank;
    return deny;
}

#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static void hdpReadRegs(HomeDisplayRegs *r, int mainBank) {
    r->dispcntMain = hdn_r32(NULL, 0x04000000);
    r->dispcntSub = hdn_r32(NULL, 0x04001000);
    r->brightMain = hdn_r16(NULL, 0x0400006C);
    r->brightSub = hdn_r16(NULL, 0x0400106C);
    r->bldcntSub = hdn_r16(NULL, 0x04001050);
    r->bldalphaSub = hdn_r16(NULL, 0x04001052);
    r->power = hdn_r16(NULL, 0x04000304);
    r->bankMain = hdn_r8(NULL, 0x04000240 + mainBank);
    r->bankD = hdn_r8(NULL, 0x04000243);
    r->bankI = hdn_r8(NULL, 0x04000249);
    r->pad = 0;
    r->pad2 = 0;
}

static uint32_t hdpCompareRegs(const HomeDisplayRegs *a, const HomeDisplayRegs *b) {
    uint32_t n = 0;
    n += a->dispcntMain != b->dispcntMain;
    n += a->dispcntSub != b->dispcntSub;
    n += a->brightMain != b->brightMain;
    n += a->brightSub != b->brightSub;
    n += a->bldcntSub != b->bldcntSub;
    n += a->bldalphaSub != b->bldalphaSub;
    n += a->power != b->power;
    n += a->bankMain != b->bankMain;
    n += a->bankD != b->bankD;
    n += a->bankI != b->bankI;
    return n;
}

/* ---- diagnostic surface -------------------------------------------------- */

#define HDP_RGB(r, g, b) ((uint16_t)(0x8000u | (r) | ((g) << 5) | ((b) << 10)))

static void hdpText(uint16_t *frame, int x, int y, const char *s, uint16_t color,
                    unsigned scale, const uint8_t *font) {
    for (; *s; ++s, x += (int)(8 * scale)) {
        const uint8_t *glyph = font + (uint8_t)*s * 8;
        for (unsigned row = 0; row < 8; ++row) {
            const uint8_t bits = glyph[row];
            for (unsigned px = 0; px < 8; ++px) {
                if (!((bits >> px) & 1)) continue;
                for (unsigned sy = 0; sy < scale; ++sy) for (unsigned sx = 0; sx < scale; ++sx) {
                    const int X = x + (int)(px * scale + sx), Y = y + (int)(row * scale + sy);
                    if (X >= 0 && X < 256 && Y >= 0 && Y < 192) frame[Y * 256 + X] = color;
                }
            }
        }
    }
}

static char *hdpHex(char *out, uint32_t value, unsigned digits) {
    for (unsigned i = digits; i-- > 0;) out[i] = "0123456789ABCDEF"[value & 15], value >>= 4;
    out[digits] = 0;
    return out + digits;
}

static char *hdpDec(char *out, uint32_t value) {
    char tmp[11]; unsigned n = 0;
    do { tmp[n++] = (char)('0' + value % 10); value /= 10; } while (value);
    while (n) *out++ = tmp[--n];
    *out = 0;
    return out;
}

static char *hdpCopy(char *out, const char *s) {
    while (*s) *out++ = *s++;
    *out = 0;
    return out;
}

static bool hdpPrintable(const volatile char *p, unsigned n) {
    for (unsigned i = 0; i < n; ++i) { const char c = p[i]; if (c != 0 && (c < 0x20 || c > 0x7E)) return false; }
    return p[0] != 0;
}

/* Paused title identity from the NDS header copy nds-bootstrap leaves in RAM. */
static void hdpTitle(char *out) {
    const uint32_t headers[2] = {0x027FFE00u, 0x02FFFE00u};
    for (unsigned h = 0; h < 2; ++h) {
        const volatile char *p = HDP_PTR(const volatile char, headers[h]);
        /* A real header carries the fixed Nintendo logo CRC; ordinary RAM rarely does. */
        if (hdn_r16(NULL, headers[h] + 0x15C) != 0xCF56) continue;
        if (!hdpPrintable(p, 12) || !hdpPrintable(p + 12, 4)) continue;
        unsigned n = 0;
        for (unsigned i = 0; i < 12 && p[i]; ++i) out[n++] = p[i];
        out[n++] = ' ';
        for (unsigned i = 12; i < 16 && p[i]; ++i) out[n++] = p[i];
        out[n] = 0;
        return;
    }
    hdpCopy(out, "UNKNOWN TITLE");
}

#ifdef HOME_DIAG_ENTRY_TIMING
/* EMULATOR-ONLY TIMING DIAGNOSTIC: the fallback diagnostic surface is stubbed
 * out purely to free region space for the frame counters. A timing run shows
 * the themed surface; if it ever fell back, this build would draw nothing,
 * which is why this build is for timing only and never ships. No guard,
 * admission or restoration check is affected. */
static void hdpRender(HomeDisplayEvidence *e, uint16_t *top, uint16_t *bottom, const uint8_t *font, int mainBank) {
    (void)e; (void)top; (void)bottom; (void)font; (void)mainBank;
}
#else
#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static void hdpRender(const HomeDisplayEvidence *e, uint16_t *top, uint16_t *bottom,
                      const uint8_t *font, int mainBank) {
    char line[64]; /* longest line: three 10-digit counters plus labels, 52 bytes */
    char *w;
    for (unsigned y = 0; y < 192; ++y) {
        const uint16_t base = HDP_RGB(2u, 3u + y / 24u, 10u + y / 16u);
        const uint16_t grid = HDP_RGB(6u, 8u + y / 24u, 16u + y / 16u);
        uint16_t *row = top + y * 256;
        for (unsigned x = 0; x < 256; ++x) row[x] = ((x & 31) == 0 || (y & 31) == 0) ? grid : base;
    }
    for (unsigned y = 0; y < 192; ++y) {
        const uint16_t base = HDP_RGB(2u, 8u + y / 32u, 4u + y / 48u);
        const uint16_t edge = HDP_RGB(28u, 28u, 28u);
        uint16_t *row = bottom + y * 256;
        for (unsigned x = 0; x < 256; ++x) row[x] = (x < 2 || x >= 254 || y < 2 || y >= 190) ? edge : base;
    }
    /* Four reference swatches: red, green, blue, white. */
    for (unsigned s = 0; s < 4; ++s) {
        const uint16_t c = s == 0 ? HDP_RGB(31u, 0u, 0u) : s == 1 ? HDP_RGB(0u, 31u, 0u)
                         : s == 2 ? HDP_RGB(0u, 0u, 31u) : HDP_RGB(31u, 31u, 31u);
        for (unsigned y = 140; y < 156; ++y) for (unsigned x = 0; x < 16; ++x) bottom[y * 256 + 176 + s * 20 + x] = c;
    }

    const uint16_t white = HDP_RGB(31u, 31u, 31u), gold = HDP_RGB(31u, 26u, 8u), grey = HDP_RGB(20u, 22u, 24u);
    hdpText(top, 8, 8, "HOME", gold, 3, font);
    hdpText(top, 112, 20, "DISPLAY PROOF", white, 1, font);
    hdpText(top, 8, 40, "PAUSED:", grey, 1, font);
    hdpTitle(line);
    hdpText(top, 72, 40, line, white, 1, font);
    w = hdpCopy(line, "ENTRY "); w = hdpDec(w, e->entries); w = hdpCopy(w, "  BANK ");
    *w++ = (char)('A' + mainBank); *w = 0;
    hdpText(top, 8, 56, line, white, 1, font);
    w = hdpCopy(line, "DISPCNT A "); w = hdpHex(w, hdn_r32(NULL, 0x04000000), 8);
    hdpText(top, 8, 72, line, grey, 1, font);
    w = hdpCopy(line, "DISPCNT B "); w = hdpHex(w, hdn_r32(NULL, 0x04001000), 8);
    hdpText(top, 8, 84, line, grey, 1, font);
    w = hdpCopy(line, "POWCNT "); w = hdpHex(w, hdn_r16(NULL, 0x04000304), 4);
    w = hdpCopy(w, "  VRAM A-D "); w = hdpHex(w, e->snapBanksLow, 8);
    hdpText(top, 8, 96, line, grey, 1, font);
    w = hdpCopy(line, "VRAM E-H "); w = hdpHex(w, e->snapBanksHigh, 8); w = hdpCopy(w, "  I "); w = hdpHex(w, e->snapBankI, 2);
    hdpText(top, 8, 108, line, grey, 1, font);
    w = hdpCopy(line, "LAST RESTORE "); w = hdpHex(w, e->restoredHash, 8); w = hdpCopy(w, " MISS "); w = hdpDec(w, e->restoreMismatches);
    hdpText(top, 8, 124, line, grey, 1, font);
    w = hdpCopy(line, "REG MISS "); w = hdpDec(w, e->registerMismatches); w = hdpCopy(w, "  GUARD OK "); w = hdpDec(w, e->guardChecks);
    hdpText(top, 8, 136, line, grey, 1, font);
    hdpText(top, 8, 176, "TOP: ENGINE A VRAM DISPLAY", grey, 1, font);

    hdpText(bottom, 8, 8, "HOME", white, 3, font);
    hdpText(bottom, 112, 20, "RESIDENT ARENA", grey, 1, font);
    hdpText(bottom, 16, 56, "B/A  RESUME", white, 2, font);
    hdpText(bottom, 16, 80, "X  LEGACY MENU", white, 2, font);
    w = hdpCopy(line, "ENTRY "); w = hdpDec(w, e->entries); w = hdpCopy(w, " PRIOR ADMIT "); w = hdpDec(w, e->admitted);
    w = hdpCopy(w, " DENY "); w = hdpDec(w, e->denied);
    hdpText(bottom, 8, 112, line, white, 1, font);
    w = hdpCopy(line, "PRIOR RESUMED "); w = hdpDec(w, e->resumed); w = hdpCopy(w, " FAIL "); w = hdpDec(w, e->failures);
    hdpText(bottom, 8, 124, line, white, 1, font);
#ifdef HOME_THEMED
    w = hdpCopy(line, "THEMED FALLBACK "); w = hdpDec(w, e->themedStatus);
    hdpText(bottom, 8, 160, line, gold, 1, font);
#endif
    hdpText(bottom, 8, 176, "BOTTOM: ENGINE B BITMAP OBJ", grey, 1, font);
}
#endif

/* ---- themed resident library (HOME_THEMED) ------------------------------- */
#ifdef HOME_THEMED
enum { HDP_THEMED_NONE = 0, HDP_THEMED_SHOWN = 1, HDP_THEMED_NO_PACK = 2, HDP_THEMED_PACK_STATUS = 3,
       HDP_THEMED_PAYL_SECTION = 4, HDP_THEMED_PAYL_HEADER = 5, HDP_THEMED_PAYL_HASH = 6, HDP_THEMED_BEGIN = 16 };
int hdpCallResident(uint32_t entry, HomeThemedContext *ctx, uint32_t stackTop);
static void hdpSample(HomeDisplayEvidence *e, uint32_t held);
#define HDP_RESIDENT_SP (HOME_RESIDENT_STACK_TOP - 512u) /* below the tiny payload's own frame */

#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static void hdpCardBeforeReveal(void *opaque) {
    HomeThemedContext *ctx = HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE);
    const HomePayloadHeader *h = HDP_PTR(const HomePayloadHeader, HOME_PAYLOAD_BASE);
    const uint32_t keys = ctx->keys;
    ctx->keys = keys | 0x40000000u;
    if (hdpCallResident(h->frame, ctx, HDP_RESIDENT_SP)) ++((HdpIoContext *)opaque)->mismatches;
    ctx->keys = keys;
}

/* Validate the boot-loaded pack and its payload, then let the payload draw
 * the first frames. Returns a HDP_THEMED_* code; only SHOWN means the frames
 * are themed. Every check is a bound the game could not have moved. */
#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static uint32_t hdpThemedBegin(HomeDisplayEvidence *e, uint16_t *top, uint16_t *bottom, uint32_t keys) {
    const volatile HomePackDescriptor *d = HDP_PTR(const volatile HomePackDescriptor, HOME_PACK_DESCRIPTOR_BASE);
    if (d->magic != HOME_PACK_DESCRIPTOR_MAGIC || d->version != 1) return HDP_THEMED_NO_PACK;
    if (d->status != HOME_PACK_LOADED || d->base != HOME_PACK_BASE || d->bytes < HOME_PACK_PAYLOAD_OFFSET + 64u ||
        d->bytes > HOME_PACK_MAX_BYTES) return HDP_THEMED_PACK_STATUS;
    const uint8_t *pack = HDP_PTR(const uint8_t, HOME_PACK_BASE);
    const uint32_t count = pack[12] | (pack[13] << 8);
    uint32_t paylBytes = 0;
    if (count > HOME_PACK_MAX_SECTIONS) return HDP_THEMED_PAYL_SECTION;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *t = pack + HOME_PACK_HEADER_BYTES + i * HOME_PACK_ENTRY_BYTES;
        const uint32_t type = t[0] | (t[1] << 8) | (t[2] << 16) | ((uint32_t)t[3] << 24);
        const uint32_t off = t[4] | (t[5] << 8) | (t[6] << 16) | ((uint32_t)t[7] << 24);
        const uint32_t n = t[8] | (t[9] << 8) | (t[10] << 16) | ((uint32_t)t[11] << 24);
        if (type == HOME_PACK_SECTION_PAYL && off == HOME_PACK_PAYLOAD_OFFSET) paylBytes = n;
    }
    if (paylBytes < 64 || paylBytes > HOME_PAYLOAD_MAX_BYTES || paylBytes > d->bytes - HOME_PACK_PAYLOAD_OFFSET || (paylBytes & 3))
        return HDP_THEMED_PAYL_SECTION;
    const HomePayloadHeader *h = HDP_PTR(const HomePayloadHeader, HOME_PAYLOAD_BASE);
    const uint32_t codeEnd = HOME_PAYLOAD_BASE + paylBytes;
    if (h->magic != HOME_PAYLOAD_MAGIC || h->abi != HOME_THEMED_ABI || h->bytes != paylBytes ||
        h->bssStart != HOME_PAYLOAD_BSS_BASE || h->bssBytes == 0 || h->bssBytes > HOME_PAYLOAD_BSS_MAX ||
        h->stackBytes > HDP_RESIDENT_SP - HOME_RESIDENT_STACK_BOTTOM ||
        (h->begin & ~1u) < HOME_PAYLOAD_BASE + 64u || (h->begin & ~1u) >= codeEnd ||
        (h->frame & ~1u) < HOME_PAYLOAD_BASE + 64u || (h->frame & ~1u) >= codeEnd) return HDP_THEMED_PAYL_HEADER;
    if (homePackHash32(HDP_PTR(const uint8_t, HOME_PAYLOAD_BASE), paylBytes, 12) != h->hash) return HDP_THEMED_PAYL_HASH;
    volatile uint32_t *bss = HDP_PTR(volatile uint32_t, HOME_PAYLOAD_BSS_BASE);
    for (uint32_t i = 0; i < (h->bssBytes + 3) / 4; ++i) bss[i] = 0;
    HomeThemedContext *ctx = HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE);
    volatile uint32_t *cw = (volatile uint32_t *)ctx;
    for (uint32_t i = 0; i < sizeof(*ctx) / 4; ++i) cw[i] = 0;
    ctx->version = 1;
    ctx->pack = HOME_PACK_BASE; ctx->packBytes = d->bytes;
    ctx->top = HOME_DISPLAY_FRAME_TOP; ctx->bottom = HOME_DISPLAY_FRAME_BOTTOM; /* arena addresses, not host pointers */
    (void)top; (void)bottom;
    const volatile HomeLaunchRecord *l = HDP_PTR(const volatile HomeLaunchRecord, HDP_LAUNCH_ADDRESS);
    ctx->launch = (l->magic == HOME_LAUNCH_MAGIC && l->version == HOME_LAUNCH_VERSION && l->bytes == sizeof(HomeLaunchRecord)) ? HDP_LAUNCH_ADDRESS : 0;
    ctx->keys = keys;
    ctx->mailbox = HDP_MAILBOX_ADDRESS;
    ctx->clockLast = hdn_r16(NULL, 0x04000006);
    ctx->magic = HOME_THEMED_CTX_MAGIC;
    const int rc = hdpCallResident(h->begin, ctx, HDP_RESIDENT_SP);
    if (rc != 0) return HDP_THEMED_BEGIN + (uint32_t)(rc & 15);
    HDP_FLUSH(top, HOME_DISPLAY_FRAMES_BYTES);
    (void)e;
    return HDP_THEMED_SHOWN;
}

/* A owns only readable OAM and bank mappings. Finalise on every exit,
 * including mailbox loss and a replay of a saved active transaction. */
static void hdpCardAfterRestore(void *opaque) {
    HomeThemedContext *c=HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE);
    const HomePayloadHeader *h=HDP_PTR(const HomePayloadHeader, HOME_PAYLOAD_BASE);
    c->keys=0x20000000u;
    if(hdpCallResident(h->frame,c,HDP_RESIDENT_SP))++((HdpIoContext *)opaque)->mismatches;
}
#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static bool hdpLeaveOwned(HdOwner *owner, HdIo *io) {
    HomeThemedContext *c=HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE);
    int rc=0;
    bool cardOwner=false;
    if(c->magic==HOME_THEMED_CTX_MAGIC && (c->version==3u || c->version==4u)) {
        const HomePayloadHeader *h=HDP_PTR(const HomePayloadHeader, HOME_PAYLOAD_BASE);
        const uint32_t f=h->frame & ~1u;
        if(h->magic!=HOME_PAYLOAD_MAGIC || f<HOME_PAYLOAD_BASE+64u || f>=HOME_PAYLOAD_BASE+HOME_PAYLOAD_MAX_BYTES) return false;
        if(c->version==3u) {
            c->keys=0x80000000u;
            rc=hdpCallResident(h->frame,c,HDP_RESIDENT_SP);
        }
        cardOwner=c->version==4u;
    }
    io->visible_resume=cardOwner && rc==0 && owner->bank_d==0x84;
    io->after_restore=cardOwner?hdpCardAfterRestore:NULL;
    const bool restored=hd_leave(owner,io);
    io->visible_resume=false;io->after_restore=NULL;
    return restored && rc==0;
}

/* ---- coherent publication ------------------------------------------------
 * A screen must always show one generation of the arena frame: never rows of
 * two payload frames split by a horizontal cut. So a screen's pending band is
 * published as a unit inside one VBlank or not at all; a band that waits is
 * re-derived from the current (complete) frame when it is finally copied. The
 * copy cost is not assumed: it is measured on this hardware (first with an
 * invisible same-content burst, then with every band) and bands are admitted
 * against the measured worst case plus a margin. A band that could not fit
 * any VBlank is published behind one forced-blank frame of its engine. */
typedef struct { uint16_t top0, top1, bottom0, bottom1; uint8_t topFirst, blankTop, blankBottom, calibrated; } HdpPending;

static void hdpMergeDirty(HdpPending *pd, const HomeThemedContext *ctx) {
    if (ctx->dirtyTop1 > ctx->dirtyTop0 && ctx->dirtyTop1 <= 192) {
        if (pd->top1 <= pd->top0) { pd->top0 = ctx->dirtyTop0; pd->top1 = ctx->dirtyTop1; }
        else { if (ctx->dirtyTop0 < pd->top0) pd->top0 = ctx->dirtyTop0; if (ctx->dirtyTop1 > pd->top1) pd->top1 = ctx->dirtyTop1; }
    }
    if (ctx->dirtyBottom1 > ctx->dirtyBottom0 && ctx->dirtyBottom1 <= 192) {
        if (pd->bottom1 <= pd->bottom0) { pd->bottom0 = ctx->dirtyBottom0; pd->bottom1 = ctx->dirtyBottom1; }
        else { if (ctx->dirtyBottom0 < pd->bottom0) pd->bottom0 = ctx->dirtyBottom0; if (ctx->dirtyBottom1 > pd->bottom1) pd->bottom1 = ctx->dirtyBottom1; }
    }
}

/* The two publishers both republish the pending bands with byte-for-byte the
 * same expression. Emitted once: these are plain (non-volatile) context fields
 * and the two stores keep their order, so one shared writer is exactly the same
 * work, and the in-game menu image is full to its last word. */
__attribute__((noinline)) static void hdpSetPending(HomeThemedContext *ctx, const HdpPending *pd) {
    ctx->pendingTop = pd->top0 < pd->top1 ? (uint32_t)pd->top0 | ((uint32_t)pd->top1 << 16) : 0u;
    ctx->pendingBottom = pd->bottom0 < pd->bottom1 ? (uint32_t)pd->bottom0 | ((uint32_t)pd->bottom1 << 16) : 0u;
}

#define HDP_CHUNK_ROWS 8u        /* 4 KiB per copy call */
#define HDP_VBLANK_END 262u      /* last VBlank line; VCOUNT wraps to 0 after it */
#define HDP_PUBLISH_MARGIN 3u    /* lines: clock resolution and bus jitter */
#define HDP_CALIB_CHUNKS 8u
#define HDP_LINES 263u

#ifdef HOME_DISPLAY_HOST_TEST
#include <string.h>
static void hdpCopyRows(uint32_t dst, const void *src, uint32_t rows) { memcpy((void *)HD_NATIVE_ADDRESS(dst), src, rows * 512u); }
#else
void hdpCopyRows(uint32_t dst, const void *src, uint32_t rows); /* homeResidentCall.s: ldm/stm, 32-bit VRAM stores */
#endif

/* Monotonic scanline clock shared with the payload's polls: consecutive
 * observations are always less than a frame apart, so it counts correctly
 * across the 263-line wrap (a plain modulo of two VCOUNT values would not). */
static uint32_t hdpClock(HomeThemedContext *ctx) {
    const uint32_t v = hdn_r16(NULL, 0x04000006);
    ctx->clockLines += (v + HDP_LINES - ctx->clockLast) % HDP_LINES;
    ctx->clockLast = v;
    return ctx->clockLines;
}

static uint32_t hdpBandNeed(const HomeThemedContext *ctx, uint32_t rows) {
    const uint32_t chunks = (rows + HDP_CHUNK_ROWS - 1u) / HDP_CHUNK_ROWS;
    return (chunks * ctx->copyCost16 + 15u) / 16u + HDP_PUBLISH_MARGIN;
}

/* Copy rows [y0, y1) of one screen as a unit; record the measured cost. */
static void hdpCopyBand(HomeThemedContext *ctx, uint32_t dst, const uint16_t *src, uint32_t y0, uint32_t y1, bool live) {
    const uint32_t start = hdpClock(ctx), v0 = ctx->clockLast;
    uint32_t chunks = 0;
    for (uint32_t y = y0; y < y1; y += HDP_CHUNK_ROWS) {
        const uint32_t rows = y1 - y < HDP_CHUNK_ROWS ? y1 - y : HDP_CHUNK_ROWS;
        hdpCopyRows(dst + y * 512u, src + y * 256u, rows); ++chunks;
    }
    const uint32_t lines = hdpClock(ctx) - start;
    const uint32_t cost16 = (lines * 16u + chunks - 1u) / chunks;
    if (cost16 > ctx->copyCost16) ctx->copyCost16 = cost16;
    if (live && (ctx->clockLast < v0 || ctx->clockLast < 192u)) ++ctx->publishOverruns; /* ended past the window it was admitted to */
}

/* One screen: publish its whole band now, or leave it whole for the next VBlank. */
/* Keep the added transition controls inside the fixed IGM reservation.
 * This scheduling helper uses Thumb; the timed row-copy loop stays ARM. */
#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static bool hdpPublishScreen(HomeThemedContext *ctx, uint16_t *y0, uint16_t *y1, uint32_t dst, const uint16_t *src, uint32_t dispcnt, uint32_t bright, uint8_t *blank) {
    if (*y0 >= *y1) return true;
    const uint32_t v = hdn_r16(NULL, 0x04000006), need = hdpBandNeed(ctx, *y1 - *y0);
    if (v < 192u || v + need > HDP_VBLANK_END) {
        if (192u + need <= HDP_VBLANK_END) return false;      /* fits a fresh VBlank: wait for it */
        /* Never fits a VBlank: blank this engine for one frame rather than show a
         * cut. Forced blank is white on this hardware, so darken first and the
         * frame is black, matching the entry and return blanks. */
        hdn_w16(NULL, bright, HD_BLANK_BLACK);
        /* Forced blank is ignored in VRAM display mode, so leave it for this
         * frame: graphics mode with nothing enabled blanks and darkens. */
        hdn_w32(NULL, dispcnt, ((hdn_r32(NULL, dispcnt) >> 16) & 3u) == 2u ? (1u << 16) | 0x80u : hdn_r32(NULL, dispcnt) | 0x80u);
        *blank = 1; ++ctx->publishBlanked;
    }
    hdpCopyBand(ctx, dst, src, *y0, *y1, !*blank);
    *y0 = *y1 = 0;
    return true;
}

#ifdef HOME_DIAG_ENTRY_TIMING
/* e->holdFrames is a lifetime count, so "== 1" was only ever true on the first
 * entry since boot and the first publication went unmeasured on every re-entry. */
static uint32_t hdpHoldFirstFrame;
#define HDP_IS_FIRST_HOLD_FRAME(e) ((e)->holdFrames == hdpHoldFirstFrame)
#else
#define HDP_IS_FIRST_HOLD_FRAME(e) ((e)->holdFrames == 1)
#endif

static void hdpPublish(HomeThemedContext *ctx, HdpPending *pd, int mainBank, const uint16_t *top, const uint16_t *bottom) {
    const uint32_t topDst = 0x06800000u + (uint32_t)mainBank * 0x20000u, bottomDst = 0x06600000u;
    const uint32_t start = hdpClock(ctx);
    ++ctx->publishCalls;
    /* Un-blank the content first, then lift the darkening, so no frame shows an
     * undarkened blank. */
    if (pd->blankTop) { hdn_w32(NULL, 0x04000000, (2u << 16) | ((uint32_t)mainBank << 18)); hdn_w16(NULL, 0x0400006C, 0); pd->blankTop = 0; }
    if (pd->blankBottom) { hdn_w32(NULL, 0x04001000, hdn_r32(NULL, 0x04001000) & ~0x80u); hdn_w16(NULL, 0x0400106C, 0); pd->blankBottom = 0; }
    if (ctx->version == 2u) {
        const uint32_t bright = ctx->transitionBrightness;
        hdn_w16(NULL, 0x0400006C, (uint16_t)bright);
        hdn_w16(NULL, 0x0400106C, (uint16_t)(bright >> 16));
    }
    if (!pd->calibrated) { /* same-content burst: bank D rows 0..63 already equal the frame, so nothing shows */
        hdpCopyBand(ctx, bottomDst, bottom, 0, HDP_CALIB_CHUNKS * HDP_CHUNK_ROWS, true);
        pd->calibrated = 1;
    }
    bool done;
    if (pd->topFirst) {
        done = hdpPublishScreen(ctx, &pd->top0, &pd->top1, topDst, top, 0x04000000, 0x0400006C, &pd->blankTop);
        done &= hdpPublishScreen(ctx, &pd->bottom0, &pd->bottom1, bottomDst, bottom, 0x04001000, 0x0400106C, &pd->blankBottom);
    } else {
        done = hdpPublishScreen(ctx, &pd->bottom0, &pd->bottom1, bottomDst, bottom, 0x04001000, 0x0400106C, &pd->blankBottom);
        done &= hdpPublishScreen(ctx, &pd->top0, &pd->top1, topDst, top, 0x04000000, 0x0400006C, &pd->blankTop);
    }
    pd->topFirst = pd->top0 < pd->top1; /* a screen that waited goes first next time */
    const uint32_t lines = hdpClock(ctx) - start;
    ctx->publishLines += lines;
    if (lines > ctx->maxPublishLines) ctx->maxPublishLines = lines;
    if (!done) ++ctx->publishDeferred;
    hdpSetPending(ctx, pd);
}

/* One payload frame call with its own timing; every call is counted. */
static int hdpPrepare(HomeThemedContext *ctx, const HomePayloadHeader *h, HdpPending *pd) {
    const uint32_t start = hdpClock(ctx);
    const int rc = hdpCallResident(h->frame, ctx, HDP_RESIDENT_SP);
    const uint32_t lines = hdpClock(ctx) - start;
    ++ctx->prepareCalls;
    ctx->prepareLines += lines;
    if (lines > ctx->maxPrepareLines) ctx->maxPrepareLines = lines;
    if (rc == 0) hdpMergeDirty(pd, ctx);
    hdpSetPending(ctx, pd);
    return rc;
}

/* Themed hold: the payload owns input semantics; the supervisor owns the
 * mailbox, VBlank pacing, VRAM publication and evidence. */
static bool hdpHoldThemed(HomeDisplayEvidence *e, uint32_t *flags, int mainBank, uint16_t *top, uint16_t *bottom) {
    HomeThemedContext *ctx = HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE);
    const HomePayloadHeader *h = HDP_PTR(const HomePayloadHeader, HOME_PAYLOAD_BASE);
    HdpPending pending = {0, 0, 0, 0, 0, 0, 0, 0};
    for (;;) {
#ifdef HOME_SERVED_READ
        /* A served read the payload posted (HCIO) is not the mailbox leaving the menu. */
        if (HDP_SHARED[4] != HDP_MENU && HDP_SHARED[4] != HOME_CATALOGUE_IO_COMMAND) { *flags |= HOME_DISPLAY_FLAG_MAILBOX_LEFT; return false; }
#else
        if (HDP_SHARED[4] != HDP_MENU) { *flags |= HOME_DISPLAY_FLAG_MAILBOX_LEFT; return false; }
#endif
        HDP_FRAME();
        ++e->holdFrames;
        const uint32_t held = HDP_SHARED[5] & HDP_KEY_MASK;
        hdpSample(e, held);
        if ((e->holdFrames & 15) == 0) HDP_FLUSH(e, sizeof(*e));
        const uint32_t before = hdpClock(ctx);
        /* 1. Publish whole bands the previous prepare left, inside this VBlank only. */
        {   const unsigned t = hdiagNow();
            hdpPublish(ctx, &pending, mainBank, top, bottom);
            if (HDP_IS_FIRST_HOLD_FRAME(e)) hdiagDur(HDIAG_D_FIRST_PUBLISH, t);
        }
        /* 2. Prepare: input step and rendering into the arena frames. May run
         *    into scanout; it touches no VRAM. */
        ctx->keys = held;
        if (hdpPrepare(ctx, h, &pending) != 0) ctx->action = HOME_THEMED_LEGACY;
        /* 3. A key change during the prepare is fed to the payload at once so
         *    its edge detection cannot miss it (the payload also latches
         *    edges it polls from the mailbox while rendering). */
        if (ctx->action == HOME_THEMED_NONE) {
            const uint32_t late = HDP_SHARED[5] & HDP_KEY_MASK;
            if (late != held) {
                hdpSample(e, late);
                ++ctx->lateSamples;
                ctx->keys = late;
                if (hdpPrepare(ctx, h, &pending) != 0) ctx->action = HOME_THEMED_LEGACY;
            }
        }
        const uint32_t lines = hdpClock(ctx) - before;
        ctx->renderLines += lines; /* whole iteration: publish + every prepare */
        if (lines > ctx->maxRenderLines) ctx->maxRenderLines = lines;
#ifdef HOME_SWITCH
        /* Resume, Close (3) and Switch (4) leave through hd_leave; Legacy (2) does not. */
        if (ctx->action == HOME_THEMED_RESUME || ctx->action > HOME_THEMED_LEGACY) return true;
#else
        if (ctx->action == HOME_THEMED_RESUME || ctx->action == HOME_THEMED_CLOSE) return true;
#endif
        if (ctx->action == HOME_THEMED_LEGACY) return false;
    }
}

static uint32_t hdpResidentStackLow(void) {
    for (uint32_t a = HOME_RESIDENT_STACK_BOTTOM; a < HDP_RESIDENT_SP; a += 4)
        if (*HDP_PTR(volatile uint32_t, a) != HOME_RESIDENT_CANARY) return a;
    return HDP_RESIDENT_SP;
}
#endif

/* ---- transaction --------------------------------------------------------- */

static void hdpSample(HomeDisplayEvidence *e, uint32_t held) {
    const unsigned i = e->inputSamples & 15;
    if (e->inputSamples && e->input[(e->inputSamples - 1) & 15].held == held) return;
    e->input[i].frame = e->holdFrames;
    e->input[i].held = held;
    ++e->inputSamples;
}

/* Hold until every key is released and then a fresh B/A (resume) or X. */
static bool hdpHold(HomeDisplayEvidence *e, uint32_t *flags) {
    unsigned released = 0;
    for (;;) {
        if (HDP_SHARED[4] != HDP_MENU) { *flags |= HOME_DISPLAY_FLAG_MAILBOX_LEFT; return false; }
        HDP_FRAME();
        ++e->holdFrames;
        const uint32_t held = HDP_SHARED[5] & HDP_KEY_MASK;
        hdpSample(e, held);
        if ((e->holdFrames & 15) == 0) HDP_FLUSH(e, sizeof(*e)); /* keep a mid-hold saved state current */
        if (held == 0) { if (released < 2) ++released; continue; }
        if (released < 2) continue;
        if (held & (HDP_KEY_B | HDP_KEY_A)) return true;
        if (held & HDP_KEY_X) return false;
    }
}

/* ARM7 answers every idle frame by writing MENU back into the mailbox. If our
 * EXIT lands between its read and that write, EXIT is lost and ARM7 stays in
 * the menu loop, so post it again whenever MENU reads back. ARM7 only writes
 * MENU while it is still looping, and clears the word only after seeing EXIT. */
static void hdpExitHandshake(HomeDisplayEvidence *e) {
    do { HDP_FRAME(); } while (HDP_SHARED[5] & HDP_KEY_MASK);
    HDP_SHARED[4] = HDP_EXIT;
    for (;;) {
        const uint32_t word = HDP_SHARED[4];
        if (word == 0) break;
        if (word == HDP_MENU) {
            HDP_SHARED[4] = HDP_EXIT;
            ++e->exitReposts;
            e->lastFlags |= HOME_DISPLAY_FLAG_EXIT_REPOSTED;
            HDP_FLUSH(e, sizeof(*e));
        }
        HDP_DELAY();
    }
}

#ifdef HOME_THEMED
/* Close hands the session to the ARM7's existing QUIT: it unloads the menu and
 * returns to the loader. The ARM7 reads the mailbox once per frame just after
 * line 191 and, unless it took the command, writes MENU straight back, so a post
 * landing between that read and write is lost. Post only below line 186, where
 * it is still waiting; read back after its read, well before the next edge,
 * which is when a taken QUIT starts replacing this image. */
#ifdef HOME_SWITCH
/* The same post for QUIT and for SWCH. A SWCH is checked by the ARM7 against
 * the running game before it releases anything; if it declines, it answers
 * SWNO in word 3 and stays in its menu loop. A command still not taken after
 * 60 posts (a second of lost races, which the timing above rules out) is
 * treated the same way. Either way nothing was released, so the caller
 * resumes the game rather than stranding it. */
static bool hdpPostHandoff(HomeDisplayEvidence *e, uint32_t command) {
    do { HDP_FRAME(); } while (HDP_SHARED[5] & HDP_KEY_MASK);   /* no held key reaches the loader */
    for (unsigned posts = 0; posts < 60u; ++posts) {
        while (hdn_r16(NULL, 0x04000006) > 185u) HDP_DELAY();
        HDP_SHARED[3] = HDP_EXIT;   /* as the legacy Quit */
        HDP_SHARED[4] = command;
        HDP_FRAME();
        while (hdn_r16(NULL, 0x04000006) < 200u) HDP_DELAY();
        if (HDP_SHARED[3] == HOME_SWITCH_REFUSED) break;
        if (HDP_SHARED[4] != HDP_MENU) return true;
        ++e->exitReposts;
        HDP_FLUSH(e, sizeof(*e));
    }
    HDP_SHARED[3] = 0;
    return false;
}
#else
static void hdpQuitHandshake(HomeDisplayEvidence *e) {
    do { HDP_FRAME(); } while (HDP_SHARED[5] & HDP_KEY_MASK);   /* no held key reaches the loader */
    for (;;) {
        while (hdn_r16(NULL, 0x04000006) > 185u) HDP_DELAY();
        HDP_SHARED[3] = HDP_EXIT;   /* as the legacy Quit */
        HDP_SHARED[4] = HDP_QUIT;
        HDP_FRAME();
        while (hdn_r16(NULL, 0x04000006) < 200u) HDP_DELAY();
        if (HDP_SHARED[4] != HDP_MENU) return;
        ++e->exitReposts;
        HDP_FLUSH(e, sizeof(*e));
    }
}
#endif
#endif

#ifndef HOME_DISPLAY_HOST_TEST
__attribute__((target("thumb"), noinline))
#endif
static HomeDisplayResult hdpFinish(HomeDisplayEvidence *e, uint32_t deny, uint32_t flags, bool resume) {
    e->lastDenyBits = deny;
    e->lastFlags = flags;
#ifdef HOME_SWITCH
    if (flags & (HOME_DISPLAY_FLAG_CLOSE | HOME_DISPLAY_FLAG_SWITCH)) {   /* counted as neither resumed nor legacy */
        const bool sw = (flags & HOME_DISPLAY_FLAG_SWITCH) != 0;
        HDP_FLUSH(e, sizeof(*e));
        if (hdpPostHandoff(e, sw ? HOME_SWITCH_COMMAND : HDP_QUIT)) return sw ? HOME_DISPLAY_SWITCH : HOME_DISPLAY_CLOSE;
        e->lastFlags |= HOME_DISPLAY_FLAG_HANDOFF_DECLINED;   /* nothing was released: resume the game */
        resume = !deny;
    }
#elif defined(HOME_THEMED)
    if (flags & HOME_DISPLAY_FLAG_CLOSE) {   /* counted as neither resumed nor legacy */
        HDP_FLUSH(e, sizeof(*e));
        hdpQuitHandshake(e);
        return HOME_DISPLAY_CLOSE;
    }
#endif
    if (resume) ++e->resumed; else ++e->legacy;
    HDP_FLUSH(e, sizeof(*e));
    if (!resume) return HOME_DISPLAY_LEGACY;
    hdpExitHandshake(e);
    return HOME_DISPLAY_RESUME;
}

HomeDisplayResult homeDisplayProbe(const uint8_t *font) {
    volatile HomeResidentProof *p = HDP_PTR(volatile HomeResidentProof, HOME_RESIDENT_BASE);
    if (!homeResidentDescriptorValid(p)) return HOME_DISPLAY_NOT_AVAILABLE;
    if (p->status != HOME_RESIDENT_READY && p->status != HOME_RESIDENT_RETURNED) return HOME_DISPLAY_NOT_AVAILABLE;

    HomeDisplayEvidence *e = HDP_PTR(HomeDisplayEvidence, HOME_DISPLAY_EVIDENCE_BASE);
    uint16_t *top = HDP_PTR(uint16_t, HOME_DISPLAY_FRAME_TOP);
    uint16_t *bottom = HDP_PTR(uint16_t, HOME_DISPLAY_FRAME_BOTTOM);
    uint8_t *scratch = HDP_PTR(uint8_t, HOME_DISPLAY_SCRATCH_BASE);
    uint32_t flags = 0;

    /* ARM7 abandons the menu if REDY is late; publish before the scans.
     * This wait does NOT cover the ARM7 paging the menu image: that finished
     * before the ARM9 called this menu at all, and the native measurement put
     * it at one frame. What it covers is the ARM9 waiting for the ARM7 key
     * loop to answer. Counted in whole frames, so it cannot lose wraps. */
#ifdef HOME_DIAG_ENTRY_TIMING
    /* superseded here by the IGML frame counters, which measure the real stall */
    HDP_SHARED[5] = HDP_REDY;
    {   unsigned n = 0;
        for (; HDP_SHARED[5] == HDP_REDY; ++n) {
            if (n == HDP_REDY_FRAMES) { flags |= HOME_DISPLAY_FLAG_REDY_TIMEOUT; break; }
            HDP_FRAME(); hdiagTick();
        }
        hdiagValue(HDIAG_D_REDY_FRAMES, n);
    }
#else
    unsigned redyFrames = 0;
    HDP_SHARED[5] = HDP_REDY;
    for (; HDP_SHARED[5] == HDP_REDY; ++redyFrames) {
        if (redyFrames == HDP_REDY_FRAMES) { flags |= HOME_DISPLAY_FLAG_REDY_TIMEOUT; break; }
        HDP_FRAME();
    }
#endif

    if (e->magic != HOME_DISPLAY_MAGIC || e->version != HOME_DISPLAY_VERSION || e->bytes != sizeof(*e)) {
        const bool canary = hdpRegionIsCanary(HOME_DISPLAY_FRAMES_BASE, HOME_DISPLAY_FRAMES_BYTES + HOME_DISPLAY_SCRATCH_BYTES);
        volatile uint32_t *words = (volatile uint32_t *)e;
        for (unsigned i = 0; i < sizeof(*e) / 4; ++i) words[i] = 0;
        e->version = HOME_DISPLAY_VERSION;
        e->bytes = sizeof(*e);
        e->framesBase = HOME_DISPLAY_FRAMES_BASE;
        e->framesBytes = HOME_DISPLAY_FRAMES_BYTES;
        e->scratchBase = HOME_DISPLAY_SCRATCH_BASE;
        e->scratchBytes = HOME_DISPLAY_SCRATCH_BYTES;
        e->initialCanariesIntact = canary;
        e->magic = HOME_DISPLAY_MAGIC; /* publish only a complete record */
    }
    ++e->entries;
    if (flags & HOME_DISPLAY_FLAG_REDY_TIMEOUT) {
        /* ARM7 never took REDY: leave the mailbox exactly as the legacy menu
         * expects to find it and let that path run unchanged. */
        ++e->failures; ++e->legacy; e->lastFlags = flags; e->lastDenyBits = 0;
        HDP_FLUSH(e, sizeof(*e));
        return HOME_DISPLAY_NOT_AVAILABLE;
    }

    HdpIoContext ctx = {HOME_DISPLAY_HASH_SEED, HOME_DISPLAY_HASH_SEED, 0, false, false, false};
    HdIo io = hd_native_io;
    io.ctx = &ctx;
    io.copy_from = hdpFrom;
    io.copy_to = hdpTo;
    io.wait_vblank = hdpBlank;
    HdOwner *owner = &e->owner;

#ifndef HOME_DIAG_ENTRY_TIMING
    e->entryClockLast = hdn_r16(NULL, 0x04000006);
#endif
    const unsigned hdiagEntryT0 = hdiagNow();
    hdpMark(e, 0);   /* probe entry, after the ARM7 REDY handshake */
#ifndef HOME_DIAG_ENTRY_TIMING
    e->entryStages[6] = redyFrames;   /* whole frames, sound; word 6 was unused */
#endif

    if (owner->active) {
        /* A previous transaction never left (for example a saved state taken
         * during the hold). Its saved copy and registers are still in the
         * arena: put them back before taking a fresh snapshot. The record is
         * outside the guard scan, so only replay a plan that names a valid
         * bank and our own scratch region. */
        flags |= HOME_DISPLAY_FLAG_STALE_ACTIVE; ++e->staleActive;
        if (owner->plan.mainBank < 0 || owner->plan.mainBank > 2 || owner->scratch != scratch) {
            flags |= HOME_DISPLAY_FLAG_STALE_INVALID;
            owner->active = false;
        } else {
            ctx.leaving = true;
            if (hdpLeaveOwned(owner, &io)) { flags |= HOME_DISPLAY_FLAG_STALE_REPLAYED; ++e->staleReplays; }
            else owner->active = false;
            if (ctx.blankTimeout) { flags |= HOME_DISPLAY_FLAG_VBLANK_TIMEOUT; ++e->vblankTimeouts; }
            ctx.leaving = false; ctx.blankTimeout = false;
            ctx.toHash = HOME_DISPLAY_HASH_SEED; ctx.mismatches = 0;
        }
    }

    {   const unsigned t = hdiagNow();
        const bool ok = homeArenaGuardsIntact();
        hdiagDur(HDIAG_D_GUARDS, t);
        if (!ok) { hdiagFlag(HDIAG_F_DENIED_GUARD); ++e->failures; ++e->denied; return hdpFinish(e, HOME_DISPLAY_DENY_GUARD, flags, false); }
    }
    hdpMark(e, 1);   /* after the whole-arena guard scan */
    ++e->guardChecks;
    if (e->admitted) { /* frames from the previous admitted entry must be untouched */
        ++e->frameHashChecks;
        const unsigned t = hdiagNow();
        if (hdpHashRegion(HOME_DISPLAY_FRAMES_BASE, HOME_DISPLAY_FRAMES_BYTES) != e->frameHash) ++e->frameHashMismatches;
        hdiagDur(HDIAG_D_REENTRY_HASH, t);
    }

    int mainBank = -1;
    const unsigned hdiagPreT = hdiagNow();
    const uint32_t deny = hdpPrecheck(e, &mainBank);
    hdiagDur(HDIAG_D_PRECHECK, hdiagPreT);
    if (deny) { hdiagFlag(HDIAG_F_DENIED_ADMIT); ++e->denied; return hdpFinish(e, deny, flags, false); }

    const unsigned hdiagBeginT = hdiagNow();
#ifdef HOME_THEMED
    e->themedStatus = hdpThemedBegin(e, top, bottom, HDP_SHARED[5] & HDP_KEY_MASK);
    if (e->themedStatus != HDP_THEMED_SHOWN)
#endif
    hdpRender(e, top, bottom, font, mainBank);
    hdiagDur(HDIAG_D_THEMED_BEGIN, hdiagBeginT);
#ifdef HOME_THEMED
    /* The payload ticks this same shared clock while it renders, so the mark
     * above is wrap-safe across that multi-frame call. Its own context clock is
     * published beside it as an independent check of the two. */
    hdiagValue(HDIAG_W_BEGIN_PAYLOAD_LINES, HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE)->clockLines);
    if (e->themedStatus != HDP_THEMED_SHOWN) hdiagFlag(HDIAG_F_FALLBACK);
#endif
    hdpMark(e, 2);   /* after re-entry hash, precheck and themed begin */
    const unsigned hdiagHashT = hdiagNow();
    e->frameHash = hdpHashRegion(HOME_DISPLAY_FRAMES_BASE, HOME_DISPLAY_FRAMES_BYTES);
    HDP_FLUSH(top, HOME_DISPLAY_FRAMES_BYTES);
    hdiagDur(HDIAG_D_POSTBEGIN_HASH, hdiagHashT);

    ctx.fromHash = HOME_DISPLAY_HASH_SEED;
    ctx.deferChecks = !HDP_TEST_INLINE_ENTRY_CHECKS;
    hdpDeferredCount = 0;
#ifdef HOME_THEMED
    if (e->themedStatus == HDP_THEMED_SHOWN && HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE)->version == 3u)
        io.before_reveal = hdpCardBeforeReveal;
#endif
    if (!hd_enter(owner, &io, scratch, HOME_DISPLAY_SCRATCH_BYTES, top, bottom)) {
        ctx.deferChecks = false; hdpDeferredCount = 0;   /* hd_enter refuses before any transfer */
        hdiagFlag(HDIAG_F_DENIED_ENTER);
        ++e->denied; ++e->failures;
        return hdpFinish(e, HOME_DISPLAY_DENY_OWNER, flags, false);
    }
    hdiagDur(HDIAG_D_ENTRY_TOTAL, hdiagEntryT0);   /* probe entry to display owned, bracketed as one */
    /* The first Home frame is on screen. Run the entry checks now: after the
     * reveal, before the hold publishes anything or renders the next frame, and
     * before savedHash, enterWriteHash and enterMismatches are recorded below. */
#ifdef HOME_DIAG_ENTRY_TIMING
    const unsigned hdiagDeferT0 = hdiagNow();
#endif
    hdpRunDeferredChecks(&ctx);
    ctx.deferChecks = false;
#ifdef HOME_DIAG_ENTRY_TIMING
    hdiagAdd(HDIAG_D_ENTER_DEFERRED, hdiagDeferT0);
    hdiagFlag(HDIAG_F_DEFERRED_MEASURED);
#endif
    hdiagState(HDIAG_S_ENTRY_DONE);                /* the protocol captures the hold in this state */
    const unsigned hdiagHoldT0 = hdiagNow();
#ifdef HOME_DIAG_ENTRY_TIMING
    /* e->holdFrames counts every hold since boot. Time THIS hold from here. */
    const uint32_t hdiagHoldStartFrames = e->holdFrames;
    hdpHoldFirstFrame = e->holdFrames + 1u;
#endif
    hdpMark(e, 3);   /* after the post-begin frame hash and hd_enter: screens dark and owned */
    ++e->admitted;
    e->planBank = (uint32_t)owner->plan.mainBank;
    e->saved.dispcntMain = owner->dispcnt_main;
    e->saved.dispcntSub = owner->dispcnt_sub;
    e->saved.brightMain = owner->masterbright_main;
    e->saved.brightSub = owner->masterbright_sub;
    e->saved.bldcntSub = owner->blcntl_sub;
    e->saved.bldalphaSub = owner->bldalpha_sub;
    e->saved.power = owner->power;
    e->saved.bankMain = owner->bank_main;
    e->saved.bankD = owner->bank_d;
    e->saved.bankI = owner->bank_i;
    e->saved.pad = 0; e->saved.pad2 = 0;
    e->savedHash = ctx.fromHash;
    e->enterWriteHash = ctx.toHash;
    e->enterMismatches = ctx.mismatches;
    HDP_FLUSH(e, sizeof(*e)); /* a saved state during the hold carries the record */

#ifdef HOME_THEMED
    const bool resume = e->themedStatus == HDP_THEMED_SHOWN ? hdpHoldThemed(e, &flags, owner->plan.mainBank, top, bottom) : hdpHold(e, &flags);
    if (e->themedStatus == HDP_THEMED_SHOWN) {
        /* Close is acted on only after hd_leave below has returned the display. */
#ifdef HOME_SWITCH
        {   /* Close (3) -> FLAG_CLOSE, Switch (4) -> FLAG_SWITCH, the next bit up */
            const uint32_t a = HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE)->action;
            _Static_assert(HOME_THEMED_SWITCH == HOME_THEMED_CLOSE + 1 && HOME_DISPLAY_FLAG_SWITCH == HOME_DISPLAY_FLAG_CLOSE << 1, "action to flag mapping");
            if (resume && (a == HOME_THEMED_CLOSE || a == HOME_THEMED_SWITCH)) flags |= HOME_DISPLAY_FLAG_CLOSE << (a - HOME_THEMED_CLOSE);
        }
#else
        if (resume && HDP_PTR(HomeThemedContext, HOME_THEMED_CTX_BASE)->action == HOME_THEMED_CLOSE) flags |= HOME_DISPLAY_FLAG_CLOSE;
#endif
        const uint32_t low = hdpResidentStackLow();
        if (!e->residentStackLow || low < e->residentStackLow) e->residentStackLow = low;
        /* The payload updated the frames during the hold; the "untouched between
         * entries" check must start from what they hold now. */
        e->frameHash = hdpHashRegion(HOME_DISPLAY_FRAMES_BASE, HOME_DISPLAY_FRAMES_BYTES);
        HDP_FLUSH(top, HOME_DISPLAY_FRAMES_BYTES);
    }
#else
    const bool resume = hdpHold(e, &flags);
#endif

    ctx.toHash = HOME_DISPLAY_HASH_SEED;
    ctx.mismatches = 0;
    ctx.leaving = true;
    /* The hold is counted in FRAMES, from the loop's own per-frame counter.
     * It used to be timed by the shared scanline clock, which ticks once per
     * frame here; samples a whole frame apart lose whole wraps, and a real
     * 2424-frame hold was reported as 301 lines. A count of an event that
     * happens exactly once per frame cannot be wrong that way. */
    (void)hdiagHoldT0;
#ifdef HOME_DIAG_ENTRY_TIMING
    hdiagValue(HDIAG_D_HOLD, e->holdFrames - hdiagHoldStartFrames);   /* THIS hold only; user time, never a cost */
#endif
    const unsigned hdiagLeaveT0 = hdiagNow();
    const bool left = hdpLeaveOwned(owner, &io);
    hdiagDur(HDIAG_D_LEAVE, hdiagLeaveT0);         /* hd_leave alone */
    hdpMark(e, 4);   /* after hd_leave: the game is back */
    if (ctx.blankTimeout) { flags |= HOME_DISPLAY_FLAG_VBLANK_TIMEOUT; ++e->vblankTimeouts; }
    hdiagState(left ? HDIAG_S_LEAVE_OK : HDIAG_S_LEAVE_FAIL);
    if (!left) { ++e->failures; return hdpFinish(e, HOME_DISPLAY_DENY_LEAVE, flags, false); }
    e->restoredHash = ctx.toHash;
    e->restoreMismatches = ctx.mismatches;
    hdpReadRegs(&e->post, owner->plan.mainBank);
    e->registerMismatches = hdpCompareRegs(&e->saved, &e->post);
    /* Evidence v2 hashes the saved visible prefixes and OAM; tail integrity
     * is a separate live-VRAM comparison above, counted in restoreMismatches. */
    ctx.fromHash = HOME_DISPLAY_HASH_SEED;
    for (unsigned bank = 0; bank < 3; ++bank)
        hdpHashSaved(&ctx, scratch + bank * 131072u, bank == 2 ? 1024u : 98304u);
    e->scratchHashAfterLeave = ctx.fromHash;
    HDP_FLUSH(scratch, HOME_DISPLAY_SCRATCH_BYTES);
    if (e->restoreMismatches || e->registerMismatches || e->restoredHash != e->savedHash) ++e->failures;
    return hdpFinish(e, 0, flags, resume);
}
#endif
