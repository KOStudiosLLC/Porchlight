/* keys7.c - ARM7 side of the harness: the NTR BIOS switch and the key service.
 *
 * 1. SCFG_ROM bit 1 (8-bit write to 0x04004000): the ARM9 BIOS becomes the NTR
 *    BIOS, as in a DS-mode Home session. melonDS takes the write only while
 *    SCFG_EXT7 bit 31 is set; the ARM9 checks the result by reading its BIOS.
 * 2. While the ARM9 command word is 1, publish HomeGuestKeys (homeGuestAbi.h
 *    section 3) once per scanline: seq odd, held + samples, seq even.
 *    Built with NO_SERVICE, nothing is ever published.
 */
#include <stdint.h>
#include "homeGuestAbi.h"
#include "../mailbox.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

#define VCOUNT      REG16(0x04000006)
#define KEYINPUT    REG16(0x04000130)
#define EXTKEYINPUT REG16(0x04000136)
#define SCFG_ROM8   REG8(0x04004000)
#define SCFG_ROM16  REG16(0x04004000)
#define SCFG_EXT7   REG32(0x04004008)

#define MB32(off) REG32(MB_BASE + (off))

static __attribute__((unused)) uint16_t sampleHeld(void)
{
    uint16_t held = (uint16_t)(~KEYINPUT & 0x3FF);
    uint16_t ext = EXTKEYINPUT;
    if (!(ext & (1u << 0))) held |= HGA_KEY_X;
    if (!(ext & (1u << 1))) held |= HGA_KEY_Y;
    if (!(ext & (1u << 6))) held |= HGA_KEY_TOUCH;
    if (ext & (1u << 7))    held |= HGA_KEY_LID;
    return held;
}

void arm7_main(void)
{
    volatile HomeGuestKeys *keys = (volatile HomeGuestKeys *)(MB_BASE + MB_KEYS);

    MB32(MB_SCFG_ROM_BEFORE) = SCFG_ROM16;
    SCFG_ROM8 = (uint8_t)(SCFG_ROM8 | 0x02);
    MB32(MB_SCFG_ROM_AFTER) = SCFG_ROM16;
    MB32(MB_SCFG_EXT7) = SCFG_EXT7;
#ifdef NO_SERVICE
    MB32(MB_SERVICE_BUILT) = 0;
#else
    MB32(MB_SERVICE_BUILT) = 1;
#endif
    MB32(MB_READY) = MB_READY_MAGIC;

    uint32_t seq = keys->seq;
    uint32_t serving = 0;
    uint16_t lastLine = 0xFFFF;
    for (;;) {
        uint32_t cmd = MB32(MB_COMMAND);
#ifdef NO_SERVICE
        (void)cmd; (void)seq; (void)serving; (void)lastLine;
        continue;
#else
        if (cmd != 1) {
            serving = 0;
            continue;
        }
        if (!serving) {
            serving = 1;
            keys->samples = 0;
            lastLine = 0xFFFF;
        }
        uint16_t line = VCOUNT;
        if (line == lastLine)
            continue;
        lastLine = line;
        uint16_t held = sampleHeld();
        keys->seq = ++seq;              /* odd: writing */
        keys->held = held;
        keys->samples = keys->samples + 1;
        keys->seq = ++seq;              /* even: stable */
#endif
    }
}
