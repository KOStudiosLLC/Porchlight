// homePlacesMake.h, placeRoom, on cards made up in memory: where does FatFs look for free room from now on, and after how many calls? The answer is compared with the plain
// one: every free stretch of the card is known here.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
static std::vector<uint8_t> card; static uint32_t fat, info, clusters, mem[2]; static unsigned reads, dues;
static uint32_t ruleFat[128];
static bool ruleRead(uint32_t sector, void *to, uint32_t bytes) { ++reads; if ((sector + 0ull) * 512 + bytes > card.size()) return false; memcpy(to, &card[sector * 512ull], bytes); return true; }
static void ruleFlush() { }
#include "common/hoprule.h"
static uint32_t *ruleNext(uint32_t next, uint32_t free, uint32_t n) { return next == mem[0] && free == mem[1] && n == clusters ? mem : nullptr; }
static void ruleNextNew(uint32_t *) { ++dues; }
#define HOP_FOLDER "/nowhere/"
#include "common/homePlacesMake.h"
static void put(uint32_t at, uint32_t v, int n) { for (int i = 0; i < n; ++i) card[at + i] = v >> (8 * i); }
static uint32_t *entry(uint32_t c) { return reinterpret_cast<uint32_t *>(&card[(fat + c / 128) * 512 + c % 128 * 4]); }
static void make(uint32_t count, unsigned spc) {
    const uint32_t spf = (count + 2 + 127) / 128; clusters = count + 2; fat = 32; info = 1;
    card.assign((32 + spf + 1) * 512ull, 0);
    put(11, 512, 2); put(13, spc, 1); put(14, 32, 2); put(16, 1, 1); put(32, 32 + spf + count * spc, 4); put(36, spf, 4); put(44, 2, 4); put(48, 1, 2); memcpy(&card[82], "FAT32   ", 8);
    put(512, 0x41615252, 4); put(512 + 484, 0x61417272, 4);
    for (uint32_t c = 0; c < clusters; ++c) *entry(c) = 0x0FFFFFFF;
}
static void open_(uint32_t from, uint32_t n) { while (n--) *entry(from++) = 0; }
static bool ask(const char *what, uint32_t mark, uint32_t need, unsigned most, int64_t wants) {      // wants: the mark after it, -1: as it was, -2: any that begins a long stretch
    uint32_t free = 0; for (uint32_t c = 2; c < clusters; ++c) free += !*entry(c);
    put(512 + 488, free, 4); put(512 + 492, mark, 4); mem[0] = mark; mem[1] = free; dues = reads = 0;
    unsigned calls = 1; uint32_t room = 0; while (!placeRoom(need, &room) && calls < 100000) ++calls;
    const uint32_t bytes = clusterSectors * 512u, leave = (32u << 20) / bytes; uint32_t run = 0; for (uint32_t c = mem[0] + 1; c < clusters && !*entry(c); ++c) ++run;
    const bool longOne = run >= leave + (need + bytes - 1) / bytes;
    const bool ok = calls <= most && (wants == -2 ? longOne : wants == -1 ? mem[0] == mark : mem[0] == uint32_t(wants)) && (mem[0] == mark) == !dues && (wants != -2 || room >= need);
    printf("%s %s: mark %u -> %u, %u free behind it, room %u MB, %u calls\n", ok ? "ok  " : "FAIL", what, mark, mem[0], run, room >> 20, calls);
    return ok;
}
int main() {
    bool ok = true;
    for (unsigned spc : {8u, 64u, 128u}) {
        const uint32_t n = 1000000, leave = (32u << 20) / (spc * 512); printf("%u KB a cluster\n", spc / 2);
        make(n, spc); open_(5000, 40); open_(n - 90000, 90002);
        ok &= ask("the long stretch at the end, FatFs in a small gap", 4999, 0, 3 + leave / 1536 + 1, -2);
        ok &= ask("the same, and room for the seven places", 4999, 93u << 20, 3 + (leave + (93u << 20) / (spc * 512)) / 1536 + 2, -2);
        const uint32_t was = mem[0]; ok &= ask("asked again: it stands there", was, 0, 3 + leave / 1536 + 1, -1);
        make(n, spc); open_(5000, 40); open_(300000, 90000);
        ok &= ask("in the middle", 4999, 0, 800, -2);
        make(n, spc); open_(5000, 40); open_(300000, leave / 2);
        ok &= ask("none so long: the longest there is", 4999, 0, 800, 299999);
        make(n, spc);
        ok &= ask("nothing free", 4999, 0, 800, -1);
        make(n, spc); open_(4000, leave * 2); open_(n - 3 * leave, 3 * leave + 2);
        ok &= ask("FatFs in a long stretch already", 3999, 0, 3 + leave / 1536 + 1, -1);
        make(n, spc); open_(n - 3 * leave, 3 * leave + 2);
        ok &= ask("the card says nothing of a mark", 0xFFFFFFFF, 0, 3 + leave / 1536 + 1, -2);
        make(n, spc); open_(5000, 40); open_(n - 90000, 90002); *entry(n - 700) = 5;
        ok &= ask("one file near the end", 4999, 0, 5 + leave / 1536 + 1, -2);
    }
    puts(ok ? "home_free_room_test: PASS" : "home_free_room_test: FAIL"); return !ok;
}
