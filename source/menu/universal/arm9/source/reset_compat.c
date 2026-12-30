// Modern-toolchain port: resetARM7()/resetARM9() are gone from modern
// libnds (confirmed absent from every installed header) but their real
// implementation (libnds 1.8.3's source/common/reset.c) is trivial and
// entirely MMIO, not CP15/assembly: write the target address to a fixed
// shared-memory location, then signal the other core over the classic
// raw IPC hardware FIFO using a fixed magic value. Confirmed this still
// works unchanged: the classic REG_IPC_SYNC/REG_IPC_FIFO_TX registers
// (0x04000180/0x04000188) are the exact same physical registers modern
// Calico's own REG_PXI_SYNC/REG_PXI_SEND use (calico/nds/pxi.h's
// IO_PXI_SYNC/IO_PXI_SEND offsets match byte-for-byte) - and the magic
// value's own low 5 bits (0x0c04000c & 0x1f = 0x0c = 12) select
// PxiChannel_Reset, which modern Calico's own pxi.h still reserves and
// documents as "Special channel used for ret2hbmenu" - i.e. this exact
// mechanism is still a first-class, intentionally-preserved concept in
// the modern architecture, not a relic. This is called exactly once, as
// the last thing this program ever does before handing off to a freshly
// loaded ROM (see both call sites, nds_bootstrap_loader.c/
// nds_loader_arm9.c), so it is written directly against the raw PXI
// registers rather than through Calico's own higher-level pxiSend() (no
// steady-state PXI mutex/IRQ state survives past this call to protect).
#include <nds/ndstypes.h>
#include <calico/nds/pxi.h>

// Only resetARM7() is ported here (this file is ARM9-only, and both real
// call sites - nds_bootstrap_loader.c/nds_loader_arm9.c - are ARM9-side
// code resetting ARM7, never the reverse) - resetARM9() is not added
// speculatively.
void resetARM7(u32 address) {
	*((vu32*)0x02FFFE34) = address;

	REG_PXI_SEND = 0x0c04000c;
	while ((REG_PXI_SYNC & 0x0f) != 1);
	REG_PXI_SYNC = 0x100;
	while ((REG_PXI_SYNC & 0x0f) != 0);
	REG_PXI_SYNC = 0;
}
