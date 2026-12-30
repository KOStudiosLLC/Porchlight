// PreviewFrameSlots is the allocator gamePreview.cpp uses for the three
// 96KiB RGB still frames. Video must take slot 0 only (192KiB left
// unallocated). Stills take frames 0, then 1, then 2, and release keeps
// those pixels. A refused allocation leaves that slot null, does not free
// the others, and cannot be marked ready.
//
// This file calls that production helper. It does not reimplement the
// preview player.
#include "previewSlotCache.h"

#include <cstdio>
#include <cstdint>
#include <cstring>

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what) {
	checks++;
	if (ok) return;
	failures++;
	std::fprintf(stderr, "FAIL %s\n", what);
}

static void fill(std::uint16_t *p, std::uint16_t pix) {
	for (std::size_t i = 0; i < PreviewFrameSlots::kPixels; i++) p[i] = pix;
}

static bool isFill(const std::uint16_t *p, std::uint16_t pix) {
	for (std::size_t i = 0; i < PreviewFrameSlots::kPixels; i++)
		if (p[i] != pix) return false;
	return true;
}

static void testVideoOnly() {
	PreviewFrameSlots slots;
	check(slots.ensureVideo(), "video ensure slot 0");
	check(slots.allocated(0) && !slots.allocated(1) && !slots.allocated(2), "video allocates only slot 0");
	check(slots.allocatedCount() == 1, "video slot count is 1");
	check(slots.attempts(0) == 1 && slots.attempts(1) == 0 && slots.attempts(2) == 0, "video never asks for slots 1 or 2");
	check(slots.bytesLive() == PreviewFrameSlots::kBytes, "video live bytes are one frame");
	check(slots.bytesPeak() == PreviewFrameSlots::kBytes, "video peak bytes are one frame");
	check(PreviewFrameSlots::kVideoUnusedBytes == 192u * 1024u, "video saving is 192KiB");
	check(!slots.ready(0), "ensure does not publish the frame");

	std::uint16_t *frame = slots.slot(0);
	check(frame != nullptr, "slot 0 pointer");
	fill(frame, 0x1111);
	check(!slots.markReady(1) && !slots.ready(1), "cannot publish missing slot 1");
	check(slots.markReady(0) && slots.ready(0), "complete slot 0 can be published");

	const std::size_t kept = slots.keepAcrossRelease();
	check(kept == slots.bytesLive(), "release reports the bytes it kept");
	check(slots.slot(0) == frame && isFill(frame, 0x1111), "release keeps slot 0 pixels");
	check(slots.ready(0), "plain release keeps the still ready");
	check(!slots.allocated(1) && !slots.allocated(2), "release does not grow a video to three slots");

	check(slots.ensureVideo(), "second video ensure");
	check(slots.slot(0) == frame && slots.attempts(0) == 1, "repeat video selection does not allocate again");
	check(slots.bytesPeak() == PreviewFrameSlots::kBytes, "repeat video peak stays one frame");

	slots.clearReady();
	check(!slots.ready(0) && isFill(frame, 0x1111) && slots.bytesLive() == PreviewFrameSlots::kBytes,
	      "clearing ready drops the flag, not the pixels or the slot");
}

static void testStillsGrowOneAtATime() {
	PreviewFrameSlots slots;
	check(slots.ensureStill(0), "still 0");
	check(slots.bytesLive() == PreviewFrameSlots::kBytes && slots.bytesPeak() == PreviewFrameSlots::kBytes,
	      "first still is one frame, not three");
	check(!slots.allocated(1) && !slots.allocated(2), "frames 1 and 2 wait");

	check(slots.ensureStill(1), "still 1");
	check(slots.bytesLive() == 2 * PreviewFrameSlots::kBytes, "two stills are two frames");
	check(slots.ensureStill(2), "still 2");
	check(slots.allocatedCount() == 3, "three stills allocate three slots");
	check(slots.bytesLive() == 3 * PreviewFrameSlots::kBytes, "still live bytes");
	check(slots.bytesPeak() == 3 * PreviewFrameSlots::kBytes, "still peak bytes");

	std::uint16_t *s0 = slots.slot(0);
	std::uint16_t *s1 = slots.slot(1);
	std::uint16_t *s2 = slots.slot(2);
	check(s0 && s1 && s2, "three still pointers");
	check(s0 != s1 && s1 != s2 && s0 != s2, "slots are distinct allocations");
	fill(s0, 0x0001);
	fill(s1, 0x0002);
	fill(s2, 0x0003);
	check(slots.markReady(0) && slots.markReady(1) && slots.markReady(2), "publish three complete stills");

	// Freeing slot 0 must not be freeing a block that also holds slot 1.
	slots.freeSlot(0);
	check(slots.slot(0) == nullptr && !slots.ready(0), "slot 0 freed once");
	check(isFill(s1, 0x0002) && isFill(s2, 0x0003), "sibling slots survive freeing slot 0");
	check(slots.bytesLive() == 2 * PreviewFrameSlots::kBytes, "live bytes fall by one frame");
	check(slots.bytesPeak() == 3 * PreviewFrameSlots::kBytes, "peak remembers the three frames");
	slots.freeSlot(0);
	check(isFill(s1, 0x0002), "second free of slot 0 is a no-op");

	check(slots.ensureStill(0), "slot 0 returns for the same still");
	check(slots.bytesLive() == 3 * PreviewFrameSlots::kBytes, "restored still set is three frames");
	check(slots.bytesPeak() == 3 * PreviewFrameSlots::kBytes, "restoring slot 0 does not raise the peak");
	check(!slots.ready(0), "a fresh slot 0 is not published");
	fill(slots.slot(0), 0x0001);
	check(slots.markReady(0), "republish slot 0");
}

static void testRepeatedSelectionRelease() {
	PreviewFrameSlots video;
	check(video.ensureVideo(), "select video");
	fill(video.slot(0), 0x0A0A);
	check(video.markReady(0), "video frame stored in slot 0");
	check(video.keepAcrossRelease() == PreviewFrameSlots::kBytes, "release video");
	check(video.ensureVideo() && video.slot(0) && isFill(video.slot(0), 0x0A0A), "reselect video, same pixels");
	check(video.keepAcrossRelease() == PreviewFrameSlots::kBytes, "release video again");
	check(video.attempts(1) == 0 && video.attempts(2) == 0, "repeated video release never touches slots 1 or 2");
	check(video.bytesPeak() == PreviewFrameSlots::kBytes, "repeated video peak is one frame");

	PreviewFrameSlots stills;
	const std::uint16_t pix[3] = {0x1111, 0x2222, 0x3333};
	std::uint16_t *ptr[3] = {};
	for (int i = 0; i < 3; i++) {
		check(stills.ensureStill(i), "select still frame");
		ptr[i] = stills.slot(i);
		fill(ptr[i], pix[i]);
		check(stills.markReady(i), "publish still frame");
	}
	check(stills.keepAcrossRelease() == 3 * PreviewFrameSlots::kBytes, "release stills");
	for (int i = 0; i < 3; i++) {
		check(stills.ensureStill(i) && stills.slot(i) == ptr[i] && isFill(ptr[i], pix[i]) && stills.ready(i),
		      "reselect stills keeps order, pointer and pixels");
	}
	check(stills.attempts(0) == 1 && stills.attempts(1) == 1 && stills.attempts(2) == 1,
	      "reselect does not allocate the stills again");
	stills.clearReady();
	check(!stills.ready(0) && !stills.ready(1) && !stills.ready(2), "animated release clears ready");
	check(isFill(ptr[0], pix[0]) && isFill(ptr[1], pix[1]) && isFill(ptr[2], pix[2]),
	      "animated release does not change still pixels");
	check(stills.bytesLive() == 3 * PreviewFrameSlots::kBytes, "animated release keeps the three frames");
}

static void testAllocFailures() {
	{
		PreviewFrameSlots slots;
		slots.failNextAllocation(0);
		check(!slots.ensureVideo(), "slot 0 allocation failure");
		check(!slots.allocated(0) && slots.slot(0) == nullptr, "failed slot 0 stays null");
		check(!slots.markReady(0) && !slots.ready(0), "failed slot 0 is not published");
		check(slots.bytesLive() == 0 && slots.bytesPeak() == 0, "failed video allocates nothing");
		check(slots.failures(0) == 1 && slots.attempts(0) == 1, "slot 0 failure counted");
		check(slots.ensureVideo() && slots.allocated(0), "slot 0 succeeds after the injected failure");
		check(slots.bytesPeak() == PreviewFrameSlots::kBytes, "peak after a recovered slot 0 failure");
	}
	{
		PreviewFrameSlots slots;
		check(slots.ensureStill(0), "still 0 before slot 1 fails");
		fill(slots.slot(0), 0x00AA);
		check(slots.markReady(0), "publish still 0");
		slots.failNextAllocation(1);
		check(!slots.ensureStill(1), "slot 1 allocation failure");
		check(slots.slot(1) == nullptr && !slots.ready(1), "failed slot 1 stays null and unready");
		check(isFill(slots.slot(0), 0x00AA) && slots.ready(0), "slot 0 survives slot 1 failure");
		check(slots.bytesLive() == PreviewFrameSlots::kBytes, "slot 1 failure does not free slot 0");
		check(slots.ensureStill(2) && slots.allocated(2), "slot 2 is independent of slot 1");
		fill(slots.slot(2), 0x00CC);
		check(slots.markReady(2), "publish slot 2 while slot 1 is missing");
		check(!slots.ready(1), "slot 1 is still unpublished");
		check(slots.ensureStill(1) && slots.allocated(1) && !slots.ready(1), "slot 1 allocates later, unready");
		check(isFill(slots.slot(0), 0x00AA) && isFill(slots.slot(2), 0x00CC), "earlier still pixels unchanged");
		check(slots.bytesPeak() == 3 * PreviewFrameSlots::kBytes, "peak counts each recovered still once");
	}
	{
		PreviewFrameSlots slots;
		check(slots.ensureStill(0) && slots.ensureStill(1), "frames 0 and 1 before slot 2 fails");
		fill(slots.slot(0), 0x000A);
		fill(slots.slot(1), 0x000B);
		const std::size_t before = slots.bytesLive();
		slots.failNextAllocation(2);
		check(!slots.ensureStill(2) && slots.slot(2) == nullptr && !slots.markReady(2), "slot 2 allocation failure");
		check(slots.bytesLive() == before && isFill(slots.slot(0), 0x000A) && isFill(slots.slot(1), 0x000B),
		      "slot 2 failure leaves 0 and 1 in place");
		check(slots.failures(2) == 1 && slots.attempts(2) == 1 && slots.attempts(0) == 1, "only slot 2 was attempted again");
		// An armed failure must not discard a frame that is already on screen.
		slots.failNextAllocation(0);
		check(slots.ensureStill(0) && isFill(slots.slot(0), 0x000A), "failure injection does not drop a resident slot");
		check(slots.failures(0) == 0, "resident slot does not count as a failed allocation");
	}
	{
		PreviewFrameSlots slots;
		const std::size_t before = slots.bytesLive();
		check(!slots.ensureStill(-1) && !slots.ensureStill(3) && !slots.ensureStill(99), "index outside 0..2 fails");
		check(slots.bytesLive() == before && slots.allocatedCount() == 0, "out-of-range ensure allocates nothing");
		check(!slots.markReady(-1) && !slots.markReady(3) && slots.slot(-1) == nullptr && slots.slot(3) == nullptr,
		      "out-of-range slot is never a pointer");
		slots.freeSlot(-1);
		slots.freeSlot(3);
		slots.freeAll();
		slots.freeAll();
		check(slots.bytesLive() == 0, "freeAll twice does not underflow");
	}
}

static void testInFlightRelease() {
	PreviewFrameSlots slots;
	check(slots.ensureStill(1), "begin still 1");
	std::uint16_t *p = slots.slot(1);
	check(p != nullptr && !slots.ready(1), "in-flight frame is allocated and not published");
	p[0] = 0x1234;
	p[PreviewFrameSlots::kPixels - 1] = 0xABCD;
	check(slots.keepAcrossRelease() == PreviewFrameSlots::kBytes, "release during the load keeps the one in-flight slot");
	check(!slots.allocated(0) && !slots.allocated(2), "in-flight release did not allocate the other slots");
	check(slots.slot(1) == p && p[0] == 0x1234 && p[PreviewFrameSlots::kPixels - 1] == 0xABCD,
	      "in-flight pointer stays valid across release");
	check(!slots.ready(1), "release does not publish a partial frame");
	check(!slots.markReady(0), "a slot that was never taken cannot be published to cover the gap");
	fill(p, 0x2222);
	check(slots.markReady(1) && slots.ready(1) && isFill(p, 0x2222), "publish only once the frame is complete");
}

static void testVideoDoesNotEraseStills() {
	PreviewFrameSlots slots;
	check(slots.ensureStill(0) && slots.ensureStill(1) && slots.ensureStill(2), "stills resident before a video");
	fill(slots.slot(0), 0x0101);
	fill(slots.slot(1), 0x0202);
	fill(slots.slot(2), 0x0303);
	check(slots.markReady(0) && slots.markReady(1) && slots.markReady(2), "stills published");
	const std::size_t attempts0 = static_cast<std::size_t>(slots.attempts(0));
	check(slots.ensureVideo(), "video ensure while still slots are resident");
	check(slots.attempts(0) == static_cast<int>(attempts0) && slots.attempts(1) == 1 && slots.attempts(2) == 1,
	      "video ensure does not allocate when slot 0 is already kept");
	check(isFill(slots.slot(0), 0x0101) && isFill(slots.slot(1), 0x0202) && isFill(slots.slot(2), 0x0303),
	      "video ensure does not clear still pixels");
	check(slots.bytesPeak() == 3 * PreviewFrameSlots::kBytes, "peak stays the still set");
}

int main() {
	testVideoOnly();
	testStillsGrowOneAtATime();
	testRepeatedSelectionRelease();
	testAllocFailures();
	testInFlightRelease();
	testVideoDoesNotEraseStills();

	PreviewFrameSlots measured;
	measured.ensureVideo();
	const std::size_t peakVideo = measured.bytesPeak();
	PreviewFrameSlots stills;
	stills.ensureStill(0);
	stills.ensureStill(1);
	stills.ensureStill(2);
	const std::size_t peakStills = stills.bytesPeak();
	std::printf("peak_video_bytes=%zu\n", peakVideo);
	std::printf("peak_stills_bytes=%zu\n", peakStills);
	std::printf("video_saving_bytes=%zu\n", PreviewFrameSlots::kVideoUnusedBytes);
	std::printf("checks=%d failures=%d\n", checks, failures);
	if (peakVideo != PreviewFrameSlots::kBytes || peakStills != 3 * PreviewFrameSlots::kBytes) {
		std::fprintf(stderr, "FAIL measured peak video=%zu stills=%zu\n", peakVideo, peakStills);
		return 1;
	}
	return failures == 0 ? 0 : 1;
}
