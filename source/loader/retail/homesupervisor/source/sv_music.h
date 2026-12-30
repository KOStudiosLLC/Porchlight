/* DSi-only independent playback. No game voice, capture or timer is lent.
 * Enter with IRQs masked. The supervisor keeps the WRAM backup across the
 * call, including a fault exit. Only the bounded audio writer runs in Home. */
#define MUSIC_RESET REG16(0x04004006u)
#define MUSIC_B REG8(0x04004044u)
#define MUSIC_C REG8(0x0400404Cu)
#define MUSIC_PORT(off) REG16(0x04004300u + (off))
#define MUSIC_IRQ (1u << 24)
/* The player takes bank 0 of either kind, WRAM-B for its program and WRAM-C for
 * its data. Where the first processor sees them, and the bank's own word there:
 * in a DS-mode game the loader's map, bank 0 in the last slot. In a game that
 * owns the console (a visit inside the hold) the SDK's: bank 0 in the first, all
 * sixteen the processors' own, and the sound processor out of its reset though
 * no program was ever given to it. One that is in use looks otherwise. */
#ifdef HSV_KEPT
#define MUSIC_THEIRS 0x80u
#define MUSIC_CODE_AT 0x03740000u
#define MUSIC_DATA_AT 0x03700000u
#else
#define MUSIC_THEIRS 0x9cu
#define MUSIC_CODE_AT 0x03778000u
#define MUSIC_DATA_AT 0x03738000u
#endif
static struct {
    uint32_t ext, pending, reset, saved[4096];
    uint16_t code[156];
} musicBackup;

#include "sv_music_program.h"
_Static_assert(sizeof(musicProgram) <= sizeof(musicBackup.code), "music code backup");
#ifndef HOME_SOUND_TEST
#define HOME_SOUND_TEST 0
#endif
/* HOME_SOUND_TEST=1 (the sound route's test kit): a check word over each whole
 * 32 KB bank as found and as given back, the player's own answer after its
 * start, and how long the second processor took over the DSi sound word. */
enum { MT_CODE_FOUND, MT_CODE_BACK, MT_DATA_FOUND, MT_DATA_BACK, MT_STARTED, MT_ROUTE_LINES, MT_COUNT };
static uint32_t musicTest[MT_COUNT];
#if HOME_SOUND_TEST
static uint32_t musicBankWord(uint32_t base)
{
    const volatile uint32_t *p = (const volatile uint32_t *)base;
    uint32_t sum = 2166136261u;
    for (unsigned i = 0; i < 8192; ++i) sum = (sum ^ p[i]) * 16777619u;
    return sum;
}
#endif

static uint32_t musicWrite(uint32_t pos, const int16_t *samples, uint32_t count)
{
    if (!count) return MUSIC_PORT(0x24) & 8191u;
    if (!samples || count > 2048 || pos >= 8192) return UINT32_MAX;
    unsigned budget = 4096;
    while (count) {
        unsigned n = 8192 - pos;
        if (n > count) n = count;
        MUSIC_PORT(4) = pos;
        for (unsigned i = 0; i < n; ++i) {
            while (MUSIC_PORT(12) & 128u) if (!--budget) return UINT32_MAX;
            MUSIC_PORT(0) = (uint16_t)*samples++;
        }
        count -= n;
        pos = 0;
    }
    return 0;
}

/* save: false when the player did not read back as written. */
HW_ONCE static bool musicMemory(bool save)
{
    bool same = true;
    /* Only the supervisor maps uncached WRAM, and only during this copy. */
    svMpu[6] = RGN(0x03700000u, 19);
    svMpu[11] |= 1u << 24;
    hsvMpuLoadTable(svMpu);
    volatile uint16_t *code = (volatile uint16_t *)MUSIC_CODE_AT;
    volatile uint32_t *data = (volatile uint32_t *)MUSIC_DATA_AT;
#if HOME_SOUND_TEST
    if (save) {
        musicTest[MT_CODE_FOUND] = musicBankWord(MUSIC_CODE_AT);
        musicTest[MT_DATA_FOUND] = musicBankWord(MUSIC_DATA_AT);
    }
#endif
    for (unsigned i = 0; i < sizeof(musicProgram)/2; ++i) {
        if (save) { musicBackup.code[i] = code[i]; code[i] = musicProgram[i]; }
        else code[i] = musicBackup.code[i];
    }
    for (unsigned i = 0; i < 4096; ++i) {
        if (save) { musicBackup.saved[i] = data[i]; data[i] = 0; }
        else data[i] = musicBackup.saved[i];
    }
    if (save)
        for (unsigned i = 0; i < sizeof(musicProgram)/2; ++i)
            if (code[i] != musicProgram[i]) same = false;
#if HOME_SOUND_TEST
    if (!save) {
        musicTest[MT_CODE_BACK] = musicBankWord(MUSIC_CODE_AT);
        musicTest[MT_DATA_BACK] = musicBankWord(MUSIC_DATA_AT);
    }
#endif
    svMpu[6] = 0;
    svMpu[11] &= ~(1u << 24);
    hsvMpuLoadTable(svMpu);
    return same;
}

// Observation is unconditional, even if another gate would refuse first.
// 86..104 in HVT1. The original clock here is the supervisor's clock
// after clockUp(). clockDown() separately restores the game's CPU bit.
#ifndef HOME_DSP_CLOCK
#define HOME_DSP_CLOCK 0
#endif
enum {
    MC_GAME, MC_HOME, MC_DURING, MC_AFTER, MC_EXT, MC_RESET, MC_LOCK,
    MC_B0, MC_B1, MC_C0, MC_C1, MC_MAP_B, MC_MAP_C, MC_DTCM,
    MC_GATES, MC_TRIES, MC_CURSOR0, MC_CURSOR1, MC_EXT_AFTER, MC_COUNT
};
static uint32_t musicLog[MC_COUNT];
static uint32_t musicStatus, musicFinalCursor;
// The core reset as the chip saw it: low 16 bits the lines waited for its
// still-in-reset flag, high 16 bits the status word read before release.
// MUSIC_RESET_NO_HOLD: the hold's own line count never completed.
// MUSIC_RESET_STILL_SET: the flag had not cleared when the wait ran out.
#define MUSIC_RESET_NO_HOLD   (1u << 12)
#define MUSIC_RESET_STILL_SET (1u << 13)
static uint32_t musicResetLog;
// One line is about 63.5 us. Allow for the partial first line. The
// independent ceiling only protects against a stopped scan counter.
static bool musicSettle(void) {
    const uint32_t start=REG16(R_VCOUNT);
    for (unsigned left=262144; left; --left)
        if (linesSince(start)>=18) return true;
    return false;
}
HOP_SMALL static void musicMeasure(const HsvState *state) {
    uint32_t *m=musicLog;
    m[MC_GAME]=state->scfgClk;
    m[MC_HOME]=m[MC_DURING]=m[MC_AFTER]=REG16(R_SCFG_CLK);
    m[MC_EXT]=m[MC_EXT_AFTER]=REG32(R_SCFG_EXT);
    m[MC_RESET]=MUSIC_RESET;
    m[MC_LOCK]=REG32(0x04004060u);
    m[MC_DTCM]=state->cp15Game[14];
    m[MC_TRIES]=m[MC_CURSOR0]=m[MC_CURSOR1]=0;
    uint32_t mask=0;
#ifdef HSV_KEPT
    if ((m[MC_EXT]&0x82000000u)!=0x82000000u) mask|=1;
    if (m[MC_RESET]) {                   /* its words are read only while its clock runs */
        if (m[MC_RESET]!=1 || !(m[MC_HOME]&2)) mask|=2;
        else if ((m[MC_TRIES]=MUSIC_PORT(8) | (uint32_t)MUSIC_PORT(12)<<16)&0xffffu) mask|=2;
    }
#else
    static const uint32_t expected[]={
        0x9094989cu,0x8084888cu,0x9094989cu,0x8084888cu,0x07c03740u,0x07403700u
    };
    if ((m[MC_EXT]&0x82040000u)!=0x82000000u) mask|=1;
    if (m[MC_RESET]) mask|=2;
#endif
    if (!(m[MC_HOME]&2)) mask|=4;
    if (m[MC_LOCK]&0x10100u) mask|=8;
    if ((m[MC_DTCM]&0xfff00000u)==0x03700000u) mask|=16;
    for (unsigned i=0;i<6;i++) {
        m[MC_B0+i]=REG32(0x04004044u+i*4u+(i>=4 ? 4u : 0u));
#ifdef HSV_KEPT
        if (i>=4) { if (m[MC_B0+i]!=(i==4 ? 0x07c03740u : 0x07403700u)) mask|=32u<<i; continue; }
        /* no bank is the sound processor's, and none but bank 0 lies in the slot it is written in */
        for (unsigned k=0;k<4;k++) {
            const uint32_t b=m[MC_B0+i]>>(8u*k)&0xffu;
            if ((b&2u) || (!(i&1u) && !k ? b!=MUSIC_THEIRS : (b&0x9du)==0x80u)) mask|=32u<<i;
        }
#else
        if (m[MC_B0+i]!=expected[i]) mask|=32u<<i;
#endif
    }
    m[MC_GATES]=mask;
    musicStatus=musicFinalCursor=musicResetLog=0;
    for (unsigned i=0;i<MT_COUNT;i++) musicTest[i]=0;
}

// Hold the core in reset for one settle period, then give its still-in-reset
// flag (status bit 2) a bounded time to clear. Observation only: whatever is
// seen is recorded and the release follows exactly as before, so this can
// never refuse a visit that the two plain writes would have admitted.
static void musicCoreReset(void) {
    MUSIC_PORT(8) = 1;
    uint32_t log = musicSettle() ? 0u : MUSIC_RESET_NO_HOLD;
    const uint32_t start=REG16(R_VCOUNT);
    uint32_t lines=0, status=MUSIC_PORT(12);
    for (unsigned left=262144; (status&4u) && left; --left) {
        lines=linesSince(start);
        if (lines>=50) break;
        status=MUSIC_PORT(12);
    }
    if (status&4u) log |= MUSIC_RESET_STILL_SET;
    musicResetLog = log | (lines&0xfffu) | ((status&0xffffu)<<16);
    MUSIC_PORT(8) = 2; /* data RAM, auto increment */
}

#if HOME_DSP_CLOCK
static bool musicClockBorrowed;
static void musicClockRestore(void) {
    if (!musicClockBorrowed) return;
    for (unsigned i=0;i<2;i++) {
        clockSet((uint16_t)musicLog[MC_HOME]);
        musicLog[MC_TRIES]++;
        musicLog[MC_AFTER]=REG16(R_SCFG_CLK);
        if (musicLog[MC_AFTER]==musicLog[MC_HOME]) break;
    }
    musicClockBorrowed=false;
}
#endif

HOP_SMALL static void musicClose(void)
{
    HsvLink *l = hsvLink();
    l->a9.pad[0] = 0;
    hsvDcCleanLine(&l->a9);
    if (musicStatus==7) musicFinalCursor=musicWrite(0,NULL,0);
    MUSIC_PORT(8) = 1;
    MUSIC_RESET = 0;
    MUSIC_B = MUSIC_THEIRS;
    MUSIC_C = MUSIC_THEIRS;
    musicMemory(false);
#ifdef HSV_KEPT
    if (musicBackup.reset) { musicSettle(); MUSIC_RESET = 1; }   /* out of its reset and without a program, as it was */
#endif
    REG32(R_SCFG_EXT) = musicBackup.ext;
    if (!musicBackup.pending) REG32(R_IF) = MUSIC_IRQ;
#if HOME_DSP_CLOCK
    musicClockRestore();
#endif
    musicLog[MC_AFTER]=REG16(R_SCFG_CLK);
    musicLog[MC_EXT_AFTER]=REG32(R_SCFG_EXT);
}

HW_ONCE static bool musicOpen(HsvState *state, HomeGuestBoot *boot)
{
    /* Only the exact map (above; the DS-mode loader's inverts them: physical
     * bank zero is virtual slot seven), writable by ARM9. Never take an active DSP. */
    const volatile HsvLink *link = (const volatile HsvLink *)UNCACHED(HSV_LINK_BASE);
    musicStatus=1;
    if (!state->lastSeq || link->romAns.pad[0] != state->lastSeq) return false;
    musicStatus=2;
    const uint32_t ext=musicLog[MC_EXT];
    if (musicLog[MC_GATES] & ~4u) return false;
    if (musicLog[MC_GATES] & 4u) {
        musicStatus=8;
#if HOME_DSP_CLOCK
        // ARM7 advertised this exact session only after the game mixer
        // was frozen and its route admitted. Never attempt a locked write.
        if (!(state->clockFlags&HGA_BOOT_CLOCK_133) || !(state->cp15Game[0]&(1u<<18)) ||
            REG32(R_SCFG_EXT)!=ext || REG16(R_SCFG_CLK)!=musicLog[MC_HOME] ||
            link->a7.phase!=HSV_A7_SERVING || link->a7.seq!=state->lastSeq) return false;
        const uint16_t requested=(uint16_t)(musicLog[MC_HOME]|2u);
        musicClockBorrowed=true;
        clockSet(requested);
        musicLog[MC_DURING]=REG16(R_SCFG_CLK);
        if (musicLog[MC_DURING]!=requested || !musicSettle()) {
            musicStatus=9;
            musicClockRestore();
            return false;
        }
#else
        return false;
#endif
    }
    musicStatus=3;
    musicBackup.ext = ext;
    musicBackup.pending = REG32(R_IF) & MUSIC_IRQ;
    musicBackup.reset = musicLog[MC_RESET];
#ifdef HSV_KEPT
    if (musicBackup.reset) { MUSIC_RESET = 0; if (!musicSettle()) { MUSIC_RESET = 1; return false; } }   /* from its reset, as below */
#endif
    if (!musicMemory(true)) {   /* the player did not read back as written: give the memory back, stop here */
        musicStatus=10;
        musicMemory(false);
#if HOME_DSP_CLOCK
        musicClockRestore();
#endif
        return false;
    }
    MUSIC_B = 0x82;
    MUSIC_C = 0x82;
    REG32(R_SCFG_EXT) = ext | (1u << 18);
    if (MUSIC_B != 0x82 || MUSIC_C != 0x82 || !(REG32(R_SCFG_EXT) & (1u << 18))) {
        musicClose();
        return false;
    }
    MUSIC_RESET = 1;
    musicStatus=4;
    if (!musicSettle()) { musicClose(); return false; }
    musicCoreReset();
    const uint32_t start=REG16(R_VCOUNT);
    unsigned wait=262144;
    musicLog[MC_CURSOR0]=musicWrite(0,NULL,0);
    do {
        if (linesSince(start)>=50 || !--wait) { musicClose(); return false; }
        musicLog[MC_CURSOR1]=musicWrite(0,NULL,0);
    } while (musicLog[MC_CURSOR1]==musicLog[MC_CURSOR0]);
    HsvLink *l = hsvLink();
    l->a9.pad[0] = state->lastSeq;
    hsvDcCleanLine(&l->a9);
    // Wait only for this visit. A refusal or a missing answer never
    // publishes a writer to the guest. The DSP has only silence so far.
    // The second processor may take about 20 ms over the DSi sound word
    // (a stepped change is 312 lines); allow 800 lines, counted line by
    // line, with a separate ceiling against a stopped scan counter.
    musicStatus=5;
    wait=4000000;
    uint32_t routeLines=0, routeLast=REG16(R_VCOUNT);
    while (link->romAns.pad[2]!=state->lastSeq) {
        const uint32_t v=REG16(R_VCOUNT);
        if (v!=routeLast) { routeLast=v; ++routeLines; }
#if HOME_HARDWARE
        hwPoll(PS);                      /* the photo goes on meanwhile */
#endif
        if (routeLines>=800 || !--wait) { musicTest[MT_ROUTE_LINES]=routeLines; musicClose(); return false; }
    }
    musicTest[MT_ROUTE_LINES]=routeLines;
    musicTest[MT_STARTED]=(uint32_t)MUSIC_PORT(0x2C) | ((uint32_t)MUSIC_PORT(0x34)<<16);
    musicStatus=6;
    if (!link->romAns.pad[3]) { musicClose(); return false; }
    musicStatus=7;
    boot->flags |= HGA_BOOT_MUSIC;
    boot->reserved[4] = (uint32_t)musicWrite;
    return true;
}
