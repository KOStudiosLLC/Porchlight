// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/dldiInternal.h"
// Modern-toolchain note: chdir() (standard newlib POSIX, confirmed
// present in sys/unistd.h) is no longer pulled in transitively here.
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/iosupport.h>
#include "common/systemdetails.h"
#include "common/legacyFifoCompat.h"
#include "common/homeGuestFixed.h"
#include "common/flashcard.h"
#include "common/arm7status.h"
#include "myDSiMode.h"

#include <nds/arm9/dldi.h>

#define CHECK_BIT(v, n) (((v) >> (n)) & 1)

#define FLASHM_BACKUPHEADER 0x3f680
#define FLASHME_MAJOR_VER 0x17c

// Make this link C-like for volatility
extern "C" {
	static volatile int _batteryLevel = 0;
	static volatile int _volumeLevel = -1;
	static volatile int _sdStatus = 0;
	static volatile int _volumeEnds = 0;

	void volBatSdCallback(u32 status, void *userdata) {
		_batteryLevel = (status & BAT_MASK) >> BAT_OFF;
		_volumeLevel = (status & VOL_MASK) >> VOL_OFF;
		_sdStatus = (status & SD_MASK) >> SD_OFF;
		_volumeEnds = (status & VOLEND_MASK) >> VOLEND_OFF;
	}

	void registerFifoHandlers() {
		fifoSetValue32Handler(FIFO_USER_03, volBatSdCallback, NULL);
	}
}

SystemDetails::SystemDetails()
{

	_isRunFromSD = false;
	_dsiWramAccess = false;
	_dsiWramMirrored = false;
	_arm7SCFGLocked = false;
	_scfgSdmmcEnabled = false;
	_isRegularDS = true;
	_isDSPhat = false;
	_hasRegulableBacklight = true;
	_i2cBricked = false;
	_nitroFsInitOk = false;
	_fatInitOk = false;
	_fifoOk = false;

	HG_NOT_IN_GUEST(fifoWaitValue32(FIFO_USER_03));

	const u32 status = HG_GUEST_VALUE(((fifoGetValue32(FIFO_USER_03)) >> INIT_OFF), HG_GUEST_ARM7_STATUS);

	// Modern-toolchain fix, revised (native-sdk-cd5a92a6-20260917/
	// LEAD-REVIEW.md: fresh direct boot Data Aborts here, PC in this
	// exact WRAM probe, fault address 0x00000000). An earlier pass
	// guarded this probe behind _arm7SCFGLocked - withdrawn: that flag
	// is not a proven WRAM-accessibility predicate and could silently
	// disable real functionality on real hardware where it doesn't
	// actually correlate with this. That attempt is preserved only as
	// the archived native-sdk-wram-probe-fix-20260917 experiment, not
	// built on further.
	//
	// This replacement targets the actual, SDK-documented mechanism,
	// read directly rather than guessed: Calico's own real ARM9 crt0 MPU
	// setup (source/nds/arm9/mpu_setup.crt0.s, fetched and disassembled
	// directly). crt0SetupMPU() unconditionally enables the ARM946E-S
	// Protection Unit and defines exactly 8 regions: Region0 =
	// MM_IO+64M (0x04000000-0x07ffffff), Region1 = MM_MAINRAM (up to
	// 16M from 0x02000000), Region2 and Region3 left completely
	// undefined (.word 0 - not enabled, no address/size at all),
	// Region4 = MM_DTCM+64K ("DTCM + high shared memory",
	// 0x02ff0000-0x02ffffff), Region5 = MM_ITCM+32K, Region6 =
	// MM_BIOS+32K, Region7 = 4K exception vectors at 0x0. DSi WRAM-B
	// (0x03700000, calico/nds/mm.h's own MM_TWLWRAM_MAP region,
	// 0x03000000+) falls inside none of these 8 regions - confirmed by
	// address-range arithmetic against each region's real base and
	// size, not assumed. On the ARM946E-S, with the Protection Unit on,
	// an address outside every enabled region is background/
	// inaccessible - this project is a port from legacy libnds, whose
	// own MPU table (or lack of one) evidently permitted this access;
	// Calico's modern default table simply never carries a region for
	// DSi-exclusive WRAM-B, since stock Calico has no built-in use for
	// it. A real, address-arithmetic-verified protection-unit gap, not
	// a guess.
	//
	// Fixed via Calico's own real, public, documented API
	// (calico/arm/mpu.h's armMpuSetRegionAddrSize()/
	// armMpuSetRegionDataPerm() - already available here via the
	// existing <nds.h> include, no new include needed): defines the
	// previously-unused Region2 as a 64KB region based at 0x03700000
	// (64KB is the smallest power-of-two CP15 PU size that is itself
	// 64KB-aligned - 0x03700000 satisfies that - and covers both
	// 0x03700000 and 0x03708000, the two addresses this probe actually
	// touches, in one region) with CP15_PU_PERM_RW (matching the same
	// permission Region1/4/5 already use for ordinary RAM, not a new
	// pattern). Region2 was entirely unused (0) beforehand, so this
	// claims free hardware capacity rather than replacing or narrowing
	// an existing region - no other region touched. Deliberately does
	// NOT enable D-Cache/I-Cache/write-buffering for this region
	// (Region2's bit position in DCacheConfig/ICacheConfig/WrBufConfig
	// is already 0/disabled from crt0's own setup, and this call leaves
	// those registers alone) - WRAM-B is live ARM9<->ARM7 shared memory
	// this exact probe round-trips through; caching it would risk the
	// probe reading back its own stale cached write instead of
	// verifying real hardware mirroring, and would risk real coherency
	// bugs for any other code sharing this bank with ARM7. No global MPU
	// disable, no MBK writes, no change to any other region - the
	// smallest addition that grants exactly the access this probe
	// needs.
	if (HG_GUEST_VALUE(isDSiMode(), false)) {
		armMpuSetRegionAddrSize(2, 0x03700000, CP15_PU_64K);
		armMpuSetRegionDataPerm(2, CP15_PU_PERM_RW);
		u32 wordBak = *(vu32*)0x03700000;
		*(vu32*)0x03700000 = 0x414C5253;
		_dsiWramAccess = *(vu32*)0x03700000 == 0x414C5253;
		_dsiWramMirrored = (*(vu32*)0x03700000 == 0x414C5253 && *(vu32*)0x03708000 == 0x414C5253);
		*(vu32*)0x03700000 = wordBak;
	}

	_arm7SCFGLocked = (*(u32*)HG_RELOC(0x02FFFDF0) == 0); // If TWiLight Menu++ is being run from DSiWarehax or flashcard, then arm7 SCFG is locked.

	_scfgSdmmcEnabled = (CHECK_BIT(status, SCFGSDMMC_BIT) != 0);

	if (CHECK_BIT(status, SNDEXTCNT_BIT) != 0) {
		_isRegularDS = false; // If sound frequency setting is found, then the console is not a DS Phat/Lite
	}

	_isDSPhat = CHECK_BIT(status, DSPHAT_BIT) != 0;

	_hasRegulableBacklight = CHECK_BIT(status, BACKLIGHT_BIT) != 0;

	_i2cBricked = CHECK_BIT(status, I2CBRICKED_BIT) != 0;

	if (HG_GUEST_VALUE(!dsiFeatures(), false)) {
		u32 wordBak = *(vu32*)0x02800000;
		u32 wordBak2 = *(vu32*)0x02C00000;
		*(vu32*)(0x02800000) = 0x314D454D;
		*(vu32*)(0x02C00000) = 0x324D454D;
		_dsDebugRam = ((*(vu32*)(0x02800000) == 0x314D454D) && (*(vu32*)(0x02C00000) == 0x324D454D));
		*(vu32*)(0x02800000) = wordBak;
		*(vu32*)(0x02C00000) = wordBak2;
	}

	// force is regular ds
	//_isRegularDS = true;
	// Restore value.
}

void SystemDetails::initArm7RegStatuses() {
	//printf("sys().initArm7RegStatuses()\n");
	if (!_fifoOk) {
		registerFifoHandlers();
	}
	_fifoOk = true;
}

int SystemDetails::batteryStatus() {
	return _batteryLevel;
}

int SystemDetails::volumeStatus() {
	return _volumeLevel;
}

int SystemDetails::volumeEndPresses() {
	return _volumeEnds;
}

SystemDetails::ESDStatus SystemDetails::sdStatus() {
	return (SystemDetails::ESDStatus)_sdStatus;
}

#ifndef HOME_GUEST
// fatMountSimple(), with the disc kept: FatFs asks its features before every change (disk_status), so that one bit makes a
// mounted card read-only.
static DvmDisc *cardDiscs[2];
// The library puts what it holds onto the card at the end of each of the calls below, and that flush gives no answer: a file list, a
// folder entry, an .ini that did not get there was "saved" to everybody above. So the failed writes are counted under the library.
// When the count went up during such a call, what is still held is put down again, and if the card takes none of it the call says EIO.
// The library also keeps what the card did not take, and before it reads anything into that place it asks the card to take it again: a card
// that takes no write any more (its lock, its end) could then not be read either: no list, no font, a page without its words. So after
// CardStops refusals in a row the card is only looked at for the rest of this run: what is still held is let go, and everything reads as it is.
// A card that never answers takes up to 8 seconds for one refusal (my_sdmmc.c, REG_SDOPT): a call goes on trying for CardPatience seconds only.
enum { CardStops = 24, CardPatience = 5 };
extern "C" u32 my_sdio_mailboxTimeouts;   // my_sd.c: every 3 seconds that this core waits for an answer. time() stands still meanwhile: the ARM7 has its interrupts off.
static struct { const DISC_INTERFACE *is; DISC_INTERFACE seen; volatile unsigned failed; unsigned row; volatile bool stopped; } cardWrites[2];
static devoptab_t cardLibrary;   // its own functions, the same for both cards
static void cardStop(int which)
{
	cardWrites[which].stopped = true;
	if (cardDiscs[which]) cardDiscs[which]->features &= ~FEATURE_MEDIUM_CANWRITE;
}
template <int N> static bool writeCounted(sec_t sector, sec_t count, const void *from)
{
	auto &card = cardWrites[N];
	const u32 passes = my_sdio_mailboxTimeouts;
	if (!card.stopped && card.is->writeSectors(sector, count, from)) { card.row = 0; return true; }
	card.failed = card.failed + 1;
	if (!card.stopped && (++card.row >= CardStops || my_sdio_mailboxTimeouts != passes)) cardStop(N);   // not answered at all: not asked again
	return card.stopped;   // let go, not written: the count tells the call (onTheCard)
}
// What the library still holds of a card that is only looked at goes, and what is really there takes its place.
// Twice as many pages are read as it has room for: one it holds among the first half is only looked up there, the second half drives that out too.
static void cardAsItIs(int which)
{
	extern unsigned g_dvmDefaultCachePages, g_dvmDefaultSectorsPerPage;
	alignas(32) static uint8_t one[512];
	dvmDiscFlush(cardDiscs[which]);
	for (unsigned i = 0; i < 2 * g_dvmDefaultCachePages; ++i) dvmDiscReadSectors(cardDiscs[which], one, i * g_dvmDefaultSectorsPerPage, 1);
}
template <int N, class Call> static int onTheCard(struct _reent *r, Call call)
{
	const unsigned before = cardWrites[N].failed;
	const int result = call();
	unsigned after = cardWrites[N].failed;
	if (after == before) return result;
	const time_t began = time(nullptr);
	while (!cardWrites[N].stopped) {   // it takes all of it now, or it has stopped: nothing between, where a list could be read as empty
		dvmDiscFlush(cardDiscs[N]);
		if (cardWrites[N].failed == after) return result;
		after = cardWrites[N].failed;
		if (time(nullptr) - began >= CardPatience) cardStop(N);
	}
	cardAsItIs(N);
	r->_errno = EIO;
	return -1;
}
template <int N> static void answersCounted(const char *name)
{
	devoptab_t *const device = const_cast<devoptab_t *>(GetDeviceOpTab(name));   // the library's own copy for this card, in memory
	if (!device) return;
	cardLibrary = *device;
	device->close_r = [](struct _reent *r, void *file) { return onTheCard<N>(r, [&] { return cardLibrary.close_r(r, file); }); };
	device->fsync_r = [](struct _reent *r, void *file) { return onTheCard<N>(r, [&] { return cardLibrary.fsync_r(r, file); }); };
	device->rename_r = [](struct _reent *r, const char *from, const char *to) { return onTheCard<N>(r, [&] { return cardLibrary.rename_r(r, from, to); }); };
	device->unlink_r = [](struct _reent *r, const char *path) { return onTheCard<N>(r, [&] { return cardLibrary.unlink_r(r, path); }); };
	device->mkdir_r = [](struct _reent *r, const char *path, int mode) { return onTheCard<N>(r, [&] { return cardLibrary.mkdir_r(r, path, mode); }); };
}
static bool mountCard(int which, const char *name, const DISC_INTERFACE *iface)
{
	extern unsigned g_dvmDefaultCachePages, g_dvmDefaultSectorsPerPage;
	if (!iface) return false;
	cardWrites[which].is = iface;
	cardWrites[which].seen = *iface;
	cardWrites[which].seen.writeSectors = which ? writeCounted<1> : writeCounted<0>;
	DvmDisc *disc = dvmDiscCreate(&cardWrites[which].seen);
	if (disc && g_dvmDefaultCachePages) disc = dvmDiscCacheCreate(disc, g_dvmDefaultCachePages, g_dvmDefaultSectorsPerPage);
	if (!disc) return false;
	if (!dvmMountVolume(name, disc, 0, "vfat")) {
		disc->vt->destroy(disc);
		return false;
	}
	cardDiscs[which] = disc;
	if (which) answersCounted<1>("fat:"); else answersCounted<0>("sd:");
	return true;
}
#endif

// For a change that goes past the five calls above (FAT_setAttr): what the library still holds is put down, and the answer is the card's.
int SystemDetails::onTheCardToo(const char *path, int result)
{
#ifndef HOME_GUEST
	if (result != 0) return result;
	const int which = GetDeviceOpTab(path) == GetDeviceOpTab("fat:");
	if (cardWrites[which].stopped) {   // it stopped inside FAT_setAttr: nothing is held any more that a flush could be refused
		cardAsItIs(which);
		errno = EIO;
		return -1;
	}
	const auto flushed = [] (int which) { if (cardDiscs[which]) dvmDiscFlush(cardDiscs[which]); return 0; };
	return which ? onTheCard<1>(_REENT, [&] { return flushed(1); }) : onTheCard<0>(_REENT, [&] { return flushed(0); });
#else
	return result;
#endif
}

bool SystemDetails::cardsAreReadOnly()
{
#ifndef HOME_GUEST
	if (cardWrites[_isRunFromSD ? 0 : 1].stopped) return true;   // the card the menu itself is on
#endif
	return _cardsReadOnly;
}

void cardStoreOut()
{
#ifndef HOME_GUEST
	if (cardDiscs[0]) dvmDiscFlush(cardDiscs[0]);
#endif
}

void SystemDetails::cardsReadOnly()
{
#ifndef HOME_GUEST
	for (int which = 0; which < 2; ++which) {
		DvmDisc *const disc = cardDiscs[which];
		if (!disc) continue;
		dvmDiscFlush(disc);
		cardStop(which);
		cardAsItIs(which);
	}
#endif
	_cardsReadOnly = true;
}

void SystemDetails::initFilesystem(const char *runningPath)
{
	extern const DISC_INTERFACE __my_io_dsisd;

	//printf("sys().initFilesystem()\n");
	if (_fatInitOk) {
		return;
	}

	HG_NOT_IN_GUEST(*(u32*)(0x2FFFD0C) = 0x54494D52);	// Run reboot timer
	if (HG_GUEST_VALUE(isDSiMode() && memcmp(io_dldi_data->iface_name, "CycloDS iEvolution", 18) == 0, false)) {
		*(u32*)(0x2FFFA04) = 0x49444C44;
		fatMountSimple("fat", &__my_io_dsisd);
		_fatInitOk = flashcardFound();
	} else {
#if defined(HOME_GUEST)
		// A visit's file system cache: the same 64 KiB as the library's default (16 pages of 8 sectors), cut into
		// 32 pages of 4. Home's start is hundreds of small folder and table reads; with 16 pages one walk of a big
		// folder threw every other folder out and each later file was found by reading its folders from the card
		// again, and a page of 8 read 6 sectors of a neighbour with every folder (folders begin 6 sectors into a
		// page on this card). Emulator, the first page ready: 1,781 sectors in 212 requests -> 761 in 166, five
		// frames earlier, the heap unchanged. make HG_FS_CACHE_PAGES= / HG_FS_CACHE_SECTORS= measure other cuts.
#ifndef HG_FS_CACHE_PAGES
#define HG_FS_CACHE_PAGES 32
#define HG_FS_CACHE_SECTORS 4
#endif
#ifndef HG_FS_CACHE_SECTORS
#define HG_FS_CACHE_SECTORS 8
#endif
		if (!sys().isRegularDS()) fatMount("sd", &__my_io_dsisd, 0, HG_FS_CACHE_PAGES, HG_FS_CACHE_SECTORS);
#else
		if (!sys().isRegularDS()) mountCard(0, "sd", &__my_io_dsisd);
#endif
#ifdef HOME_GUEST
		fatMountSimple("fat", dldiGetInternal());
#else
		mountCard(1, "fat", dldiGetInternal());
#endif
		_fatInitOk = (sdFound() || flashcardFound());
	}
	HG_NOT_IN_GUEST(*(u32*)(0x2FFFD0C) = 0);
	_isRunFromSD = (strncmp(runningPath, "sd:/", 4) == 0);
	chdir(_isRunFromSD ? "sd:/" : "fat:/");

	if (!_nitroFsInitOk && runningPath != NULL) {
		_nitroFsInitOk = nitroFSInit(runningPath) == 1;
	}
}
