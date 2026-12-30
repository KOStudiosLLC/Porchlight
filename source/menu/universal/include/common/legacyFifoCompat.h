#pragma once
// Modern-toolchain port: the classic libnds "FIFO value message" API
// (fifoSendValue32/fifoGetValue32/fifoCheckValue32/fifoSetValue32Handler,
// FIFO_USER_01..08, FIFO_MAXMOD, FIFO_SOUND, FIFO_DSWIFI, etc.) does not
// exist anywhere in the installed modern libnds/Calico headers - confirmed
// by grepping every header actually installed, not assumed absent. It has
// been replaced by Calico's own, lower-level PXI channel API
// (calico/nds/pxi.h: pxiSend/pxiSetHandler/PxiChannel).
//
// This is a NEW, Calico-native implementation of the OLD call-site names
// this project's own four custom channels use (FIFO_USER_01..04 - see
// RESOURCE-MAP.md's own inventory), not a copy-paste of old headers: real
// pxiSend/pxiSetHandler calls underneath, with a small per-channel latch so
// the existing check-then-get call sites (fifoCheckValue32 + fifoGetValue32,
// a PULL pattern) keep working over PXI's PUSH-only handler model. Every
// existing call site in this project (romsel_dsimenutheme + universal, 13
// files) needs zero changes beyond including this header in place of
// <nds/ipc.h>'s absent equivalent - "preserve IRQ/FIFO/audio/SD ownership"
// by keeping the SAME channel-per-subsystem mapping, adapted to the real
// new primitive, not pasted over it.
//
// Corrected per lead review (menu-integration-20260916/lead-fifo-review/
// REVIEW.md), which compiled the prior version against a real PXI transport
// and demonstrated two concrete bugs:
//
// 1. The original shim used pxiSend()'s plain 26-bit immediate plus a
//    lossy small-integer remap for the two >26-bit fourCC values
//    ('PICO'/'SNDO'). That collided with this project's OWN ordinary
//    values on the SAME channel (e.g. FIFO_USER_02's existing
//    fifoSendValue32(FIFO_USER_02, 1) reboot command decoded back as
//    'PICO' on receipt, since 1 was also the chosen PICO sentinel) -
//    restricting the remap to one channel does not fix a same-channel
//    collision. Fixed by sending the full, real 32-bit value through
//    pxiSendWithData()'s extended-packet path instead of pxiSend()'s
//    26-bit one, so no value on any channel is ever reinterpreted -
//    confirmed against calico's actual pxi.c (_pxiProcessPacket /
//    _pxiProcessData): an extended send delivers its handler exactly two
//    IRQ-context calls in guaranteed order (a header call carrying no
//    payload, then one call per data word), and calico's own global
//    send mutex (s_pxiSendMutex, pxiSendExtPacket) makes each multi-word
//    send atomic with respect to every other channel's send - so a
//    per-channel "have we seen this message's header yet" flag is
//    sufficient to reassemble the one real data word without needing a
//    global receive-side channel tag.
// 2. The original shim only ever called pxiSetHandler() lazily, inside
//    fifoSetValue32Handler() - so a channel this project only ever polls
//    (fifoCheckValue32/fifoGetValue32, no handler registered, e.g.
//    FIFO_USER_04 per the review) never had a PXI receive handler
//    installed at all, and silently dropped every message sent to it.
//    Fixed with legacyFifoCompatInit(), which installs a receive handler
//    on all four channels unconditionally, and must be called once at
//    startup on each core BEFORE the other core can possibly send -
//    call it first thing in main(), before any subsystem that might
//    call fifoSendValue32() (Wi-Fi, sound, etc.) starts.
//
// Also fixed: pull semantics are now a real bounded ring buffer per
// channel (LEGACY_FIFO_QUEUE_DEPTH slots), not a single overwrite latch -
// closer to the original FIFO's actual queuing behavior, so a burst of
// sends between two polls is not silently collapsed to just the last one.
#include <calico.h>

#ifdef __cplusplus
extern "C" {
#endif

// Real Calico PXI user channels, one per legacy FIFO_USER_0N this project
// actually uses (RESOURCE-MAP.md's inventory: only 01..04, never 05+ in
// the ORIGINAL source - the legacy-toolchain candidate's own new
// FIFO_USER_05/06 are that candidate's own separate addition, irrelevant
// here since this is a from-scratch modern-toolchain snapshot).
#define FIFO_USER_01 PxiChannel_User0
#define FIFO_USER_02 PxiChannel_User1
#define FIFO_USER_03 PxiChannel_User2
#define FIFO_USER_04 PxiChannel_User3
// FIFO_USER_06: this candidate's own addition (mirroring the already-
// lead-reviewed legacy candidate's identical choice), carrying ARM7's own
// arm7Vblanks counter to ARM9 for a hook (navHooks.h)
// instead of a placeholder zero. Deliberately not FIFO_USER_05/03 (this
// project's other channels already carry unrelated payloads); confirmed
// via RESOURCE-MAP.md-style inventory that PxiChannel_User4 is unused
// elsewhere in this project.
#define FIFO_USER_06 PxiChannel_User4

typedef void (*FifoValue32Handler)(u32 value, void *userdata);

// Must be called once, early in main(), on BOTH cores, before any code on
// either core could call fifoSendValue32() - see point 2 above. Installing
// a handler on a channel with nothing behind it yet is harmless (messages
// simply have nowhere to go until the other core also calls this).
void legacyFifoCompatInit(void);

void fifoSendValue32(PxiChannel channel, u32 value);
bool fifoCheckValue32(PxiChannel channel);
u32 fifoGetValue32(PxiChannel channel);
void fifoSetValue32Handler(PxiChannel channel, FifoValue32Handler handler, void *userdata);
// fifoWaitValue32(): old libnds's own busy-wait helper (block until a
// value is pending, i.e. fifoCheckValue32() becomes true). This project's
// own systemdetails.cpp calls it once, at startup, to synchronously wait
// for ARM7's first status word - a real, intentional blocking wait at a
// point before the main loop exists yet (not a per-tick call, so it does
// not conflict with "connect/disconnect without blocking UI", which is
// about steady-state operation). Implemented here as a plain spin-wait
// over fifoCheckValue32(), matching the old function's own documented
// busy-wait behavior.
void fifoWaitValue32(PxiChannel channel);

#ifdef __cplusplus
}
#endif
