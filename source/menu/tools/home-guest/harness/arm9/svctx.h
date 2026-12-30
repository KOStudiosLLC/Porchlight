/*
 * svctx.h - the supervisor double's context block, shared by sv.S and C.
 *
 * The block lives in the supervisor reserve (section .svdata, 0x0246xxxx),
 * which both the game MPU and the session MPU map read-write, so the entry
 * trampoline can use it on both sides of the MPU switch.
 *
 * CP15 sets are 17 words, in this order:
 *   0 c1 control, 1 c2 data cacheable, 2 c2 code cacheable, 3 c3 write buffer,
 *   4 c5 data perms (extended), 5 c5 code perms (extended), 6..13 c6 regions 0-7,
 *   14 c9 DTCM, 15 c9 ITCM, 16 c13 (c13,c0,1)
 */
#ifndef HGH_SVCTX_H
#define HGH_SVCTX_H

#define CP15_WORDS        17

#define SV_HARNESS_SP     0
#define SV_HARNESS_CPSR   4
#define SV_BANKED         8     /* irq, svc, abt, und x {sp, lr, spsr} = 48 bytes */
#define SV_GAME_CP15      56    /* 17 words, read at entry */
#define SV_SESS_CP15      124   /* 17 words, what the harness asks for */
#define SV_SESS_READBACK  192   /* 17 words, read back right after the switch */
#define SV_BOOT           260
#define SV_ENTRY          264
#define SV_STACK_SYS      268
#define SV_STACK_IRQ      272
#define SV_STACK_SVC      276
#define SV_REC_R0         280
#define SV_REC_CPSR       284
#define SV_REC_IME        288
#define SV_REC_IE         292
#define SV_REC_IF         296
#define SV_REC_DISPSTAT   300
#define SV_REC_TM2H       304
#define SV_REC_TM3H       308
#define SV_REC_MBRIGHT_A  312
#define SV_REC_SP_IRQ     316
#define SV_REC_SP_SVC     320
#define SV_REC_SP_SYS     324
#define SV_REC_CP15       328   /* 17 words */
#define SV_ABORTED        396
#define SV_ABORT_CPSR     400
#define SV_ABORT_LR       404
#define SV_ABORT_SPSR     408
#define SV_ABORT_CTRL     412
#define SV_CALL_CPSR      416
#define SV_ENTRY_VCOUNT   420   /* VCOUNT when the latency ticks started, right before the BLX */
#define SV_REC_MBRIGHT_B  424
#define SV_REC_DISPCNT_B  428
#define SV_BYTES          432

#ifndef __ASSEMBLER__
#include <stdint.h>

typedef struct SvCtx {
    uint32_t harnessSp;
    uint32_t harnessCpsr;
    uint32_t banked[4][3];
    uint32_t gameCp15[CP15_WORDS];
    uint32_t sessCp15[CP15_WORDS];
    uint32_t sessReadback[CP15_WORDS];
    uint32_t boot;
    uint32_t entry;
    uint32_t stackSys, stackIrq, stackSvc;
    uint32_t recR0, recCpsr, recIme, recIe, recIf, recDispstat, recTm2h, recTm3h, recMbrightA;
    uint32_t recSpIrq, recSpSvc, recSpSys;
    uint32_t recCp15[CP15_WORDS];
    uint32_t aborted, abortCpsr, abortLr, abortSpsr, abortCtrl;
    uint32_t callCpsr;
    uint32_t entryVcount;
    uint32_t recMbrightB, recDispcntB;
} SvCtx;

_Static_assert(__builtin_offsetof(SvCtx, gameCp15) == SV_GAME_CP15, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, sessCp15) == SV_SESS_CP15, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, sessReadback) == SV_SESS_READBACK, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, boot) == SV_BOOT, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, recR0) == SV_REC_R0, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, recSpSys) == SV_REC_SP_SYS, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, recCp15) == SV_REC_CP15, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, aborted) == SV_ABORTED, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, callCpsr) == SV_CALL_CPSR, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, entryVcount) == SV_ENTRY_VCOUNT, "svctx");
_Static_assert(__builtin_offsetof(SvCtx, recDispcntB) == SV_REC_DISPCNT_B, "svctx");
_Static_assert(sizeof(SvCtx) == SV_BYTES, "svctx");

extern SvCtx sv_ctx;
/* Runs the whole entry: saves banked registers, switches to the session MPU,
 * enters the guest in SYS mode, records the state at return, restores the game
 * MPU and banked registers. Returns the guest's r0 (or 0xAB0A0001 after an
 * abort). The caller has already done IME/IE/timers/DMA/display/boot block. */
uint32_t sv_enter(void);
void sv_abort(void);
void cp15_read_set(uint32_t *out);
void dcache_clean_invalidate_all(void);
#endif

#endif
