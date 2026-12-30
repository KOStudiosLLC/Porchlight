// Modern-toolchain note: nds/arm7/input.h and nds/arm7/touch.h are both
// gone from modern libnds (confirmed absent from the installed headers,
// not merely renamed). What this file actually needs from them still
// exists, just relocated: REG_KEYXY moved into nds/arm7/serial.h, and the
// touch API is now the core-agnostic nds/touch.h (a thin typedef over
// calico/nds/touch.h's real TouchData/touchRead - my_touch.c's own fix
// has the fuller rationale).
#include <nds/arm7/serial.h>
#include <nds/touch.h>
#include <nds/system.h>

#include <nds/ndstypes.h>

// my_inputGetAndSend() used to relay REG_KEYXY plus a touch sample (from
// my_touchReadXY()/my_touchPenDown(), this project's own codec-chip-aware
// touch reading in my_touch.c) to ARM9 via fifoSendDatamsg(FIFO_SYSTEM,
// ...) using the classic FifoMessage union's SystemInput member. Real
// investigation, not a guess at either half of this removal:
//
// - FifoMessage (the type itself, not just the transport functions) is
//   confirmed gone from modern libnds - grepped nds/ipc.h and nds/
//   system.h directly, neither defines it, and this project never
//   defined its own copy either.
// - Even if that type were rebuilt, this exact send would have nowhere
//   real to arrive: confirmed via a whole-project grep that NOTHING
//   anywhere in this codebase (ARM9 side) ever registered a receive
//   handler for FIFO_SYSTEM. The classic architecture's ARM9-side
//   consumer of this exact channel/message was stock libnds's own
//   internal key-state handler (feeding keysCurrent()) - gone from
//   modern libnds along with the rest of the classic FIFO subsystem, so
//   this send never had a reachable receiver in this port to begin with.
//
// The real modern replacement is Calico's own native touch/keypad relay
// (calico/nds/touch.h's touchStartServer(), calico/nds/keypad.h) - ARM9's
// standard scanKeys()/keysHeld() already report KEY_TOUCH and read touch
// position through it directly (confirmed: the physical probe in this
// same packet already relies on exactly this, with no custom relay of
// its own, and it works). That relay needs to be started explicitly on
// THIS project's own custom ARM7 core (arm7/source/main.c now calls
// touchStartServer(80, 0x10) - see that file), since - unlike the probe,
// which links no custom ARM7 code at all and gets it for free from
// Calico's own stock ds7_maine.elf default core - this project ships its
// own ARM7 binary, which never had a reason to start that server before.
//
// CORRECTED in v32: "touch/keypad relay" above was one relay too few.
// touchStartServer() covers touch ONLY; the extended keys this file used
// to relay by hand - X, Y and the lid hinge, which live in REG_KEYXY /
// REG_RCNT_EXT where only ARM7 can read them - have their own separate
// server, keypadStartExtServer(), which this port never started, so
// keysHeld() on ARM9 reported none of them. arm7/source/main.c now starts
// it too; see that call site for the stock-order and non-collision
// evidence.
//
// The library's server reads the pen on either way, through the codec too when the chip is in DSi mode (as a console's start
// leaves it), if my_touchInit() has set it up: my_touch.c.
void my_inputGetAndSend(void) {
}
