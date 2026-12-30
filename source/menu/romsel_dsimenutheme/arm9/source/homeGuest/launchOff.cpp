// Home guest variant, lever L3 (STUDY-A-MENU-AS-HOME.md sections 4g and 7).
//
// While a game is paused the menu cannot launch anything itself: its loaders
// end in resetARM7/swiSoftReset over the paused game's memory, and the ARM7
// belongs to nds-bootstrap (study W7). Home launches through the supervisor's
// swap path (nds-bootstrap's SWCH) instead. There is no flashcard either: the
// guest reaches SD only through the Home service.
//
// So the guest build compiles out the 32 KiB DLDI space (my_dldi.s and
// dldi_internal.c), the legacy boot helper (load.bin), both .nds loaders and
// the GBA-slot flashcard drivers, and this file provides their entry points in
// a safe "not available here" state:
//  - the loaders return an error, which every caller already handles as a
//    failed launch;
//  - io_dldi_data / dldiGetInternal() describe an empty interface (no name,
//    no features, startup fails), so a mount attempt fails cleanly instead of
//    reading through NULL (a data abort on this toolchain);
//  - the GBA-slot helpers do nothing.
#if defined(HOME_GUEST) && HOME_GUEST_NO_FLASHCARD
#include <nds.h>
#include "common/dldiInternal.h"
#include "common/nds_loader_arm9.h"
#include "common/nds_bootstrap_loader.h"
#include "io_sc_common.h"
#include "io_m3_common.h"
#include "io_g6_common.h"
#include "exptools.h"

namespace {
bool noMedium(void) { return false; }
bool noRead(sec_t, sec_t, void *) { return false; }
bool noWrite(sec_t, sec_t, const void *) { return false; }
const DLDI_INTERFACE s_noDldi = [] {
	DLDI_INTERFACE d = {};
	d.disc.startup = noMedium;
	d.disc.isInserted = noMedium;
	d.disc.readSectors = noRead;
	d.disc.writeSectors = noWrite;
	d.disc.clearStatus = noMedium;
	d.disc.shutdown = noMedium;
	return d;
}();
// Distinct from any error the real loaders return (1..3 in nds_loader_arm9.c).
constexpr int kLaunchNotAvailableInHome = 100;
} // namespace

extern "C" {
const DLDI_INTERFACE *io_dldi_data = &s_noDldi;
const DISC_INTERFACE *dldiGetInternal(void) { return &s_noDldi.disc; }

int runNdsFile(const char *, int, const char **, bool, bool, bool, bool, bool, bool, bool, int) {
	return kLaunchNotAvailableInHome;
}
int bootstrapHbRunNdsFile(const char *, const char *, const char *, const char *, u32, const char *, const char *, u32,
                          int, bool, int, const char **, int, int, bool, bool, int, bool, bool) {
	return kLaunchNotAvailableInHome;
}
void bootstrapHbRunPrep(int) {}
// The guest never hands the console over, so there are no start-up keys to protect.
void launchWaitForKeysUp(void) {}

void _SC_changeMode(u8) {}
void _M3_changeMode(u32) {}
void _G6_SelectOperation(u16) {}
}

void cExpansion::OpenNorWrite(void) {}
void cExpansion::CloseNorWrite(void) {}
void cExpansion::SetRompage(u16) {}
void cExpansion::SetRampage(u16 page) { iRamPage = page; }
u16 cExpansion::Rampage(void) { return iRamPage; }
void cExpansion::SetSerialMode(void) {}
void cExpansion::SetShake(u16) {}
void cExpansion::EnableBrowser(void) {}
void cExpansion::WritePSRAM(u32, const u8 *, u32) {}
void cExpansion::WriteSram(uint32, const u8 *, uint32) {}
void cExpansion::ReadSram(uint32, u8 *data, uint32 size) { memset(data, 0xFF, size); }
void cExpansion::SoftReset(void) {}
void cExpansion::Block_Erase(u32) {}
void cExpansion::WriteNorFlash(u32, const u8 *, u32) {}
void cExpansion::ReadNorFlashID(void) { iId = 0; }
void cExpansion::ChipReset(void) {}
#endif
