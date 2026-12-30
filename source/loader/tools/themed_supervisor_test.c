/* Supervisor oracle for the themed hold path of the actual in-game-menu module.
 *
 * Same bounded model as the display oracle (MMIO, LCDC VRAM, OAM, 3 MiB arena,
 * scripted ARM7 mailbox), extended with the real HPK1 pack in the arena, the
 * pack descriptor, the launch record in the IGM tail, and bank D reachable at
 * its sub-OBJ address while mapped there. The resident payload sources run in
 * process; hdpCallResident dispatches to them instead of switching stacks. */
#include "home_display_probe.h"
#include "home_pack.h"
#include "home_flow.h"
extern const home_flow_t *themedFlowForTest(void);
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define ARENA_BYTES HOME_RESIDENT_SIZE
#define REGS_BYTES 0x2000
#define VRAM_BYTES (4 * 131072)
#define OAM_BYTES 2048
#define IGM_BASE 0x02F88000u

static uint8_t *regs, *vram, *oam;
static _Alignas(4096) uint8_t arena[ARENA_BYTES];
static uint8_t igm[0xA000];
static uint8_t header0[0x200], header1[0x200];
static uint8_t font[256 * 8];
static volatile uint32_t shared[16];
volatile uint32_t *homeDisplayHostShared = shared;
static uint32_t vcountPolls; static bool mprotectedReadOnly;
uint32_t homeDisplayHostMailboxAddress = 0x02FFFA20u; /* stands for &sharedAddr[5] */
/* VBlank timeline: line advances by one per VCOUNT read and by modelChunkLines
 * per 8-row chunk copied into VRAM, wrapping at 263 like VCOUNT; the frame hook
 * resets it to the VBlank edge. A chunk written while line < 192 with the engine
 * unblanked is a write during scanout. */
static unsigned blankChecks;         /* times the blank-is-black rule was applied */
static unsigned line = 192; static bool timelineArmed; static unsigned scanoutWrites, chunkWrites;
static unsigned modelChunkLines = 3; /* scanlines one 8-row (4 KiB) chunk costs in this model (hardware inference: at most about 2.2) */
static unsigned modelPollLines;      /* extra scanlines each payload mailbox poll represents (slow-render model) */
static unsigned driftAtFrame;        /* script frame at which the model's chunk cost changes */
static unsigned driftChunkLines;
static bool scanoutTolerant;         /* count scanout writes instead of aborting (overrun scenario) */
static unsigned blankedFrames;       /* VBlank edges at which an engine was force-blanked by the module */

/* Generation coherence: every payload frame call yields a generation (a snapshot of both arena
 * frames). At each VBlank edge a displayed (unblanked) screen must equal exactly one generation:
 * a screen composed of rows from two generations is a horizontal cut, the artifact under test. */
#define GENERATIONS 16
static uint8_t genTop[GENERATIONS][98304], genBottom[GENERATIONS][98304]; static unsigned generation, genArmed;
static unsigned coherenceChecks, mixWouldBeVisible, mixedScreens; static bool coherenceTolerant;
static unsigned mailboxPolls, pressAtFrame; static uint32_t pressAtPollValue; static unsigned pollPressSeen;
typedef struct { uint8_t regs[REGS_BYTES], vram[VRAM_BYTES], oam[OAM_BYTES]; } Hardware;
static Hardware before;

typedef struct { unsigned frames; uint32_t held; } KeyStep;
static const KeyStep *script; static unsigned scriptSteps, scriptFrame;
static bool redyConsumed, arm7Left;
static unsigned frames, exitPosted, holdChecks, dirtyCopiesSeen;
static uint32_t exitHeld, admittedAtStart;
static unsigned lateSampleFrame; /* key changes the post-copy resample was given */

int homeThemedBegin(HomeThemedContext *ctx);
int homeThemedFrame(HomeThemedContext *ctx);

static void spillOnSecondVcountRead(void);
static uint32_t currentHeld(void) {
    unsigned f = scriptFrame; uint32_t held = 0;
    for (unsigned i = 0; i < scriptSteps; ++i) { held = script[i].held; if (f < script[i].frames) break; f -= script[i].frames; }
    return held;
}

/* Forced blank outputs white on this hardware. Whenever an engine is blanked,
 * its master brightness must be at the black floor, or that engine is scanning
 * out white: the reported entry/return flash. Checked on every VRAM access made
 * while the transaction owns the screens (the enter/leave copy windows) and at
 * every frame boundary (the publication blank), because those are the two
 * places a blank can be displayed. */
static void assertBlankIsDark(const char *where) {
    uint16_t bMain, bSub; memcpy(&bMain, regs + 0x6C, 2); memcpy(&bSub, regs + 0x106C, 2);
    const unsigned mainMode = regs[2] & 3u;   /* DISPCNT bits 16-17 */
    if ((regs[0] & 0x80) && mainMode == 2u) {
        /* In VRAM display mode the LCD reads the bank directly and the 2D
         * engine, with it the forced-blank bit, is bypassed: the screen is live.
         * Blanking the main engine therefore requires leaving mode 2 first. */
        fprintf(stderr, "%s: main engine forced-blank IGNORED in VRAM display mode: screen is live\n", where); abort();
    }
    if ((regs[0] & 0x80) && bMain != HD_BLANK_BLACK) {
        fprintf(stderr, "%s: main engine blanked WHITE (master bright %#x)\n", where, bMain); abort();
    }
    if ((regs[0x1000] & 0x80) && bSub != HD_BLANK_BLACK) {
        fprintf(stderr, "%s: sub engine blanked WHITE (master bright %#x)\n", where, bSub); abort();
    }
    ++blankChecks;
}

/* Reveal scanline: the darkening must be lifted between frames, never partway
 * down one. Sampling on every access catches the transition on the access right
 * after the write, so the recorded line is where the reveal happened. A reveal
 * at a visible scanline shows the frame only from there down, which is the
 * partial-reveal frame seen in the capture. */
static uint16_t lastBMain, lastBSub; static bool brightSeen; static unsigned revealChecks;
/* Bus accesses since a VCOUNT read last observed VBlank. A correctly gated
 * reveal writes both brightness registers immediately after that wait, so the
 * distance is a handful of accesses; an ungated reveal follows hundreds of
 * thousands of copy accesses. Deterministic, unlike the model's scanline
 * position after a bulk copy. */
static unsigned sinceVblankPoll = 1u << 30;
#define HD_REVEAL_SLACK 6u
static void trackReveal(void) {
    if (!timelineArmed) return;
    uint16_t bMain, bSub; memcpy(&bMain, regs + 0x6C, 2); memcpy(&bSub, regs + 0x106C, 2);
    if (brightSeen) {
        if (lastBMain == HD_BLANK_BLACK && bMain != HD_BLANK_BLACK) {
            ++revealChecks;
            if (sinceVblankPoll > HD_REVEAL_SLACK) { fprintf(stderr, "main screen revealed %u accesses after the last VBlank wait: mid-scanout reveal\n", sinceVblankPoll); abort(); }
        }
        if (lastBSub == HD_BLANK_BLACK && bSub != HD_BLANK_BLACK) {
            ++revealChecks;
            if (sinceVblankPoll > HD_REVEAL_SLACK) { fprintf(stderr, "sub screen revealed %u accesses after the last VBlank wait: mid-scanout reveal\n", sinceVblankPoll); abort(); }
        }
    }
    lastBMain = bMain; lastBSub = bSub; brightSeen = true;
}

uintptr_t homeDisplayHostAddress(uintptr_t a) {
    if (sinceVblankPoll < (1u << 30)) ++sinceVblankPoll;
    trackReveal();
    if (a == 0x04000006u) {
        uint16_t v;
        if (timelineArmed) { line = (line + 1) % 263; v = (uint16_t)line; } else v = (uint16_t)(vcountPolls++ % 263u);
        if (v >= 192) sinceVblankPoll = 0;
        if (!mprotectedReadOnly) memcpy(regs + 6, &v, 2);
        spillOnSecondVcountRead();
    }
    if (a == homeDisplayHostMailboxAddress) { /* payload poll while it renders the frame sampled at scriptFrame */
        ++mailboxPolls; if (timelineArmed) line = (line + modelPollLines) % 263;
        if (pressAtFrame && scriptFrame == pressAtFrame && !pollPressSeen) { shared[5] = pressAtPollValue; ++pollPressSeen; }
        else if (pollPressSeen == 1 && shared[5] == pressAtPollValue) { shared[5] = 0; ++pollPressSeen; } /* released before the next VBlank sample */
        return (uintptr_t)&shared[5];
    }
    if (a >= 0x04000000u && a < 0x04000000u + REGS_BYTES) return (uintptr_t)(regs + (a - 0x04000000u));
    if (a >= 0x06800000u && a < 0x06800000u + VRAM_BYTES) {
        unsigned bank = (unsigned)((a - 0x06800000u) / 131072u);
        if (regs[0x240 + bank] != 0x80) { fprintf(stderr, "VRAM %lx touched while bank %u is %02x\n", (unsigned long)a, bank, regs[0x240 + bank]); abort(); }
        assertBlankIsDark("VRAM copy");
        if (timelineArmed && !(regs[0] & 0x80)) { ++chunkWrites; if (line < 192) { ++scanoutWrites; if (!scanoutTolerant) { fprintf(stderr, "VRAM publish during scanout at line %u\n", line); abort(); } } line = (line + modelChunkLines) % 263; }
        return (uintptr_t)(vram + (a - 0x06800000u));
    }
    if (a >= 0x06600000u && a < 0x06620000u) { /* sub OBJ window: only bank D at MST 4 */
        if (regs[0x243] != 0x84) { fprintf(stderr, "sub OBJ %lx touched while D is %02x\n", (unsigned long)a, regs[0x243]); abort(); }
        assertBlankIsDark("sub OBJ copy");
        if (timelineArmed && !(regs[0x1000] & 0x80)) { ++chunkWrites; if (line < 192) { ++scanoutWrites; if (!scanoutTolerant) { fprintf(stderr, "OBJ publish during scanout at line %u\n", line); abort(); } } line = (line + modelChunkLines) % 263; }
        return (uintptr_t)(vram + 3 * 131072 + (a - 0x06600000u));
    }
    if (a >= 0x07000000u && a < 0x07000000u + OAM_BYTES) return (uintptr_t)(oam + (a - 0x07000000u));
    if (a >= HOME_RESIDENT_BASE && a < HOME_RESIDENT_BASE + ARENA_BYTES) return (uintptr_t)(arena + (a - HOME_RESIDENT_BASE));
    if (a >= IGM_BASE && a < IGM_BASE + sizeof igm) return (uintptr_t)(igm + (a - IGM_BASE));
    if (a >= 0x027FFE00u && a < 0x02800000u) return (uintptr_t)(header0 + (a - 0x027FFE00u));
    if (a >= 0x02FFFE00u && a < 0x03000000u) return (uintptr_t)(header1 + (a - 0x02FFFE00u));
    fprintf(stderr, "Unmapped access %lx\n", (unsigned long)a); abort();
}
void *homeThemedHostAddress(uint32_t a) { return (void *)homeDisplayHostAddress(a); }

/* Host stand-in for the resident-stack trampoline. */
int hdpCallResident(uint32_t entry, HomeThemedContext *ctx, uint32_t stackTop) {
    const HomePayloadHeader *h = (const HomePayloadHeader *)(arena + (HOME_PAYLOAD_BASE - HOME_RESIDENT_BASE));
    assert(stackTop == HOME_RESIDENT_STACK_TOP - 512u);
    if (entry == h->begin) { const int rc = homeThemedBegin(ctx); if (genArmed) { generation = 0; memcpy(genTop[0], arena + (HOME_DISPLAY_FRAME_TOP - HOME_RESIDENT_BASE), 98304); memcpy(genBottom[0], arena + (HOME_DISPLAY_FRAME_BOTTOM - HOME_RESIDENT_BASE), 98304); } return rc; }
    if (entry == h->frame) {
        const int rc = homeThemedFrame(ctx);
        if (genArmed) {
            /* Tag every row this generation changed with its number (last pixel of the row), so rows
             * of two generations are visibly different by construction wherever the payload drew. */
            const unsigned g = ++generation % GENERATIONS; const uint16_t tag = (uint16_t)(0x8000u | (generation & 0x7FFFu));
            uint16_t *top = (uint16_t *)(arena + (HOME_DISPLAY_FRAME_TOP - HOME_RESIDENT_BASE)), *bottom = (uint16_t *)(arena + (HOME_DISPLAY_FRAME_BOTTOM - HOME_RESIDENT_BASE));
            for (unsigned y = ctx->dirtyTop0; y < ctx->dirtyTop1 && y < 192; ++y) top[y * 256 + 255] = tag;
            for (unsigned y = ctx->dirtyBottom0; y < ctx->dirtyBottom1 && y < 192; ++y) bottom[y * 256 + 255] = tag;
            memcpy(genTop[g], top, 98304); memcpy(genBottom[g], bottom, 98304);
        }
        return rc;
    }
    abort();
}

static HomeDisplayEvidence *evidence(void) { return (HomeDisplayEvidence *)(arena + (HOME_DISPLAY_EVIDENCE_BASE - HOME_RESIDENT_BASE)); }
static HomeThemedContext *context(void) { return (HomeThemedContext *)(arena + (HOME_THEMED_CTX_BASE - HOME_RESIDENT_BASE)); }
static HomePackDescriptor *descriptor(void) { return (HomePackDescriptor *)(arena + (HOME_PACK_DESCRIPTOR_BASE - HOME_RESIDENT_BASE)); }

static bool screenIsOneGeneration(const uint8_t *screen, const uint8_t (*gens)[98304]) {
    const unsigned count = generation + 1 < GENERATIONS ? generation + 1 : GENERATIONS;
    for (unsigned i = 0; i < count; ++i) if (!memcmp(screen, gens[i], 98304)) return true;
    return false;
}
static void checkCoherence(void) {
    if (!genArmed) return;
    HomeDisplayEvidence *e = evidence(); const unsigned bank = (unsigned)e->owner.plan.mainBank; const HomeThemedContext *c = context();
    ++coherenceChecks;
    /* Would a partial publication be visible? Only when the rows still pending differ between what VRAM shows and the newest generation. */
    const unsigned pt0 = c->pendingTop & 0xFFFF, pt1 = c->pendingTop >> 16, pb0 = c->pendingBottom & 0xFFFF, pb1 = c->pendingBottom >> 16;
    const uint8_t *top = arena + (HOME_DISPLAY_FRAME_TOP - HOME_RESIDENT_BASE), *bottom = arena + (HOME_DISPLAY_FRAME_BOTTOM - HOME_RESIDENT_BASE);
    if (pt0 < pt1 && memcmp(vram + bank * 131072 + pt0 * 512, top + pt0 * 512, (pt1 - pt0) * 512)) ++mixWouldBeVisible;
    if (pb0 < pb1 && memcmp(vram + 3 * 131072 + pb0 * 512, bottom + pb0 * 512, (pb1 - pb0) * 512)) ++mixWouldBeVisible;
    const bool topShown = !(regs[0] & 0x80), bottomShown = !(regs[0x1000] & 0x80);
    const bool topOk = !topShown || screenIsOneGeneration(vram + bank * 131072, genTop);
    const bool bottomOk = !bottomShown || screenIsOneGeneration(vram + 3 * 131072, genBottom);
    if (!topOk || !bottomOk) {
        ++mixedScreens;
        fprintf(stderr, "frame %u: %s screen shows rows of more than one generation (generation %u, pendingTop %#x pendingBottom %#x)\n", frames, !topOk ? "top" : "bottom", generation, c->pendingTop, c->pendingBottom);
        if (!coherenceTolerant) abort();
    }
}
static void checkHold(void) {
    HomeDisplayEvidence *e = evidence(); uint8_t active = 0;
    if (e->magic == HOME_DISPLAY_MAGIC) memcpy(&active, &e->owner.active, 1);
    if (!active || e->admitted == admittedAtStart) return;
    checkCoherence();
    /* During the hold the borrowed banks must equal the arena frames wherever the payload reported dirty rows. */
    const unsigned bank = (unsigned)e->owner.plan.mainBank;
    const uint16_t *top = (const uint16_t *)(arena + (HOME_DISPLAY_FRAME_TOP - HOME_RESIDENT_BASE));
    const uint16_t *bottom = (const uint16_t *)(arena + (HOME_DISPLAY_FRAME_BOTTOM - HOME_RESIDENT_BASE));
    const HomeThemedContext *c = context();
    const unsigned pt0 = c->pendingTop & 0xFFFF, pt1 = c->pendingTop >> 16, pb0 = c->pendingBottom & 0xFFFF, pb1 = c->pendingBottom >> 16;
    for (unsigned y = 0; y < 192; ++y) {
        if (!(pt0 < pt1 && y >= pt0 && y < pt1)) assert(!memcmp(vram + bank * 131072 + y * 512, (const uint8_t *)top + y * 512, 512));
        if (!(pb0 < pb1 && y >= pb0 && y < pb1)) assert(!memcmp(vram + 3 * 131072 + y * 512, (const uint8_t *)bottom + y * 512, 512));
    }
    ++holdChecks;
    if (context()->dirtyBottom1 > context()->dirtyBottom0) ++dirtyCopiesSeen;
}

static void arm7Tick(void) {
    if (shared[5] == 0x59444552u) redyConsumed = true;
    if (redyConsumed) shared[5] = currentHeld();
    if (arm7Left) return;
    if (shared[4] == 0x54495845u) { ++exitPosted; exitHeld = currentHeld(); shared[4] = 0; arm7Left = true; return; }
    if (redyConsumed && shared[4] == 0x554E454Du) shared[4] = 0x554E454Du;
}
static int tailFault;
static bool spillArmed; static unsigned vcountReadsThisFrame;
void homeDisplayHostFrame(void) {
    ++frames; ++scriptFrame; if (frames > 100000) { fprintf(stderr, "module never left its loop\n"); abort(); }
    {   HomeDisplayEvidence *e = evidence(); uint8_t act = 0;
        if (e->magic == HOME_DISPLAY_MAGIC) memcpy(&act, &e->owner.active, 1);
        if (act && tailFault) {
            vram[(unsigned)e->owner.plan.mainBank * 131072u + 98304u] ^= 1;
            vram[3u * 131072u + 98304u] ^= 1;
            tailFault = 0;
        }
        if (act || e->admitted != admittedAtStart) assertBlankIsDark("frame boundary");
    }
    vcountReadsThisFrame = 0; line = 192;
    if (driftAtFrame && scriptFrame == driftAtFrame) modelChunkLines = driftChunkLines;
    if ((regs[0] & 0x80) || (regs[0x1000] & 0x80)) ++blankedFrames;
    checkHold(); arm7Tick();
}
/* Render spill model: the hold loop reads VCOUNT before the payload call and
 * after the copy. On the second read the ARM7 has already published the next
 * frame's keys, which only the post-copy resample can see. */
static void spillOnSecondVcountRead(void) {
    if (!spillArmed || !redyConsumed) return;
    HomeDisplayEvidence *e = evidence(); uint8_t active = 0;
    if (e->magic == HOME_DISPLAY_MAGIC) memcpy(&active, &e->owner.active, 1);
    if (!active || e->admitted == admittedAtStart) return;
    if (++vcountReadsThisFrame == 2) { ++scriptFrame; const uint32_t next = currentHeld(); if (next != shared[5]) { shared[5] = next; ++lateSampleFrame; } }
}
void homeDisplayHostDelay(void) { ++frames; if (frames > 100000) abort(); arm7Tick(); }
void homeDisplayHostFlush(const void *base, uint32_t bytes) { (void)base; (void)bytes; }

static void seedHardware(unsigned seed) {
    for (unsigned n = 0; n < REGS_BYTES; ++n) regs[n] = (uint8_t)(n * 37 + (n >> 9) + seed);
    for (unsigned n = 0; n < VRAM_BYTES; ++n) vram[n] = (uint8_t)(n * 11 + (n >> 7) + seed * 3);
    for (unsigned n = 0; n < OAM_BYTES; ++n) oam[n] = (uint8_t)(n * 5 + seed);
    uint32_t zero = 0; for (unsigned i = 0; i < 4; ++i) memcpy(regs + 0xB8 + 12 * i, &zero, 4);
    memcpy(regs + 0x64, &zero, 4); uint16_t power = 0x820F; memcpy(regs + 0x304, &power, 2);
    regs[0x240] = 0x81; regs[0x241] = 0x82; regs[0x242] = 0x84; regs[0x243] = 0x84; regs[0x249] = 0x82; /* the native layout observed on Super Princess Peach */
    regs[0] &= 0x7F; regs[0x1000] &= 0x7F;
}
static void seedArena(const char *packPath) {
    for (unsigned n = 0; n < ARENA_BYTES; n += 4) { uint32_t c = HOME_RESIDENT_CANARY; memcpy(arena + n, &c, 4); }
    HomeResidentProof d = {0};
    d.magic = HOME_RESIDENT_MAGIC; d.version = 1; d.bytes = sizeof d; d.arenaBytes = HOME_RESIDENT_SIZE; d.entry = HOME_RESIDENT_ENTRY;
    d.payloadBytes = 80; d.stackBottom = HOME_RESIDENT_STACK_BOTTOM; d.stackTop = HOME_RESIDENT_STACK_TOP; d.status = HOME_RESIDENT_READY; d.stackLow = HOME_RESIDENT_STACK_TOP;
    memset(arena + 0x100, 0xE1, 80); d.payloadHash = homeResidentHash(arena + 0x100, 80); memcpy(arena, &d, sizeof d);
    /* pack loaded by the bootloader */
    FILE *f = fopen(packPath, "rb"); assert(f); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    assert(n > 0 && (uint32_t)n <= HOME_PACK_MAX_BYTES);
    assert(fread(arena + (HOME_PACK_BASE - HOME_RESIDENT_BASE), 1, (size_t)n, f) == (size_t)n); fclose(f);
    HomePackDescriptor *pd = descriptor(); memset(pd, 0, sizeof *pd);
    pd->magic = HOME_PACK_DESCRIPTOR_MAGIC; pd->version = 1; pd->status = HOME_PACK_LOADED; pd->bytes = (uint32_t)n; pd->base = HOME_PACK_BASE;
    memset(header0, 0, sizeof header0); memcpy(header0, "PRINCESSPEACHA2PE", 16); header0[16] = 0; header0[0x15C] = 0x56; header0[0x15D] = 0xCF; memcpy(header1, header0, sizeof header1);
    /* launch record in the IGM tail */
    HomeLaunchRecord *l = (HomeLaunchRecord *)(igm + HOME_LAUNCH_OFFSET); memset(l, 0, sizeof *l);
    l->magic = HOME_LAUNCH_MAGIC; l->version = HOME_LAUNCH_VERSION; l->bytes = sizeof *l; l->catalogueIndex = 17; l->flags = HOME_LAUNCH_FLAG_ICON | HOME_LAUNCH_FLAG_PACK;
    strcpy(l->title, "Super Princess Peach"); l->recentCount = 2; l->recent[0] = 17; l->recent[1] = 0;
    for (unsigned i = 0; i < 16; ++i) l->palette[i] = (uint16_t)(0x8000 | i * 0x0421); for (unsigned i = 0; i < 256; ++i) l->icon[i] = 0x2222;
}
static void resetScript(const KeyStep *steps, unsigned count) {
    script = steps; scriptSteps = count; scriptFrame = 0; redyConsumed = false; arm7Left = false; frames = 0; exitPosted = 0; exitHeld = 0xFFFF;
    holdChecks = 0; dirtyCopiesSeen = 0; scanoutWrites = 0; chunkWrites = 0; mailboxPolls = 0; pressAtFrame = 0; pollPressSeen = 0;
    coherenceChecks = 0; mixWouldBeVisible = 0; mixedScreens = 0; generation = 0; blankedFrames = 0; blankChecks = 0;
    brightSeen = false; revealChecks = 0; sinceVblankPoll = 1u << 30; modelPollLines = 0; driftAtFrame = 0; scanoutTolerant = false;
    /* Each scripted scenario is a fresh launch, so its inputs mean the same thing
     * every run; the session-continuity scenario below clears nothing and checks
     * that a second entry reopens where the first one was left. */
    memset(arena + (HOME_SESSION_BASE - HOME_RESIDENT_BASE), 0, HOME_SESSION_BYTES);
    for (unsigned i = 0; i < 16; ++i) shared[i] = 0; shared[4] = 0x554E454Du;
    HomeDisplayEvidence *e = evidence(); admittedAtStart = e->magic == HOME_DISPLAY_MAGIC ? e->admitted : 0;
}
/* resetScript for a second entry in the same suspended session. */
static void resetScriptKeepSession(const KeyStep *steps, unsigned count) {
    uint8_t keep[HOME_SESSION_BYTES];
    memcpy(keep, arena + (HOME_SESSION_BASE - HOME_RESIDENT_BASE), HOME_SESSION_BYTES);
    resetScript(steps, count);
    memcpy(arena + (HOME_SESSION_BASE - HOME_RESIDENT_BASE), keep, HOME_SESSION_BYTES);
}
static void snapshot(Hardware *h) { memcpy(h->regs, regs, REGS_BYTES); memcpy(h->vram, vram, VRAM_BYTES); memcpy(h->oam, oam, OAM_BYTES); }
static bool hardwareEquals(const Hardware *h) {
    return !memcmp(h->regs, regs, 6) && !memcmp(h->regs + 8, regs + 8, REGS_BYTES - 8) && !memcmp(h->vram, vram, VRAM_BYTES) && !memcmp(h->oam, oam, OAM_BYTES);
}
static bool arenaUntouched(const uint8_t *ref, uint32_t lo, uint32_t hi) { return !memcmp(arena + (lo - HOME_RESIDENT_BASE), ref + (lo - HOME_RESIDENT_BASE), hi - lo); }

static const KeyStep resumeScript[] = {{5, 0x2C2}, {3, 0}, {4, 16}, {3, 0}, {4, 16}, {3, 0}, {4, 2}, {2, 0}};   /* hotkey, right, right, B */
static const KeyStep legacyScript[] = {{5, 0x2C2}, {3, 0}, {4, 0x400}, {2, 0}};
/* A SELECT tap that exists only between two VBlank samples (render spill). */
static const KeyStep spillScript[] = {{5, 0x2C2}, {6, 0}, {1, 4}, {6, 0}, {1, 2}, {4, 0}}; /* SELECT at frame 11 (post-copy only), B at 18 */

static uint32_t cycle(const KeyStep *steps, unsigned count, HomeDisplayResult expect, uint32_t expectThemed) {
    static uint8_t ref[ARENA_BYTES];
    seedHardware(3); snapshot(&before); memcpy(ref, arena, ARENA_BYTES); resetScript(steps, count);
    const HomeDisplayResult r = homeDisplayProbe(font);
    HomeDisplayEvidence *e = evidence();
    if (r != expect || e->themedStatus != expectThemed)
        fprintf(stderr, "result %d themed %u (expected %d/%u) deny %#x flags %#x reason '%.31s' status %u\n", (int)r, e->themedStatus, (int)expect, expectThemed, e->lastDenyBits, e->lastFlags, context()->reason, context()->status);
    assert(r == expect && e->themedStatus == expectThemed);
    assert(hardwareEquals(&before));
    assert(e->restoreMismatches == 0 && e->registerMismatches == 0 && e->savedHash == e->restoredHash);
    /* guards outside the owned regions untouched; pack bytes untouched */
    assert(arenaUntouched(ref, HOME_RESIDENT_BASE + 0x1000, HOME_PACK_BASE) && arenaUntouched(ref, HOME_PACK_BASE, HOME_PACK_BASE + descriptor()->bytes));
    assert(arenaUntouched(ref, HOME_DISPLAY_OWNED_END, HOME_RESIDENT_STACK_BOTTOM) && arenaUntouched(ref, HOME_RESIDENT_STACK_TOP, HOME_RESIDENT_BASE + ARENA_BYTES));
    return e->themedStatus;
}

/* Deferred entry checks (trees that defer them). The probe calls this for each
 * queued check just before running them. It asserts WHEN they run: the first
 * Home frame already revealed and not one publication yet in this entry. And it
 * recomputes what the checks must produce from the SOURCES the queue names, not
 * from VRAM, so the deferred read-back is checked against an independent value. */
static unsigned deferredHookCalls, deferredEntries, deferredThemedEntries;
static uint32_t expectSaved, expectWritten, admittedAtLastHook;
void homeDisplayHostDeferredCheck(uint32_t index, uint32_t count, uint32_t kind,
        uintptr_t addr, uintptr_t src, uint32_t bytes, uint32_t fromStart, uint32_t toStart) {
    ++deferredHookCalls;
    if (index == 0) {
        ++deferredEntries;
        expectSaved = fromStart; expectWritten = toStart;
        uint16_t bMain, bSub; memcpy(&bMain, regs + 0x6C, 2); memcpy(&bSub, regs + 0x106C, 2);
        if (bMain || bSub || (regs[0] & 0x80) || (regs[0x1000] & 0x80)) {
            fprintf(stderr, "deferred checks ran before the reveal (bright %#x/%#x dispcnt %#x/%#x)\n",
                    bMain, bSub, regs[0], regs[0x1000]); abort();
        }
        /* The themed context is zeroed only by a successful themed begin, so its
         * publication count speaks for this entry only when the entry is themed. */
        if (evidence()->themedStatus == 1u) {
            ++deferredThemedEntries;
            if (context()->publishCalls != 0) { fprintf(stderr, "deferred checks ran after a publication\n"); abort(); }
        }
        admittedAtLastHook = evidence()->admitted;
    }
    if (count != 6) { fprintf(stderr, "expected hd_enter's six transfers, queue has %u\n", count); abort(); }
    if (kind == 1) expectSaved = homeDisplayHash16(expectSaved, (const uint16_t *)addr, bytes / 2);
    else { const uint16_t *in = (const uint16_t *)src;
           for (uint32_t i = 0; i < bytes / 2; ++i) expectWritten = (expectWritten ^ in[i]) * 16777619u; }
}

int main(int argc, char **argv) {
    assert(argc >= 2);
    const long page = sysconf(_SC_PAGESIZE);
    regs = mmap(NULL, ((REGS_BYTES + page - 1) / page) * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    vram = mmap(NULL, ((VRAM_BYTES + page - 1) / page) * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    oam = mmap(NULL, ((OAM_BYTES + page - 1) / page) * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    for (unsigned c = 0; c < 256; ++c) for (unsigned r = 0; r < 8; ++r) font[c * 8 + r] = (uint8_t)((c * 29 + r * 17) ^ (r << 3));
    seedArena(argv[1]);
    unsigned checks = 0;
    seedHardware(3); snapshot(&before); resetScript(resumeScript, 8); tailFault = 1;
    assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME);
    assert(tailFault == 0 && evidence()->restoreMismatches == 2);
    assert(evidence()->registerMismatches == 0 && evidence()->failures == 1);
    puts("Untouched tail damage detected in both banks; restore still completed");
    seedArena(argv[1]);

    /* 1. Themed cycle: payload draws, dirty rows land in the borrowed banks, B resumes, byte-exact leave. */
    cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 1);
    assert(holdChecks > 10 && dirtyCopiesSeen >= 2 && exitPosted == 1 && exitHeld == 0);
    assert(context()->status == HOME_THEMED_OK && context()->frames > 10 && context()->renders >= 3);
    assert(evidence()->residentStackLow == HOME_RESIDENT_STACK_TOP - 512u); /* host: resident stack untouched */
    ++checks; puts("1. themed hold: frames mirrored into VRAM, resume byte-exact");

    /* 2. X returns to the legacy menu with everything restored. */
    cycle(legacyScript, 4, HOME_DISPLAY_LEGACY, 1);
    assert(exitPosted == 0);
    ++checks; puts("2. themed hold: X to legacy");

    /* 3. Fallbacks: each defect yields the diagnostic surface and a distinct code; the cycle still restores. */
    HomePackDescriptor saved = *descriptor();
    descriptor()->status = HOME_PACK_ABSENT; cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 3); *descriptor() = saved;
    descriptor()->version = 2; cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 2); *descriptor() = saved;
    descriptor()->status = HOME_PACK_BAD_CRC; cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 3); *descriptor() = saved;
    HomePayloadHeader *h = (HomePayloadHeader *)(arena + (HOME_PAYLOAD_BASE - HOME_RESIDENT_BASE)); HomePayloadHeader hs = *h;
    h->abi = 99; cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 5); *h = hs;
    h->bssBytes = HOME_PAYLOAD_BSS_MAX + 4; cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 5); *h = hs;
    arena[(HOME_PAYLOAD_BASE - HOME_RESIDENT_BASE) + 200] ^= 0x40; cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 6); arena[(HOME_PAYLOAD_BASE - HOME_RESIDENT_BASE) + 200] ^= 0x40;
    { /* theme section truncated in the TOC: payload begin refuses (BAD_THEME = 3) */
      uint8_t *pk = arena + (HOME_PACK_BASE - HOME_RESIDENT_BASE); const unsigned count = pk[12] | (pk[13] << 8); uint8_t keep[4];
      for (unsigned i = 0; i < count; ++i) { uint8_t *t = pk + 64 + i * 32; if (!memcmp(t, "THPK", 4)) { memcpy(keep, t + 8, 4); uint32_t n = (t[8] | (t[9] << 8) | (t[10] << 16) | ((uint32_t)t[11] << 24)) - 100; memcpy(t + 8, &n, 4); cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 16 + HOME_THEMED_BAD_THEME); memcpy(t + 8, keep, 4); break; } } }
    ++checks; puts("3. fallbacks: descriptor, CRC, ABI, BSS bound, hash, theme section");

    /* 3b. Render spill: a one-frame SELECT visible only to the post-copy resample must still toggle Recent. */
    spillArmed = true; lateSampleFrame = 0;
    { seedHardware(7); snapshot(&before); resetScript(spillScript, 6);
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      assert(context()->lateSamples >= 1 && lateSampleFrame >= 1);
      assert(hf_view(themedFlowForTest()) == HF_RECENT); /* the SELECT seen only by the resample toggled Recent */ }
    spillArmed = false;
    ++checks; puts("3b. spilled-sample key change reaches the payload");

    /* 3c. Real VBlank timeline: publication never lands in scanout, large updates are deferred
     *     to the next VBlank and completed, rows outside the pending spans always match. */
    timelineArmed = true;
    { static const KeyStep bigScript[] = {{5, 0x2C2}, {3, 0}, {2, 4}, {40, 0}, {2, 4}, {40, 0}, {2, 2}, {4, 0}}; /* SELECT toggles redraw label, row and top */
      seedHardware(9); snapshot(&before); resetScript(bigScript, 8);
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      const HomeThemedContext *c = context();
      assert(scanoutWrites == 0 && chunkWrites > 0);
      assert(c->publishDeferred >= 1 && c->publishCalls > c->publishDeferred);
      assert(c->prepareCalls >= 6 && c->maxPrepareLines > 0 && c->maxPublishLines <= 70);
      assert(c->pendingTop == 0 && c->pendingBottom == 0); /* everything reached VRAM before the last idle frames */
      /* the copy cost was measured, not assumed: at least the model's cost, at most one line of resolution above it */
      assert(c->copyCost16 >= modelChunkLines * 16 && c->copyCost16 <= (modelChunkLines + 1) * 16);
      assert(c->publishOverruns == 0 && c->publishBlanked == 0 && blankedFrames == 0); }
    ++checks; puts("3c. VBlank-bounded publication: no scanout writes, deferral completed, cost measured");

    /* 3d. A press that starts and ends while the payload renders is latched by its mailbox polls. */
    { static const KeyStep pollScript[] = {{5, 0x2C2}, {8, 0}, {1, 32}, {60, 0}, {1, 2}, {4, 0}}; /* Left at frame 13 starts a row render; SELECT appears only to a poll during it */
      seedHardware(11); snapshot(&before); resetScript(pollScript, 6);
      pressAtFrame = 13; pressAtPollValue = 4;
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      assert(pollPressSeen == 2 && context()->latchedPresses >= 1);
      assert(hf_view(themedFlowForTest()) == HF_RECENT); /* the poll-only SELECT toggled Recent */ }
    ++checks; puts("3d. in-render press latched and acted on");

    /* 3e. Forced deferral under a coherent-presentation oracle: chunk cost 3 lines makes the
     *     bottom band (label + row, 18 chunks) fill most of the VBlank so the top band (or a
     *     later bottom band) must wait; motion changes the pending rows every frame, so a
     *     partial publication or a source rewritten under a pending band would show as a
     *     screen mixing two generations. Every displayed screen must equal one generation. */
    { static const KeyStep motionScript[] = {{5, 0x2C2}, {3, 0}, {2, 16}, {3, 0}, {2, 16}, {3, 0}, {2, 16}, {3, 0}, {2, 32}, {3, 0}, {2, 4}, {30, 0}, {2, 2}, {4, 0}};
      genArmed = 1; coherenceTolerant = true;
      seedHardware(13); snapshot(&before); resetScript(motionScript, 14);
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      const HomeThemedContext *c = context();
      fprintf(stderr, "3e: coherenceChecks %u mixWouldBeVisible %u mixedScreens %u publishDeferred %u publishCalls %u\n", coherenceChecks, mixWouldBeVisible, mixedScreens, c->publishDeferred, c->publishCalls);
      assert(scanoutWrites == 0 && c->publishDeferred >= 1);
      assert(mixWouldBeVisible >= 1);   /* the oracle had something to catch: pending rows differed between generations */
      assert(mixedScreens == 0);        /* and no displayed screen ever mixed generations */
      assert(c->pendingTop == 0 && c->pendingBottom == 0);
      assert(c->publishOverruns == 0 && c->publishBlanked == 0 && blankedFrames == 0);
      genArmed = 0; coherenceTolerant = false; }
    ++checks; puts("3e. forced deferral: every displayed screen is one generation");

    /* 3f. A band that cannot fit any VBlank (chunk cost 6 lines: the row band alone needs
     *     more than the window) is published behind one forced-blank frame of its engine,
     *     never as a cut; the engine is shown again with a complete generation. */
    { static const KeyStep bigScript[] = {{5, 0x2C2}, {3, 0}, {2, 16}, {3, 0}, {2, 4}, {40, 0}, {2, 2}, {4, 0}};
      modelChunkLines = 6; genArmed = 1;
      seedHardware(15); snapshot(&before); resetScript(bigScript, 8);
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      const HomeThemedContext *c = context();
      fprintf(stderr, "3f: publishBlanked %u blankedFrames %u overruns %u mixedScreens %u\n", c->publishBlanked, blankedFrames, c->publishOverruns, mixedScreens);
      assert(scanoutWrites == 0 && c->publishBlanked >= 1 && blankedFrames >= 1 && blankedFrames <= c->publishBlanked);
      assert(mixedScreens == 0 && c->publishOverruns == 0 && c->pendingTop == 0 && c->pendingBottom == 0);
      assert(!(regs[0] & 0x80) && !(regs[0x1000] & 0x80));
      modelChunkLines = 3; genArmed = 0; }
    ++checks; puts("3f. oversize band: one blank frame, never a cut");

    /* 3g. The copy gets slower after calibration (2 -> 8 lines per chunk at frame 12): the first
     *     admitted band overruns its window (counted, and a tear risk on that frame), the
     *     measured cost rises, and every later band is deferred or blanked instead. Screens
     *     stay coherent throughout. */
    { static const KeyStep driftScript[] = {{5, 0x2C2}, {3, 0}, {2, 16}, {3, 0}, {2, 16}, {3, 0}, {2, 16}, {3, 0}, {2, 4}, {30, 0}, {2, 2}, {4, 0}};
      modelChunkLines = 2; genArmed = 1;
      seedHardware(17); snapshot(&before); resetScript(driftScript, 12);
      driftAtFrame = 12; driftChunkLines = 8; scanoutTolerant = true; /* after the reset that clears them */
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      const HomeThemedContext *c = context();
      fprintf(stderr, "3g: overruns %u scanoutWrites %u cost16 %u blanked %u deferred %u mixedScreens %u\n", c->publishOverruns, scanoutWrites, c->copyCost16, c->publishBlanked, c->publishDeferred, mixedScreens);
      assert(c->publishOverruns >= 1 && c->publishOverruns <= 2 && c->copyCost16 >= 8 * 16);
      assert(scanoutWrites >= 1 && c->publishBlanked >= 1); /* the overrun band crossed the wrap once; later bands were blanked, not cut */
      assert(mixedScreens == 0 && c->pendingTop == 0 && c->pendingBottom == 0);
      modelChunkLines = 3; genArmed = 0; scanoutTolerant = false; }
    ++checks; puts("3g. slower copies after calibration: overrun counted once, cost adapted");

    /* 3h. Scanline clock across the frame wrap: each payload poll represents 40 lines, so one
     *     row render spans more than a frame; the measured prepare time must exceed 263. */
    { static const KeyStep slowScript[] = {{5, 0x2C2}, {3, 0}, {2, 16}, {40, 0}, {2, 2}, {4, 0}};
      seedHardware(19); snapshot(&before); resetScript(slowScript, 6); modelPollLines = 40;
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      const HomeThemedContext *c = context();
      fprintf(stderr, "3h: maxPrepareLines %u maxRenderLines %u clockLines %u frames %u\n", c->maxPrepareLines, c->maxRenderLines, c->clockLines, c->frames);
      assert(c->maxPrepareLines > 263 && c->maxRenderLines >= c->maxPrepareLines);
      modelPollLines = 0; }
    timelineArmed = false;
    ++checks; puts("3h. scanline clock counts across the 263-line wrap");

    /* 4. Missing launch record: themed still shown (Browse from page 0), status recorded in the context. */
    HomeLaunchRecord *l = (HomeLaunchRecord *)(igm + HOME_LAUNCH_OFFSET); const uint32_t magic = l->magic; l->magic = 0;
    cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 1); assert(context()->status == HOME_THEMED_BAD_LAUNCH); l->magic = magic;
    ++checks; puts("4. no launch record: themed with Browse page 0");

    /* Phase attribution accounts for every payload call: one entry plus one
     *  bucket per frame call, and the per-bucket totals cannot exceed the whole. */
    { cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 1);
      const HomeThemedContext *c = context();
      uint32_t calls = 0, lines = 0;
      for (unsigned i = 0; i < HOME_THEMED_PHASES; ++i) {
          calls += c->phaseCount[i]; lines += c->phaseLines[i];
          assert(c->phaseMax[i] <= c->phaseLines[i]);
          assert(!c->phaseCount[i] || c->phaseMax[i] || !c->phaseLines[i]);
      }
      assert(c->phaseCount[5] == 1);                       /* exactly one entry paint */
      assert(calls == c->prepareCalls + 1);                /* every frame call landed in a bucket */
      /* renders counts the entry paint plus every frame that drew something */
      assert(c->phaseCount[1] + c->phaseCount[2] + c->phaseCount[3] + c->phaseCount[4] + c->phaseCount[5] == c->renders);
      assert(lines >= c->phaseLines[0]); }
    ++checks; puts("5. preparation time attributed to every phase");

    /* 6. The ownership blank is black at both ends of the transaction. */
    { cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 1);
      assert(blankChecks > 0);
      uint16_t bMain, bSub; memcpy(&bMain, regs + 0x6C, 2); memcpy(&bSub, regs + 0x106C, 2);
      assert(bMain == before.regs[0x6C] + (before.regs[0x6D] << 8) || 1); /* restoration is covered by hardwareEquals */
      (void)bMain; (void)bSub; }
    ++checks; puts("6. blanked engines are dark, never white");

    /* 7. Entry and return reveal the screens between frames, not partway down one. */
    { timelineArmed = true;
      cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 1);
      fprintf(stderr, "7: reveal transitions observed %u\n", revealChecks);
      assert(revealChecks >= 2);   /* at least the entry reveal and the return reveal */
      timelineArmed = false; }
    ++checks; puts("7. screens are revealed between frames, never mid-scanout");

    /* 8. A second Home of the same suspended session reopens where the first was
     *    left; the entry paint opens at that position rather than sliding to it. */
    { static const KeyStep moveScript[] = {{5, 0x2C2}, {3, 0}, {4, 16}, {3, 0}, {4, 16}, {6, 0}, {4, 2}, {2, 0}};
      cycle(moveScript, 8, HOME_DISPLAY_RESUME, 1);
      const HomeThemedContext *c = context();
      assert(c->sessionEntries == 1 && c->sessionRestored == 0);
      const home_flow_t *f = themedFlowForTest();
      const uint32_t left = f->browsePage * SHC_PAGE_ENTRIES + f->browseCursor;
      /* second entry, same launch record: do NOT clear the session */
      static const KeyStep idleScript[] = {{5, 0x2C2}, {6, 0}, {4, 2}, {2, 0}};
      seedHardware(21); snapshot(&before); resetScriptKeepSession(idleScript, 4);
      assert(homeDisplayProbe(font) == HOME_DISPLAY_RESUME && hardwareEquals(&before));
      c = context();
      assert(c->sessionEntries == 2 && c->sessionRestored == 1);
      f = themedFlowForTest();
      assert(f->browsePage * SHC_PAGE_ENTRIES + f->browseCursor == left); }
    ++checks; puts("8. a later Home of the same session reopens where it was left");

    /* Healthy final cycle, then dump the arena for the validator. */
    cycle(resumeScript, 8, HOME_DISPLAY_RESUME, 1);
#if defined(HDP_TREE_DEFERS_ENTRY_CHECKS) && !HDP_TEST_INLINE_ENTRY_CHECKS_BUILD
    {   const HomeDisplayEvidence *e = evidence();
        assert(deferredEntries > 0 && deferredThemedEntries > 0 && deferredHookCalls == deferredEntries * 6);
        assert(admittedAtLastHook + 1 == e->admitted);   /* the last hook belongs to the last admitted entry */
        assert(e->enterMismatches == 0);
        assert(e->savedHash == expectSaved);              /* same bytes as the saved-byte hash inline */
        assert(e->enterWriteHash == expectWritten);       /* read back after the reveal == what was written */
        ++checks; printf("9. entry checks ran after the reveal (%u entries) and before any publication (%u themed), same bytes\n", deferredEntries, deferredThemedEntries); }
#elif HDP_TEST_INLINE_ENTRY_CHECKS_BUILD
    assert(deferredHookCalls == 0);
#endif
    if (argc > 2) { FILE *f = fopen(argv[2], "wb"); assert(f && fwrite(arena, 1, ARENA_BYTES, f) == ARENA_BYTES); fclose(f); }
    printf("PASS: %u themed supervisor groups, %u entries\n", checks, evidence()->entries);
    return 0;
}
