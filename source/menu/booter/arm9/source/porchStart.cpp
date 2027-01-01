// porchStart.cpp - BOOT.NDS: the change-over (porchSwitch.h says how). Runs once at power-on, after the card is started and before the card library sees it: that keeps
// sectors in memory, and to make it start afresh would be a second start of the card. On a card that never had an update it reads two folders and writes nothing.
#include <nds.h>
#include <fat.h>
#include <cstdio>
#include <cstring>
#include "porchSides.h"
#include "startWait.h"

extern const DISC_INTERFACE __my_io_dsisd;
static bool cardRead(void *, uint32_t sector, uint32_t count, void *to) { return __my_io_dsisd.readSectors(sector, count, to); }
static bool cardWrite(void *, uint32_t sector, const void *from) { return __my_io_dsisd.writeSectors(sector, 1, from); }

#ifdef START_PICTURE
// What the change-over is about to do, in the words of the page that fetched it (Porchlight 0.2 and later leave their name in update/version.lst: porchPack.h, Head)
static bool nameOf(PorchSwitch::Volume &card, uint32_t number, char name[16]) {
	for (const char *path : {PORCH_UPDATE "/version.lst", PORCH_UPDATE "/in/00.NEW", PORCH_UPDATE "/old/00.OLD"}) {
		PorchSwitch::Place p; PorchSwitch::Value v;
		if (!card.find(path, &p, &v) || v.size < 1024 || !card.sound(v)) continue;
		const uint8_t *b = card.sector(card.sectorAt(v, 0));
		if (!b || memcmp(b, "PORCHUP1", 8) || PorchSwitch::get32(b + 12) != number) continue;
		int i = 0;
		while (i < 15 && b[32 + i] > ' ' && b[32 + i] <= '~') { name[i] = b[32 + i] == '-' ? ' ' : (char)b[32 + i]; i++; }	// files are called "Beta-5", people read "Beta 5"
		name[i] = 0;
		return i && !b[32 + i];
	}
	return false;
}
static void announced(PorchSwitch::Volume &card, const PorchSwitch::Record &r, bool back) {
	using namespace PorchSwitch;
	const bool on = r.moving ? r.state == Trial : r.state == Go && !back;		// a new one goes in, or was going in when the power went
	const bool off = r.moving ? !on : r.state == Back || (r.state == Trial && (back || r.why || r.stood != 1)) || (back && r.oldGood && r.state != Go);
	if (!on && !off) return;
	char name[16], words[48];
	const bool known = nameOf(card, r.moving ? r.liveId : on ? r.inId : r.oldId, name);
	snprintf(words, sizeof words, known ? on ? "Updating to %s" : "Going back to %s" : on ? "Updating" : "Going back", name);
	startWaitUpdate(words, on);
}
#endif

// The other menu of this card (porchSides.h): TWiLight Menu++ is the live one. And this program was started there, under its name for that: Porchlight is wanted back
static bool twilight, home;
bool porchTwilight(void) { return twilight; }
void porchHome(void) { home = true; }

// Before anything else, for what the update below knows lies under these names. False: it stands half-way, or nobody can tell: a mark that cannot be read may say so.
// A card that never answers there goes on after ten times. step: L+R was for this change, whatever became of it
static bool porchSides(PorchSwitch::Volume &card, bool held, bool &step) {
	static PorchSides::Sides sides(card);
	static int again;
	const bool mark = sides.open() && sides.load();
	if (card.unread()) return ++again >= 10;
	if (!mark || !sides.halfWay()) sides.mended();
	if (!mark) return true;
	const bool back = held || home;
	step = sides.halfWay() || sides.twilight() || sides.m.wanted == PorchSides::Twilight;
#ifdef START_PICTURE
	const bool to = sides.halfWay() ? sides.twilight() : sides.m.wanted == PorchSides::Twilight && !back, turns = sides.halfWay() || to != sides.twilight();
	if (turns) startWaitUpdate(to ? "Starting TWiLight Menu++" : "Starting Porchlight", false);
#endif
	const bool moved = sides.start(back);
	twilight = sides.twilight();
	const bool half = sides.halfWay() && sides.saved();
#ifdef START_PICTURE
	if (turns && !half) startWaitThrough(moved && !twilight);
#endif
	nocashMessage(!half ? PorchSides::kCan : "two menus: half-way\n");
	return !half;
}

static bool wentBack;
bool porchWentBack(void) { return wentBack; }

// False: the card could not be read, or a change-over stands half-way: once more, with the card started afresh
static bool porchStart(void) {
	static PorchSwitch::Volume card({cardRead, cardWrite, nullptr});
	static PorchSwitch::Switch files(card);
	card.fresh();
	if (!card.mount()) return !card.unread();	// not a card for us, or one that did not answer
	scanKeys();
	const uint32_t both = KEY_L | KEY_R;
	const bool held = (keysHeld() & both) == both;
	bool step = false;
	if (!porchSides(card, held, step)) return false;
	if (twilight) return true;			// its files are none of the mark's: that one is at rest, and waits for ours
	const bool mark = files.open() && files.load();
	bool changed = false;
	if (mark) {
		const bool back = held && !step;		// L+R was for the other menu: one power-on goes one step
#ifdef START_PICTURE
		announced(card, files.r, back);			// how long it takes is the card's affair
#endif
		changed = files.start(back);
	}
	else files.none();
	const bool half = mark && files.r.moving && files.saved();
	// The version of before is live again
	const bool back = !half && changed && files.r.state == PorchSwitch::Rest && files.r.why != PorchSwitch::WhyNotWhole && files.r.why != PorchSwitch::WhyChanged;
	wentBack |= back;
#ifdef START_PICTURE
	// half: it is looked at again, and the porch stays as it is
	if (mark && !half) startWaitThrough(back || (changed && files.r.state == PorchSwitch::Trial));
#endif
	// The menu looks for these words in BOOT.NDS before it prepares an update
	char line[160];
	snprintf(line, sizeof line, "Porchlight: %s, state %d, %s (%s)\n", !mark ? "no mark" : changed ? "looked after" : "as it was", files.r.state, PorchSwitch::whyText(files.r.why), PorchSwitch::kStarterSign);
	nocashMessage(line);
	// Cut off half-way because the card fell silent, or not even the mark could be read: to open the card's files now would start a mixture of two versions. So the card
	// is started afresh and looked at again: what was begun is finished then, and nothing is begun a second time. A card that takes no write any more is never opened
	// half-way: main.cpp's tries end, and the page says that something is wrong with it. Without a mark there is nothing half-way: after ten times it goes on.
	static int again;
	return mark ? !half : !card.unread() || ++again >= 10;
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
	return fatMountSimple("sd", &card) || (started = false);	// the next try starts the card afresh
}
