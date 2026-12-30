#include "cardRun.h"

#include <nds.h>
#include <calico/system/tick.h>
#include <nds/disc_io.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <sys/stat.h>
#include "common/homeGuestFixed.h"
#include "common/logging.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "myDSiMode.h"
#include "cardRunMailbox.h"
// The ARM7 half's own header, for SDMMC_ASYNC_ARM / SDMMC_ASYNC_KICK. It IS on the ARM9
// include path - romsel_dsimenutheme/arm9/Makefile:26 lists $(UNIVERSAL)/sdmmc/arm7/include -
// and on the host test's (ds/tools/run_cardrun_hosttest.sh passes the same -I), so the two
// values are taken from the one place that defines them instead of being copied here.
#include "my_sdmmc_async.h"

// The one entry point libfat uses, in universal/sdmmc/arm9/source/my_sd.c. It flushes the
// destination (clean AND invalidate on this build) and spins on the ARM7 with interrupts
// enabled, which is exactly the behaviour the shipping read path is built on - so calling
// it directly changes nothing about cache handling or about what the mixer sees.
extern "C" bool my_sdio_ReadSectors(sec_t sector, sec_t numSectors, void *buffer);

// my_sd.c counts every command the ARM9 asks the ARM7 for - libfat's page reads as well as
// this module's chunks - so the two read paths can be compared on the same number.
extern "C" u32 my_sdio_readCalls;
extern "C" u32 my_sdio_readSectorCount;

// graphics.cpp:404 owns the menu's vblank counter; the watchdog and the bounded spins are
// the only things here that need a clock coarser than the system tick.
extern volatile u32 vblankCount;

// my_sd.c's window on the shared work area: 0x02FFFA00, or 0x0CFFFA00 once the DSi mirror
// has been probed. Used here only to hand the ARM7 the mailbox address, once.
extern "C" vu32 *sharedAddr;

// The engine's two doorbells go through my_sd.c, which owns the mailbox and its request
// protocol (universal/include/common/sdMailbox.h). They used to be a bare IPC_SendSync;
// the ARM7 now ignores any sync interrupt that does not carry a published request, so a
// bare send would be dropped along with the stray ones this change exists to reject.
extern "C" bool my_sdio_mailboxArm(u32 mailboxAddress);   // SDMMC_ASYNC_ARM, 0 to disarm
extern "C" bool my_sdio_mailboxKick(void);                // SDMMC_ASYNC_KICK

// True while the ARM7 still holds the pointer this file hands it, i.e. while it can still
// write into `mailbox`. Read before that memory is reused or handed to another program.
extern "C" bool my_sdio_arm7HoldsAsyncMailbox(void);

// systemdetails.cpp:118 writes this marker when the ARM7 has been handed a DLDI blob to
// wrap (the CycloDS iEvolution path), in which case its sector space is not the DSi SD's.
// Behind a macro only so ds/tools/cardrun_hosttest.cpp can link this exact file on a host
// that has no DS memory map; the shipping build compiles the literal address.
#ifndef CARDRUN_DLDI_MARKER
#define CARDRUN_DLDI_MARKER HG_GUEST_VALUE((*(vu32 *)0x02FFFA04), 0u)
#endif

namespace {

/* ---------------------------------------------------------------- timer ------------- */
// Calico owns the /64 system tick. Callers retain their existing modulo16
// intervals (~125ms wrap), without taking a hardware timer from the runtime.

/* ---------------------------------------------------------------- state ------------- */

struct Geometry {
	u32 partLba;
	u32 sectorsPerCluster;
	u32 fatStart;
	u32 dataStart;
	u32 fatSectors;
	u32 numFats;
	u32 rootCluster;
	u32 totalClusters;
};

Geometry geom = {0, 0, 0, 0, 0, 0, 0, 0};
bool geomTried = false;
bool geomOk = false;
int chunkSectors = CARDRUN_CHUNK_DEFAULT;

char lastError[64] = "not tried";
// NOT "card: ..." anything: this string lives in the module binary, and a raw scan of the
// SD image for printable text finds it whether or not a single line was ever logged. Reading
// it as a log line cost a round of debugging.
char geomLine[128] = "unresolved";

// One sector of scratch for the MBR, the BPB and the self-check windows, and one 4KB page
// of FAT. A 4MB clip in 32KB clusters is 128 FAT entries = 512 bytes, so a whole chain walk
// is one page read; consecutive clips in the same region reuse it.
u8 scratch[CARDRUN_SECTOR] __attribute__((aligned(32)));
u8 fatPage[4096] __attribute__((aligned(32)));
u32 fatPageLba = 0xFFFFFFFF;

// Round-0 instrumentation.
u32 statReads = 0, statBytes = 0, statUsTotal = 0, statUsMin = 0xFFFFFFFF, statUsMax = 0;
u32 statErrors = 0;
// Driver traffic since the last stats reset, and the share of it that the video reader's own
// sized reads caused. The second is what answers "how many CMD18s does a frame cost" on
// either path; the first also carries the clip's reads and every libfat lookup.
u32 baseDriverCalls = 0, baseDriverSectors = 0;
u32 statReadCalls = 0, statReadSectors = 0;
u32 statHist[CARDRUN_HIST_BUCKETS] = {0};

void setError(const char *why) {
	strncpy(lastError, why, sizeof(lastError) - 1);
	lastError[sizeof(lastError) - 1] = 0;
}

u16 rd16(const u8 *b, int o) { return (u16)(b[o] | (b[o + 1] << 8)); }

u32 rd32(const u8 *b, int o) {
	return (u32)b[o] | ((u32)b[o + 1] << 8) | ((u32)b[o + 2] << 16) | ((u32)b[o + 3] << 24);
}

bool readSectors(u32 lba, u32 count, void *dst) {
	// No counting here any more: my_sd.c counts this call and libfat's alike, which is the
	// only way the fread control can be graded on the same footing.
	if (my_sdio_ReadSectors((sec_t)lba, (sec_t)count, dst)) return true;
	statErrors++;
	return false;
}

// Does this sector look like a FAT BPB rather than an MBR? Checked before trusting the
// partition table, so a card written as a superfloppy still resolves.
bool looksLikeBpb(const u8 *s) {
	if (rd16(s, 0x0B) != CARDRUN_SECTOR) return false;
	const u8 spc = s[0x0D];
	if (!spc || (spc & (spc - 1))) return false;
	return rd16(s, 0x0E) != 0;
}

bool resolveGeometry() {
	if (geomTried) return geomOk;
	geomTried = true;
	geomOk = false;

	if (!readSectors(0, 1, scratch)) { setError("LBA 0 unreadable"); return false; }
	if (rd16(scratch, 0x1FE) != 0xAA55) { setError("no 55AA at LBA 0"); return false; }

	u32 partLba = 0;
	if (!looksLikeBpb(scratch)) {
		partLba = 0xFFFFFFFF;
		for (int i = 0; i < 4; i++) {
			const int e = 0x1BE + i * 16;
			const u8 type = scratch[e + 4];
			const u32 start = rd32(scratch, e + 8);
			const u32 count = rd32(scratch, e + 12);
			const bool fat = (type == 0x0B || type == 0x0C || type == 0x06 || type == 0x0E
			                  || type == 0x04 || type == 0x01);
			if (fat && start && count) { partLba = start; break; }
		}
		if (partLba == 0xFFFFFFFF) { setError("no FAT partition in the MBR"); return false; }
		if (!readSectors(partLba, 1, scratch)) { setError("BPB unreadable"); return false; }
		if (rd16(scratch, 0x1FE) != 0xAA55) { setError("no 55AA in the BPB"); return false; }
	}

	if (rd16(scratch, 0x0B) != CARDRUN_SECTOR) { setError("bytes/sector is not 512"); return false; }
	const u32 spc = scratch[0x0D];
	if (!spc || (spc & (spc - 1))) { setError("sectors/cluster not a power of two"); return false; }
	const u32 reserved = rd16(scratch, 0x0E);
	if (!reserved) { setError("reserved sectors is 0"); return false; }
	const u32 numFats = scratch[0x10];
	if (!numFats || numFats > 2) { setError("numFATs out of range"); return false; }
	if (rd16(scratch, 0x11) != 0) { setError("not FAT32 (root entries set)"); return false; }
	if (rd16(scratch, 0x16) != 0) { setError("not FAT32 (FATsz16 set)"); return false; }
	if (memcmp(scratch + 0x52, "FAT32", 5) != 0) { setError("no FAT32 signature"); return false; }
	const u32 fatSectors = rd32(scratch, 0x24);
	if (!fatSectors) { setError("FATsz32 is 0"); return false; }
	const u32 rootCluster = rd32(scratch, 0x2C);
	if (rootCluster < 2) { setError("root cluster < 2"); return false; }
	u32 totalSectors = rd16(scratch, 0x13);
	if (!totalSectors) totalSectors = rd32(scratch, 0x20);
	if (!totalSectors) { setError("total sectors is 0"); return false; }

	geom.partLba = partLba;
	geom.sectorsPerCluster = spc;
	geom.numFats = numFats;
	geom.fatSectors = fatSectors;
	geom.rootCluster = rootCluster;
	geom.fatStart = partLba + reserved;
	geom.dataStart = geom.fatStart + numFats * fatSectors;
	if (geom.dataStart <= geom.fatStart || totalSectors <= (geom.dataStart - partLba)) {
		setError("data start past the end of the partition");
		return false;
	}
	geom.totalClusters = (totalSectors - (geom.dataStart - partLba)) / spc;
	if (!geom.totalClusters) { setError("no clusters"); return false; }

	snprintf(geomLine, sizeof(geomLine),
	         "part %lu spc %lu fat %lu x%lu@%lu data %lu clusters %lu chunk %d",
	         (unsigned long)geom.partLba, (unsigned long)geom.sectorsPerCluster,
	         (unsigned long)geom.fatSectors, (unsigned long)geom.numFats,
	         (unsigned long)geom.fatStart, (unsigned long)geom.dataStart,
	         (unsigned long)geom.totalClusters, chunkSectors);
	geomOk = true;
	setError("ok");
	return true;
}

u32 clusterLba(u32 cluster) {
	return geom.dataStart + (cluster - 2) * geom.sectorsPerCluster;
}

// Next cluster in the chain, out of a cached 4KB page of FAT.
bool nextCluster(u32 cluster, u32 *out) {
	const u32 entrySector = geom.fatStart + (cluster >> 7);   // 128 u32 entries per sector
	const u32 page = entrySector & ~7u;
	if (page != fatPageLba) {
		if (!readSectors(page, 8, fatPage)) return false;
		fatPageLba = page;
	}
	const u32 off = (entrySector - page) * CARDRUN_SECTOR + (cluster & 127) * 4;
	*out = rd32(fatPage, (int)off) & 0x0FFFFFFF;
	return true;
}

bool validCluster(u32 c) { return c >= 2 && c < geom.totalClusters + 2 && c < 0x0FFFFFF8; }

bool buildRuns(CardRun *cr) {
	cr->runCount = 0;
	cr->sectorsTotal = 0;
	if (!validCluster(cr->firstCluster)) { setError("first cluster out of range"); return false; }

	const u32 need = (cr->size + CARDRUN_SECTOR - 1) / CARDRUN_SECTOR;
	const u32 spc = geom.sectorsPerCluster;
	u32 cluster = cr->firstCluster;
	u32 runStart = cluster;
	u32 runLen = 1;
	u32 have = 0;
	u32 guard = 0;

	for (;;) {
		if (++guard > geom.totalClusters + 2) { setError("chain does not terminate"); return false; }

		if (have + runLen * spc >= need) {          // this run finishes the file
			if (cr->runCount >= cr->room()) { setError("too many runs"); return false; }
			cr->spans()[cr->runCount].lba = clusterLba(runStart);
			cr->spans()[cr->runCount].sectors = runLen * spc;
			cr->runCount++;
			have += runLen * spc;
			break;
		}

		u32 nxt = 0;
		if (!nextCluster(cluster, &nxt)) { setError("FAT unreadable"); return false; }
		if (validCluster(nxt) && nxt == cluster + 1) { runLen++; cluster = nxt; continue; }

		if (cr->runCount >= cr->room()) { setError("too many runs"); return false; }
		cr->spans()[cr->runCount].lba = clusterLba(runStart);
		cr->spans()[cr->runCount].sectors = runLen * spc;
		cr->runCount++;
		have += runLen * spc;
		if (!validCluster(nxt)) { setError("chain ended early"); return false; }
		cluster = nxt;
		runStart = nxt;
		runLen = 1;
	}

	// Trim the tail so a read can never run past the end of the file into whatever shares
	// the last cluster's neighbourhood.
	if (have > need) {
		cr->spans()[cr->runCount - 1].sectors -= (have - need);
		have = need;
	}
	cr->sectorsTotal = have;
	return true;
}

// Read one window of at most a sector, for the self-check. Uses the scratch sector, so it
// has none of cardRunReadSync()'s alignment or slack requirements.
bool readWindow(CardRun *cr, u32 fileOff, u32 len, u8 *dst) {
	if (len == 0 || len > CARDRUN_SECTOR) return false;
	const u32 skew = fileOff & (CARDRUN_SECTOR - 1);
	if (skew + len > CARDRUN_SECTOR) return false;
	const u32 wantSector = fileOff / CARDRUN_SECTOR;

	u32 sec = 0;
	for (int i = 0; i < cr->runCount; i++) {
		const u32 n = cr->spans()[i].sectors;
		if (wantSector < sec + n) {
			if (!readSectors(cr->spans()[i].lba + (wantSector - sec), 1, scratch)) return false;
			tonccpy(dst, scratch + skew, len);
			return true;
		}
		sec += n;
	}
	return false;
}

// Resolve the same bytes both ways and compare. Byte 0 always; a window inside the LAST run
// as well whenever the file is fragmented, because that is the only thing that exercises
// the chain walk rather than just the first-cluster arithmetic.
bool selfCheck(CardRun *cr, FILE *f) {
	const long savedPos = ftell(f);
	u8 ours[64], theirs[64];
	bool ok = true;

	u32 offsets[2];
	int n = 0;
	offsets[n++] = 0;
	if (cr->runCount > 1) {
		u32 before = 0;
		for (int i = 0; i < cr->runCount - 1; i++) before += cr->spans()[i].sectors;
		u32 off = before * CARDRUN_SECTOR;
		if (off + sizeof(ours) > cr->size) off = cr->size > sizeof(ours) ? cr->size - sizeof(ours) : 0;
		if (off) offsets[n++] = off;
	}

	for (int i = 0; i < n && ok; i++) {
		const u32 len = (cr->size - offsets[i]) < sizeof(ours) ? (cr->size - offsets[i]) : sizeof(ours);
		if (!readWindow(cr, offsets[i], len, ours)) { setError("self-check read failed"); ok = false; break; }
		if (fseek(f, (long)offsets[i], SEEK_SET) != 0) { setError("self-check seek failed"); ok = false; break; }
		if (fread(theirs, 1, len, f) != len) { setError("self-check fread short"); ok = false; break; }
		if (memcmp(ours, theirs, len) != 0) { setError("self-check MISMATCH"); ok = false; break; }
	}

	fseek(f, savedPos, SEEK_SET);
	return ok;
}

/* ------------------------------------------------------- round 18b: the engine ----- */

// The ARM9's BSS is main RAM and the ARM7 addresses it directly - which is not an assumption
// but the way the shipping driver already works, since libfat hands it malloc'd cache pages
// through exactly this route (my_sd.c:100-108).
CardRunMailbox mailbox __attribute__((aligned(32)));

// The cache rule is the layout. If either of these ever stops holding, an invalidate of the
// ARM7's half would throw away one of the ARM9's own writes, and the symptom would be one
// corrupt frame every few minutes rather than a build failure.
static_assert((CARDRUN_MB_SPLIT & 31) == 0, "the ARM7's half must start on a cache line");
static_assert((sizeof(CardRunMailbox) & 31) == 0, "the mailbox must end on a cache line");
static_assert(sizeof(CardRunMailbox) == CARDRUN_MB_SPLIT + 64, "unexpected mailbox padding");
static_assert(offsetof(CardRunMailbox, completedSeq) == CARDRUN_MB_SPLIT,
              "the ARM7's half must start exactly at the split");

bool asyncArmed = false;
bool asyncRefused = false;      // tried once and failed; do not try again this session

// The ARM7 was handed this file's mailbox and never said it had let go. Sticky for the rest
// of the session: that memory has to be treated as still live on the other core, so the
// engine is never armed again and nothing here pretends the pointer is dead.
bool engineMailboxStuck = false;
u32 seqCounter = 0;

struct Op {
	bool live;
	bool done;
	cardRunHandle handle;       // the seq of this request's LAST queue entry
	u32 firstSeq;
	u8 *base;                   // cache-maintenance range
	u32 rangeBytes;
	u32 delivered;
	u32 submitTicks;
	u32 submitCalls;
	u32 submitChunks;
	u32 submitVb;
	u32 pendingPolls;
	int result;
};
Op ops[CARDRUN_OPS];

u32 statSubmits = 0, statCompletions = 0, statInflightUs = 0, statInflightUsMax = 0;
u32 statPendingPolls = 0, statMaxDepth = 0, statCancels = 0, statTimeouts = 0;
u32 statLeadUs = 0, statLeadUsMax = 0;
u32 lastCompletedSeq = 0, lastProgressVb = 0;
// The engine's counters live in the mailbox, which stops being readable the moment it is
// disarmed, so they are carried over into these on the way out.
u32 statEngineChunks = 0, statEngineSectors = 0;
u32 baseEngineChunks = 0, baseEngineSectors = 0;


void mbFlushHead() { DC_FlushRange((void *)&mailbox, 32); }
void mbInvalidateB() {
	DC_InvalidateRange((u8 *)&mailbox + CARDRUN_MB_SPLIT, sizeof(mailbox) - CARDRUN_MB_SPLIT);
}

Op *opFor(cardRunHandle h) {
	if (h < 0) return NULL;
	for (int i = 0; i < CARDRUN_OPS; i++)
		if (ops[i].live && ops[i].handle == h) return &ops[i];
	return NULL;
}

Op *opAlloc() {
	for (int i = 0; i < CARDRUN_OPS; i++) if (!ops[i].live) return &ops[i];
	return NULL;
}

// The 18a transfer: walk the runs, one driver call per chunk, blocking. This is also the
// priority path - it goes through my_sdio_ReadSectors, so the ARM7 serves it from the
// IPC_SYNC interrupt the instant the chunk in flight finishes, ahead of everything queued.
int transferSync(CardRun *cr, u8 *base, u32 first, u32 end) {
	u32 cur = first;
	u32 sec = 0;
	for (int i = 0; i < cr->runCount && cur < end; i++) {
		const u32 n = cr->spans()[i].sectors;
		if (cur >= sec + n) { sec += n; continue; }
		const u32 within = cur - sec;
		u32 take = n - within;
		if (take > end - cur) take = end - cur;
		u32 lba = cr->spans()[i].lba + within;
		while (take) {
			const u32 c = take > (u32)chunkSectors ? (u32)chunkSectors : take;
			if (!readSectors(lba, c, base + (cur - first) * CARDRUN_SECTOR)) {
				setError("card read failed");
				return CARDRUN_ERR_CARD;
			}
			lba += c;
			cur += c;
			take -= c;
		}
		sec += n;
	}
	if (cur < end) { setError("runs do not cover the read"); return CARDRUN_ERR_RANGE; }
	return CARDRUN_DONE;
}

// Publish one queue entry per contiguous run segment. The ARM7 splits each into chunks
// itself, so the ARM9 never has to think about the chunk size here.
int publishAsync(CardRun *cr, u8 *base, u32 first, u32 end, u32 *lastSeqOut, u32 *firstSeqOut) {
	mbInvalidateB();
	const u32 depth = mailbox.head - mailbox.tail;
	u32 free = CARDRUN_MB_SLOTS - depth;

	// Count the entries first, so a request is published whole or not at all: a half
	// published read would transfer the front of a frame and silently drop the rest.
	u32 needSlots = 0;
	{
		u32 cur = first, sec = 0;
		for (int i = 0; i < cr->runCount && cur < end; i++) {
			const u32 n = cr->spans()[i].sectors;
			if (cur >= sec + n) { sec += n; continue; }
			const u32 within = cur - sec;
			u32 take = n - within;
			if (take > end - cur) take = end - cur;
			cur += take;
			sec += n;
			needSlots++;
		}
		if (cur < end) { setError("runs do not cover the read"); return CARDRUN_ERR_RANGE; }
	}
	if (needSlots == 0) { setError("nothing to publish"); return CARDRUN_ERR_RANGE; }
	if (needSlots > free) { setError("queue full"); return CARDRUN_ERR_BUSY; }

	u32 head = mailbox.head;
	u32 cur = first, sec = 0;
	u32 firstSeq = 0, lastSeq = 0;
	for (int i = 0; i < cr->runCount && cur < end; i++) {
		const u32 n = cr->spans()[i].sectors;
		if (cur >= sec + n) { sec += n; continue; }
		const u32 within = cur - sec;
		u32 take = n - within;
		if (take > end - cur) take = end - cur;

		CardRunMbReq *r = (CardRunMbReq *)&mailbox.req[head % CARDRUN_MB_SLOTS];
		r->lba = cr->spans()[i].lba + within;
		r->sectors = take;
		r->dst = (u32)(uintptr_t)(base + (cur - first) * CARDRUN_SECTOR);
		r->seq = ++seqCounter;
		if (!firstSeq) firstSeq = r->seq;
		lastSeq = r->seq;

		head++;
		cur += take;
		sec += n;
	}

	// The entries must be in memory before head moves, or the ARM7 can read a slot the
	// ARM9 has not filled yet. Two flushes in program order, contents first.
	DC_FlushRange((void *)&mailbox.req[0], sizeof(mailbox.req));
	mailbox.head = head;
	mbFlushHead();

	my_sdio_mailboxKick();

	if (head - mailbox.tail > statMaxDepth) statMaxDepth = head - mailbox.tail;
	*lastSeqOut = lastSeq;
	*firstSeqOut = firstSeq;
	return CARDRUN_DONE;
}

// Wait for the engine to stop touching main RAM. Bounded by one chunk plus a wide margin;
// if it does not clear, the engine is wedged and the caller disarms rather than spins.
// swiDelay(100) is about 6us, so 20000 of them is ~120ms - two orders of magnitude above a
// chunk. The vblank deadline alone is not enough: every caller of this can be reached with
// interrupts masked, and then vblankCount never advances and the spin never ends.
#define CARDRUN_SPIN_LIMIT 20000

bool waitNotBusy() {
	const u32 deadline = vblankCount + 4;       // ~67ms, two orders above a chunk
	for (u32 spins = 0; spins < CARDRUN_SPIN_LIMIT; spins++) {
		mbInvalidateB();
		if (!mailbox.busy) return true;
		if (vblankCount > deadline) return false;
		swiDelay(100);
	}
	return false;
}

// Take the engine's own counters before the mailbox stops being read, or a mid-session
// disarm silently loses everything it did (B7).
void keepEngineCounters() {
	mbInvalidateB();
	statEngineChunks += mailbox.chunksDone - baseEngineChunks;
	statEngineSectors += mailbox.sectorsDone - baseEngineSectors;
	baseEngineChunks = baseEngineSectors = 0;
}

// Ask the ARM7 to let go of `mailbox`, and wait until it says it has.
//
// This is the half the old code got wrong. Zeroing `magic` is advisory: the ARM7 reads it
// once on its way into a chunk, so a disarm that lands after that check leaves the engine
// still writing completedSeq/tail/curDone into this file's memory - and at a game launch
// nds-bootstrap has by then copied the loader over exactly that memory. The comment above
// this function used to claim `magic` prevented that. It did not.
//
// The ARM7 now answers for itself, in a word that lives in the shared block rather than in
// the mailbox being handed back, and it answers from inside its interrupts-off handler at a
// point where no chunk can be in flight. So DISOWNED is a real guarantee: no write through
// the pointer can follow it.
//
// The doorbell is re-sent on every pass. A publish can be refused if another caller owns
// the sdmmc mailbox at that instant, and re-sending costs nothing and heals that.
bool releaseEngineMailbox() {
	const u32 deadline = vblankCount + 30;     // ~0.5s, two orders above one chunk
	for (u32 spins = 0; spins < CARDRUN_SPIN_LIMIT; spins++) {
		my_sdio_mailboxArm(0);
		if (!my_sdio_arm7HoldsAsyncMailbox()) return true;
		if (vblankCount > deadline) break;
		swiDelay(100);
	}
	return !my_sdio_arm7HoldsAsyncMailbox();
}

// Stop the engine, in the one order that is safe: stop it being given new work, get the
// ARM7 to disown the pointer, and only then treat this memory as ours again.
void stopEngine() {
	keepEngineCounters();
	mailbox.armed = 0;
	mailbox.cancelSeq = seqCounter;
	mbFlushHead();
	waitNotBusy();                 // courtesy: usually makes the disown immediate

	const bool released = releaseEngineMailbox();

	asyncArmed = false;
	for (int i = 0; i < CARDRUN_OPS; i++) ops[i].live = false;

	if (released) {
		// The ARM7 is provably not touching this memory any more, so it is ours to zero
		// and to let the next program have.
		mailbox.magic = 0;
		mbFlushHead();
		return;
	}

	// It never let go. The magic stays as it is - zeroing it would only be pretending -
	// and this memory must not be treated as free. Async stays off for the rest of the
	// session, and this says so where someone will read it.
	engineMailboxStuck = true;
	asyncRefused = true;
	statTimeouts++;
	setError("ARM7 still holds the card mailbox");
	logPrint("card: the ARM7 did not let go of the read mailbox; async is off for the rest "
	         "of this session and that memory is being kept\n");
}

void disarmAsync(const char *why) {
	if (!asyncArmed) return;
	stopEngine();
	asyncRefused = true;
	setError(why);
	logPrint("card: async off (%s)\n", why);
}

bool armAsync() {
	if (asyncArmed) return true;
	if (asyncRefused) return false;
	if (engineMailboxStuck) { setError("ARM7 still holds the card mailbox"); return false; }
	if (ms().cardAsync == 0) { setError("async off (CARD_ASYNC=0)"); asyncRefused = true; return false; }

	toncset((void *)&mailbox, 0, sizeof(mailbox));
	mailbox.magic = CARDRUN_MB_MAGIC;
	mailbox.chunkSectors = (u32)chunkSectors;
	mailbox.armed = 1;
	DC_FlushRange((void *)&mailbox, sizeof(mailbox));

	if (!my_sdio_mailboxArm((u32)(uintptr_t)&mailbox)) {
		// The publish itself was refused, so the ARM7 was never given the pointer and this
		// memory was never at risk. Nothing to release.
		setError("could not reach the ARM7 to arm");
		asyncRefused = true;
		mailbox.magic = 0;
		mailbox.armed = 0;
		mbFlushHead();
		logPrint("card: async off (could not reach the ARM7 to arm)\n");
		return false;
	}

	// The ARM7 stamps ack when it takes the mailbox. Without this handshake a refusal - DLDI,
	// a mismatched build, a magic that did not survive - would be indistinguishable from a
	// wedged ARM7 and would cost the watchdog half a second on the first frame.
	const u32 deadline = vblankCount + 4;
	bool acked = false;
	for (u32 spins = 0; spins < CARDRUN_SPIN_LIMIT && !acked; spins++) {
		mbInvalidateB();
		if (mailbox.ack == CARDRUN_MB_MAGIC) { acked = true; break; }
		if (vblankCount > deadline) break;
		swiDelay(100);
	}
	if (!acked) {
		// It may yet arrive and take the mailbox, so giving up locally is not enough: the
		// pointer has already been sent. Stop it being given work, then go through the
		// same ordered release as a shutdown - it is the identical hazard.
		setError("ARM7 did not take the mailbox");
		asyncRefused = true;
		mailbox.armed = 0;
		mbFlushHead();
		if (releaseEngineMailbox()) {
			mailbox.magic = 0;
			mbFlushHead();
			logPrint("card: async off (ARM7 did not take the mailbox)\n");
		} else {
			engineMailboxStuck = true;
			statTimeouts++;
			setError("ARM7 still holds the card mailbox");
			logPrint("card: the ARM7 did not let go of the read mailbox after a failed arm; "
			         "async is off for the rest of this session and that memory is being kept\n");
		}
		return false;
	}

	lastCompletedSeq = 0;
	lastProgressVb = vblankCount;
	baseEngineChunks = baseEngineSectors = 0;   // the ARM7 zeroed them as it took the arm
	asyncArmed = true;
	return true;
}

}   // namespace

/* ---------------------------------------------------------------- timer ------------- */

u32 cardRunTimerTicks(void) {
	return (u16)tickGetCount();
}

u32 cardRunTicksToUs(u32 ticks) {
	// 64 system clocks a tick, 33 513 982 system clocks a second.
	return (u32)(((u64)ticks * 64000000ULL) / 33513982ULL);
}

void cardRunNoteRead(u32 startTicks, u32 startCalls, u32 bytes) {
	// Attribute the driver commands this one read caused, whichever path served it. On the
	// fread path those are libfat's 4KB pages; on the direct path they are our chunks.
	statReadCalls += my_sdio_readCalls - startCalls;
	const u32 ticks = (u32)(u16)(cardRunTimerTicks() - startTicks);
	const u32 us = cardRunTicksToUs(ticks);
	statReads++;
	statBytes += bytes;
	statUsTotal += us;
	if (us < statUsMin) statUsMin = us;
	if (us > statUsMax) statUsMax = us;
	int b = 0;
	if (us >= 16000) b = 5;
	else if (us >= 8000) b = 4;
	else if (us >= 4000) b = 3;
	else if (us >= 2000) b = 2;
	else if (us >= 1000) b = 1;
	statHist[b]++;
}

void cardRunStatsReset(void) {
	statReads = statBytes = statUsTotal = statErrors = 0;
	statReadCalls = statReadSectors = 0;
	baseDriverCalls = my_sdio_readCalls;
	baseDriverSectors = my_sdio_readSectorCount;
	statUsMin = 0xFFFFFFFF;
	statUsMax = 0;
	for (int i = 0; i < CARDRUN_HIST_BUCKETS; i++) statHist[i] = 0;
	statSubmits = statCompletions = statInflightUs = statInflightUsMax = 0;
	statLeadUs = statLeadUsMax = 0;
	statPendingPolls = statMaxDepth = statCancels = statTimeouts = 0;
	statEngineChunks = statEngineSectors = 0;
	if (asyncArmed) {
		mbInvalidateB();
		baseEngineChunks = mailbox.chunksDone;
		baseEngineSectors = mailbox.sectorsDone;
	}
}

u32 cardRunStatReads(void) { return statReads; }
u32 cardRunStatBytes(void) { return statBytes; }
u32 cardRunStatUsTotal(void) { return statUsTotal; }
u32 cardRunStatUsMin(void) { return statUsMin == 0xFFFFFFFF ? 0 : statUsMin; }
u32 cardRunStatUsMax(void) { return statUsMax; }
// Every CMD18 and every sector the whole menu moved in this window: libfat's lookups and
// page reads, this module's chunks, and the ARM7 engine's chunks, which never pass through
// my_sd.c at all and so have to come back through the mailbox.
u32 cardRunStatCalls(void) {
	return (my_sdio_readCalls - baseDriverCalls) + cardRunStatChunks();
}
u32 cardRunStatSectors(void) {
	u32 engine = statEngineSectors;
	if (asyncArmed) { mbInvalidateB(); engine += mailbox.sectorsDone - baseEngineSectors; }
	return (my_sdio_readSectorCount - baseDriverSectors) + engine;
}
u32 cardRunStatReadCalls(void) { return statReadCalls; }
u32 cardRunDriverCalls(void) { return my_sdio_readCalls; }
u32 cardRunStatErrors(void) { return statErrors; }
u32 cardRunStatHist(int bucket) {
	return (bucket >= 0 && bucket < CARDRUN_HIST_BUCKETS) ? statHist[bucket] : 0;
}
int cardRunChunkSectors(void) { return chunkSectors; }
const char *cardRunLastError(void) { return lastError; }
const char *cardRunGeometryLine(void) { return geomOk ? geomLine : lastError; }

/* ---------------------------------------------------------------- api --------------- */

bool cardRunAvailable(void) {
	if (ms().cardDirect == 0) { setError("off (CARD_DIRECT=0)"); return false; }

	// CARD_DIRECT doubles as the chunk-size lever for a hardware bisect: 1 keeps the
	// default, 8/16/32 pin the ARM7's longest unavailable window to 0.6/1.2/2.4 ms.
	if (ms().cardDirect >= CARDRUN_CHUNK_MIN) {
		int n = ms().cardDirect;
		if (n > CARDRUN_CHUNK_MAX) n = CARDRUN_CHUNK_MAX;
		chunkSectors = n;
	}

	// The ARM7 driver reaches the DSi SD only. A flashcard's fat: is mounted on a DLDI
	// interface the ARM9 drives itself, and the CycloDS iEvolution case makes the ARM7 wrap
	// an opaque DLDI blob (my_sdmmc.c:637) - neither is this sector space.
	if (!isDSiMode()) { setError("off (DS mode)"); return false; }
	if (!sys().isRunFromSD()) { setError("off (not running from SD)"); return false; }
	if (CARDRUN_DLDI_MARKER == 0x49444C44) { setError("off (dldi)"); return false; }

	return resolveGeometry();
}

u32 cardRunMostRuns(u32 bytes) { return resolveGeometry() ? bytes / (geom.sectorsPerCluster * CARDRUN_SECTOR) + 1 : 0; }

static bool openChecked(CardRun *cr, const char *path, FILE *f);

bool cardRunOpen(CardRun *cr, const char *path, FILE *f) {
	cr->armed = false;
	cr->runCount = 0; cr->size = 0; cr->firstCluster = 0; cr->sectorsTotal = 0;
	if (!cardRunAvailable()) return false;
	if (!path || strncmp(path, "sd:/", 4) != 0) { setError("not an sd: path"); return false; }
	return openChecked(cr, path, f);
}

// Any path on the card (Home inside a game names its files without "sd:"); a file that is not
// the card's own (nitro:) has no cluster of the card's and is refused here, anything else that
// does not resolve to the file's own bytes is refused by the self-check.
bool cardRunOpenAsSectors(CardRun *cr, const char *path, FILE *f) {
	cr->armed = false;
	cr->runCount = 0; cr->size = 0; cr->firstCluster = 0; cr->sectorsTotal = 0;
	if (!resolveGeometry()) return false;
	if (!path || !strncmp(path, "nitro:", 6)) { setError("not a file of the card's"); return false; }
	return openChecked(cr, path, f);
}

static bool openChecked(CardRun *cr, const char *path, FILE *f) {
	cr->armed = false;
	cr->runCount = 0;
	cr->size = 0;
	cr->firstCluster = 0;
	cr->sectorsTotal = 0;

	// The menu writes to this card while it runs - settings.ini, log.txt, preview.log,
	// recentlyplayed.ini - and any of those can move the FAT out from under a cached page.
	// A stale page yields a wrong run list, and the self-check cannot catch that: it reads
	// byte 0 and a window in the last run, both of which a plausibly-wrong chain can still
	// satisfy. One 4KB read an open is the whole price of not having to reason about it.
	fatPageLba = 0xFFFFFFFF;

	// st_ino is the directory entry's first cluster, FAT32 high word included
	// (_FAT_directory_entryStat); nds_loader_arm9.c:456 already hands the same field to
	// runNds as the file's cluster, so this is a dependency the menu already carries.
	struct stat st;
	if (stat(path, &st) != 0) { setError("stat failed"); return false; }
	if (st.st_size <= 0) { setError("empty file"); return false; }

	cr->size = (u32)st.st_size;
	cr->firstCluster = (u32)st.st_ino;
	if (!buildRuns(cr)) return false;
	if (!f || !selfCheck(cr, f)) return false;

	cr->armed = true;
	setError("ok");
	return true;
}

void cardRunClose(CardRun *cr) {
	cr->armed = false;
	cr->runCount = 0;
	cr->size = 0;
	cr->sectorsTotal = 0;
}

void cardRunDisarm(CardRun *cr) { cr->armed = false; }

// Validate a request and work out the sector span and the cache-maintenance base. Shared by
// the synchronous and the asynchronous entry points so the two can never disagree about what
// a request means.
static int prepare(CardRun *cr, void *dst, u32 fileOff, u32 *bytes,
                   u8 **baseOut, u32 *firstOut, u32 *endOut, bool needCacheLine) {
	if (!cr || !cr->armed || !dst || !*bytes) { setError("submit refused"); return CARDRUN_ERR_STATE; }
	if (fileOff >= cr->size) return CARDRUN_ERR_RANGE;
	if (*bytes > cr->size - fileOff) *bytes = cr->size - fileOff;

	const u32 skew = fileOff & (CARDRUN_SECTOR - 1);
	u8 *base = (u8 *)dst - skew;
	// Word alignment keeps the ARM7 on its 5-instruction drain loop; a 32-byte boundary is
	// additionally required for an asynchronous read, because the ARM9 is running during the
	// transfer and a cache line shared with any other object is the classic intermittent
	// corruption bug.
	const u32 mask = needCacheLine ? 31u : 3u;
	if ((((uintptr_t)base) & mask) != 0) {
		setError(needCacheLine ? "destination not 32-byte aligned" : "destination not word aligned");
		return CARDRUN_ERR_ALIGN;
	}
	*baseOut = base;
	*firstOut = fileOff / CARDRUN_SECTOR;
	*endOut = (fileOff + *bytes + CARDRUN_SECTOR - 1) / CARDRUN_SECTOR;
	return CARDRUN_DONE;
}

u32 cardRunReadSync(CardRun *cr, void *dst, u32 fileOff, u32 bytes) {
	u8 *base;
	u32 first, end;
	if (prepare(cr, dst, fileOff, &bytes, &base, &first, &end, false) != CARDRUN_DONE) return 0;
	// my_sdio_ReadSectors flushes each chunk itself, exactly as it does for libfat.
	return transferSync(cr, base, first, end) == CARDRUN_DONE ? bytes : 0;
}

cardRunHandle cardRunSubmit(CardRun *cr, void *dst, u32 fileOff, u32 bytes) {
	const bool wantAsync = (ms().cardAsync != 0) && !asyncRefused;
	if (wantAsync && !asyncArmed) armAsync();
	const bool async = asyncArmed;

	u8 *base;
	u32 first, end;
	if (prepare(cr, dst, fileOff, &bytes, &base, &first, &end, async) != CARDRUN_DONE) return -1;

	Op *op = opAlloc();
	if (!op) { setError("no free op slot"); return -1; }

	op->live = true;
	op->done = false;
	op->firstSeq = 0;
	op->base = base;
	op->rangeBytes = (end - first) * CARDRUN_SECTOR;
	op->delivered = bytes;
	op->submitTicks = cardRunTimerTicks();
	op->submitCalls = my_sdio_readCalls;
	op->submitChunks = asyncArmed ? mailbox.chunksDone : 0;
	op->submitVb = vblankCount;
	op->pendingPolls = 0;
	op->result = CARDRUN_PENDING;

	if (!async) {
		op->handle = (cardRunHandle)(++seqCounter);
		op->result = transferSync(cr, base, first, end);
		op->done = true;
		if (op->result != CARDRUN_DONE) { op->live = false; return -1; }
		statSubmits++;
		statCompletions++;
		cardRunNoteRead(op->submitTicks, op->submitCalls, bytes);
		return op->handle;
	}

	// The ARM9 must not touch the buffer again until DONE, so everything it might still
	// have dirty goes out now. DC_FlushRange on this build is clean AND invalidate, so this
	// also drops the stale lines the ARM7 is about to make wrong.
	DC_FlushRange(base, op->rangeBytes);

	u32 lastSeq = 0, firstSeq = 0;
	const int rc = publishAsync(cr, base, first, end, &lastSeq, &firstSeq);
	if (rc != CARDRUN_DONE) { op->live = false; return -1; }

	op->handle = (cardRunHandle)lastSeq;
	op->firstSeq = firstSeq;
	statSubmits++;
	return op->handle;
}

int cardRunPoll(cardRunHandle h) {
	Op *op = opFor(h);
	if (!op) return CARDRUN_ERR_STATE;
	if (op->done) return op->result;

	// What the ARM9 spends here is the whole of what the asynchronous path costs it, so the
	// read timer brackets THIS, not the submit. Bracketing the submit measured how long the
	// consumer chose not to look, which on a prefetch that runs a frame ahead is a frame
	// period - a true number that answers a question nobody asked, and reads in the log
	// exactly like a 50ms stall.
	const u32 pollTicks = cardRunTimerTicks();
	const u32 pollCalls = my_sdio_readCalls;

	mbInvalidateB();

	if ((u32)h <= mailbox.cancelSeq) {
		op->result = CARDRUN_ERR_CANCELLED;
		op->done = true;
		return op->result;
	}
	if (mailbox.errorCode && mailbox.errorSeq && mailbox.errorSeq <= (u32)h
	    && mailbox.errorSeq >= op->firstSeq) {
		op->result = CARDRUN_ERR_CARD;
		op->done = true;
		statErrors++;
		disarmAsync("ARM7 reported a card error");
		return op->result;
	}
	if (mailbox.completedSeq >= (u32)h) {
		// The bytes are in main RAM; drop anything the ARM9 may have speculatively pulled
		// into the cache for this range since the flush.
		DC_InvalidateRange(op->base, op->rangeBytes);
		op->result = CARDRUN_DONE;
		op->done = true;
		// Lead: submit to the poll that saw it land. This is how far AHEAD the prefetch is
		// running, not how long the transfer took - the ARM9 has no way to timestamp the
		// ARM7's completion, and `chunks per read` is the honest measure of the transfer.
		// A healthy lead is about one frame period; a lead near zero would mean the fetch
		// had become just-in-time and the overlap had been lost.
		const u32 lead = cardRunTicksToUs((u32)(u16)(cardRunTimerTicks() - op->submitTicks));
		statLeadUs += lead;
		if (lead > statLeadUsMax) statLeadUsMax = lead;
		statCompletions++;
		// The engine's chunks never pass through my_sd.c, so attribute them by hand or the
		// per-read figure counts only whatever else happened to use the card meanwhile.
		statReadCalls += mailbox.chunksDone - op->submitChunks;
		cardRunNoteRead(pollTicks, pollCalls, op->delivered);
		return CARDRUN_DONE;
	}

	op->pendingPolls++;
	statPendingPolls++;
	return CARDRUN_PENDING;
}

u32 cardRunDelivered(cardRunHandle h) {
	Op *op = opFor(h);
	if (!op) return 0;
	if (op->result != CARDRUN_DONE) return 0;
	const u32 n = op->delivered;
	op->live = false;          // the caller has the bytes; the slot is free
	return n;
}

void cardRunCancel(cardRunHandle h) {
	Op *op = opFor(h);
	if (!op) return;
	op->live = false;
	if (!asyncArmed || op->done) return;
	statCancels++;
	if ((u32)h > mailbox.cancelSeq) {
		mailbox.cancelSeq = (u32)h;
		mbFlushHead();
	}
	// Ordering is strictly FIFO, so this watermark also abandons anything submitted before
	// it - which is exactly what the one consumer of this API wants, and is why the caller
	// must not interleave two independent streams of requests without cancelling both.
	if (!waitNotBusy()) disarmAsync("ARM7 stayed busy through a cancel");
}

void cardRunShutdown(void) {
	if (!asyncArmed) return;
	stopEngine();
	// Deliberately NOT asyncRefused: a shutdown is the normal end of a preview, and the
	// next one re-arms. Only a failure makes the refusal permanent.
}

void cardRunTick(void) {
	if (!asyncArmed) return;
	mbInvalidateB();
	if (mailbox.completedSeq != lastCompletedSeq) {
		lastCompletedSeq = mailbox.completedSeq;
		lastProgressVb = vblankCount;
		return;
	}
	bool waiting = false;
	for (int i = 0; i < CARDRUN_OPS; i++) if (ops[i].live && !ops[i].done) waiting = true;
	if (!waiting) { lastProgressVb = vblankCount; return; }
	// 30 vblanks with something outstanding and nothing completing. The ARM7 is not coming
	// back; take the whole session to the synchronous path rather than hold a frame for ever.
	if (vblankCount - lastProgressVb >= 30) {
		statTimeouts++;
		disarmAsync("ARM7 made no progress for 30 vblanks");
	}
}

bool cardRunAsyncArmed(void) { return asyncArmed; }

bool cardRunBusy(void) {
	if (!asyncArmed) return false;
	for (int i = 0; i < CARDRUN_OPS; i++)
		if (ops[i].live && !ops[i].done) return true;
	return false;
}

u32 cardRunStatSubmits(void) { return statSubmits; }
u32 cardRunStatCompletions(void) { return statCompletions; }
u32 cardRunStatLeadUsAvg(void) { return statCompletions ? statLeadUs / statCompletions : 0; }
u32 cardRunStatLeadUsMax(void) { return statLeadUsMax; }
u32 cardRunStatPendingPolls(void) { return statPendingPolls; }
u32 cardRunStatMaxDepth(void) { return statMaxDepth; }
u32 cardRunStatCancels(void) { return statCancels; }
u32 cardRunStatTimeouts(void) { return statTimeouts; }
u32 cardRunStatChunks(void) {
	u32 n = statEngineChunks;
	if (asyncArmed) { mbInvalidateB(); n += mailbox.chunksDone - baseEngineChunks; }
	return n;
}
