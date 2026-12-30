#pragma once
// Modern-toolchain port: resetARM7()/swiSoftReset() are gone from modern
// libnds (confirmed absent from every installed header). Real, verbatim
// ports of their actual old libnds 1.8.3 implementations live in this
// project's own reset_compat.c (resetARM7 - pure MMIO, no CP15/assembly)
// and swiSoftReset.s (fixed ARM946E-S CPU/CP15 semantics, unaffected by
// libnds version) - both ARM9-only, matching this header and both real
// call sites (nds_bootstrap_loader.c/nds_loader_arm9.c).
#ifdef ARM9
#ifdef __cplusplus
extern "C" {
#endif

void resetARM7(unsigned int address);
void swiSoftReset(void);
void sceneSoftReset(const void* player, u32 bytes, const void* sound);	// swiSoftReset.s

#ifdef __cplusplus
}
#endif
#endif // ARM9
