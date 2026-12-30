/* mailbox.h - ARM9 <-> ARM7 words in the supervisor block (HGA_SUPERVISOR_BASE).
 * The ARM7 addresses them at 0x02AD00xx; the ARM9 through the uncached mirror
 * 0x0CAD00xx. The key sample (HomeGuestKeys) is at offset 0. */
#ifndef HGH_MAILBOX_H
#define HGH_MAILBOX_H

#define MB_BASE            0x02AD0000u
#define MB_BASE_UNCACHED   0x0CAD0000u
#define MB_KEYS            0x00u    /* HomeGuestKeys, 32 bytes */
#define MB_COMMAND         0x40u    /* ARM9 -> ARM7: 1 = serve keys, 0 = stop */
#define MB_READY           0x44u    /* ARM7 -> ARM9: MB_READY_MAGIC once set up */
#define MB_SCFG_ROM_BEFORE 0x48u
#define MB_SCFG_ROM_AFTER  0x4Cu
#define MB_SCFG_EXT7       0x50u
#define MB_SERVICE_BUILT   0x54u    /* 1 = the key service is built in, 0 = NO_SERVICE */

#define MB_READY_MAGIC     0x7A7E7A7Eu

#endif
