// Fixed addresses the menu uses, and what a Home guest build does instead.
//
// A Home guest is this menu running while a DS game is paused
// (STUDY-A-MENU-AS-HOME.md, guest Home; homeGuestAbi.h ABI 2.0). The paused
// game's 4 MiB (0x02000000-0x023FFFFF) and the top 16 KiB (0x02FFC000-0x02FFFFFF)
// are no-access during Home, the GBA slot and the ARM7's memory are the game's,
// and the arena the guest runs from is read-only. Every place the menu used a
// fixed address there takes one of these forms (docs: universal/home_guest/README.md):
//
//   HG_RELOC(addr)            a READ the guest still needs: the DSi user settings
//   PersonalData              at 0x02000400, the NVRAM user settings at 0x02FFFC80
//                             (libnds' PersonalData) and the words at 0x02003000,
//                             0x02FFE1A0 and 0x02FFFDF0. In a guest it reads the
//                             runtime's copy (__hg_fixed), filled at entry from the
//                             boot block; in the normal build it is exactly (addr).
//   HG_GUEST_VALUE(e, v)      a probe of hardware the paused game owns (the Slot-2
//                             marker, the Memory Expansion Pak): e in the normal
//                             build, the guest's answer v in a guest (the
//                             "absent" answer, or the copy's own, as for
//                             HG_TWL_SETTINGS_CAPTURED).
//   HG_GUEST_UNREACHABLE();   the first statement of a launch, reset or hand-off
//                             path (Home launches through the supervisor): nothing
//                             in the normal build; in a guest it leaves Home with
//                             HG_FAULT_UNREACHABLE, so the fixed-address writes
//                             after it are dead code the compiler drops.
//   HG_GUEST_SKIP();          the first statement of a function that only drives
//   HG_GUEST_SKIP_RETURN(v);  hardware the paused game owns (Slot-2 modes, the SD
//                             mailbox of the menu's own ARM7): nothing in the normal
//                             build; in a guest the function returns at once (v).
//   HG_NOT_IN_GUEST(stmt)     one statement a guest does not run (a boot-chain flag,
//                             a wait for the menu's own ARM7): stmt in the normal
//                             build, nothing in a guest.
//   #ifndef HOME_GUEST        whole blocks a guest never compiles.
//
// In the normal build every form expands to the tokens that were there before,
// so the normal menu compiles to the same bytes. Enforced twice:
// tools/home-guest/guest_image_check.py fails the guest build when any fixed
// address is left in the image, and tools/host-tests/home_guest_fixed_test.py
// fails when a guest-built source line uses one outside these forms.
#pragma once

#ifdef HOME_GUEST
#include <stdint.h>
#include "homeGuestAbi.h"

// The copies, laid out like the memory they replace.
typedef struct HgFixedCopy {
	uint8_t  twlSettings[0x100]; // 0x02000400-0x020004FF: the launcher's DSi user settings
	uint8_t  personalData[0x70]; // 0x02FFFC80-0x02FFFCEF: NVRAM user settings (PersonalData)
	uint32_t backlightLevel;     // 0x02003000
	uint32_t twlHeaderMbk;       // 0x02FFE1A0: the menu's own DSi-header MBK word
	uint32_t twlScfgBackup;      // 0x02FFFDF0: 0 means the ARM7 SCFG is locked
	uint32_t valid;              // HGA_FIXED_* bits the supervisor marked valid
} HgFixedCopy;

#ifdef __cplusplus
extern "C" {
#endif
extern HgFixedCopy __hg_fixed;
uintptr_t hgRelocateFixedSlow(uintptr_t addr);               // no copy: leaves Home (HG_FAULT_FIXED_ADDR)
__attribute__((noreturn)) void hgGuestUnreachable(unsigned line); // leaves Home (HG_FAULT_UNREACHABLE)
#ifdef __cplusplus
}
#endif

// A constant address folds to one field. An address with no copy keeps its
// literal in the image (the argument of the slow path), so the image check
// still sees it and fails the build.
static inline __attribute__((always_inline)) uintptr_t hgRelocateFixed(uintptr_t a)
{
	if (a >= 0x02000400u && a < 0x02000500u)
		return (uintptr_t)__hg_fixed.twlSettings + (a - 0x02000400u);
	if (a >= 0x02FFFC80u && a < 0x02FFFCF0u)
		return (uintptr_t)__hg_fixed.personalData + (a - 0x02FFFC80u);
	if (a == 0x02003000u)
		return (uintptr_t)&__hg_fixed.backlightLevel;
	if (a == 0x02FFE1A0u)
		return (uintptr_t)&__hg_fixed.twlHeaderMbk;
	if (a == 0x02FFFDF0u)
		return (uintptr_t)&__hg_fixed.twlScfgBackup;
	return hgRelocateFixedSlow(a);
}

#define HG_RELOC(addr)           (hgRelocateFixed((uintptr_t)(addr)))
#define HG_PERSONAL_DATA         ((PERSONAL_DATA *)HG_RELOC(0x02FFFC80))
#define HG_GUEST_VALUE(e, v)     (v)
#define HG_GUEST_UNREACHABLE()   hgGuestUnreachable(__LINE__)
#define HG_GUEST_SKIP()          return
#define HG_GUEST_SKIP_RETURN(v)  return (v)
#define HG_NOT_IN_GUEST(stmt)    ((void)0)
// What needs the card written: v while a game is held, e once it is closed (HOME_WRITES, and a loader that says so: hgSdMayWrite()).
#if HOME_WRITES
#include <stdbool.h>
#ifdef __cplusplus
extern "C"
#endif
bool hgSdMayWrite(void);
#define HG_WRITE_VALUE(e, v)     (hgSdMayWrite() ? (e) : (v))
#define HG_IF_WRITES(stmt)       do { if (hgSdMayWrite()) { stmt; } } while (0)
#define HG_UNWRITTEN_RETURN(v)   do { if (!hgSdMayWrite()) return (v); } while (0)
#define HG_UNWRITTEN_SKIP()      do { if (!hgSdMayWrite()) return; } while (0)
#else
#define HG_WRITE_VALUE(e, v)     (v)
#define HG_IF_WRITES(stmt)       ((void)0)
#define HG_UNWRITTEN_RETURN(v)   return (v)
#define HG_UNWRITTEN_SKIP()      return
#endif

// mainAll.cpp asks dsiFeatures() whether a DSi launcher can have left its user
// settings at 0x02000400, then checks the bytes. In a guest the loader captured
// them at boot (boot->dsiSettings) or did not: the same bytes are then checked
// in the copy, so Home shows the language, colour, name and region the menu
// shows outside Home.
#define HG_TWL_SETTINGS_CAPTURED ((__hg_fixed.valid & HGA_FIXED_DSI_SETTINGS) != 0)

// The status word the menu's own ARM7 sends at start-up (arm7status.h, after
// >> INIT_OFF). No such ARM7 runs during Home; Home only exists on a DSi:
// regulable backlight (bit 0), SD/MMC enabled (bit 1), DSi sound (bit 2), not a
// DS Phat (bit 3 clear), I2C fine (bit 4 clear).
#define HG_GUEST_ARM7_STATUS     0x7u

// libnds' PersonalData is the fixed address 0x02FFFC80. A guest build includes
// this header before anything else (-include in the guest CFLAGS), so the libnds
// definition is replaced here and its include guard keeps it from coming back.
#ifndef HG_HOST_TEST
#ifdef __cplusplus
extern "C" {   // as <nds.h> includes it: libnds' system.h has no linkage guard of its own
#endif
#include <nds/system.h>
#ifdef __cplusplus
}
#endif
#undef PersonalData
#define PersonalData HG_PERSONAL_DATA
#endif

#else

#define HG_RELOC(addr)           (addr)
#define HG_PERSONAL_DATA         PersonalData
#define HG_GUEST_VALUE(e, v)     (e)
#define HG_GUEST_UNREACHABLE()
#define HG_GUEST_SKIP()
#define HG_GUEST_SKIP_RETURN(v)
#define HG_NOT_IN_GUEST(stmt)    stmt
#define HG_WRITE_VALUE(e, v)     (e)
#define HG_IF_WRITES(stmt)       stmt
#define HG_UNWRITTEN_RETURN(v)
#define HG_UNWRITTEN_SKIP()

#endif
