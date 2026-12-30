/*
 * svpresent.h - the supervisor double's display state (ABI 2.0 section 6):
 * boot->present, the IRQ tail dispatcher and what the harness records about
 * each present() call. Lives in the supervisor reserve (.sv), like sv.S.
 */
#ifndef HGH_SVPRESENT_H
#define HGH_SVPRESENT_H

#define PS_SWITCHED    4
#define PS_GUEST_IRQ   8
#define PS_TAIL_CALLS  12
#define PS_VBLANKS     16
#define PS_PRESENTED   20
#define PS_VBL_IRQS    24

#define SV_VRAM_SAVE   0x02410000u   /* 128 KiB in the supervisor reserve: fbBank's game contents */
#define PS_MAX_RECS    64

#ifndef __ASSEMBLER__
#include <stdint.h>

typedef struct PresentRec {
    uint32_t cpsr;          /* CPSR at the call (before masking) */
    uint32_t frame;         /* the frame pointer passed */
    uint32_t ticks;         /* TM0/TM1 cascade (F/1) since entry, when the copy started */
    uint32_t vcountCall;    /* VCOUNT at the call */
    uint32_t vcountCopy;    /* VCOUNT when the copy started */
    uint32_t mbA, mbB;      /* MASTER_BRIGHT A/B at the call */
    uint32_t fbAddrBefore;  /* boot->fbAddress at the call */
    uint32_t tailVblanks;   /* the dispatcher's VBlanks (IE&IF bit 0 with VCOUNT >= 192) at the call */
    uint32_t vblIrqs;       /* VBlank IRQs handed to the guest (IE&IF bit 0, any VCOUNT) at the call */
    uint32_t ticksEnd;      /* the cascade when the copy ended */
    uint32_t pad;
} PresentRec;

typedef struct SvPresent {
    uint32_t bank, switched, guestIrq, tailCalls, vblanks, presented, vblIrqs;
    uint32_t bootAddr;
    uint32_t vramcnt, dispcntA, dispcap, mbA;   /* saved at the takeover */
    uint32_t nrec;
    PresentRec rec[PS_MAX_RECS];
} SvPresent;

_Static_assert(__builtin_offsetof(SvPresent, switched) == PS_SWITCHED, "svpresent");
_Static_assert(__builtin_offsetof(SvPresent, guestIrq) == PS_GUEST_IRQ, "svpresent");
_Static_assert(__builtin_offsetof(SvPresent, tailCalls) == PS_TAIL_CALLS, "svpresent");
_Static_assert(__builtin_offsetof(SvPresent, vblanks) == PS_VBLANKS, "svpresent");
_Static_assert(__builtin_offsetof(SvPresent, presented) == PS_PRESENTED, "svpresent");
_Static_assert(__builtin_offsetof(SvPresent, vblIrqs) == PS_VBL_IRQS, "svpresent");

extern volatile SvPresent sv_ps;
uint32_t sv_present(const uint16_t *frame);   /* boot->present */
void sv_irq_tail(void);                        /* [DTCM+3FFC] while the guest runs */
#endif

#endif
