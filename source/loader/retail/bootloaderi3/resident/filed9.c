/* The pages of a program that are on the card already, in a file of its own (home_keeper.h KprFiled; noted by ../dldi/noted.c). First processor, in a visit, on the
 * resident part's stack with interrupts off. The sum decides, before a page is left unwritten and again behind Home; one that does not fit goes the usual way. */
#include <stdint.h>
#include "home_brew.h"

#define KEEPER9 ((const volatile KprHeader *)KPR_A9_BASE)
#define PAGES   ((uint16_t *)KPR_PAGES)
#define PART    1024u                           /* bytes, a screen line's time (KprHeader.poll) */
uint32_t brewFiledPage(uint32_t page);
BrewFiled brewFiled = { (uint32_t)brewFiledPage, 0, 0, 0, 0 };

static uint32_t number(uint32_t page)
{
    return (page < KPR_LO_END ? page - KPR_LO_START : page - KPR_HI_START + (KPR_LO_END - KPR_LO_START)) / KPR_PAGE;
}
__attribute__((target("arm"), noinline)) static uint32_t still(uint32_t page)      /* its first sector, if it holds what came from there; or 0 */
{
    const volatile KprFiled *f = KPR_FILED + number(page);
    __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" : : "r"((uint32_t)f & ~31u) : "memory");      /* (the second processor writes it) */
    const uint32_t sector = f->sector, want = f->sum;
    if (!sector || sector & KPR_FILED_COMES) return 0;
    uint64_t sum = 0;
    for (uint32_t at = page; at < page + KPR_PAGE; at += PART) {
        sum = brewSum(at, at + PART, sum);
        ((void (*)(void))KEEPER9->poll)();
    }
    return brewSumEnd(sum) == want ? sector : 0u;
}
uint32_t brewFiledPage(uint32_t page)
{
    const uint32_t sector = still(page);
    if (sector) ++brewFiled.stayed;
    return sector;
}

/* The pages that Home has used, from the file they came from; those in a row there and here together. Whatever is as it was, untouched or read again, has
 * no entry any more (E_STAY). 0: that is all of them; else another round is to come, and it goes only for what is not right yet. */
static uint32_t back(uint32_t sector, uint32_t pages, uint32_t to)
{
    return pages ? ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))KEEPER9->card)(KPR_F_CARD, KPR_CARD_READ, sector, pages * 8u, to) : 0u;
}
uint32_t brewFiledBack(void);
uint32_t brewFiledBack(void)
{
    if (!KEEPER9->filed) return 0;
    uint32_t left = 0;
    for (uint32_t look = 0; look < 2u; ++look) {
        uint32_t first = 0, sector = 0, run = 0;
        left = 0;
        for (uint32_t i = 0, p = KPR_LO_START; p < KPR_HI_END; ++i, p = p + KPR_PAGE == KPR_LO_END ? KPR_HI_START : p + KPR_PAGE) {
            if (PAGES[i] != E_FILE) continue;
            if (still(p)) { PAGES[i] = E_STAY; continue; }
            left = 1;
            if (look) continue;
            const uint32_t s = KPR_FILED[i].sector;
            ++brewFiled.again;
            if (run && (first + run * KPR_PAGE != p || sector + run * 8u != s || run == KPR_CARD_MAX / 8u)) { back(sector, run, first); run = 0; }
            if (!run) { first = p; sector = s; }
            ++run;
        }
        back(sector, run, first);
        if (!left) break;
    }
    return left;
}
