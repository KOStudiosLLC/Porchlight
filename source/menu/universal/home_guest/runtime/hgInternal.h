// Guest Home runtime: declarations shared by the runtime's own files only.
#pragma once
#include <stdint.h>
#include "homeGuestAbi.h"

#ifdef __cplusplus
extern "C" {
#endif

// hgHeap.c: the heap over the boot block's lent ranges. `imageLentEnd` is the
// end of the image's own lent span (BSS, data run copy, stacks), which is
// carved off lent[0]. Returns the number of heap regions (0 = no heap).
uint32_t hgHeapInit(const HomeGuestRange *lent, uint32_t count, uint32_t imageLentEnd, uint32_t budget);
// Persistent early capture immediately after the aligned image span. Charged
// to the same budget; never handed to malloc, included in used/writtenTop.
uint32_t hgHeapInitReserved(const HomeGuestRange *lent, uint32_t count, uint32_t imageLentEnd,
                            uint32_t budget, uint32_t reserve);
int hgHeapSbrkCore(intptr_t incr, uint32_t *old); // 1 = served, 0 = refused
uint32_t hgHeapRemaining(void);
void hgSdBegin(void);
uint32_t hgHeapWrittenTop(void);                 // the report's writtenTop (0 = no heap)
void hgHeapPublishEnd(void);                     // ARM only: fake_heap_start/end

// hgService.c
void hgServiceInit(const HomeGuestBoot *boot);
// hgProfile.c (HG_PROFILE builds only)
void hgProfileStart(uint32_t owned);
void hgVBlankIsr(void);

// The IRQ sources the runtime owns this session (IE & IF & owned is all the
// IRQ entry ever acknowledges). Set once at start-up, before IRQs are enabled.
extern uint32_t __hg_irq_owned;
// Enabled-but-not-owned sources the IRQ entry found pending and disabled.
extern volatile uint32_t __hg_irq_strays;

// The menu's own DSi-header MBK word (header offset 0x1A0), which the normal
// menu reads at 0x02FFE1A0. The ABI's mbkWord is the loader's own header
// word, so the guest carries the menu's value itself; the guest build passes
// the value the menu's .nds is packed with (tools/home-guest/menu_header_mbk.txt).
#ifndef HG_MENU_TWL_HEADER_MBK
#error "HG_MENU_TWL_HEADER_MBK must be set by the guest build"
#endif

// The standard install path: argv[0] when the boot block's menuPath is empty.
#define HG_STANDARD_MENU_PATH "sd:/_nds/TWiLightMenu/dsimenu.srldr"

#ifdef __cplusplus
}
#endif
