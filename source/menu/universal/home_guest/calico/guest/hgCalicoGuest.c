// Calico guest mode: the members whose code only talks to the menu's own ARM7
// program (PXI, power management, the block device, sound) or reads the ARM7
// transfer region. During Home the ARM7 is nds-bootstrap's (study W7) and the
// PXI FIFO and IPC sync belong to the paused game, so a guest link replaces
// these archive members whole with the answers below. New code, not vendored
// (written against Calico's public headers); the upstream members are
// libcalico_ds9.a(pxi.o, pm.o, pm_arm9.o, blk.o, dldi_stub.o, sound.o).
//
// Every call answers "not available here" at once: nothing waits for an ARM7
// that will never answer, nothing touches IPC/FIFO registers, nothing blocks.
// tools/home-guest/guest_image_check.py fails the guest build if any of the
// upstream members is still pulled from the archive.
#include <calico/types.h>
#include <calico/system/mailbox.h>
#include <calico/nds/pxi.h>
#include <calico/nds/pm.h>
#include <calico/nds/arm9/sound.h>
#include <calico/dev/blk.h>
#include <calico/dev/dldi.h>

// ---------------------------------------------------------------------------
// PXI (pxi.o): there is no peer. Sends are dropped and counted, waits return.
// ---------------------------------------------------------------------------
volatile u32 __hg_pxi_dropped;

void pxiWaitForPing(void) {}
void pxiSetHandler(PxiChannel ch, PxiHandlerFn fn, void* user) { (void)ch; (void)fn; (void)user; }
void pxiSetMailbox(PxiChannel ch, struct Mailbox* mb) { (void)ch; (void)mb; }
void pxiWaitRemote(PxiChannel ch) { (void)ch; }
void pxiSendPacket(u32 packet) { (void)packet; __hg_pxi_dropped++; }
void pxiSendExtPacket(u32 packet, const u32* data) { (void)packet; (void)data; __hg_pxi_dropped++; }
void pxiBeginReceive(PxiChannel ch) { (void)ch; }
u32 pxiEndReceive(PxiChannel ch) { (void)ch; return PXI_NO_REPLY; }

// ---------------------------------------------------------------------------
// Power management (pm.o, pm_arm9.o). Leaving Home is the guest's own exit
// (hgExit); POWER, lid and sleep are the supervisor's and the service's.
// ---------------------------------------------------------------------------
static bool s_sleepAllowed = true;

void pmInit(void) {}
void pmAddEventHandler(PmEventCookie* cookie, PmEventFn handler, void* user) { (void)cookie; (void)handler; (void)user; }
void pmRemoveEventHandler(PmEventCookie* cookie) { (void)cookie; }
bool pmShouldReset(void) { return false; }
void pmPrepareToReset(void) {}
bool pmIsSleepAllowed(void) { return s_sleepAllowed; }
void pmSetSleepAllowed(bool allowed) { s_sleepAllowed = allowed; }
void pmEnterSleep(void) {}
bool pmHasResetJumpTarget(void) { return false; }
void pmClearResetJumpTarget(void) {}
bool pmMainLoop(void) { return true; }

// ABI 2.0 has no battery status: report full and not charging, the state
// that shows no warning. (The service's status word arrives in a later minor.)
unsigned pmGetBatteryState(void) { return 15; }
void pmSetPowerLed(PmLedMode mode) { (void)mode; }
void pmMicSetAmp(bool enable, unsigned gain) { (void)enable; (void)gain; }
bool pmReadNvram(void* data, u32 addr, u32 len) { (void)data; (void)addr; (void)len; return false; }
bool scfgSetMcPower(bool on) { (void)on; return false; }

// ---------------------------------------------------------------------------
// Block devices (blk.o, dldi_stub.o): none. SD reaches a guest through the
// Home service's sector mailbox (boot->sdMailbox, a later ABI minor), which
// the menu's own my_sd.c layer talks to, never Calico's blkDev.
// ---------------------------------------------------------------------------
void blkInit(void) {}
void blkSetDevCallback(BlkDevCallbackFn fn) { (void)fn; }
bool blkDevIsPresent(BlkDevice dev) { (void)dev; return false; }
bool blkDevInit(BlkDevice dev) { (void)dev; return false; }
u32 blkDevGetSectorCount(BlkDevice dev) { (void)dev; return 0; }
bool blkDevReadSectors(BlkDevice dev, void* buffer, u32 first_sector, u32 num_sectors)
{
	(void)dev; (void)buffer; (void)first_sector; (void)num_sectors;
	return false;
}
bool blkDevWriteSectors(BlkDevice dev, const void* buffer, u32 first_sector, u32 num_sectors)
{
	(void)dev; (void)buffer; (void)first_sector; (void)num_sectors;
	return false;
}
bool dldiDumpInternal(void* buffer) { (void)buffer; return false; }

// ---------------------------------------------------------------------------
// Sound (sound.o): the paused game owns the sound hardware; Home audio is the
// ARM9 mixer and ARM7 stream of a later stage (study 4e). Silent until then.
// ---------------------------------------------------------------------------
void soundInit(void) {}
void soundSynchronize(void) {}
void soundSetPower(bool enable) { (void)enable; }
void soundSetAutoUpdate(bool enable) { (void)enable; }
unsigned soundGetActiveChannels(void) { return 0; }
void soundSetMixerVolume(unsigned vol) { (void)vol; }
void soundSetMixerConfigDirect(unsigned config) { (void)config; }
void soundSetMixerSleep(bool enable) { (void)enable; }
void soundPreparePcm(unsigned ch, unsigned vol, unsigned pan, unsigned timer, SoundMode mode,
	SoundFmt fmt, const void* sad, unsigned pnt, unsigned len)
{
	(void)ch; (void)vol; (void)pan; (void)timer; (void)mode; (void)fmt; (void)sad; (void)pnt; (void)len;
}
void soundPreparePsg(unsigned ch, unsigned vol, unsigned pan, unsigned timer, SoundDuty duty)
{
	(void)ch; (void)vol; (void)pan; (void)timer; (void)duty;
}
void soundPrepareCapDirect(unsigned cap, unsigned config, void* dad, unsigned len)
{
	(void)cap; (void)config; (void)dad; (void)len;
}
void soundStart(u32 mask) { (void)mask; }
void soundStop(u32 mask) { (void)mask; }
void soundChSetVolume(unsigned ch, unsigned vol) { (void)ch; (void)vol; }
void soundChSetPan(unsigned ch, unsigned pan) { (void)ch; (void)pan; }
void soundChSetTimer(unsigned ch, unsigned timer) { (void)ch; (void)timer; }
void soundChSetDuty(unsigned ch, SoundDuty duty) { (void)ch; (void)duty; }

// ---------------------------------------------------------------------------
// Wireless manager (wlmgr.o): the status bar asks for the Wi-Fi state and signal.
// Wi-Fi is the paused game's radio, and a guest has none (study L2): stopped,
// no signal. Linking the upstream member would pull the packet heap and the
// cross-CPU mutex (netbuf.o, smutex.32.o) with it.
// ---------------------------------------------------------------------------
#include <calico/nds/wlmgr.h>

WlMgrState wlmgrGetState(void) { return WlMgrState_Stopped; }
unsigned wlmgrGetRssi(void) { return 0; }
