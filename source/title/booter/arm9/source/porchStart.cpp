// porchStart.cpp - BOOT.NDS: the change-over (porchSwitch.h says how). Runs once at power-on, after the card is started and before the card library sees it: that keeps
// sectors in memory, and to make it start afresh would be a second start of the card. On a card that never had an update it reads two folders and writes nothing.
#include <nds.h>
#include <fat.h>
#include <cstdio>
#include "porchSwitch.h"
#include "startWait.h"

extern const DISC_INTERFACE __my_io_dsisd;
static bool cardRead(void *, uint32_t sector, uint32_t count, void *to) { return __my_io_dsisd.readSectors(sector, count, to); }
static bool cardWrite(void *, uint32_t sector, const void *from) { return __my_io_dsisd.writeSectors(sector, 1, from); }

// False: the card could not be read, so nothing was looked at
static bool porchStart(void) {
	static PorchSwitch::Volume card({cardRead, cardWrite, nullptr});
	static PorchSwitch::Switch files(card);
	card.fresh();
	if (!card.mount()) return !card.unread();	// not a card for us, or one that did not answer
	const bool mark = files.open() && files.load();
	bool changed = false;
#ifdef START_PICTURE
	if (mark && (files.r.moving || files.r.state != PorchSwitch::Rest)) startWaitBegin();	// files go in or back: how long that takes is the card's affair
#endif
	if (mark) { scanKeys(); const uint32_t both = KEY_L | KEY_R; changed = files.start((keysHeld() & both) == both); }
	else files.none();
	// The menu looks for these words in BOOT.NDS before it prepares an update
	char line[160];
	snprintf(line, sizeof line, "Porchlight: %s, state %d, %s (%s)\n", !mark ? "no mark" : changed ? "looked after" : "as it was", files.r.state, PorchSwitch::whyText(files.r.why), PorchSwitch::kStarterSign);
	nocashMessage(line);
	return true;
}

// The card is started once, whatever comes after: the library gets it as one that runs already
static bool runs(void) { return true; }
bool porchMount(void) {
	static bool started, looked;
	if (!started && !(started = __my_io_dsisd.startup())) return false;
	if (!looked && !(looked = porchStart())) return started = false;	// a change cut off half-way has to be finished before anything of ours starts
	static DISC_INTERFACE card;	// the library keeps the address
	card = __my_io_dsisd;
	card.startup = runs;
	return fatMountSimple("sd", &card);
}
