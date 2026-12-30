/* First 64 bytes of the resident payload: validated by the supervisor before
 * any call. The hash field is patched by the pack generator. */
#include "home_pack.h"

int homeThemedBegin(HomeThemedContext *ctx);
int homeThemedFrame(HomeThemedContext *ctx);
extern char __bss_start[], __bss_end[], __payload_end[];

__attribute__((section(".payloadhdr"), used))
const HomePayloadHeader homePayloadHeader = {
    HOME_PAYLOAD_MAGIC, HOME_THEMED_ABI,
    0, /* bytes: patched by the generator to the section length */
    0, /* hash: patched by the generator */
    (uint32_t)__bss_start, 0 /* bssBytes: patched */,
    4096, (uint32_t)homeThemedBegin, (uint32_t)homeThemedFrame, {0}
};
