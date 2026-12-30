/*
 * Portable mode helpers for the project-local IRQ-safe svcCpuSet wrapper.
 * The encoding matches /opt/devkitpro/calico/include/calico/nds/bios.h:
 * bits 0..20 are transfer units, bit 24 selects fixed-source fill, and
 * bit 26 selects 32-bit units.  Valid callers provide aligned buffers.
 */
#ifndef CPU_SET_IRQ_H
#define CPU_SET_IRQ_H

#include <stdint.h>

#define PALCOPY_COUNT(_mode)       ((uint32_t)(_mode) & UINT32_C(0x001fffff))
#define PALCOPY_FIXED              UINT32_C(0x01000000)
#define PALCOPY_UNIT32             UINT32_C(0x04000000)
#define PALCOPY_ALLOWED_MODE_MASK  UINT32_C(0x051fffff)

/*
 * The wrapper deliberately accepts only the documented CPU_SET flags.
 * Any other flag causes an immediate no-access return in the wrapper.
 */
#define PALCOPY_DOCUMENTED(_mode) \
    ((((uint32_t)(_mode)) & ~PALCOPY_ALLOWED_MODE_MASK) == 0u)

#endif
