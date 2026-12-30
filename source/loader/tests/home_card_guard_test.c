/* The guard over the card while a game waits (home_card_guard.h), against a plain reading of the same list. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "home_card_guard.h"
static int bad; static unsigned asked, refused;
#define IS(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); if (++bad > 5) exit(1); } } while (0)
static HsvProtect *p; static uint32_t table[8192];
static uint32_t r32(void) { static uint32_t s = 1; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
static int ours(uint32_t c) { for (uint32_t i = 0; i < p->runCount; ++i) if (c >= p->runs[i].first && c < p->runs[i].first + p->runs[i].count) return 1; return 0; }
static void sectorOf(uint32_t at, uint8_t *d) {
    const uint32_t per = 512 / p->entryBytes;
    for (uint32_t i = 0; i < per; ++i) { const uint32_t v = table[at * per + i]; memcpy(d + i * p->entryBytes, &v, p->entryBytes); }
}
static int ask(uint32_t s, const uint8_t *d) { const int r = hcgMayWrite(p, s, d); ++asked; refused += !r; return r; }
static void round_(uint32_t wide, uint32_t spc) {
    const uint32_t clusters = 4000, per = wide ? 128 : 256, end = wide ? 0x0FFFFFFFu : 0xFFFFu;
    memset(p, 0, sizeof(*p)); p->magic = HSV_PROTECT_MAGIC; p->entryBytes = wide ? 4 : 2; p->partStart = 63; p->fatStart = 63 + 32; p->fatSectors = (clusters + 2 + per - 1) / per;
    p->numFats = 2; p->rootSectors = wide ? 0 : 32; p->dataStart = p->fatStart + 2 * p->fatSectors + p->rootSectors; p->rootStart = wide ? 0 : p->dataStart - 32;
    p->secPerClus = spc; p->clusters = clusters; p->partSectors = p->dataStart - 63 + clusters * spc; p->fsInfo = wide ? 64 : 0;
    for (uint32_t i = 0; i < clusters + 2; ++i) table[i] = r32() % 3 ? 0 : (r32() % clusters) + 2;
    for (uint32_t c = 2 + r32() % 9; c < clusters - 300 && p->runCount < 60;) {
        const uint32_t n = 1 + r32() % 280; HsvRun run = {c, n, 0}; p->runs[p->runCount++] = run; c += n + (r32() % 3 ? r32() % 90 : 0);
    }
    for (uint32_t i = 0; i < p->runCount; ++i) {
        HsvRun *r = &p->runs[i]; r->next = i + 1 == p->runCount || !(r32() % 4) ? HSV_PROTECT_END : p->runs[(i * 7 + 3) % p->runCount].first;
        for (uint32_t c = r->first; c < r->first + r->count; ++c) table[c] = c + 1 < r->first + r->count ? c + 1 : r->next == HSV_PROTECT_END ? end : r->next;
    }
    uint8_t d[512]; memset(d, 0, sizeof(d));
    for (uint32_t s = 0; s < p->dataStart; ++s) {
        if (s >= p->fatStart && s < p->fatStart + 2 * p->fatSectors) continue;
        IS(ask(s, d) == ((wide && s == 64) || (!wide && s >= p->rootStart)));
    }
    for (uint32_t c = 2; c < clusters + 2; ++c) for (uint32_t k = 0; k < spc; ++k) IS(ask(p->dataStart + (c - 2) * spc + k, d) == !ours(c));
    IS(!ask(p->dataStart + clusters * spc, d)); IS(!ask(0xFFFFFFFFu, d));
    for (uint32_t copy = 0; copy < 2; ++copy) for (uint32_t at = 0; at < p->fatSectors; ++at) {
        const uint32_t s = p->fatStart + copy * p->fatSectors + at;
        sectorOf(at, d); IS(ask(s, d));                                      /* as it is */
        for (int n = 0; n < 40; ++n) {                                       /* one link another: refused where it is one of ours, and only there */
            const uint32_t i = r32() % per, c = at * per + i; uint8_t *e = d + i * p->entryBytes, keep[4]; memcpy(keep, e, 4 < p->entryBytes ? 4 : p->entryBytes);
            uint32_t v = r32() % 5 ? r32() % (clusters + 2) : 0; if (v == table[c]) v ^= 1; memcpy(e, &v, p->entryBytes);
            IS(ask(s, d) == !(c < clusters + 2 && ours(c))); memcpy(e, keep, p->entryBytes);
        }
        if (wide) { for (uint32_t i = 0; i < per; ++i) d[i * 4 + 3] ^= 0xA0; IS(ask(s, d)); }   /* the four bits that are no link */
    }
    for (uint32_t i = 0; i < p->runCount; ++i) if (p->runs[i].next == HSV_PROTECT_END) {      /* the last piece: any of the eight marks of an end, no other */
        const uint32_t c = p->runs[i].first + p->runs[i].count - 1, at = c / per; uint8_t *e = d + (c % per) * p->entryBytes; sectorOf(at, d);
        for (uint32_t n = 0; n < 16; ++n) { const uint32_t v = (end & ~15u) | n; memcpy(e, &v, p->entryBytes); IS(ask(p->fatStart + at, d) == (n >= 8)); }
    }
    p->magic ^= 1; IS(!ask(p->dataStart + 5, d) && !ask(p->fatStart, d)); p->magic ^= 1; p->runCount = 0; IS(!ask(p->dataStart + 5, d));
}
int main(void) {
    p = malloc(HSV_PROTECT_BYTES);
    for (int i = 0; i < 12; ++i) for (uint32_t spc = 1; spc <= 128; spc *= 8) round_(i & 1, spc);
    printf(bad ? "" : "ok: %u questions, %u refused\n", asked, refused); return bad != 0;
}
