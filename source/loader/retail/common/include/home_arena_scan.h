#ifndef HOME_ARENA_SCAN_H
#define HOME_ARENA_SCAN_H
#ifndef HOME_ARENA_ADDRESS
#define HOME_ARENA_ADDRESS(a) (a)
#endif
/* The scan walks the arena as a chain of contiguous checked intervals. The
 * region decisions the original loop re-derived on every word (pack skip end
 * from the descriptor, payload BSS, display-owned end, stack) are hoisted out
 * of the per-word hot loop: each is decided once, and the following interval
 * starts at its resume address. Every `a = <resume>` jump follows an
 * `a < <stop>` bound, so the checked words are exactly the ones the original
 * per-word skip loop checked -- no word gained, none lost, same order, same
 * early return on the first bad word. The per-word canary check, the volatile
 * loads, the excluded owned regions and HDIAG_SCAN_TICK are all unchanged.
 * Only the four per-word address comparisons against the skip boundaries are
 * gone from the hot loop. */
#ifndef HOME_ARENA_SCAN_DECL
#define HOME_ARENA_SCAN_DECL static
#endif
/* Native release checks the same intervals in eight-word bursts; diagnostics
 * retain per-word clock ticks. No checked byte or refusal is removed. */
static inline bool homeArenaSpanIntact(uint32_t a,uint32_t end) {
#if defined(__arm__) && defined(HOME_THEMED) && defined(HOME_DISPLAY_PROOF) && defined(HOME_RESIDENT_PROOF) && !defined(HOME_DISPLAY_HOST_TEST) && !defined(HOME_DIAG_ENTRY_TIMING)
    extern bool homeArenaSpanNative(uint32_t begin,uint32_t end,uint32_t canary);
    return homeArenaSpanNative(a,end,HOME_RESIDENT_CANARY);
#else
    for(;a<end;a+=4){HDIAG_SCAN_TICK(a);if(*(volatile uint32_t *)HOME_ARENA_ADDRESS(a)!=HOME_RESIDENT_CANARY)return false;}
    return true;
#endif
}
HOME_ARENA_SCAN_DECL bool homeArenaGuardsIntact(void) {
    uint32_t a = HOME_RESIDENT_GUARDS;
    const uint32_t end = HOME_RESIDENT_BASE + HOME_RESIDENT_SIZE;
#ifdef HOME_THEMED
    /* Two layout facts the interval chain depends on. Today both hold with
     * equality, which is why the chain is exactly equivalent to the original
     * per-word skip loop. Asserted rather than assumed: if either stops
     * holding, this fails the build instead of silently mis-scanning.
     *
     * If a pack could end PAST the payload BSS base, the jump below would move
     * `a` backwards and the pack tail would be scanned as guard words. */
    _Static_assert(HOME_PACK_BASE + HOME_PACK_MAX_BYTES <= HOME_RESIDENT_BSS_BASE,
                   "a maximum-size pack must not extend past the payload BSS base");
#ifdef HOME_DISPLAY_PROOF
    /* If the payload BSS ended past the display frames base, the unconditional
     * resume to HOME_DISPLAY_OWNED_END would skip words the original checked. */
    _Static_assert(HOME_RESIDENT_BSS_BASE + HOME_RESIDENT_BSS_BYTES <= HOME_DISPLAY_FRAMES_BASE,
                   "the payload BSS must not extend past the display frames base");
#endif
    /* Loaded pack bytes (boot CRC, per-entry payload hash) and payload BSS. */
    const volatile HomePackDescriptor *d = (const volatile HomePackDescriptor *)HOME_ARENA_ADDRESS(HOME_PACK_DESCRIPTOR_BASE);
    if(!homeArenaSpanIntact(a,HOME_PACK_BASE))return false;
    a=HOME_PACK_BASE;
    if (d->magic == HOME_PACK_DESCRIPTOR_MAGIC && d->bytes && d->bytes <= HOME_PACK_MAX_BYTES)
        a = HOME_PACK_BASE + ((d->bytes + 3u) & ~3u);
    if(!homeArenaSpanIntact(a,HOME_RESIDENT_BSS_BASE))return false;
    a=HOME_RESIDENT_BSS_BASE;
    a = HOME_RESIDENT_BSS_BASE + HOME_RESIDENT_BSS_BYTES;
#endif
#ifdef HOME_DISPLAY_PROOF
    /* Frames, scratch and evidence are owned and hashed separately. */
    if(!homeArenaSpanIntact(a,HOME_DISPLAY_FRAMES_BASE))return false;
    a=HOME_DISPLAY_FRAMES_BASE;
    a = HOME_DISPLAY_OWNED_END;
#endif
    if(!homeArenaSpanIntact(a,HOME_RESIDENT_STACK_BOTTOM))return false;
    a=HOME_RESIDENT_STACK_BOTTOM;
    a = HOME_RESIDENT_STACK_TOP;
    if(!homeArenaSpanIntact(a,end))return false;
    a=end;
    return true;
}

#endif
