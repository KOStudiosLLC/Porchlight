#include "coverLoad.h"

#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "common/lodepng.h"
#include "pngSize.h"
void navTakeCardBudget(void);   // navCatalogue.h: the ring and the other readers stand back for this pass

namespace {

constexpr size_t Piece = 16384;          // one read a pass: about 7 ms of card time on a console
constexpr size_t Largest = 256 * 1024;   // a cover file is 20 to 45 KiB; anything far larger is refused

enum class Phase { Idle, Open, Read, Queue, Decode, Ready, Failed };
Phase phase = Phase::Idle;
char path[256];
FILE *file = nullptr;
unsigned char *bytes = nullptr;          // the file, while this side still owns it
size_t size = 0, got = 0;
const unsigned char *resident = nullptr;

// What the decode's thread works on. From launch() until its `done` the thread
// owns every field but `wanted`; the menu's thread reads them only after `done`.
struct Work {
	const unsigned char *in = nullptr;
	size_t inBytes = 0;
	unsigned char *owned = nullptr;      // the file's bytes when they were read for this decode
	CoverPixels image;
	unsigned width = 0, height = 0, error = 0;
	volatile bool done = false;
	bool running = false;
	bool wanted = false;                 // false: cancelled, the picture is thrown away
} work;

Thread thread;
alignas(8) u8 stack[16384];

int decode(void *) {
	unsigned char *pixels = nullptr;     // null as well when there was no memory for it
	work.error = !pngFits(work.in, work.inBytes, 256, 192) ? 1 : lodepng_decode32(&pixels, &work.width, &work.height, work.in, work.inBytes);
	work.image.at.reset(pixels);
	work.image.bytes = pixels ? 4u * work.width * work.height : 0;
	work.done = true;
	return 0;
}

bool atOnce = false;                     // coverLoadAtOnce()

// The thread has finished: take its result, or throw it away.
void reap() {
	if (!work.running || !work.done) return;
	if (!atOnce) threadJoin(&thread);
	work.running = false;
	free(work.owned);
	work.owned = nullptr;
	if (!work.wanted) {
		work.image.clear();
		return;
	}
	work.wanted = false;
	if (work.error || !work.image.size()) {
		work.image.clear();
		phase = Phase::Failed;
	} else {
		phase = Phase::Ready;
	}
}

void launch() {
	work.in = resident ? resident : bytes;
	work.inBytes = size;
	work.owned = bytes;
	bytes = nullptr;
	work.width = work.height = work.error = 0;
	work.done = false;
	work.running = true;
	work.wanted = true;
	phase = Phase::Decode;
	if (atOnce) { decode(nullptr); reap(); return; }
	// Below the menu's own thread: it runs only while that one waits.
	threadPrepare(&thread, decode, nullptr, stack + sizeof(stack), MAIN_THREAD_PRIO + 8);
	threadAttachLocalStorage(&thread, nullptr);
	threadStart(&thread);
}

void fail() {
	if (file) fclose(file);
	file = nullptr;
	free(bytes);
	bytes = nullptr;
	phase = Phase::Failed;
}

}   // namespace

void coverLoadCancel() {
	if (file) fclose(file);
	file = nullptr;
	free(bytes);
	bytes = nullptr;
	if (phase == Phase::Decode) work.wanted = false;
	if (phase == Phase::Ready) work.image.clear();
	resident = nullptr;
	size = got = 0;
	path[0] = 0;
	phase = Phase::Idle;
}

static unsigned turn = 0;
unsigned coverLoadTurn() { return turn; }
void coverLoadStart(const char *file_, const unsigned char *resident_, size_t residentBytes) {
	coverLoadCancel(); ++turn;
	snprintf(path, sizeof(path), "%s", file_ ? file_ : "");
	resident = resident_;
	if (resident) {
		size = residentBytes;
		phase = Phase::Queue;
	} else {
		phase = path[0] ? Phase::Open : Phase::Failed;
	}
}

void coverLoadAtOnce(bool on) {          // not while a cover is on its way
	if (!work.running) atOnce = on;
}

CoverLoad coverLoadStep() {
	reap();
	switch (phase) {
	case Phase::Idle:
		return CoverLoad::Idle;
	case Phase::Open: {
		navTakeCardBudget();
		file = fopen(path, "rb");
		if (!file) { fail(); break; }
		struct stat st;
		if (fstat(fileno(file), &st) || st.st_size <= 0 || (size_t)st.st_size > Largest) { fail(); break; }
		size = (size_t)st.st_size;
		got = 0;
		bytes = (unsigned char *)malloc(size);
		if (!bytes) { fail(); break; }
		phase = Phase::Read;
		return CoverLoad::Busy;
	}
	case Phase::Read: {
		navTakeCardBudget();
		const size_t want = atOnce || size - got < Piece ? size - got : Piece;
		if (fread(bytes + got, 1, want, file) != want) { fail(); break; }
		got += want;
		if (got < size) return CoverLoad::Busy;
		fclose(file);
		file = nullptr;
		phase = Phase::Queue;
		[[fallthrough]];
	}
	case Phase::Queue:
		if (work.running) return CoverLoad::Busy;   // a cancelled decode is still ending
		launch();
		if (phase == Phase::Failed) break;
		return phase == Phase::Ready ? CoverLoad::Ready : CoverLoad::Busy;
	case Phase::Decode:
		return CoverLoad::Busy;
	case Phase::Ready:
		return CoverLoad::Ready;
	case Phase::Failed:
		break;
	}
	return phase == Phase::Ready ? CoverLoad::Ready : CoverLoad::Failed;
}

bool coverLoadTake(CoverPixels &image, unsigned &width, unsigned &height) {
	if (phase != Phase::Ready) return false;
	image.at = std::move(work.image.at);
	image.bytes = work.image.bytes;
	work.image.clear();
	width = work.width;
	height = work.height;
	phase = Phase::Idle;
	path[0] = 0;
	return true;
}

#if PORCH_UPDATES && !defined(HOME_GUEST)
bool coverLoadBusy() { return work.running && !work.done; }
#endif
