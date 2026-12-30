// Assembler-safe copies of the ABI constants hgEntry.s needs. homeGuestAbi.h
// is C only (it includes <stdint.h> unconditionally), and it is the supervisor
// lane's file, copied verbatim. hgStartup.c checks every value below against
// homeGuestAbi.h with _Static_assert, so a changed ABI cannot build a wrong entry.
#pragma once

#define HGA_ASM_GUEST_MAGIC   0x31494748   /* HGA_GUEST_MAGIC 'HGI1' */
#define HGA_ASM_BOOT_MAGIC    0x31424748   /* HGA_BOOT_MAGIC 'HGB1' */
#define HGA_ASM_ABI_MAJOR     2            /* HGA_ABI_MAJOR */
/* The minor version this IMAGE says it needs (header.abiMinor): a supervisor takes an image whose minor is not
 * above its own. The build says it (HG_SAYS_ABI_MINOR): 4 for an image that must still start under a 2.4
 * supervisor, 5 for a hardware session (interface 2.5, section 6c), which a 2.5 supervisor requires. */
#ifndef HG_SAYS_ABI_MINOR
#error "HG_SAYS_ABI_MINOR must be set by the guest build"
#endif
#define HGA_ASM_ABI_MINOR     HG_SAYS_ABI_MINOR
#define HGA_ASM_GUEST_BASE    0x02800000   /* HGA_GUEST_BASE */
#define HGA_ASM_LENT_HI_BASE  0x02B00000   /* HGA_LENT_HI_BASE */

/* HomeGuestBoot field offsets */
#define HGA_ASM_BOOT_OFF_MAGIC      0
#define HGA_ASM_BOOT_OFF_ABI_MAJOR  4
#define HGA_ASM_BOOT_OFF_LENT_COUNT 32
#define HGA_ASM_BOOT_OFF_LENT0      36     /* lent[0].start; .end is +4 */

#define HG_ASM_FAULT_BAD_BOOT 0x80000001   /* HG_FAULT_BAD_BOOT */
