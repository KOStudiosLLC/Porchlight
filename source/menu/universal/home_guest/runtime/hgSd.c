// Guest Home: SD sectors through nds-bootstrap's ARM7 Home service (ABI 2.2,
// homeGuestAbi.h section 3a).
//
// The menu's own SD driver (universal/sdmmc/arm9/source/my_sd.c) talks to the
// menu's own ARM7 program, which does not run during Home (study W7). In a
// guest, my_sd.c's disc interface calls these instead, so libfat, NitroFS and
// every file the menu reads work unchanged: the ARM7 key service reads the
// sectors with nds-bootstrap's SD driver into a buffer inside boot->lent[].
//
// One request at a time, from the main thread (libfat's only caller): the
// buffer's D-cache lines are cleaned and invalidated first, the request line
// is written back in two steps (fields, then seq), and the reply line is
// invalidated before every read of it. A buffer the ARM7 would refuse (not
// 32-byte aligned, or outside the lent ranges: a stack buffer is in lent_hi,
// but libfat's page cache comes from malloc with 8-byte alignment) goes
// through a bounce buffer in the image's own zero-filled data.
//
// General sector writes remain refused. The separate settings-record service
// accepts only a validated record in a preallocated, protected store.
#include <calico/types.h>
#include <calico/arm/cache.h>
#include <calico/arm/common.h>
#include <calico/nds/lcd.h>
#include <string.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
#if QUICK_SWAP
#include "common/home_hop.h"
#endif
#include "common/homeSettingsStoreFormat.h"

#define HG_SD_BOUNCE_SECTORS 32u // 16 KiB

static u8 s_bounce[HG_SD_BOUNCE_SECTORS * 512u] __attribute__((aligned(32)));
static u32 s_seq;
// A request the ARM7 has not answered yet: its reply lands in lent memory, so
// the guest must not leave until it is in (hgLeaveIfSafe, hgStartup.c).
static volatile u32 s_busy;
static u32 s_settingsUnsafe;
// A read nobody waits for (hgSdPost): its number while it is on its way, else 0. And how the last few ended, each beside its number:
// more than one asks (the music, the row's covers), and the numbers have gaps, for the reads that are waited for count too.
static volatile u32 s_posted;
#define HG_SD_ENDS 8u
static volatile struct { u32 number; s32 end; } s_ends[HG_SD_ENDS];
static u32 s_postedAt, s_postedSectors;
static bool postedIn(void);

bool hgSdBusy(void)
{
	return s_busy != 0 || s_settingsUnsafe != 0 || !postedIn();
}

// Counters for the report and the frame log.
u32 __hg_sd_requests, __hg_sd_sectors, __hg_sd_bounced, __hg_sd_errors, __hg_sd_lastStatus;
u32 __hg_sd_lines;                      // scanlines spent waiting for the service (all requests)

static volatile HomeGuestSd *mailbox(void)
{
	const HomeGuestBoot *b = hgBoot();
	return (b && b->sdMailbox) ? (volatile HomeGuestSd *)(uintptr_t)b->sdMailbox : NULL;
}

// A new Home within this pause has fresh BSS but the same mailbox.
// Never mistake the previous Home's last answer for this one's first.
void hgSdBegin(void)
{
	volatile HomeGuestSd *sd = mailbox();
	if (!sd) return;
	armDCacheInvalidate((void *)&sd->rep, sizeof(sd->rep));
	s_seq = sd->rep.seq;
}

bool hgSdAvailable(void)
{
	return mailbox() != NULL;
}

// The one place the guest may write and the ARM7 reads: a word of the request's line that no request uses. A request half written
// may go out with it, but the ARM7 looks at none before its seq, and that is written last.
void hgSdWord(uint32_t word)
{
	volatile HomeGuestSd *sd = mailbox();
	if (!sd) return;
	sd->req.reserved[0] = word;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
}

static bool insideLent(u32 a, u32 bytes)
{
	const HomeGuestBoot *b = hgBoot();
	for (u32 i = 0; i < b->lentCount; i++)
		if (a >= b->lent[i].start && a < b->lent[i].end && bytes <= b->lent[i].end - a)
			return true;
	return false;
}

// ---- A read that is not waited for --------------------------------------------------------------
// The ARM7 works on it while this processor goes on. There is one mailbox, so whatever asks next lets it end first (hgSdFinish),
// and Home does not leave before it is in (hgSdBusy). Asked for and taken by the first thread; any thread may see that it is in:
// whoever comes second finds s_posted already 0.
static bool postedIn(void)
{
	const u32 seq = s_posted;
	if (!seq) return true;
	volatile HomeGuestSd *sd = mailbox();
	if (!sd) { s_ends[s_postedAt].end = -1; s_posted = 0; return true; }
	armDCacheInvalidate((void *)&sd->rep, sizeof(sd->rep));
	if (sd->rep.seq != seq) return false;
	const u32 status = sd->rep.status;
	const u32 irq = armIrqLockByPsr();
	if (s_posted == seq) {
		__hg_sd_lastStatus = status;
		if (status == HGA_SD_OK) __hg_sd_sectors += s_postedSectors; else __hg_sd_errors++;
		s_ends[s_postedAt].end = status == HGA_SD_OK ? 1 : -1;
		s_posted = 0;
	}
	armIrqUnlockByPsr(irq);
	return true;
}

void hgSdFinish(void)
{
	while (!postedIn()) {}
}

bool hgSdPostOpen(void)
{
	return !postedIn();
}

u32 hgSdPost(u32 sector, u32 count, void *buffer)
{
	volatile HomeGuestSd *sd = mailbox();
	const u32 a = (u32)(uintptr_t)buffer;
	if (!sd || !count || count > HGA_SD_MAX_SECTORS || (a & 31) || !insideLent(a, count * 512u)) return 0;
	hgSdFinish();
	armDCacheFlush(buffer, count * 512u);
	// In one piece: a thread that comes between would wait for the answer to a question not yet asked.
	const u32 irq = armIrqLockByPsr();
	sd->req.op = HGA_SD_READ;
	sd->req.sector = sector;
	sd->req.count = count;
	sd->req.buffer = a;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	s_postedSectors = count;
	const u32 number = ++s_seq;
	s_postedAt = (s_postedAt + 1u) % HG_SD_ENDS;
	s_ends[s_postedAt].number = number;
	s_ends[s_postedAt].end = 0;
	s_posted = number;
	sd->req.seq = number;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	armIrqUnlockByPsr(irq);
	__hg_sd_requests++;
	++hgVisit[HV_sd_requests];
	return number;
}

int hgSdPosted(u32 number, bool wait)
{
	if (!number) return -1;
	while (!postedIn())
		if (s_posted == number && !wait) return 0;
		else if (s_posted != number) break;       // another's is on its way: this one has long ended
	for (u32 i = 0; i < HG_SD_ENDS; i++)
		if (s_ends[i].number == number) return s_ends[i].end;
	return -1;                                        // so long ago that nobody knows
}

// One request of at most HGA_SD_MAX_SECTORS into an ARM7-acceptable buffer.
static bool requestOp(u32 op, u32 sector, u32 count, void *buffer)
{
	volatile HomeGuestSd *sd = mailbox();
	if (!sd) { __hg_sd_lastStatus = HGA_SD_IO_ERROR; return false; }
	hgSdFinish();
#if QUICK_SWAP
	if (buffer)
#endif
	armDCacheFlush(buffer, count * 512u); // no line of the buffer is left in the cache
	sd->req.op = op;
	sd->req.sector = sector;
	sd->req.count = count;
	sd->req.buffer = (u32)(uintptr_t)buffer;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	const u32 seq = ++s_seq;
	s_busy = 1;
	sd->req.seq = seq;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	__hg_sd_requests++;
	u32 last = REG_VCOUNT & 0x1FF, lines = 0;
	for (;;) {
		armDCacheInvalidate((void *)&sd->rep, sizeof(sd->rep));
		if (sd->rep.seq == seq)
			break;
		const u32 v = REG_VCOUNT & 0x1FF;
		if (v != last) {
			lines += v > last ? v - last : v + 263u - last;
			last = v;
		}
	}
	__hg_sd_lines += lines;
    ++hgVisit[HV_sd_requests];
    hgVisit[HV_sd_lines] += lines;
    hgPeak(HV_sd_peak,lines);
    if (__hg_vblank_count <= hgVisit[HV_move_until]) {
        ++hgVisit[HV_sd_moving];
        hgVisit[HV_moving_sd_lines] += lines;
    }
	u32 status = sd->rep.status;
	// A successful settings reply must cover the entire requested buffer.
	if ((op == HGS_SD_READ || op == HGS_SD_COMMIT) &&
	    status == HGA_SD_OK && sd->rep.sectors != count) status = HGS_SD_UNCERTAIN;
	if ((op == HGS_SD_COMMIT || op == HGS_SD_READ) && status == HGS_SD_UNCERTAIN) s_settingsUnsafe = 1;
    if ((op == HGS_SD_READ || op == HGS_SD_COMMIT) && status == HGA_SD_OK) s_settingsUnsafe = 0;
    s_busy = 0;
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 9
	hgHwEarlyStop();
#endif
	hgLeaveIfSafe();   // a leave asked while this request was out is taken now
	__hg_sd_lastStatus = status;
	if (status != HGA_SD_OK) {
		__hg_sd_errors++;
		return false;
	}
	__hg_sd_sectors += count;
	return true;
}

#if QUICK_SWAP
// Games that wait (home_hop.h): one request, answered at once. false: not offered here. *no: 0 yes, else HOP_NO_*. word: the place's
// number, or PRINT's clock. to: lent memory of `bytes` for the answer or the picture, or none.
bool hgSdHop(u32 op, u32 word, void *to, u32 bytes, u32 *no)
{
	volatile HomeGuestSd *sd = mailbox();
	*no = 0;
	if (!sd || (to && !insideLent((u32)(uintptr_t)to, bytes))) return false;
	if (to) armDCacheFlush(to, bytes);
	const bool ok = requestOp(op, word, to ? 1 : 0, to);
	*no = sd->rep.sectors;                 // (the line was read with the reply and nobody writes it before the next request but its live words)
	if (!ok && __hg_sd_lastStatus == HGA_SD_BAD_REQUEST) { *no = HOP_NO_GAME; return true; }      /* a loader without the hop: the held program is none that can wait */
	if (ok && to && op != HGA_SD_HOP_PRINT) armDCacheInvalidate(to, bytes);
	return ok;
}
// How far the running game is out [0] and the other one in [1], of how many [2].
void hgSdHopLive(u32 live[3])
{
	volatile HomeGuestSd *sd = mailbox();
	live[0] = live[1] = live[2] = 0;
	if (!sd) return;
	armDCacheInvalidate((void *)&sd->rep, sizeof(sd->rep));
	for (int i = 0; i < 3; i++) live[i] = sd->rep.reserved[i];
}
#endif

// The lid (interface 2.5, section 3a): the one HGA_SD_SLEEP request. It comes back when the lid has been
// open for two frames; idle() is called between looks at the answer (a wait for the next vertical blank).
// Returns the answer's status; *framesShut = the frames the lid was shut. Main thread, no request open.
u32 hgSdLidSleep(u32 *framesShut, void (*idle)(void))
{
	volatile HomeGuestSd *sd = mailbox();
	if (framesShut) *framesShut = 0;
	if (!sd) return HGA_SD_IO_ERROR;
	hgSdFinish();
	sd->req.op = HGA_SD_SLEEP;
	sd->req.sector = 0;
	sd->req.count = 0;
	sd->req.buffer = 0;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	const u32 seq = ++s_seq;
	s_busy = 1;
	sd->req.seq = seq;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	for (;;) {
		armDCacheInvalidate((void *)&sd->rep, sizeof(sd->rep));
		if (sd->rep.seq == seq)
			break;
		if (idle) idle();
	}
	const u32 status = sd->rep.status;
	if (framesShut) *framesShut = sd->rep.sectors;
	s_busy = 0;
	hgLeaveIfSafe();   // a leave asked while this request was out is taken now
	return status;
}

// The screens' brightness (HGA_SD_BRIGHTNESS). Main thread. A read under way ends first: there is one place for answers, and this
// one's would stand where the read's is still looked for, without end.
u32 hgSdBrightness(u32 level)
{
	volatile HomeGuestSd *sd = mailbox();
	if (!sd) return HGA_SD_IO_ERROR;
	hgSdFinish();
	sd->req.op = HGA_SD_BRIGHTNESS;
	sd->req.sector = level;
	sd->req.count = 0;
	sd->req.buffer = 0;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	const u32 seq = ++s_seq;
	s_busy = 1;
	sd->req.seq = seq;
	armDCacheFlush((void *)&sd->req, sizeof(sd->req));
	do armDCacheInvalidate((void *)&sd->rep, sizeof(sd->rep)); while (sd->rep.seq != seq);
	const u32 status = sd->rep.status;
	s_busy = 0;
	hgLeaveIfSafe();   // a leave asked while this request was out is taken now
	return status;
}

// The card is out: a read failed, or none was made for a second (still), and the card's first sector, asked for twice, does not come either.
bool hgSdGone(bool still)
{
	static u32 errors, requests, at;
	if (!mailbox() || s_busy) return false;
	if (errors == __hg_sd_errors) {
		if (requests != __hg_sd_requests) { requests = __hg_sd_requests; at = __hg_vblank_count; }
		if (!still || __hg_vblank_count - at < 60u) return false;
	}
	bool gone = true;
	for (int i = 0; i < 2 && gone; ++i) gone = !requestOp(HGA_SD_READ, 0, 1, s_bounce) && __hg_sd_lastStatus == HGA_SD_IO_ERROR;
	errors = __hg_sd_errors; requests = __hg_sd_requests; at = __hg_vblank_count;
	return gone;
}

bool hgSdReadSectors(u32 sector, u32 count, void *buffer)
{
	u8 *out = (u8 *)buffer;
	const u32 a = (u32)(uintptr_t)buffer;
	if (!(a & 31) && insideLent(a, count * 512u)) {
		while (count) {
			const u32 n = count < HGA_SD_MAX_SECTORS ? count : HGA_SD_MAX_SECTORS;
			if (!requestOp(HGA_SD_READ, sector, n, out))
				return false;
			sector += n;
			count -= n;
			out += n * 512u;
		}
		return true;
	}
	while (count) {
		const u32 n = count < HG_SD_BOUNCE_SECTORS ? count : HG_SD_BOUNCE_SECTORS;
		if (!requestOp(HGA_SD_READ, sector, n, s_bounce))
			return false;
		memcpy(out, s_bounce, n * 512u);
		__hg_sd_bounced += n; hgVisit[HV_sd_bounced] += n;
		sector += n;
		count -= n;
		out += n * 512u;
	}
	return true;
}

// Writing (HGA_SD_WRITE), once the game is closed and the loader has taken note of it (HGA_SDW_AFTER_CLOSE); while it is held only with
// a loader that keeps watch over what is the game's (HGA_SDW_ON). With any other nothing is written. A piece the card did not take
// ends the writing of this visit.
static bool s_writeFailed, s_gameClosed;
static volatile bool s_wrote; static volatile u32 s_wroteAt;
// Something is being written: a piece went out in the last half second. What writes a file says nothing of its end here.
bool hgSdUnfinished(void) { return s_wrote && __hg_vblank_count - s_wroteAt < 30u; }
// But this one did: what it has just written is whole, and before it nobody else had a change half done (hgSdUnfinished was false when it began).
void hgSdWhole(void) { s_wrote = false; }
void hgSdGameClosed(void) { s_gameClosed = true; }
void hgSdWriteNoMore(void) { s_writeFailed = true; }
bool hgSdWriteLost(void) { return s_writeFailed; }
bool hgSdMayWrite(void)
{
	const volatile HomeGuestBoot *b = hgBoot();
	return b && (b->sdWrite & (s_gameClosed ? HGA_SDW_AFTER_CLOSE : HGA_SDW_ON)) && !s_writeFailed && !s_settingsUnsafe;
}
bool hgSdWriteSectors(u32 sector, u32 count, const void *buffer)
{
	const u8 *in = (const u8 *)buffer;
	if (!hgSdMayWrite()) return false;
	while (count) {
		const u32 n = count < HG_SD_BOUNCE_SECTORS ? count : HG_SD_BOUNCE_SECTORS;
		memcpy(s_bounce, in, n * 512u);
		s_wroteAt = __hg_vblank_count; s_wrote = true;
		// The game's save may still be on its way to the card (it was made just before the tap): the loader says "not now" until it is there.
		bool out = requestOp(HGA_SD_WRITE, sector, n, s_bounce);
		for (u32 from = __hg_vblank_count; !out && __hg_sd_lastStatus == HGA_SD_WRITES_OFF && __hg_vblank_count - from < 180u; ) {
			for (const u32 at = __hg_vblank_count; __hg_vblank_count == at; ) {}
			out = requestOp(HGA_SD_WRITE, sector, n, s_bounce);
		}
		s_wroteAt = __hg_vblank_count;
		if (!out || mailbox()->rep.sectors != n) { s_writeFailed = true; return false; }
		sector += n; count -= n; in += n * 512u;
	}
	return true;
}

uint32_t hgSettingsRecord(unsigned op, unsigned index, void *record) {
    const HomeGuestBoot *b = hgBoot();
    if (!b || b->settingsRecords != HGS_STORE_SLOTS ||
        (op != HGS_SD_READ && op != HGS_SD_COMMIT)) return HGA_SD_WRITES_OFF;
    if (op == HGS_SD_COMMIT) memcpy(s_bounce, record, 512);
    const bool ok = requestOp(op, index, 1, s_bounce);
    if (ok && op == HGS_SD_READ) memcpy(record, s_bounce, 512);
    return ok ? HGA_SD_OK : __hg_sd_lastStatus;
}

// No second cache: the caller borrows this buffer only until its next IO.
// requestOp retires the ARM7 write before polling a pending Home leave.
const uint8_t *hgSettingsRead(unsigned index, unsigned count) {
    const HomeGuestBoot *b = hgBoot();
    if (!b || b->settingsRecords != HGS_STORE_SLOTS || !count ||
        count > HGS_SD_READ_MAX || index >= HGS_STORE_SECTORS ||
        count > HGS_STORE_SECTORS - index) return NULL;
    _Static_assert(HGS_SD_READ_MAX <= HG_SD_BOUNCE_SECTORS, "settings batch fits existing bounce buffer");
    return requestOp(HGS_SD_READ, index, count, s_bounce) ? s_bounce : NULL;
}
