// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/dldiInternal.h"
#include <nds/disc_io.h>
// DEVICE_TYPE_DSI_SD (old libnds's nds/disc_io.h) is gone from modern
// libnds (confirmed absent) - it was purely a cosmetic fourCC identifier
// tag for this DISC_INTERFACE's own ioType field, never consumed
// elsewhere in this project (confirmed by grep). Restored with its exact
// original value (traced to libnds 1.8.3's own disc_io.h source).
#define DEVICE_TYPE_DSI_SD (('_') | ('S' << 8) | ('D' << 16) | ('_' << 24))
#include "common/legacyFifoCompat.h"
// The request protocol this driver's doorbell now uses - what it is, why the
// old one re-ran commands, and which words it claims: see that header.
#include "common/sdMailbox.h"
// SDMMC_ASYNC_ARM / SDMMC_ASYNC_KICK, taken from the one place that defines
// them. It is on the ARM9 include path (arm9/Makefile:26).
#include "my_sdmmc_async.h"
#include "common/homeGuestFixed.h"
#include <nds/ipc.h>
#include <nds/interrupts.h>
#include <nds/bios.h>
#include <nds/system.h>
#include <nds/memory.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/dldi.h>
// For the stop below, and for nothing else. Same three the project's own
// fatal paths already use (universal/arm9/source/my_gurumeditation.c:29-34,
// mainAll.cpp's "FAT init failed!"): a console on the sub screen, iprintf,
// and the no$ debug channel.
#include <nds/arm9/console.h>
#include <nds/debug.h>
#include <stdio.h>
// Modern-toolchain fix: this file's own 0x0CFFFA00 legacy shared-RAM-
// alias probe below (real, pre-existing code, unmodified) needs the
// same real SDK MPU API already applied to systemdetails.cpp's WRAM-B
// probe - see that fix's own comment for the full crt0SetupMPU()
// evidence chain. Not repeated here beyond what's needed to explain
// this specific region.
#include <calico/arm/mpu.h>
#include <calico/nds/mm.h>

vu32* sharedAddr = (vu32*)HG_GUEST_VALUE(0x02FFFA00, 0);

#ifdef HOME_GUEST
// Home guest (ABI 2.2): the menu's own ARM7 does not run during Home; SD sectors
// come from nds-bootstrap's ARM7 Home service instead (universal/home_guest/
// runtime/hgSd.c), read-only. The disc interface below calls it first thing.
bool hgSdAvailable(void);
bool hgSdReadSectors(u32 sector, u32 count, void *buffer);
bool hgSdWriteSectors(u32 sector, u32 count, const void *buffer);
void homeSoundCardHook(void) __attribute__((weak));
#endif

// How many requests this core has published. With the protocol working this
// matches the ARM7's own executed count (give or take the one in flight); any
// standing gap means a request was dropped or run twice, which is exactly what
// this change exists to prevent.
u32 my_sdio_mailboxRequests = 0;

// There is one mailbox and one set of parameter words, so only one caller may
// have a request outstanding at a time. Every path below is believed to run on
// the main thread only - the two ARM9 interrupt handlers do no card work, and
// Calico's wireless threads never touch the filesystem - but that is an
// argument about today's callers, not a property of the code, so ownership is
// a real test-and-set rather than a counter that only reports violations.
// Without it a second publisher could overwrite a request the ARM7 had not yet
// claimed, and the first caller would then be handed the second caller's result.
u32 my_sdio_mailboxOverlaps = 0;    // times a caller found the mailbox already owned
u32 my_sdio_mailboxRefusals = 0;    // times a caller gave up waiting for ownership
static bool sdMailboxOwned = false;

// The test and the set are one step against this core's interrupts, and on this
// platform masking interrupts also prevents a thread switch (the scheduler runs
// off the interrupt tail and nothing here blocks), so no second caller can slip
// between them.
static bool sdMailboxTryClaim(void) {
	int oldIme = enterCriticalSection();
	const bool got = !sdMailboxOwned;
	if (got) sdMailboxOwned = true;
	leaveCriticalSection(oldIme);
	return got;
}

static void sdMailboxRelease(void) {
	int oldIme = enterCriticalSection();
	sdMailboxOwned = false;
	leaveCriticalSection(oldIme);
}

// swiDelay(100) is about 6us, so these are roughly 0.6s to get the mailbox and
// 3s for one completion pass - both far beyond any real transfer, which is the
// point: they are here to turn a wedge into a reported failure, not to cut a
// slow card short. Four re-rings put the permanent stop at about 15 seconds.
#define SDMB_CLAIM_SPINS 100000
#define SDMB_WAIT_SPINS  500000
#define SDMB_RERINGS     4

// Wait for the mailbox, counting and refusing rather than publishing over a
// request that is still live.
static bool sdMailboxAcquire(void) {
	if (sdMailboxTryClaim()) return true;
	my_sdio_mailboxOverlaps++;
	for (u32 spins = 0; spins < SDMB_CLAIM_SPINS; spins++) {
		swiDelay(100);
		if (sdMailboxTryClaim()) return true;
	}
	my_sdio_mailboxRefusals++;
	return false;
}

u32 my_sdio_mailboxTimeouts = 0;    // completion passes that ran out of time
u32 my_sdio_mailboxRerings = 0;     // of those, ones that re-rang and kept waiting
u32 my_sdio_mailboxFatal = 0;       // set just before the driver stops for good

// Kept so the operator's log line does not change shape, and kept at zero on
// purpose. This driver can no longer take a request back (see sdMailbox.h), so
// there is no "retracted" case and no separate "stalled" case any more: a
// completion wait either completes or ends in the stop below.
u32 my_sdio_mailboxRetracted = 0;   // always 0 - retracting is gone
u32 my_sdio_mailboxStalled = 0;     // always 0 - there is one wait, not two

// Non-zero when we are on the plain mapping instead of the uncached 0x0CFFFA00
// mirror, and therefore have to maintain both cache lines by hand. Read by
// sdMailboxRing() in sdMailbox.h and by the log line.
u32 sdMailboxArm9Cached = 0;

// The ARM7's own words. They are the second cache line of the block and the ARM7
// is their only writer, so invalidating them can never discard an ARM9 write.
static void sdMailboxInvalidateArm7Words(void) {
	if (sdMailboxArm9Cached)
		DC_InvalidateRange((void *)&sharedAddr[SDMB_ARM7_LINE2_WORD], SDMB_ARM7_LINE2_BYTES);
}

// Word 3 is ARM7-written but sits in the ARM9's line, so it needs the same
// treatment - and it is safe to give it, because every publish ends by flushing
// that line and this core writes nothing into it again until the next publish.
// There is therefore no ARM9 write for this to discard. Proof by enumeration of
// every writer of words 0..7: words 0/1/2/3 and the request word are written
// only inside the publish blocks below, the tag lives in the ARM9's own BSS, and
// words 5..7 have no writer at all.
static u32 sdMailboxResultWord(void) {
	if (sdMailboxArm9Cached)
		DC_InvalidateRange((void *)&sharedAddr[SDMB_ARM9_LINE1_WORD], SDMB_ARM9_LINE1_BYTES);
	return sharedAddr[SDMB_WORD_RESULT];
}

// What the other processor's half of the driver says of itself. In Home that half is not there and sharedAddr is no place: it has run
// nothing and holds nothing. (Asked by the menu's log, which Home writes since it may write to the card.)
static u32 arm7Says(u32 word) {
#ifdef HOME_GUEST
	return word == SDMB_WORD_ASYNC ? SDMB_ASYNC_DISOWNED : 0;
#else
	sdMailboxInvalidateArm7Words(); return sharedAddr[word];
#endif
}
u32 my_sdio_arm7Executed(void) { return arm7Says(SDMB_WORD_EXECUTED); }
u32 my_sdio_arm7Ignored(void)  { return arm7Says(SDMB_WORD_IGNORED); }
u32 my_sdio_arm7LastRequest(void) { return arm7Says(SDMB_WORD_LASTREQ); }
u32 my_sdio_arm7AsyncState(void)  { return arm7Says(SDMB_WORD_ASYNC); }

// True while the ARM7 still holds the async engine's mailbox - i.e. while that ARM9 memory
// must not be reused or handed to another program. Exposed as a plain answer so callers do
// not need the word's encoding.
bool my_sdio_arm7HoldsAsyncMailbox(void) {
	return my_sdio_arm7AsyncState() != SDMB_ASYNC_DISOWNED;
}

// The end of the road. Reached only when the ARM7 has not answered a request
// after every re-ring, which means it is wedged or gone. It does not return, and
// that is the point: returning is the only way a buffer the ARM7 may still be
// writing gets back to the filesystem, and there is no way from this core to
// prove it is not writing. So the driver stops instead, and says why.
//
// What this may touch, and why each is safe with the other processor wedged:
//   * the counters below - plain words in this core's own BSS;
//   * nocashMessage - one store to an unmapped I/O address that real hardware
//     ignores and an emulator prints. Already used elsewhere in this build;
//   * the two brightness registers and consoleDemoInit/iprintf - the ARM9's own
//     video hardware and a static console. No allocation, no file, no card, and
//     nothing that waits on the ARM7. This is the same screen the project's own
//     guru-meditation handler and its "FAT init failed!" path already use, and
//     that handler is known to render in this build from a captured fault;
//   * ARM9 interrupts are masked first, so this core's own vblank work cannot
//     paint over the message afterwards. swiDelay does not need them.
// It reads the request word once, for the message only. Nothing is decided on
// that read - by now there is nothing left to decide.
static void sdMailboxStop(u32 tag, u32 cmd) {
	(void)enterCriticalSection();
	my_sdio_mailboxFatal = 1;

	const u32 resultWord = sdMailboxResultWord();   // also invalidates line 1
	const u32 reqWord    = sharedAddr[SDMB_WORD_REQUEST];
	sdMailboxInvalidateArm7Words();
	const u32 lastReq  = sharedAddr[SDMB_WORD_LASTREQ];
	const u32 executed = sharedAddr[SDMB_WORD_EXECUTED];

	nocashMessage("SD mailbox: the ARM7 stopped answering. Halted to protect the card.\n");

	*(vu16 *)0x0400006C = 1 << 14;      // main screen, no fade
	*(vu16 *)0x0400106C = 1 << 14;      // sub screen, no fade
	consoleDemoInit();
	iprintf("\n The SD card is not safe to use.\n\n");
	iprintf(" The other processor stopped\n answering a card command, so this\n"
	        " menu has stopped rather than risk\n writing in the wrong place.\n\n");
	iprintf(" Nothing has been lost. Turn the\n console off and on again.\n\n");
	iprintf(" cmd %lu  want %08lX  got %08lX\n req %08lX  last %08lX\n ran %lu  rerings %lu\n",
	        (unsigned long)cmd, (unsigned long)tag, (unsigned long)resultWord,
	        (unsigned long)reqWord, (unsigned long)lastReq,
	        (unsigned long)executed, (unsigned long)my_sdio_mailboxRerings);

	for (;;) swiDelay(100);
}

// Wait for the ARM7 to overwrite the completion word.
//
// There is no failure return, and there is no second kind of wait. Testing
// whether the ARM7 "has claimed yet" is worthless across cores - the answer is
// stale the instant it is read - so this does not test it. When a pass runs out
// of time it rings the doorbell again and carries on waiting. Ringing again is
// safe because it writes no memory at all: the ARM7 acts on a doorbell only when
// the request word is live, and it claims by zeroing that word with its own
// interrupts off. So an extra doorbell either starts a request that was already
// fully published - parameters and completion word first, request word last, all
// in one step - or finds the word idle and is counted as ignored. It cannot run
// anything twice and it cannot pair a command with the wrong parameters. What it
// can do is recover a doorbell that was lost, which is a failure mode the old
// give-up path had no answer for at all.
static void sdMailboxAwait(u32 tag, u32 cmd) {
	for (u32 pass = 0; ; pass++) {
		for (u32 spins = 0; spins < SDMB_WAIT_SPINS; spins++) {
			if (sdMailboxResultWord() != tag) return;
			swiDelay(100);
		}
		my_sdio_mailboxTimeouts++;
		if (pass >= SDMB_RERINGS) break;
		my_sdio_mailboxRerings++;
		{
			// The doorbell and nothing else. The request word is not written
			// here, now or ever again after the publish.
			int oldIme = enterCriticalSection();
			IPC_SendSync(cmd);
			leaveCriticalSection(oldIme);
		}
	}
	sdMailboxStop(tag, cmd);
}

// The async card engine's doorbells go through the same protocol, or the ARM7
// would ignore them along with the stray interrupts. They publish and return -
// the engine's own mailbox carries their completion - so they hold ownership
// only for the publication itself.
bool my_sdio_mailboxArm(u32 mailboxAddress) {
	if (!sdMailboxAcquire()) return false;
	sdMailboxRingArg0(sharedAddr, SDMMC_ASYNC_ARM, mailboxAddress);
	my_sdio_mailboxRequests++;
	sdMailboxRelease();
	return true;
}

bool my_sdio_mailboxKick(void) {
	if (!sdMailboxAcquire()) return false;
	sdMailboxRing(sharedAddr, SDMMC_ASYNC_KICK);
	my_sdio_mailboxRequests++;
	sdMailboxRelease();
	return true;
}

//---------------------------------------------------------------------------------
bool my_sdio_Startup() {
#ifdef HOME_GUEST
	return hgSdAvailable();
#else
//---------------------------------------------------------------------------------
	#ifdef SDMMC_USE_FIFO
	fifoSendValue32(FIFO_SDMMC,SDMMC_HAVE_SD);
	while(!fifoCheckValue32(FIFO_SDMMC));
	int result = fifoGetValue32(FIFO_SDMMC);

	if(result==0) return false;

	fifoSendValue32(FIFO_SDMMC,SDMMC_SD_START);

	fifoWaitValue32(FIFO_SDMMC);

	result = fifoGetValue32(FIFO_SDMMC);
	#else
	// Modern-toolchain fix (lead-flagged Data Abort, corrected fixture:
	// native-sdk-331cb717-20260917, raw fault PC resolving here, r3
	// holding this exact 0x0CFFFA00 address). Same real gap as the
	// WRAM-B probe, a second legacy memory alias Calico's default MPU
	// table (source/nds/arm9/mpu_setup.crt0.s, already verified) does
	// not cover: 0x0C000000+ is calico/nds/mm.h's own real
	// MM_MAINRAM2_TWL - a second, TWL-mode-only bus alias of main RAM,
	// distinct from Region1's own MM_MAINRAM (0x02000000) mapping and
	// not covered by any of Calico's 8 default regions (confirmed by
	// address-range arithmetic, same method as the WRAM-B fix). This
	// project is a port from legacy libnds, whose own MPU table
	// evidently covered this alias too; Calico's modern default table
	// has no built-in reason to. Claims the previously-unused Region3
	// (Region2 is already claimed by the WRAM-B fix) as a 16MB region at
	// MM_MAINRAM2_TWL - not an arbitrary "blind broad" size: it exactly
	// matches CP15_PU_16M, the same size Region1 itself already uses for
	// real Main RAM at this project's own confirmed is_twl=true runtime
	// (crt0SetupMPU(is_twl)'s own r0!=0 branch, traced earlier), so this
	// grants exactly as much of the alias as the real primary mapping
	// already grants of the non-aliased original, nothing more. Real,
	// documented CP15_PU_PERM_RW (same as Region1/4/5, not a new
	// pattern). No cache/write-buffer enable, for the same reason as the
	// WRAM-B fix: sharedAddr[] below is live ARM9<->ARM7 IPC memory this
	// same function polls (`while (sharedAddr[3] == ...) swiDelay(100);`
	// a few lines down) - caching it would break that handshake by
	// letting ARM9 read back its own stale cached view instead of
	// ARM7's real write. No global MPU disable, no MBK writes, no
	// SDIO-replacement rewrite (calico/dev/blk.h's real BlkDevice_TwlSdCard
	// API is a genuine, real, documented modern replacement for this
	// entire hand-rolled shared-memory SD driver - flagged for the lead
	// to weigh separately; swapping this project's whole SD/DLDI/libfat
	// stack onto it is a far larger change than "smallest fix" and was
	// not attempted here).
	armMpuSetRegionAddrSize(3, MM_MAINRAM2_TWL, CP15_PU_16M);
	armMpuSetRegionDataPerm(3, CP15_PU_PERM_RW);
	// WITHDRAWN (native-sdk-sd-protocol-fix-20260917's own "protocol
	// mismatch" fix, previously here, removed the redirect below on the
	// theory that ARM7's hardcoded 0x02FFFA00 literals could never see
	// data ARM9 wrote via this 0x0CFFFA00 alias. That theory does not
	// survive independent verification and is retracted, not silently
	// dropped: BlocksDS's own real memory-map documentation (fetched
	// directly) confirms 0x0C000000 is a genuine hardware mirror of the
	// exact same physical main RAM as 0x02000000, and that its whole
	// purpose is to be an UNCACHED window onto that same memory
	// precisely for cases like this - "we can use the MPU to enable
	// accesses to one of the mirrors as cached memory, and to a
	// different mirror as uncached memory." ARM7 has no data cache at
	// all, so its own 0x02FFFA00 literals see whatever physical RAM
	// currently holds regardless of which mirror ARM9 used to write it;
	// the redirect below was very likely correct, working-as-intended
	// legacy behavior, not a bug. Restored unmodified. The real cause of
	// the SDRD hang in native-sdk-4936fdd9-20260917 is not yet
	// established - ARM7's own reported state in that fixture may or may
	// not be valid (flagged for independent verification, not attributed
	// here) and no further change is being guessed at pending that.
	*(vu32*)0x0CFFFA00 = 0x54534554;
	if (*(vu32*)0x0CFFFA00 == 0x54534554) {
		sharedAddr = (vu32*)0x0CFFFA00;
	}

	// Which mapping we ended up on decides whether the ARM7's own words have to
	// be invalidated before they are read. The mirror above is uncached by
	// construction (see the MPU note); the plain mapping's cacheability is not
	// established anywhere, so assume it is cached and maintain it.
	sdMailboxArm9Cached = (sharedAddr != (vu32*)0x0CFFFA00) ? 1u : 0u;

	int result = 0;

	if (sharedAddr[1] == 0x49444C44) {
		sharedAddr[0] = (u32)io_dldi_data;
		sysSetCardOwner(BUS_OWNER_ARM7);
	} else {
		if (!sdMailboxAcquire()) return false;
		{
			int oldIme = enterCriticalSection();
			sharedAddr[3] = 0x56484453;
			sdMailboxRing(sharedAddr, 0);
			leaveCriticalSection(oldIme);
		}
		my_sdio_mailboxRequests++;
		sdMailboxAwait(0x56484453, 0);
		result = (int)sharedAddr[3];
		sdMailboxRelease();

		if (result==0) return false;
	}

	if (!sdMailboxAcquire()) return false;
	{
		int oldIme = enterCriticalSection();
		sharedAddr[3] = 0x54534453;
		sdMailboxRing(sharedAddr, 1);
		leaveCriticalSection(oldIme);
	}
	my_sdio_mailboxRequests++;
	sdMailboxAwait(0x54534453, 1);
	result = (int)sharedAddr[3];
	sdMailboxRelease();
	#endif

	return result == 0;
#endif
}

//---------------------------------------------------------------------------------
bool my_sdio_IsInserted() {
//---------------------------------------------------------------------------------
#ifdef HOME_GUEST
	return hgSdAvailable();
#endif
	#ifdef SDMMC_USE_FIFO
	fifoSendValue32(FIFO_SDMMC,SDMMC_SD_IS_INSERTED);

	fifoWaitValue32(FIFO_SDMMC);

	int result = fifoGetValue32(FIFO_SDMMC);
	#else
	if (!sdMailboxAcquire()) return false;
	{
		int oldIme = enterCriticalSection();
		sharedAddr[3] = 0x4E494453;
		sdMailboxRing(sharedAddr, 3);
		leaveCriticalSection(oldIme);
	}
	my_sdio_mailboxRequests++;
	sdMailboxAwait(0x4E494453, 3);
	int result = (int)sharedAddr[3];
	sdMailboxRelease();
	#endif

	return result == 1;
}

// Every sector read anyone asks the ARM7 for, libfat's included. libfat costs one command
// per 4KB page and the direct reader one per chunk, and until these existed the card: line
// could only see its own commands - so the fread control could not be graded at all.
u32 my_sdio_readCalls = 0;
u32 my_sdio_readSectorCount = 0;

//---------------------------------------------------------------------------------
bool my_sdio_ReadSectors(sec_t sector, sec_t numSectors,void* buffer) {
//---------------------------------------------------------------------------------
	my_sdio_readCalls++;
	my_sdio_readSectorCount += numSectors;
#ifdef HOME_GUEST
	// Home's music first (menuHome.cpp): its queue is topped up from inside the card reads that
	// would otherwise keep the main loop from it. Absent in the guest images without the menu.
	if (homeSoundCardHook) homeSoundCardHook();
	return hgSdReadSectors(sector, numSectors, buffer);
#endif

	DC_FlushRange(buffer,numSectors * 512);

	#ifdef SDMMC_USE_FIFO
	FifoMessage msg;

	msg.type = SDMMC_SD_READ_SECTORS;
	msg.sdParams.startsector = sector;
	msg.sdParams.numsectors = numSectors;
	msg.sdParams.buffer = buffer;

	fifoSendDatamsg(FIFO_SDMMC, sizeof(msg), (u8*)&msg);

	fifoWaitValue32(FIFO_SDMMC);

	int result = fifoGetValue32(FIFO_SDMMC);
	#else
	// Parameters, then the request word, then the doorbell - all in one step, so
	// nothing can see a new request carrying the previous command, and nothing
	// else on this core can publish in the middle of it.
	if (!sdMailboxAcquire()) return false;
	{
		int oldIme = enterCriticalSection();
		sharedAddr[0] = sector;
		sharedAddr[1] = numSectors;
		sharedAddr[2] = (vu32)buffer;
		sharedAddr[3] = 0x44524453;
		sdMailboxRing(sharedAddr, 4);
		leaveCriticalSection(oldIme);
	}
	my_sdio_mailboxRequests++;
	// This either returns because the ARM7 answered, or does not return at all.
	// It never hands `buffer` back on a timeout, because the ARM7 might be
	// writing into it and there is no way from this core to know that it is not.
	sdMailboxAwait(0x44524453, 4);
	int result = (int)sharedAddr[3];
	sdMailboxRelease();
	#endif

	return result == 0;
}

//---------------------------------------------------------------------------------
bool my_sdio_WriteSectors(sec_t sector, sec_t numSectors,const void* buffer) {
//---------------------------------------------------------------------------------
#ifdef HOME_GUEST
	return hgSdWriteSectors(sector, numSectors, buffer);   // refused while a game is held
#endif
	DC_FlushRange(buffer,numSectors * 512);

	#ifdef SDMMC_USE_FIFO
	FifoMessage msg;

	msg.type = SDMMC_SD_WRITE_SECTORS;
	msg.sdParams.startsector = sector;
	msg.sdParams.numsectors = numSectors;
	msg.sdParams.buffer = (void*)buffer;
	
	fifoSendDatamsg(FIFO_SDMMC, sizeof(msg), (u8*)&msg);

	fifoWaitValue32(FIFO_SDMMC);

	int result = fifoGetValue32(FIFO_SDMMC);
	#else
	if (!sdMailboxAcquire()) return false;
	{
		int oldIme = enterCriticalSection();
		sharedAddr[0] = sector;
		sharedAddr[1] = numSectors;
		sharedAddr[2] = (vu32)buffer;
		sharedAddr[3] = 0x52574453;
		sdMailboxRing(sharedAddr, 5);
		leaveCriticalSection(oldIme);
	}
	my_sdio_mailboxRequests++;
	sdMailboxAwait(0x52574453, 5);
	int result = (int)sharedAddr[3];
	sdMailboxRelease();
	#endif

	return result == 0;
}


//---------------------------------------------------------------------------------
bool my_sdio_ClearStatus() {
//---------------------------------------------------------------------------------
	return true;
}

//---------------------------------------------------------------------------------
bool my_sdio_Shutdown() {
//---------------------------------------------------------------------------------
	return true;
}

const DISC_INTERFACE __my_io_dsisd = {
	DEVICE_TYPE_DSI_SD,
	FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE,
	(FN_MEDIUM_STARTUP)&my_sdio_Startup,
	(FN_MEDIUM_ISINSERTED)&my_sdio_IsInserted,
	(FN_MEDIUM_READSECTORS)&my_sdio_ReadSectors,
	(FN_MEDIUM_WRITESECTORS)&my_sdio_WriteSectors,
	(FN_MEDIUM_CLEARSTATUS)&my_sdio_ClearStatus,
	(FN_MEDIUM_SHUTDOWN)&my_sdio_Shutdown
};
