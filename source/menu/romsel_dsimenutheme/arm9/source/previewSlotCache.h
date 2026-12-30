#pragma once
// Lazy 16-bit RGB slots for the per-title preview.
//
// The menu used to take one contiguous block of three 96KiB frames in
// gamePreviewSelect and gamePreviewPrimeFrame0, including when the title
// was video and only slot 0 was ever a picture. These slots are separate
// allocations. slot(n) is null until that frame has been ensured, and it
// is never an interior pointer of another slot.
//
// Video ensures slot 0 only, which is the 192KiB the other two frames
// used to reserve. A still ensures each index as that frame is stored,
// up to three, and those bytes survive release so the same title comes
// back with the same pixels. Release does not free and does not publish.
//
// A failed ensure leaves that slot null, does not free its siblings, and
// cannot be marked ready. Callers mark a frame ready only after every
// pixel of a complete frame is in the slot.

#include <cstddef>
#include <cstdint>
#include <new>

class PreviewFrameSlots {
public:
	static constexpr int kCount = 3;
	static constexpr std::size_t kPixels = 256u * 192u;
	static constexpr std::size_t kBytes = kPixels * sizeof(std::uint16_t);
	static constexpr std::size_t kVideoUnusedBytes = 2u * kBytes;

	static_assert(kBytes == 96u * 1024u, "one still frame is 96KiB of RGB");
	static_assert(kVideoUnusedBytes == 192u * 1024u, "video does not reserve slots 1 and 2");

	PreviewFrameSlots() = default;
	PreviewFrameSlots(const PreviewFrameSlots &) = delete;
	PreviewFrameSlots &operator=(const PreviewFrameSlots &) = delete;
	~PreviewFrameSlots() { freeAll(); }

	// Null when i is out of range or that slot has not been allocated.
	std::uint16_t *slot(int i) const {
		if (i < 0 || i >= kCount) return nullptr;
		return slot_[i];
	}
	bool allocated(int i) const { return slot(i) != nullptr; }
	int allocatedCount() const {
		int n = 0;
		for (int i = 0; i < kCount; i++)
			if (slot_[i]) n++;
		return n;
	}
	bool any() const {
		for (int i = 0; i < kCount; i++)
			if (slot_[i]) return true;
		return false;
	}

	// Ready only after markReady, and only while the slot is still allocated.
	bool ready(int i) const {
		return i >= 0 && i < kCount && slot_[i] && ready_[i];
	}

	// Slot 0 only. Slots 1 and 2 are not allocated and not cleared.
	bool ensureVideo() { return ensureIndex(0); }

	// One still frame. An index outside 0..2 allocates nothing.
	bool ensureStill(int index) { return ensureIndex(index); }

	// False when the slot is missing: an incomplete or absent frame stays unready.
	bool markReady(int index) {
		if (!slot(index)) return false;
		ready_[index] = true;
		return true;
	}

	// Drops the published flags only. Pixels and allocations stay.
	void clearReady() {
		for (int i = 0; i < kCount; i++) ready_[i] = false;
	}

	// gamePreviewRelease. Storage, pixels and ready flags are kept so a
	// repeat selection of the same stills does not decode again and does
	// not allocate again. Video therefore stays at whatever it ensured
	// (slot 0) instead of growing back to three frames.
	std::size_t keepAcrossRelease() const { return live_; }

	std::size_t bytesLive() const { return live_; }
	std::size_t bytesPeak() const { return peak_; }
	int attempts(int i) const { return (i >= 0 && i < kCount) ? attempts_[i] : 0; }
	int failures(int i) const { return (i >= 0 && i < kCount) ? failures_[i] : 0; }

	// Host tests inject one refused allocation. Firmware never calls this.
	// Ignored when that slot is already resident: a failure must not drop
	// a frame the menu is still showing.
	void failNextAllocation(int index) { failNext_ = index; }

	// Free one slot once. A null or out-of-range slot is left alone.
	// Peak is a high-water mark and does not fall.
	void freeSlot(int index) {
		if (index < 0 || index >= kCount || !slot_[index]) return;
		delete[] slot_[index];
		slot_[index] = nullptr;
		ready_[index] = false;
		if (live_ >= kBytes) live_ -= kBytes;
		else live_ = 0;
	}

	void freeAll() {
		for (int i = 0; i < kCount; i++) freeSlot(i);
	}

private:
	bool ensureIndex(int index) {
		if (index < 0 || index >= kCount) return false;
		if (slot_[index]) return true;
		attempts_[index]++;
		if (failNext_ == index) {
			failNext_ = -1;
			failures_[index]++;
			return false;
		}
		std::uint16_t *born = new (std::nothrow) std::uint16_t[kPixels];
		if (!born) {
			failures_[index]++;
			return false;
		}
		slot_[index] = born;
		live_ += kBytes;
		if (live_ > peak_) peak_ = live_;
		return true;
	}

	std::uint16_t *slot_[kCount] = {};
	bool ready_[kCount] = {};
	std::size_t live_ = 0;
	std::size_t peak_ = 0;
	int attempts_[kCount] = {};
	int failures_[kCount] = {};
	int failNext_ = -1;
};
