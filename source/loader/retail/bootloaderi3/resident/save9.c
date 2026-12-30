/*
 * save9.c - the battery save of a game in an emulator with a disk in memory (common/include/home_brewsave.h). First processor.
 *
 * In the program, around its own functions (brew.s brewAround9): brewBusy, brewIdle, brewStart, brewStarted, brewLoaded. brewSaveKeep: in a visit
 * (k9_main.c, OTHER_SAVE), the program stands and its memory is still where it was.
 */
#include <stdbool.h>
#include <stdint.h>
#include "home_brewsave.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define KEEPER9  ((const volatile KprHeader *)KPR_A9_BASE)

BrewSave brewSave;                                  /* (its address is in BrewHeader) */
extern uint32_t brewQuick(uint32_t at, uint32_t bytes, uint32_t sum);       /* brew.s */
__attribute__((aligned(32))) uint32_t brewPart[128];         /* a sector */
#define part brewPart
extern void brewSelfSeen(uint32_t at, bool visit), brewSelfStop(bool ours); /* self9.c */

/* Where the program has its save memory now, 0: nowhere, or it is not of the file's size */
uint32_t brewPlace(void)
{
    const BrewSave *B = &brewSave;
    uint32_t at = 0, bytes = 0;
    if (B->kind == BSV_SNES) {
        at = REG32(B->base + 12u);
        bytes = REG32(B->base + 20u) + 1u;
    } else if (B->kind == BSV_MD) {
        const uint32_t c = REG32(B->base);
        if (c < 0x02000000u || c >= 0x023FF000u || (c & 3u)) return 0;
        bytes = REG32(c + 0x248u);
        at = REG8(c + 0x264u) ? B->window + REG32(c + 0x24Cu) : B->buffer;
    }
    if (!B->bytes || bytes != B->bytes || (at & 3u) || at < 0x02000000u || at >= 0x02400000u || bytes > 0x02400000u - at) return 0;
    return at;
}

#define place brewPlace
static void copy(uint32_t to, uint32_t from, uint32_t bytes) { for (uint32_t i = 0; i < bytes; i += 4u) REG32(to + i) = REG32(from + i); }

void brewBusy(void) { brewSave.busy = 1; }
void brewIdle(void) { brewSave.busy = 0; }
/* The game starts, the first time or once more. Then the memory still holds what the game last saved, which is newer than the file it loads next. */
void brewStart(void)
{
    BrewSave *B = &brewSave;
    B->busy = 1;
    if (!B->loaded) return;
    const uint32_t at = place();
    if (at) {
        copy(B->keep, at, B->bytes);
        B->kept = 1;
    } else {
        B->loaded = B->bytes = 0;                   /* nothing is written any more */
        B->lost = 1;
    }
}
void brewStarted(void) { if (brewSave.kind == BSV_MD) brewSave.busy = 0; }      /* (the other one loads right behind it) */
void brewLoaded(void)
{
    BrewSave *B = &brewSave;
    B->at = place();
    if (B->at && B->kept) copy(B->at, B->keep, B->bytes);
    else {
        B->loaded = B->at && bsvSum((const uint32_t *)B->at, B->bytes, BSV_SEED, B->kind == BSV_MD) == B->first;
        B->lost = !B->loaded;
        if (B->loaded) {
            B->quick = brewQuick(B->at, B->bytes, 0);
            brewSelfSeen(B->at, false);
        }
    }
    B->busy = 0;
}

/* ---- before a visit, at each picture of the wait for it (other9.c busy). A game writes its save over several pictures, and one half of it is no save:
 * then the visit waits until what is new there has stood still for a while. Nothing new: it does not wait. One that never stands still (a clock in
 * there) costs the longer wait once, then the shorter one, until it does stand still. brewQuick only says how long to wait; whether there is anything
 * to write is never left to a sum (same). */
#define STILL_FRAMES 8u
#define NEVER_FRAMES 120u
bool brewSaveMoves(uint32_t request, uint32_t waited)
{
    static uint32_t asked, at, last, still, looks, most = NEVER_FRAMES;
    static bool moves;
    const BrewSave *B = &brewSave;
    if (asked == request && at == waited) return moves;         /* (asked more than once in a picture) */
    if (asked != request) still = looks = 0;                    /* (the request may have waited for something else before) */
    asked = request;
    at = waited;
    moves = false;
    const uint32_t from = B->loaded ? place() : 0u;
    if (!from) return false;
    const uint32_t now = brewQuick(from, B->bytes, 0);
    if (now == B->quick) return false;
    still = still && now == last ? still + 1u : 1u;
    last = now;
    if (still > STILL_FRAMES) { most = NEVER_FRAMES; return false; }
    if (++looks > most) { most = STILL_FRAMES; return false; }
    return moves = true;
}

/* ---- in a visit */
static uint32_t card(uint32_t f, uint32_t op, uint32_t at, uint32_t count, const void *from)        /* 0: done (k9_main.c kprFile) */
{
    return count ? ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))KEEPER9->card)(f, op, at, count, (uint32_t)from) : 0u;
}
static uint32_t sum(uint32_t at, uint32_t bytes, uint32_t turned)       /* (something of the picture may want its turn meanwhile) */
{
    uint32_t s = BSV_SEED;
    for (uint32_t n; bytes; at += n, bytes -= n) {
        n = bytes > 4096u ? 4096u : bytes;
        s = bsvSum((const uint32_t *)at, n, s, turned);
        ((void (*)(void))KEEPER9->poll)();
    }
    return s;
}
static uint32_t quick(uint32_t at, uint32_t bytes)
{
    uint32_t s = 0;
    for (uint32_t n; bytes; at += n, bytes -= n) {
        n = bytes > 4096u ? 4096u : bytes;
        s = brewQuick(at, n, s);
        ((void (*)(void))KEEPER9->poll)();
    }
    return s;
}
/* Is this what the card's own file has, byte for byte? The page table's place is free now, before anything of the program's moves (k9_main.c firstOut).
 * A card that does not answer: no. */
static bool same(uint32_t at, uint32_t bytes, uint32_t turned)
{
    const volatile uint32_t *const there = (const volatile uint32_t *)KPR_PAGES;
    for (uint32_t row = 0, n; bytes; row += 8u, at += n, bytes -= n) {
        n = bytes > 4096u ? 4096u : bytes;
        if (card(KPR_F_SAVE, KPR_CARD_READ, row, (n + 511u) / 512u, (const void *)KPR_PAGES)) return false;
        for (uint32_t i = 0; i < n; i += 4u) {
            uint32_t w = REG32(at + i);
            if (turned) w = (w & 0x00FF00FFu) << 8 | (w >> 8 & 0x00FF00FFu);
            if (w != there[i / 4u]) return false;
            if (!(i & 0x3FCu)) ((void (*)(void))KEEPER9->poll)();
        }
    }
    return true;
}
static void turn(uint32_t at, uint32_t bytes)
{
    for (uint32_t i = 0; i < bytes; i += 4u) {
        const uint32_t w = REG32(at + i);
        REG32(at + i) = (w & 0x00FF00FFu) << 8 | (w >> 8 & 0x00FF00FFu);
        if (!(i & 0xFFCu)) ((void (*)(void))KEEPER9->poll)();
    }
}
static uint32_t whole(uint32_t f, uint32_t at, uint32_t from, uint32_t bytes)
{
    const uint32_t rows = bytes / 512u, rest = bytes % 512u;
    uint32_t bad = card(f, KPR_CARD_WRITE, at, rows, (const void *)from);
    if (!rest || bad) return bad;
    for (uint32_t i = 0; i < 128u; ++i) part[i] = i < rest / 4u ? REG32(from + rows * 512u + i * 4u) : 0u;
    return card(f, KPR_CARD_WRITE, at + rows, 1, part);
}
static bool empty(uint32_t at, uint32_t bytes)
{
    for (uint32_t i = 4; i < bytes; i += 4u) if (REG32(at + i) != REG32(at)) return false;
    return true;
}
/* False: there is something to say, the game's progress is not on the card */
bool brewSaveKeep(void)
{
    BrewSave *B = &brewSave;
    brewSelfStop(true);
    if (B->lost) {                                                      /* (once) */
        B->lost = 0;
        return false;
    }
    if (!B->loaded) return true;
    if (B->busy) return false;
    const bool md = B->kind == BSV_MD;
    const uint32_t at = md ? place() : B->at, bytes = B->bytes;         /* (the other one's table lies in fast memory) */
    if (!at) return false;
    if (empty(at, bytes) || (!B->failed && same(at, bytes, md))) {
        brewSelfSeen(at, true);
        return true;
    }
    const uint32_t q = quick(at, bytes), s = sum(at, bytes, md);
    if (md) turn(at, bytes);
    uint32_t bad = 0;
    if (!B->noted) {                                                    /* else the one beside the file stays till the file is whole */
        BsvNote *const note = (BsvNote *)part;
        bad = whole(KPR_F_BESIDE, BSV_DATA, at, bytes) || card(KPR_F_BESIDE, KPR_CARD_READ, BSV_FORM, 1, part);
        if (!bad) {
            bad = note->magic || note->bytes != bytes;                  /* (what the loader has written there) */
            note->magic = BSV_MAGIC;
            note->sum = s;
            note->check = 0;
            note->check = bsvSum(part, 512u, BSV_SEED, 0);
        }
        bad = bad || card(KPR_F_BESIDE, KPR_CARD_WRITE, BSV_NOTE, 1, part);
        B->noted = !bad;
    }
    bad = bad || whole(KPR_F_SAVE, 0, at, bytes);
    if (!bad) {                                                         /* else the note stays: the loader finishes it */
        for (uint32_t i = 0; i < 128u; ++i) part[i] = 0;
        bad = card(KPR_F_BESIDE, KPR_CARD_WRITE, BSV_NOTE, 1, part);
        B->noted = 0;                                                   /* (the file is whole: the next one goes beside it first again) */
        if (bad) {                                                      /* a note that stays must not bring back an older save: what it is about is spoilt */
            for (uint32_t i = 0; i < 128u; ++i) part[i] = ~REG32(at + (i * 4u) % bytes);
            card(KPR_F_BESIDE, KPR_CARD_WRITE, BSV_DATA, 1, part);
        }
    }
    if (md) turn(at, bytes);
    B->failed = bad;
    if (bad) B->errors++;
    else { B->quick = q; B->writes++; brewSelfSeen(at, true); }
    return !bad;
}
