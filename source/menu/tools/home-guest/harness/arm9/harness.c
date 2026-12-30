/*
 * harness.c - Home guest harness, ARM9 side (ABI 2.0).
 *
 * A test double of the Home supervisor (plus, on the ARM7, the key service):
 * it plays a small DS-mode "game", loads a guest image the way the Home
 * loader does, enters it following homeGuestAbi.h sections 3-7 inside a
 * VBlank, serves its present() calls and IRQs the way the real supervisor
 * does (svpresent.c, sv.S), hands the display back, and checks the guest came
 * back clean (section 4's exit contract, section 8's promises).
 * Every result is a no$gba print starting "HGH ", one per line.
 */
#include <stdint.h>
#include "homeGuestAbi.h"
#include "svctx.h"
#include "svpresent.h"
#include "hio.h"
#include "../mailbox.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define REG8(a)  (*(volatile u8 *)(a))
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))

#define REG_DISPCNT_A   REG32(0x04000000)
#define REG_DISPSTAT    REG16(0x04000004)
#define REG_VCOUNT      REG16(0x04000006)
#define REG_DISPCAPCNT  REG32(0x04000064)
#define REG_MBRIGHT_A   REG16(HGA_MASTER_BRIGHT_A)
#define REG_MBRIGHT_B   REG16(HGA_MASTER_BRIGHT_B)
#define REG_DISPCNT_B   REG32(0x04001000)
#define FEEDBACK_DIM    0x8006u   /* the real supervisor's first visual: down 6/16 on both engines */
#define FB_BANK         3u        /* bank D: the fake game never displays it */
#define LINE_TICKS      2130u     /* bus cycles (F/1 timer ticks) per scanline */
#define FRAME_LINES     263u
#define REG_DMACNT(n)   REG32(0x040000B8 + 12 * (n))
#define REG_TMCNT_L(n)  REG16(0x04000100 + 4 * (n))
#define REG_TMCNT_H(n)  REG16(0x04000102 + 4 * (n))
#define REG_IME         REG32(0x04000208)
#define REG_IE          REG32(0x04000210)
#define REG_IF          REG32(0x04000214)
#define REG_VRAMCNT_A   REG8(0x04000240)
#define REG_VRAMCNT_D   REG8(0x04000243)
#define REG_DIVCNT      REG16(0x04000280)
#define REG_DIV_NUMER_L REG32(0x04000290)
#define REG_DIV_NUMER_H REG32(0x04000294)
#define REG_DIV_DENOM_L REG32(0x04000298)
#define REG_DIV_DENOM_H REG32(0x0400029C)
#define REG_SQRTCNT     REG16(0x040002B0)
#define REG_SQRT_PARAM_L REG32(0x040002B8)
#define REG_SQRT_PARAM_H REG32(0x040002BC)
#define REG_POWCNT1     REG16(0x04000304)
#define REG_SCFG_CLK9   REG16(0x04004004)

#define IRQ_VBLANK  (1u << 0)
#define IRQ_TIMER1  (1u << 4)
#define IRQ_IPCSYNC (1u << 16)

#define DTCM_BASE   0x027E0000u
#define DTCM_BYTES  0x4000u
#define DTCM_W(off) REG32(DTCM_BASE + (off))
#define ITCM_BYTES  0x8000u

#define GAME_RAM    0x02100000u
#define GAME_RAM_BYTES 0x00100000u
#define BANK_A      0x06800000u
#define BANK_D      0x06860000u
#define FRAME_BYTES (256u * 192u * 2u)
#define BOOT_ADDR   0x02400000u   /* HGA_SV_RESERVE_BASE: the real boot block */
#define BADBOOT_ADDR 0x02402000u  /* the bad-magic copy for the pre-call */
#define CANARY_ADDR HGA_LENT_HI_BASE
#define SV_SP_SYS   0x02440000u
#define SV_SP_IRQ   0x02444000u
#define SV_SP_SVC   0x02448000u
#define ABORT_VEC   0x027FFD9Cu   /* NTR BIOS: exception handler pointer */
#define C13_MARK    0x13579BDFu
#define TM1_RELOAD  62918u        /* 65536 - 2618: /64 prescaler, about 200 Hz */

#define MB(off) REG32(MB_BASE_UNCACHED + (off))

#define RGB15(r, g, b) ((u16)((r) | ((g) << 5) | ((b) << 10) | 0x8000))
#define GAME_BG     RGB15(0, 14, 14)
#define GAME_EDGE   RGB15(31, 0, 31)
#define GAME_MOVER  RGB15(31, 31, 31)
#define BAND_PASS   RGB15(0, 31, 0)
#define BAND_FAIL   RGB15(31, 0, 0)
#define MOVER_Y     150
#define MOVER_SIZE  16

extern const u8 guest_hgi[];
extern const u32 guest_hgi_size;

/* ------------------------------------------------------------------------ */
/* the game                                                                  */

volatile u32 vblCount, t1Count;
static const u16 gameReload[4] = {0, TM1_RELOAD, 0, 0};

static void draw_mover(u32 frame);

/* the game's IRQ handler (BIOS protocol): the square moves on every VBlank */
void game_irq(void)
{
    u32 f = REG_IE & REG_IF;
    REG_IF = f;
    DTCM_W(0x3FF8) |= f;
    if (f & IRQ_VBLANK) {
        vblCount++;
        draw_mover(vblCount);
    }
    if (f & IRQ_TIMER1)
        t1Count++;
}

static inline void cpu_halt(void)
{
    __asm__ volatile("mcr p15, 0, %0, c7, c0, 4" :: "r"(0) : "memory");
}

static inline void irq_cpsr_enable(void)
{
    u32 c;
    __asm__ volatile("mrs %0, cpsr\n bic %0, %0, #0xC0\n msr cpsr_c, %0" : "=r"(c) :: "memory");
}

static void fill16(u32 addr, u32 count, u16 v)
{
    volatile u16 *p = (volatile u16 *)addr;
    while (count--)
        *p++ = v;
}

static void rect(u32 fb, int x, int y, int w, int h, u16 c)
{
    for (int j = y; j < y + h; j++)
        fill16(fb + 2u * (u32)(j * 256 + x), (u32)w, c);
}

static int moverX = -1;
static void draw_mover(u32 frame)
{
    if (moverX >= 0)
        rect(BANK_A, moverX, MOVER_Y, MOVER_SIZE, MOVER_SIZE, GAME_BG);
    moverX = (int)((frame * 3u) % (256u - MOVER_SIZE));
    rect(BANK_A, moverX, MOVER_Y, MOVER_SIZE, MOVER_SIZE, GAME_MOVER);
}

static void draw_game(void)
{
    fill16(BANK_A, 256u * 192u, GAME_BG);
    rect(BANK_A, 0, 0, 256, 4, GAME_EDGE);
    rect(BANK_A, 0, 188, 256, 4, GAME_EDGE);
    moverX = -1;
    draw_mover(0);
}

/* one game frame: wait for the next VBlank IRQ (which moves the square) */
static void game_frame(void)
{
    u32 v = vblCount;
    while (vblCount == v)
        cpu_halt();
}

/* ------------------------------------------------------------------------ */
/* the launcher leftovers the loader captures at boot                        */

static u8 leftSettings[0x100] __attribute__((aligned(4)));
static u8 leftPersonal[0x70] __attribute__((aligned(4)));
static u32 leftBacklight, leftMbk;

static void copy_bytes(u8 *dst, u32 src, u32 n)
{
    for (u32 i = 0; i < n; i++)
        dst[i] = REG8(src + i);
}

/* ------------------------------------------------------------------------ */
/* supervisor double                                                         */

typedef struct SessionSave {
    u32 ie, ifEntry, ime;
    u16 tmL[4], tmH[4];
    u32 dma[4];
    u16 divcnt, sqrtcnt;
    u32 divNumer[2], divDenom[2], sqrtParam[2];
    u32 dtcm3ff8, dtcm3ffc;
    u32 abortVec;
    u16 dispstat, mbA, mbB;          /* mbA/mbB: the game's, from before the request's dim */
    u16 dispstatAtCall;
    int display;                      /* 1 = the real entry: dim, VBlank entry, hand-back */
} SessionSave;

static void build_boot(HomeGuestBoot *b)
{
    volatile u32 *w = (volatile u32 *)b;
    for (u32 i = 0; i < sizeof(*b) / 4; i++)
        w[i] = 0;
    b->magic = HGA_BOOT_MAGIC;
    b->abiMajor = HGA_ABI_MAJOR;
    b->abiMinor = HGA_ABI_MINOR;
    b->bytes = sizeof(HomeGuestBoot);
    b->flags = HGA_BOOT_TIMERS23 | ((REG_SCFG_CLK9 & 1) ? HGA_BOOT_CLOCK_133 : HGA_BOOT_CLOCK_LOCKED);
    b->session = 1;
    b->reason = HGA_REASON_HOTKEY;
    b->irqAllowed = HGA_IRQ_ALLOWED_BASE | HGA_IRQ_TIMER2 | HGA_IRQ_TIMER3;
    b->dmaFree = 1u << 3;
    b->lentCount = 2;
    b->lent[0].start = HGA_LENT_HI_BASE;
    b->lent[0].end = HGA_LENT_HI_END;
    b->lent[1].start = HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES;
    b->lent[1].end = HGA_LENT_LO_END;
    b->displayFlags = HGA_DISP_ENGINE_A_TOP | HGA_DISP_OTHER_DIMMED;
    b->fbBank = FB_BANK;
    b->present = (u32)sv_present;
    b->fbAddress = 0;                   /* set by the first present() */
    b->keysAddress = MB_BASE_UNCACHED + MB_KEYS;
    b->sdMailbox = 0;
    b->gameCode[0] = 'H'; b->gameCode[1] = 'G'; b->gameCode[2] = 'H'; b->gameCode[3] = 'N';
    b->fixedValid = 0xFFu & ~HGA_FIXED_MENU_PATH;
    b->backlightLevel = leftBacklight;
    b->mbkWord = leftMbk;
    b->arm7ScfgLocked = 1;
    b->dsiWramMirror = 0;
    for (u32 i = 0; i < sizeof(leftSettings); i++) b->dsiSettings[i] = leftSettings[i];
    for (u32 i = 0; i < sizeof(leftPersonal); i++) b->personalData[i] = leftPersonal[i];
    const char *path = "sd:/_nds/TWiLightMenu/dsimenu.srldr";
    for (u32 i = 0; path[i]; i++) b->menuPath[i] = path[i];
}

static void session_cp15(u32 *s)
{
    u32 g[CP15_WORDS];
    cp15_read_set(g);
    s[0] = g[0];                /* control as the game has it: MPU, caches, high vectors, TCMs */
    s[1] = (1u << 1) | (1u << 3);   /* D-cacheable: main RAM, guest image */
    s[2] = (1u << 1) | (1u << 3);   /* I-cacheable: same */
    s[3] = (1u << 1);               /* write buffer: main RAM */
    s[4] = 0x55055011u;         /* data: 0 RW, 1 RW, 2 none, 3 RO, 4 RO, 5 none, 6 RO, 7 RO */
    s[5] = 0x50005010u;         /* code: 1 X, 3 X, 7 X */
    s[6] = 0x04000033u;         /* 0: I/O+VRAM 64 MiB */
    s[7] = 0x0200002Fu;         /* 1: main RAM 16 MiB */
    s[8] = 0x0200002Bu;         /* 2: the paused game 4 MiB */
    s[9] = 0x02800029u;         /* 3: the guest image 2 MiB */
    s[10] = 0x0C00002Fu;        /* 4: uncached mirror 16 MiB (key sample) */
    s[11] = 0x02FFC01Bu;        /* 5: top 16 KiB */
    s[12] = 0x02A00027u;        /* 6: rest of the arena 1 MiB */
    s[13] = 0xFFFF001Du;        /* 7: BIOS 32 KiB */
    s[14] = g[14];
    s[15] = g[15];
    s[16] = C13_MARK;
}

/* the start of the next VBlank (VCOUNT 192), IRQs off: VCOUNT is the clock */
static void wait_vblank_start(void)
{
    while (REG_VCOUNT == 192) {}
    while (REG_VCOUNT != 192) {}
}

/* The request: the real supervisor's first visual, both engines dimmed at a VBlank. */
static void request_dim(SessionSave *s)
{
    wait_vblank_start();
    s->mbA = REG_MBRIGHT_A;
    s->mbB = REG_MBRIGHT_B;
    REG_MBRIGHT_A = FEEDBACK_DIM;
    REG_MBRIGHT_B = FEEDBACK_DIM;
}

/* ABI sections 3-7. Returns the guest's r0. */
static u32 run_session(HomeGuestBoot *boot, const HomeGuestHeader *hdr, SessionSave *s, int display)
{
    s->display = display;
    /* a. interrupts */
    s->ime = REG_IME;
    REG_IME = 0;
    s->ie = REG_IE;
    REG_IE = 0;
    s->ifEntry = REG_IF;
    /* b. timers */
    for (int i = 0; i < 4; i++) {
        s->tmL[i] = REG_TMCNT_L(i);
        s->tmH[i] = REG_TMCNT_H(i);
        REG_TMCNT_H(i) = 0;
    }
    /* c. DMA, divider, square root */
    for (int i = 0; i < 4; i++)
        s->dma[i] = REG_DMACNT(i);
    s->divcnt = REG_DIVCNT;
    s->divNumer[0] = REG_DIV_NUMER_L; s->divNumer[1] = REG_DIV_NUMER_H;
    s->divDenom[0] = REG_DIV_DENOM_L; s->divDenom[1] = REG_DIV_DENOM_H;
    s->sqrtcnt = REG_SQRTCNT;
    s->sqrtParam[0] = REG_SQRT_PARAM_L; s->sqrtParam[1] = REG_SQRT_PARAM_H;
    s->dispstat = REG_DISPSTAT;
    /* d. DTCM IRQ words: the tail dispatcher in front of the guest's entry */
    s->dtcm3ff8 = DTCM_W(0x3FF8);
    s->dtcm3ffc = DTCM_W(0x3FFC);
    if (hdr->irqEntry)
        DTCM_W(0x3FFC) = (u32)sv_irq_tail;
    /* present()/dispatcher state; the display itself is left alone (section 6) */
    volatile u32 *psw = (volatile u32 *)&sv_ps;
    for (u32 i = 0; i < sizeof(sv_ps) / 4; i++)
        psw[i] = 0;
    sv_ps.bank = FB_BANK;
    sv_ps.guestIrq = hdr->irqEntry;
    sv_ps.bootAddr = (u32)boot;
    /* i. abort catcher: the NTR BIOS calls [0x027FFD9C] */
    s->abortVec = REG32(ABORT_VEC);
    REG32(ABORT_VEC) = (u32)sv_abort;
    /* f. the key service serves */
    MB(MB_COMMAND) = 1;
    /* g, h, j: CP15 c13, session MPU, stacks, entry (sv.S) */
    sv_ctx.boot = (u32)boot;
    sv_ctx.entry = hdr->entry;
    sv_ctx.stackSys = SV_SP_SYS;
    sv_ctx.stackIrq = SV_SP_IRQ;
    sv_ctx.stackSvc = SV_SP_SVC;
    sv_ctx.aborted = 0;
    session_cp15(sv_ctx.sessCp15);
    dcache_clean_invalidate_all();
    if (display)
        wait_vblank_start();            /* enter inside a VBlank, as the real supervisor does */
    s->dispstatAtCall = REG_DISPSTAT;
    return sv_enter();
}

/* After the real supervisor's displayHandBackRows/Switch: the guest's last
 * frame stays up one more frame while fbBank gets the game's rows back behind
 * the beam; at the next VBlank engine A, the bank and the brightness go back,
 * so the next frame is the game's own. Returns at that VBlank. */
static void display_hand_back(const SessionSave *s)
{
    const u32 b = sv_ps.bank;
    volatile u32 *bank = (volatile u32 *)HGA_VRAM_LCDC(b);
    const volatile u32 *save = (const volatile u32 *)SV_VRAM_SAVE;
    if (sv_ps.switched) {
        while (REG_VCOUNT != 192) {}
        for (u32 w = 192u * 128u; w < 0x20000u / 4u; ++w)
            bank[w] = save[w];
        while (REG_VCOUNT != 0) {}
        for (u32 row = 0; row < 192u; ++row) {
            while (REG_VCOUNT <= row) {}
            for (u32 w = row * 128u; w < (row + 1u) * 128u; ++w)
                bank[w] = save[w];
        }
        while (REG_VCOUNT < 192u) {}
        REG8(0x04000240 + b) = (u8)sv_ps.vramcnt;
        REG_DISPCNT_A = sv_ps.dispcntA;
        REG_DISPCAPCNT = sv_ps.dispcap;
    } else if (s->display) {
        while (REG_VCOUNT != 192) {}
    }
    if (s->display) {
        REG_MBRIGHT_A = s->mbA;
        REG_MBRIGHT_B = s->mbB;
    }
}

/* l. ABI section 8 (CP15 and banked registers are already back, sv.S) */
static void restore_session(const SessionSave *s)
{
    REG_IME = 0;                        /* first: after an abort the guest's IME=1 is still set */
    REG_IE = 0;
    REG32(ABORT_VEC) = s->abortVec;
    DTCM_W(0x3FF8) = s->dtcm3ff8;
    DTCM_W(0x3FFC) = s->dtcm3ffc;
    REG_DIVCNT = s->divcnt & 3u;
    REG_DIV_NUMER_L = s->divNumer[0]; REG_DIV_NUMER_H = s->divNumer[1];
    REG_DIV_DENOM_L = s->divDenom[0]; REG_DIV_DENOM_H = s->divDenom[1];
    REG_SQRTCNT = s->sqrtcnt & 1u;
    REG_SQRT_PARAM_L = s->sqrtParam[0]; REG_SQRT_PARAM_H = s->sqrtParam[1];
    REG_DISPSTAT = s->dispstat;
    for (int i = 0; i < 4; i++)
        REG_DMACNT(i) = s->dma[i];
    display_hand_back(s);
    MB(MB_COMMAND) = 0;
    /* IF bits 3-6 back to their entry values (sections 5 and 8), then the timers */
    u32 clr = REG_IF & 0x78u & ~s->ifEntry;
    if (clr)
        REG_IF = clr;
    for (int i = 0; i < 4; i++) {
        REG_TMCNT_H(i) = 0;
        REG_TMCNT_L(i) = s->tmL[i];     /* the saved counter as reload */
        REG_TMCNT_H(i) = s->tmH[i];     /* start with the saved control (loads it) */
        REG_TMCNT_L(i) = gameReload[i]; /* then the game's reload */
    }
    REG_IE = s->ie;
}

/* ------------------------------------------------------------------------ */
/* checks                                                                    */

static u32 failMask;
static char failNames[256];
static int nChecks;

static void add_fail_name(const char *n)
{
    u32 len = 0;
    while (failNames[len]) len++;
    if (len && len < sizeof(failNames) - 1) failNames[len++] = ',';
    for (; *n && len < sizeof(failNames) - 1; n++) failNames[len++] = *n;
    failNames[len] = 0;
}

static void check(const char *name, int ok, const char *fmt, u32 a, u32 b)
{
    /* one print per line: "HGH CHECK <name> PASS|FAIL <values>" */
    static const char head[] = "HGH CHECK %s %s ";
    char full[128];
    u32 n = 0;
    for (const char *p = head; *p; p++) full[n++] = *p;
    for (const char *p = fmt; *p && n < sizeof(full) - 1; p++) full[n++] = *p;
    full[n] = 0;
    nChecks++;
    if (!ok) {
        failMask |= 1;
        add_fail_name(name);
    }
    hp(full, name, ok ? "PASS" : "FAIL", a, b);
}

static int sess_executable(u32 a)
{
    if (a >= 0xFFFF0000u && a < 0xFFFF8000u) return 1;
    if (a >= 0x02A00000u && a < 0x02B00000u) return 0;
    if (a >= 0x02FFC000u && a < 0x03000000u) return 0;
    if (a >= 0x02800000u && a < 0x02A00000u) return 1;
    if (a >= 0x02000000u && a < 0x02400000u) return 0;
    if (a >= 0x02000000u && a < 0x03000000u) return 1;
    return 0;
}

static void result_screen(int pass)
{
    rect(BANK_A, 0, 72, 256, 48, pass ? BAND_PASS : BAND_FAIL);
}

static void run_game_forever(void)
{
    for (;;)
        game_frame();
}

static void halt_with(const char *why)
{
    hp("HGH RESULT FAIL %s\n", why);
    result_screen(0);
    run_game_forever();
}

/* ------------------------------------------------------------------------ */

int main(void)
{
    /* 2. launcher leftovers first */
    copy_bytes(leftSettings, 0x02000400u, sizeof(leftSettings));
    copy_bytes(leftPersonal, 0x02FFFC80u, sizeof(leftPersonal));
    leftBacklight = REG32(0x02003000u);
    leftMbk = REG32(0x02FFE1A0u);

    crc_init();
    hp("HGH START harness abi=%u.%u guest=%u bytes\n", HGA_ABI_MAJOR, HGA_ABI_MINOR, guest_hgi_size);
    hp("HGH LEFTOVERS backlight=%08x mbk=%08x settings0=%08x personal0=%08x\n",
       leftBacklight, leftMbk, *(u32 *)leftSettings, *(u32 *)leftPersonal);

    /* 16 MiB main RAM, no aliasing (uncached mirror, so no cache in the way) */
    {
        static const u32 at[4] = {0x0C000000u, 0x0C400000u, 0x0C800000u, 0x0CC00000u};
        for (int i = 0; i < 4; i++) REG32(at[i]) = 0x51AB0000u + (u32)i;
        int ok = 1;
        for (int i = 0; i < 4; i++) ok &= REG32(at[i]) == 0x51AB0000u + (u32)i;
        hp("HGH RAM %s 16MiB words=%08x,%08x,%08x,%08x\n", ok ? "PASS" : "FAIL",
           REG32(at[0]), REG32(at[1]), REG32(at[2]), REG32(at[3]));
        if (!ok)
            halt_with("ram");
    }

    /* ARM7: NTR BIOS switch */
    {
        u32 n = 0;
        while (MB(MB_READY) != MB_READY_MAGIC && n < 20000000u)
            n++;
        int ready = MB(MB_READY) == MB_READY_MAGIC;
        u32 biosWord = REG32(0xFFFF02F8u);
        hp("HGH ARM7 %s scfgRom=%x->%x scfgExt7=%08x service=%u\n", ready ? "READY" : "SILENT",
           MB(MB_SCFG_ROM_BEFORE), MB(MB_SCFG_ROM_AFTER), MB(MB_SCFG_EXT7), MB(MB_SERVICE_BUILT));
        hp("HGH BIOS %s word[FFFF02F8]=%08x\n", biosWord == ABORT_VEC ? "NTR" : "DSI", biosWord);
    }

    /* the loader: image to the arena, header checked */
    const HomeGuestHeader *hdr = (const HomeGuestHeader *)HGA_GUEST_BASE;
    u32 imgCrc;
    {
        u32 n = guest_hgi_size;
        if (n > HGA_GUEST_MAX_BYTES || (n & 3))
            halt_with("image-size");
        for (u32 i = 0; i < n / 4; i++)
            REG32(HGA_GUEST_BASE + 4 * i) = ((const u32 *)guest_hgi)[i];
        dcache_clean_invalidate_all();
        static const u8 zero4[4] = {0, 0, 0, 0};
        u32 c = crc32_update(0, (const void *)HGA_GUEST_BASE, 16);
        c = crc32_update(c, zero4, 4);
        c = crc32_update(c, (const void *)(HGA_GUEST_BASE + 20), n - 20);
        u32 lentTotal = (HGA_LENT_HI_END - HGA_LENT_HI_BASE) + (HGA_LENT_LO_END - (HGA_SV_RESERVE_BASE + HGA_SV_RESERVE_BYTES));
        int ok = hdr->magic == HGA_GUEST_MAGIC && hdr->abiMajor == HGA_ABI_MAJOR && hdr->abiMinor <= HGA_ABI_MINOR
            && hdr->headerBytes == sizeof(HomeGuestHeader) && hdr->imageBytes == n && hdr->imageCrc32 == c
            && (hdr->entry & ~1u) >= HGA_GUEST_BASE && (hdr->entry & ~1u) < HGA_GUEST_BASE + n
            && (hdr->irqEntry == 0 || ((hdr->irqEntry & ~1u) >= HGA_GUEST_BASE && (hdr->irqEntry & ~1u) < HGA_GUEST_BASE + n))
            && hdr->lentHiBytes <= HGA_LENT_HI_END - HGA_LENT_HI_BASE
            && lentTotal - hdr->lentHiBytes >= hdr->minHeapBytes;
        hp("HGH IMAGE %s magic=%08x abi=%u.%u bytes=%u crc=%08x/%08x entry=%08x irq=%08x lentHi=%x minHeap=%x flags=%x\n",
           ok ? "PASS" : "FAIL", hdr->magic, hdr->abiMajor, hdr->abiMinor, hdr->imageBytes, hdr->imageCrc32, c,
           hdr->entry, hdr->irqEntry, hdr->lentHiBytes, hdr->minHeapBytes, hdr->flags);
        if (!ok)
            halt_with("image-header");
        imgCrc = crc32_words((const u32 *)HGA_GUEST_BASE, n / 4);
    }

    /* 3. the game world */
    u32 gameCrc, dtcmHash, itcmHash, bankDCrc;
    for (u32 i = 0; i < GAME_RAM_BYTES / 4; i++)
        REG32(GAME_RAM + 4 * i) = (0x9E3779B9u * (i + 1)) ^ 0x6A09E667u;
    gameCrc = crc32_words((const u32 *)GAME_RAM, GAME_RAM_BYTES / 4);
    for (u32 i = 0; i < (DTCM_BYTES - 8) / 4; i++)
        DTCM_W(4 * i) = 0xD7C30000u ^ (i * 0x01010101u);
    DTCM_W(0x3FF8) = 0;
    DTCM_W(0x3FFC) = (u32)game_irq;
    dtcmHash = crc32_words((const u32 *)DTCM_BASE, (DTCM_BYTES - 8) / 4);
    {
        volatile u32 *itcm;
        __asm__("mov %0, #0" : "=r"(itcm));   /* address 0 without the compiler's help */
        for (u32 i = 0; i < ITCM_BYTES / 4; i++)
            itcm[i] = 0x17C30000u ^ (i * 0x00010203u);
        itcmHash = crc32_words(itcm, ITCM_BYTES / 4);
    }

    REG_POWCNT1 = 0x8203;               /* LCDs, 2D A, 2D B, engine A on the top screen */
    REG_VRAMCNT_A = 0x80;
    REG_VRAMCNT_D = 0x80;
    draw_game();
    for (u32 y = 0; y < 192; y++)       /* bank D: loud leftovers */
        for (u32 x = 0; x < 256; x++)
            REG16(BANK_D + 2 * (y * 256 + x)) = (((x >> 3) ^ (y >> 3)) & 1) ? RGB15(31, 0, 31) : RGB15(31, 31, 0);
    fill16(BANK_D + FRAME_BYTES, (0x20000u - FRAME_BYTES) / 2, RGB15(0, 31, 31));
    bankDCrc = crc32_words((const u32 *)BANK_D, 0x20000u / 4);
    REG_DISPCNT_A = 0x00020000;         /* VRAM display, bank A */
    REG_DISPCNT_B = 0x00010000;         /* normal, no layers: backdrop */
    REG16(0x05000400) = RGB15(24, 10, 2);
    REG_MBRIGHT_A = 0;
    REG_MBRIGHT_B = 0;
    REG_DISPCAPCNT = 0;

    REG_TMCNT_L(0) = 0;
    REG_TMCNT_H(0) = 0x0083;            /* free-running, /1024, no IRQ */
    REG_TMCNT_L(1) = TM1_RELOAD;
    REG_TMCNT_H(1) = 0x00C1;            /* /64, IRQ, about 200 Hz */
    REG_DISPSTAT = (u16)(REG_DISPSTAT | (1u << 3));
    REG_IF = ~0u;
    REG_IE = IRQ_VBLANK | IRQ_TIMER1 | IRQ_IPCSYNC;
    REG_IME = 1;
    irq_cpsr_enable();

    /* 4. run the game, then leave one Timer1 IRQ pending */
    for (int i = 0; i < 60; i++)
        game_frame();
    hp("HGH GAME running vbl=%u t1=%u gameCrc=%08x dtcm=%08x itcm=%08x\n", vblCount, t1Count, gameCrc, dtcmHash, itcmHash);
    REG_IME = 0;
    {
        u32 n = 0;
        while (!(REG_IF & IRQ_TIMER1) && n < 10000000u)
            n++;
    }
    REG_TMCNT_H(1) = 0;
    u32 pendingArranged = REG_IF & IRQ_TIMER1;
    hp("HGH PENDING timer1 IF=%08x IE=%08x\n", REG_IF, REG_IE);

    /* 5. bad-boot pre-call: the guest must refuse before touching lent memory
     * (no dim and no VBlank alignment: it must not get as far as present()) */
    SessionSave save;
    u32 badR0, badCanaryOk, badAborted, badPresented;
    {
        for (u32 i = 0; i < 16; i++)
            REG32(CANARY_ADDR + 4 * i) = 0xCA11AB00u + i;
        HomeGuestBoot *bad = (HomeGuestBoot *)BADBOOT_ADDR;
        build_boot(bad);
        bad->magic = 0x31424749u;       /* 'IGB1': wrong */
        badR0 = run_session(bad, hdr, &save, 0);
        badAborted = sv_ctx.aborted;
        badPresented = sv_ps.presented;
        restore_session(&save);         /* IME stays 0: keep the Timer1 IRQ pending */
        badCanaryOk = 1;
        for (u32 i = 0; i < 16; i++)
            badCanaryOk &= REG32(CANARY_ADDR + 4 * i) == 0xCA11AB00u + i;
        hp("HGH PRECALL r0=%08x canary=%s aborted=%u presented=%u IF=%08x\n", badR0, badCanaryOk ? "intact" : "CHANGED",
           badAborted, badPresented, REG_IF);
    }

    /* 6. the real entry: request (dim) at one VBlank, entry at the next */
    HomeGuestBoot *boot = (HomeGuestBoot *)BOOT_ADDR;
    build_boot(boot);
    const u32 dispcntA0 = REG_DISPCNT_A, dispcntB0 = REG_DISPCNT_B, dispcap0 = REG_DISPCAPCNT;
    const u32 vramcntD0 = REG_VRAMCNT_D, powcnt0 = REG_POWCNT1;
    request_dim(&save);
    hp("HGH REQUEST dim=%04x/%04x vcount=%u\n", REG_MBRIGHT_A, REG_MBRIGHT_B, REG_VCOUNT);
    u32 r0 = run_session(boot, hdr, &save, 1);

    /* k. what the registers said at return (sv.S recorded them) + memory that
     * the restore does not touch */
    SvCtx rec = sv_ctx;
    HomeGuestReport rep = boot->report;
    const u32 fbAddress = boot->fbAddress;
    static SvPresent ps;
    ps = *(const SvPresent *)&sv_ps;

    restore_session(&save);             /* ends at the VBlank where the game's display is back */
    u32 t1Before = t1Count, vblBefore = vblCount;
    REG_IME = 1;
    __asm__ volatile("nop\n nop\n nop\n nop" ::: "memory");
    u32 t1After = t1Count;
    hp("HGH RESUMED vcount=%u\n", REG_VCOUNT);
    {
        u32 n = 0;
        while (vblCount < vblBefore + 3 && n < 20000000u)
            n++;
    }
    u32 vblAfter = vblCount;

    u32 gameCrcNow = crc32_words((const u32 *)GAME_RAM, GAME_RAM_BYTES / 4);
    u32 imgCrcNow = crc32_words((const u32 *)HGA_GUEST_BASE, guest_hgi_size / 4);
    u32 dtcmNow = crc32_words((const u32 *)DTCM_BASE, (DTCM_BYTES - 8) / 4);
    u32 bankDNow = crc32_words((const u32 *)BANK_D, 0x20000u / 4);
    u32 itcmNow;
    {
        volatile u32 *itcm;
        __asm__("mov %0, #0" : "=r"(itcm));
        itcmNow = crc32_words(itcm, ITCM_BYTES / 4);
    }

    int aborted = rec.aborted != 0;
    u32 abortPc = 0;
    if (aborted) {
        u32 lr = rec.abortLr;
        const char *kind = "data";
        abortPc = lr - 8;
        if (!sess_executable(lr - 4)) {
            kind = "prefetch";
            abortPc = lr - 4;
        }
        hp("HGH ABORT mode=%02x pc=0x%08x spsr=0x%08x kind=%s lr=%08x ctrl=%08x\n",
           rec.abortCpsr & 0x1F, abortPc, rec.abortSpsr, kind, lr, rec.abortCtrl);
    }

    hp("HGH ENTER vcount=%u entry=%08x boot=%08x flags=%x fbBank=%u present=%08x\n",
       rec.entryVcount, hdr->entry, (u32)boot, boot->flags, FB_BANK, (u32)sv_present);
    hp("HGH EXIT r0=%08x detail=%08x heapHW=%u fails=%u frames=%u presented=%u cpsr=%08x/%08x\n",
       r0, rep.exitDetail, rep.heapHighWater, rep.allocFailures, rep.framesShown, ps.presented, rec.recCpsr, rec.callCpsr);
    hp("HGH IRQTAIL calls=%u vblankIrqs=%u vblanksInVblank=%u\n", ps.tailCalls, ps.vblIrqs, ps.vblanks);

    /* present() calls: when each copy ran, counted in VBlanks from the entry
     * VBlank (0) by the F/1 cascade started at entry; the frame shows on the
     * frame after that VBlank */
    u32 nrec = ps.nrec, idx[PS_MAX_RECS];
    u32 modeBad = 0, alignBad = 0, lentBad = 0, bDimBad = 0;
    for (u32 i = 0; i < nrec; i++) {
        const PresentRec *pr = &ps.rec[i];
        /* ticks give the line to +-1; VCOUNT at the copy gives it exactly */
        u32 line = rec.entryVcount + pr->ticks / LINE_TICKS;
        int d = (int)(pr->vcountCopy % FRAME_LINES) - (int)(line % FRAME_LINES);
        if (d > (int)FRAME_LINES / 2) d -= (int)FRAME_LINES;
        if (d < -(int)FRAME_LINES / 2) d += (int)FRAME_LINES;
        line = (u32)((int)line + d);
        idx[i] = (line - 192u) / FRAME_LINES;
        u32 copyLines = (pr->ticksEnd - pr->ticks) / LINE_TICKS;
        if ((pr->cpsr & 0x1F) != 0x1F) modeBad++;
        if (pr->frame & 31) alignBad++;
        int inside = 0;
        for (u32 k = 0; k < boot->lentCount; k++)
            if (pr->frame >= boot->lent[k].start && pr->frame + HGA_FRAME_BYTES <= boot->lent[k].end) inside = 1;
        if (!inside) lentBad++;
        if (pr->mbB != FEEDBACK_DIM) bDimBad++;
        if (i < 16 || i + 2 >= nrec)
            hp("HGH PRESENT #%u mode=%02x frame=%08x vcount=%u->%u vblank=%u shows=+%u copyLines=%u mbA=%04x mbB=%04x fb=%08x vblIrqs=%u tailVblanks=%u\n",
               i + 1, pr->cpsr & 0x1F, pr->frame, pr->vcountCall, pr->vcountCopy, idx[i], idx[i] + 1,
               copyLines, pr->mbA, pr->mbB, pr->fbAddrBefore, pr->vblIrqs, pr->tailVblanks);
    }

    /* m. checks */
    if (!aborted) {
        check("exit-code", r0 == HGA_EXIT_RESUME, "r0=%08x\n", r0, 0);
        check("exit-detail", rep.exitDetail == 0x480003FFu, "detail=%08x want=%08x\n", rep.exitDetail, 0x480003FFu);
        check("heap-high-water", rep.heapHighWater > 0, "heapHighWater=%u\n", rep.heapHighWater, 0);
        check("alloc-failures", rep.allocFailures == 1, "allocFailures=%u want=1\n", rep.allocFailures, 0);
        check("frames-shown", rep.framesShown == ps.presented, "framesShown=%u presentCalls=%u\n", rep.framesShown, ps.presented);
    }
    check("game-ram", gameCrcNow == gameCrc, "crc=%08x want=%08x\n", gameCrcNow, gameCrc);
    check("image", imgCrcNow == imgCrc, "crc=%08x want=%08x\n", imgCrcNow, imgCrc);
    check("dtcm", dtcmNow == dtcmHash, "crc=%08x want=%08x\n", dtcmNow, dtcmHash);
    check("itcm", itcmNow == itcmHash, "crc=%08x want=%08x\n", itcmNow, itcmHash);
    check("if-timer1-pending", pendingArranged && (rec.recIf & IRQ_TIMER1), "IF=%08x arranged=%x\n", rec.recIf, pendingArranged);
    if (!aborted) {
        check("ie-ime-zero", rec.recIe == 0 && rec.recIme == 0, "IE=%08x IME=%x\n", rec.recIe, rec.recIme);
        check("cpsr", (rec.recCpsr & 0xFF) == (rec.callCpsr & 0xFF) && (rec.recCpsr & 0x80),
              "cpsr=%08x called=%08x\n", rec.recCpsr, rec.callCpsr);
        check("sp-sys", rec.recSpSys == SV_SP_SYS, "sp=%08x want=%08x\n", rec.recSpSys, SV_SP_SYS);
        check("sp-irq", rec.recSpIrq == SV_SP_IRQ, "sp=%08x want=%08x\n", rec.recSpIrq, SV_SP_IRQ);
        check("sp-svc", rec.recSpSvc == SV_SP_SVC, "sp=%08x want=%08x\n", rec.recSpSvc, SV_SP_SVC);
        static const char *cpName[CP15_WORDS] = {"c1", "c2d", "c2i", "c3", "c5d", "c5i", "c6r0", "c6r1", "c6r2",
            "c6r3", "c6r4", "c6r5", "c6r6", "c6r7", "c9d", "c9i", "c13"};
        u32 bad = 0;
        for (int i = 0; i < CP15_WORDS; i++)
            if (rec.recCp15[i] != rec.sessReadback[i]) bad |= 1u << i;
        check("cp15", bad == 0, "mismatch=%05x c13=%08x\n", bad, rec.recCp15[16]);
        for (int i = 0; i < CP15_WORDS; i++)
            if (bad & (1u << i))
                hp("HGH CP15 %s got=%08x set=%08x\n", cpName[i], rec.recCp15[i], rec.sessReadback[i]);
        check("dispstat", (rec.recDispstat & ~7u) == ((u32)save.dispstatAtCall & ~7u), "dispstat=%04x entry=%04x\n",
              rec.recDispstat, save.dispstatAtCall);
        check("timers23-stopped", rec.recTm2h == 0 && rec.recTm3h == 0, "tm2=%04x tm3=%04x\n", rec.recTm2h, rec.recTm3h);
    }
    check("entry-in-vblank", rec.entryVcount >= 192, "vcount=%u\n", rec.entryVcount, 0);
    check("present-sys-mode", nrec > 0 && modeBad == 0, "calls=%u notSys=%u\n", nrec, modeBad);
    check("present-frame", nrec > 0 && alignBad == 0 && lentBad == 0, "misaligned=%u outsideLent=%u\n", alignBad, lentBad);
    check("first-frame-latency", nrec > 0 && idx[0] + 1 <= 2, "shows=+%u after the entry VBlank\n", nrec ? idx[0] + 1 : 0, 0);
    if (!aborted) {
        u32 paceBad = 0;
        for (u32 i = 1; i < 13; i++)
            if (i >= nrec || idx[i] != idx[i - 1] + 1) paceBad |= 1u << i;
        check("pacing", nrec >= 13 && paceBad == 0, "frames1-13 gaps=%04x vblank13=%u\n", paceBad, nrec >= 13 ? idx[12] : 0);
    }
    {
        int ok = nrec >= 2 && ps.rec[0].fbAddrBefore == 0 && ps.rec[0].mbA == FEEDBACK_DIM && ps.rec[1].mbA == 0
            && ps.rec[1].fbAddrBefore == HGA_VRAM_LCDC(FB_BANK) && fbAddress == HGA_VRAM_LCDC(FB_BANK)
            && rec.recMbrightB == FEEDBACK_DIM && rec.recDispcntB == dispcntB0;
        check("takeover", ok, "mbA=%08x fbAddress=%08x\n", (nrec >= 2 ? ((u32)ps.rec[0].mbA << 16) | ps.rec[1].mbA : 0), fbAddress);
        hp("HGH TAKEOVER mbA_before=%04x mbA_after=%04x mbA_return=%04x mbB_return=%04x dispcntB=%08x/%08x fbBefore=%08x\n",
           nrec ? ps.rec[0].mbA : 0, nrec >= 2 ? ps.rec[1].mbA : 0, rec.recMbrightA, rec.recMbrightB, rec.recDispcntB,
           dispcntB0, nrec ? ps.rec[0].fbAddrBefore : 0);
    }
    check("bottom-dimmed", nrec > 0 && bDimBad == 0 && rec.recMbrightB == FEEDBACK_DIM, "callsNotDim=%u mbB=%04x\n", bDimBad, rec.recMbrightB);
    check("irq-tail", hdr->irqEntry && ps.tailCalls > 0 && ps.vblIrqs > 0, "calls=%u vblankIrqs=%u\n", ps.tailCalls, ps.vblIrqs);
    check("fbbank-restored", bankDNow == bankDCrc, "crc=%08x want=%08x\n", bankDNow, bankDCrc);
    {
        int ok = REG_DISPCNT_A == dispcntA0 && REG_VRAMCNT_D == vramcntD0 && REG_DISPCAPCNT == dispcap0
            && REG_MBRIGHT_A == save.mbA && REG_MBRIGHT_B == save.mbB && REG_DISPCNT_B == dispcntB0 && REG_POWCNT1 == powcnt0;
        check("display-restored", ok, "dispcntA=%08x mb=%08x\n", REG_DISPCNT_A, ((u32)REG_MBRIGHT_A << 16) | REG_MBRIGHT_B);
    }
    check("bad-boot-precall", badR0 == 0x80000001u && badCanaryOk && !badAborted && !badPresented,
          "r0=%08x canary=%u\n", badR0, badCanaryOk);
    check("resume", vblAfter > vblBefore && t1After == t1Before + 1, "vbl+=%u t1+=%u\n", vblAfter - vblBefore, t1After - t1Before);

    int pass = !aborted && !failMask;
    if (aborted)
        hp("HGH RESULT ABORT-CAUGHT pc=0x%08x checks=%u failed=%s\n", abortPc, nChecks, failNames[0] ? failNames : "none");
    else if (pass)
        hp("HGH RESULT PASS exit=0x%x detail=0x%08x heapHW=%u fails=%u frames=%u latency=+%u\n",
           r0, rep.exitDetail, rep.heapHighWater, rep.allocFailures, rep.framesShown, nrec ? idx[0] + 1 : 0);
    else
        hp("HGH RESULT FAIL %s\n", failNames);

    /* n. result screen; the game keeps running */
    result_screen(pass);
    REG_TMCNT_L(1) = TM1_RELOAD;
    REG_TMCNT_H(1) = 0x00C1;
    run_game_forever();
    return 0;
}
