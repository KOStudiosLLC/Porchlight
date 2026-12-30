#pragma once
// powerTapReply.h - POWER tapped in the menu with nothing paused: the path from
// the power chip to the menu's reply (HUD spec step 7). Shared by the ARM7 and
// the ARM9; everything here is pure and host-tested
// (tools/host-tests/power_tap_mailbox_test.py).
//
// Today (flag OFF) the ARM7 keeps Calico's default (pm.c pmInit): the chip's
// "begin" event (the button going down) requests a reset, the ARM7 main loop
// leaves, and on release the console resets to the system menu (a tap) or the
// chip's "shutdown" event powers it off (a hold).
//
// With MENU_POWER_TAP_REPLY the ARM7 changes exactly two of Calico's power
// chip handlers and nothing else:
//   begin (MCU_IRQ_PWRBTN_BEGIN)  no reset request; the ARM7 stays off the I2C
//                                 bus until the chip has decided tap or hold -
//                                 as it is today, when its loop has already
//                                 left by then;
//   tap   (MCU_IRQ_PWRBTN_RESET)  counted; the ARM7 main loop sends the count
//                                 to the ARM9 on PxiChannel_User5.
// Hold (MCU_IRQ_PWRBTN_SHUTDOWN) and battery-empty keep Calico's own handler,
// mcuIssueShutdown, installed by pmInit and never replaced; the hold delay
// register (0x81) and every other chip register are only ever read. A hold
// powers off exactly as before, as fast as before.
//
// OFF until measurement M4 passes on the test DSi (the test card is in
// ds/agent-coordination-20260916/hud-system/nothing-paused/production/). Build
// with `make MENU_POWER_TAP_REPLY=1` to turn it on.
#include <stdint.h>

#ifndef MENU_POWER_TAP_REPLY
#define MENU_POWER_TAP_REPLY 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

// PxiChannel_User5 (calico/nds/pxi.h: 28). The menu's other user channels:
// FIFO_USER_01..04 = User0..3, FIFO_USER_06 = User4 (legacyFifoCompat.h).
#define POWER_TAP_PXI_CHANNEL 28

// One 26-bit PXI immediate: bits 24-25 the kind, bits 0-23 the payload.
enum {
	PowerTapMsg_Taps = 0,        // payload: taps counted since the ARM7 started, mod 2^24
	PowerTapMsg_Registers = 1,   // payload: chip registers 0x80 | 0x81 << 8 | 0x12 << 16 (read once at start)
};
#define POWER_TAP_PAYLOAD_MASK 0xFFFFFFu

static inline uint32_t powerTapMsg(unsigned kind, uint32_t payload) {
	return ((uint32_t)(kind & 3u) << 24) | (payload & POWER_TAP_PAYLOAD_MASK);
}
static inline unsigned powerTapMsgKind(uint32_t msg) { return (msg >> 24) & 3u; }
static inline uint32_t powerTapMsgPayload(uint32_t msg) { return msg & POWER_TAP_PAYLOAD_MASK; }

// ------------------------------------------------------------------ ARM7
// The chip is deciding (between begin and tap/hold): keep the ARM7's own I2C
// reads (volume, battery, backlight) off the bus, at most this many frames.
#define POWER_TAP_QUIET_MAX_FRAMES 300

typedef struct PowerTapArm7 {
	uint32_t sent;        // the count last sent
	uint32_t registers;   // 0x80 | 0x81 << 8 | 0x12 << 16
	uint32_t quietFrames; // frames spent quiet for the current press
} PowerTapArm7;

// Once per VBlank, from the main loop. `taps`: the MCU thread's count.
// Writes the messages to send (0 or 2: the count, then the registers - the
// ARM9 logs them once for M4) and returns how many.
static inline int powerTapArm7Service(PowerTapArm7 *s, uint32_t taps, uint32_t out[2]) {
	taps &= POWER_TAP_PAYLOAD_MASK;
	if (taps == s->sent) return 0;
	s->sent = taps;
	out[0] = powerTapMsg(PowerTapMsg_Taps, taps);
	out[1] = powerTapMsg(PowerTapMsg_Registers, s->registers);
	return 2;
}
// Once per VBlank: whether the ARM7 must stay off I2C this frame. `deciding`:
// the chip's power button state is "begin" (mcuGetPwrBtnState()).
static inline int powerTapArm7Quiet(PowerTapArm7 *s, int deciding) {
	if (!deciding) { s->quietFrames = 0; return 0; }
	if (s->quietFrames >= POWER_TAP_QUIET_MAX_FRAMES) return 0;
	++s->quietFrames;
	return 1;
}

// ------------------------------------------------------------------ ARM9
typedef struct PowerTapArm9 {
	volatile uint32_t latest;         // the latest count (PXI handler, IRQ mode)
	volatile uint32_t registers;
	volatile uint32_t haveRegisters;
	uint32_t taken;                   // the count the main loop has answered up to
} PowerTapArm9;

// The PXI handler (IRQ mode): stores, never blocks.
static inline void powerTapArm9Receive(PowerTapArm9 *s, uint32_t msg) {
	if (powerTapMsgKind(msg) == PowerTapMsg_Taps) s->latest = powerTapMsgPayload(msg);
	else if (powerTapMsgKind(msg) == PowerTapMsg_Registers) { s->registers = powerTapMsgPayload(msg); s->haveRegisters = 1; }
}
// The main loop: the taps that arrived since the last call. A count the ARM9
// missed is carried by the next one (counts, not events); taps taken while the
// menu cannot answer (starting up, launching, lid shut) are simply dropped by
// the caller.
static inline uint32_t powerTapArm9Take(PowerTapArm9 *s) {
	const uint32_t now = s->latest;
	const uint32_t n = (now - s->taken) & POWER_TAP_PAYLOAD_MASK;
	s->taken = now;
	return n;
}

#ifdef __cplusplus
}
#endif
