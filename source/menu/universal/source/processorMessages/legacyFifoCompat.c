// See legacyFifoCompat.h for the full design rationale, including the two
// bugs the lead's review found in the prior version of this file (lossy
// small-integer remap colliding with ordinary same-channel values; lazy,
// per-call-site handler registration silently dropping poll-only
// channels) and how each is fixed here.
#include "common/legacyFifoCompat.h"

#define LEGACY_FIFO_NUM_CHANNELS 5 // PxiChannel_User0..User4
#define LEGACY_FIFO_QUEUE_DEPTH 8  // bounded, matches this project's other fixed service budgets

typedef struct {
    volatile u32 queue[LEGACY_FIFO_QUEUE_DEPTH];
    volatile u8 head, tail, count;
    // An extended send (pxiSendWithData) always delivers this channel's
    // handler exactly two IRQ-context calls, in order: first the header
    // (carries no real payload - our own sends always pass imm=0), then
    // one call per data word (always exactly 1 word here). This flag
    // tracks which of the two we are about to receive; it is only ever
    // touched from IRQ context (legacyFifoOnMessage itself), never from
    // fifoGetValue32()'s main-loop side, so it needs no locking of its own.
    volatile bool awaitingBody;
    FifoValue32Handler handler;
    void *userdata;
} LegacyFifoChannel;

static LegacyFifoChannel g_ch[LEGACY_FIFO_NUM_CHANNELS];

static int legacyFifoIndex(PxiChannel channel) {
    const int idx = (int)channel - (int)PxiChannel_User0;
    return (idx >= 0 && idx < LEGACY_FIFO_NUM_CHANNELS) ? idx : -1;
}

// Runs in IRQ context (PxiHandlerFn's own documented contract, calico/nds/
// pxi.h) - kept O(1), no allocation, no SD/network work, same discipline
// already applied to every other IRQ-context path in this project.
static void legacyFifoOnMessage(void *user, u32 data) {
    const PxiChannel channel = (PxiChannel)(uptr)user;
    const int idx = legacyFifoIndex(channel);
    if (idx < 0) return;
    LegacyFifoChannel *c = &g_ch[idx];
    if (!c->awaitingBody) {
        // Header word of our own single-data-word extended packet -
        // carries no payload (we always send imm=0), just arms the next
        // call to be treated as the real value.
        c->awaitingBody = true;
        return;
    }
    c->awaitingBody = false;
    if (c->count < LEGACY_FIFO_QUEUE_DEPTH) {
        c->queue[c->tail] = data;
        c->tail = (u8)((c->tail + 1) % LEGACY_FIFO_QUEUE_DEPTH);
        c->count++;
    } // else: queue saturated - drop this value rather than block or grow unbounded
    if (c->handler) c->handler(data, c->userdata);
}

void legacyFifoCompatInit(void) {
    for (int i = 0; i < LEGACY_FIFO_NUM_CHANNELS; i++) {
        const PxiChannel channel = (PxiChannel)(PxiChannel_User0 + i);
        pxiSetHandler(channel, legacyFifoOnMessage, (void *)(uptr)channel);
    }
}

void fifoSendValue32(PxiChannel channel, u32 value) {
    // Extended packet, not pxiSend()'s plain 26-bit one: carries the real,
    // full 32-bit value with no remap and no possible collision with any
    // other value this project ever sends on any channel (see header).
    pxiSendWithData(channel, 0, &value, 1);
}
bool fifoCheckValue32(PxiChannel channel) {
    const int idx = legacyFifoIndex(channel);
    return idx >= 0 && g_ch[idx].count > 0;
}
u32 fifoGetValue32(PxiChannel channel) {
    const int idx = legacyFifoIndex(channel);
    if (idx < 0) return 0;
    LegacyFifoChannel *c = &g_ch[idx];
    if (!c->count) return 0;
    // The producer (legacyFifoOnMessage) runs only in IRQ context; this
    // consumer runs in ordinary main-loop context, so only this side's
    // read-modify-write needs to exclude that IRQ, not the reverse.
    const IrqState st = irqLock();
    const u32 value = c->queue[c->head];
    c->head = (u8)((c->head + 1) % LEGACY_FIFO_QUEUE_DEPTH);
    c->count--;
    irqUnlock(st);
    return value;
}
void fifoSetValue32Handler(PxiChannel channel, FifoValue32Handler handler, void *userdata) {
    const int idx = legacyFifoIndex(channel);
    if (idx < 0) return;
    g_ch[idx].handler = handler;
    g_ch[idx].userdata = userdata;
    // Handler installation on the PXI channel itself already happened in
    // legacyFifoCompatInit() - this only wires up the legacy-API-shaped
    // callback the call site registers, on top of it.
}
void fifoWaitValue32(PxiChannel channel) {
    while (!fifoCheckValue32(channel)) {
        // Real spin-wait, matching old libnds's own fifoWaitValue32()
        // semantics - this project's only call site (systemdetails.cpp)
        // uses it once at startup, before any thread/IRQ scheduling
        // concern applies, so a plain busy loop is correct here (not a
        // safe general-purpose primitive for later use elsewhere).
    }
}
