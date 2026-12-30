#ifndef HOME_TRACE_H
#define HOME_TRACE_H
#include "home_protection.h"
#define HGT_FILE "sd:/_nds/nds-bootstrap/home/visits.bin"
#define HGT_MAGIC 0x31545648u /* HVT1 */
#define HGT_FLAG (1u << 9)
#define HGT_REPORT (HGA_SV_RESERVE_BASE + 0xa00u)
#define HGT_STORE (HGA_SCRATCH_BASE + 0x24000u)
/* Between the settings' work and the visits, 8 KiB: the last lines of a game that changes its picture line by line
 * (sv_lines.c). Never cleared; an address that can be divided by its size. */
#define HSL_RING (HGT_STORE - 0x2000u)
/* Word 5 of a visit's line while Home gets ready before the game (bootloaderi, homeGuestEarly.c). The visit's own record,
 * written when it ends, takes its place; so a line that still has it is of a start that stopped there. */
#define HGT_EARLY 0x4C524145u /* EARL */
/* And of one after which the ARM9 did not answer: this console cannot do it, whatever the game, so no start does until this
 * number changes (it must whenever that step is mended). */
#define HGT_LOST 0x31534F4Cu /* LOS1 */
typedef struct HgtStore { HsvSettingsMap map; uint32_t next; } HgtStore;
HGA_STATIC_ASSERT(HGS_STORE_SECTORS==512 && HGT_STORE+sizeof(HgtStore)<=HGA_SCRATCH_BASE+HGA_SCRATCH_BYTES,"visit ring fits");
HGA_STATIC_ASSERT(HGT_REPORT + 512 <= HGA_SV_RESERVE_BASE+0x1000u,"visit report below stacks");
HGA_STATIC_ASSERT(HGT_STORE+sizeof(HgtStore)<=0x02AC4840u,"the visit ring ends before the pill (home_hud.h HSV_HUD_BASE)");
#ifdef HSV_SETTINGS_WORK_ADDR
HGA_STATIC_ASSERT(HSV_SETTINGS_WORK_ADDR+sizeof(HgsRecordWork)<=HSL_RING,"separate settings, lines and visits");
#endif
static inline uint32_t hgtCheck(const uint32_t *p) {
    uint32_t sum=2166136261u;
    for (unsigned i=0;i<127;i++) sum=(sum^p[i])*16777619u;
    return sum;
}
static inline int hgtValid(const uint32_t *p, unsigned slot) {
    return p[0]==HGT_MAGIC && p[1]==slot &&
        (!p[2] || ((p[2]-1)&511)==slot) && p[127]==hgtCheck(p);
}
static inline int hgtSeparate(const HsvSettingsMap *a, const HsvSettingsMap *b, uint32_t step) {
    if (!step || step>HGS_STORE_SECTORS) return 0;
    for (unsigned i=0;i<HGS_STORE_SECTORS;i+=step)
        for (unsigned j=0;j<HGS_STORE_SECTORS;j+=step)
            if (a->sectors[i]==b->sectors[j]) return 0;
    return 1;
}
#endif
