/*
 * IRQ-safe, project-local replacement for the svcCpuSet ABI.
 *
 * Linked with --wrap=svcCpuSet so libnds palette uploads can execute from
 * VBlank without entering BIOS.  This file never calls __real_svcCpuSet,
 * another BIOS service, DMA, a scheduler, or an allocator.
 */
#include <stdint.h>

#include "cpu_set_irq.h"

void __wrap_svcCpuSet(const void *src, void *dst, uint32_t mode)
{
    uint32_t count;

    if (!PALCOPY_DOCUMENTED(mode))
        return;

    count = PALCOPY_COUNT(mode);
    if (count == 0u)
        return;

    if ((mode & PALCOPY_UNIT32) != 0u) {
        volatile const uint32_t *in = (volatile const uint32_t *)src;
        volatile uint32_t *out = (volatile uint32_t *)dst;

        if ((mode & PALCOPY_FIXED) != 0u) {
            const uint32_t value = *in;
            while (count-- != 0u)
                *out++ = value;
        } else {
            while (count-- != 0u)
                *out++ = *in++;
        }
        return;
    }

    {
        volatile const uint16_t *in = (volatile const uint16_t *)src;
        volatile uint16_t *out = (volatile uint16_t *)dst;

        if ((mode & PALCOPY_FIXED) != 0u) {
            const uint16_t value = *in;
            while (count-- != 0u)
                *out++ = value;
        } else {
            while (count-- != 0u)
                *out++ = *in++;
        }
    }
}
