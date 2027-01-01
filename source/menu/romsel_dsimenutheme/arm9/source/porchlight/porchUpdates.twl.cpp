// porchUpdates.cpp - the menu's side of an update, in small pieces while nobody touches anything. What it does by itself:
//   at the first start of a new version: says "good" once the page has lasted (porchMenu.h), then removes the parts nobody needs any more
//   update files somebody copied to the top of the card (porchlight-<version>.update): looks which is the newest that can go in, and says that it is there. It is
//   put together by the updates program (updates/), when the person says so in Settings, or behind the shut lid if updates are automatic
// The words for the Updates page in Settings lie in update/news.txt.
#include <nds.h>
#include <memory>
#include <new>
#include "common/twlmenusettings.h"
#include "../navHudNotice.h"
#include "porchMenu.h"
#include "porchCopied.h"
#include "porchSays.h"
#include "porchKeys.h"
#include "porchLamp.h"
#include "porchWifi.h"
#include "common/systemdetails.h"
#include <time.h>
#include "porchUpdates.h"
#include "porchDoor.h"
#ifndef HOME_GUEST
#include "common/systemdetails.h"
#include "../graphics/fontHandler.h"
#include "../ndsheaderbanner.h"
#include "../navDialogInput.h"
#include "../fileBrowse.h"
#include "../sound.h"
#ifdef WIDE_TILES
#include "../pages/yourDsi.h"
#include "updateWords.h"      // the updates program's own: the same words for the same trouble
#endif
#endif

using namespace PorchUpdate;
extern "C" const unsigned porchHere = kPorchHere;
extern volatile u32 vblankCount;
void navLogNote(const char *text);   // navCatalogue.cpp: one line in preview.log
bool coverLoadBusy();                // coverLoad.cpp: a cover is being decoded
extern const DISC_INTERFACE __my_io_dsisd;
#ifndef HOME_GUEST
extern bool showdialogbox, dbox_showIcon, dbox_selectMenu; extern void bgOperations(bool waitFrame);
#endif

void porchOtherBack(void);                       // porchOther.twl.cpp
namespace {
constexpr const char *kProgram = "sd:/_nds/TWiLightMenu/updates.srldr";
#if PORCH_ONLINE
constexpr bool kOnline = true;
#else
constexpr bool kOnline = false;                 // no server is built into the updates program: only what is copied to the card, and nobody is asked about a daily look
#endif
constexpr u32 kQuiet = 120;                                                     // pictures without a key before anything is done
constexpr u32 kLines = 263, kSpare = 8, kWait = 30;                            // the lines of a picture (63.6 us each); left alone before its end; pictures without room for a step, then one goes all the same

enum Doing : u8 { First, Look, Over } doing;
Porch *porch; Copied *search; PorchWifi onCard;          // onCard: update/wifi.bin, as it was read last
u32 fileWaits;                   // an update file that may go in while the lid is shut
u32 seen, quiet; bool said, may; u32 cost, worked;       // may: this picture; cost: lines a step takes, the mean of the last ones; worked: the picture of the last step
bool tells;                      // this start has something to say already (a new version's first, one that came back, a file that is there or did not go in): it asks nothing

u32 ms_(void) { return (u32)((u64)vblankCount * 1000000ull / 59826); }
bool readRaw(void *, uint32_t sector, uint32_t count, void *to) { return __my_io_dsisd.readSectors(sector, count, to); }
const Hands hands = {"sd:", readRaw, [](void *) { return false; }, nullptr};             // it hands nothing over itself

void note(const char *what, const char *more = "") { char l[160]; snprintf(l, sizeof l, "updates: %s%s", what, more); navLogNote(l); nocashMessage(l); nocashMessage("\n"); }
bool have(void) { if (!porch) porch = new (std::nothrow) Porch(hands); return porch; }
constexpr u32 kReady = 0x80000000u;             // in foundTold: that one was told of when it was ready, too
void sayFound(const char *version, bool ready = false) {        // a line has room for 24 letters
	char l[25]; const std::string name = Words::called(version); version = name.c_str(); const int n = (int)name.size();
	if (ready) snprintf(l, sizeof l, "Update %.*s is ready", n > 8 ? 8 : n, version); else snprintf(l, sizeof l, n > 4 ? "%.*s is available" : "Update %.*s is available", n > 11 ? 11 : n, version);
#ifdef WIDE_TILES
	hudNoticeAsks(NoticeDoes::Update, 0x5552, l, "What's new");        // and "Update now" stands there
#else
	hudNotice(0x5552, l, ready ? "Restart to install it" : "Press SELECT to see it");
#endif
}
// A Head is about a kilobyte, and the lid can shut over a page that is deep in the stack already: they lie on the heap. Without memory nothing is said or written; the next start does it.
std::unique_ptr<Head> room(void) { return std::unique_ptr<Head>(new (std::nothrow) Head); }
void drop(void) { delete search; search = nullptr; }
// All files were looked at. The newest that can go in is only offered. Of those that cannot, Settings speaks of the newest, and only if there is nothing better.
void over(void) {
	doing = Over; fileWaits = 0; if (!search) return;
	const auto h = room(); if (!h) return;
	PorchWifi &w = onCard; const Head *runs = have() && porch->runs(h.get()) ? h.get() : nullptr; const Copied::Best &b = search->best(); Copied::No no = search->no(); bool here = b.number, gone = false;
	if (here && access(kProgram, F_OK)) { here = false; no = {Copied::Computer, b.number, 0, {}, false}; memcpy(no.version, b.head.version, sizeof no.version - 1); }        // nothing here could put it in
	if (here) {
		fileWaits = b.number; note("an update file: ", b.file + 4);
		if (w.make() && w.found > b.number && w.found != w.copied && News::says("found")) return;              // the page has a newer one still, and that was said
		const bool other = w.found != b.number, tell = (w.foundTold & ~kReady) != b.number; if (other) w.found = w.copied = b.number;
		if (tell) w.foundTold = b.number;
		News::place(); News::put("found", runs, b.head); porchLamp(true);
		if ((other || tell) && w.save() && tell) { tells = true; sayFound(b.head.version); }
		return;
	}
	if (w.read() && w.copied) { gone = w.found == w.copied; if (gone) w.found = 0; w.copied = 0; w.save(); }
	if (w.found && News::says("found")) return;                                             // the page has one: that is the way
	if (!no.why) { if (News::says("refused") || (gone && News::says("found"))) { News::put("none", runs, "", ""); said = porch != nullptr; } return; }            // that file is gone: its parts go too
	if (no.again) fileWaits = no.number;
	News::place();
	if (News::refused(runs, no.version, no.why, no.lack)) { tells = true;
#ifdef WIDE_TILES
		hudNoticeAsks(NoticeDoes::Update, 0x5550, "Couldn't install update", "See why");
#else
		hudNotice(0x5550, "Couldn't install update", "Press SELECT to see why");
#endif
	}         // said once for this file and this reason
}
void isGood(void) { const auto h = room(); note("the new version is good"); if (h && porch->runs(h.get())) { News::put("now", h.get(), *h); char l[25]; snprintf(l, sizeof l, "Updated to %.8s", Words::called(h->version).c_str()); 
#ifdef WIDE_TILES
	if (YourDsi::newsUnread()) hudNoticeAsks(NoticeDoes::News, 0x5553, l, "What's new"); else
#endif
	hudNotice(0x5553, l); } said = true; }     // and the parts nobody needs go

// What the updates program left: the console had to be restarted, there is a newer version, or it is on the card and goes in at the next start. Each is said
// once; the lamp stays while the version waits.
void wifiSays(Porch::Now now) {
	PorchWifi &w = onCard; if (!w.read()) return;
	const auto h = room(); if (!h) return;
	const bool newer = now == Porch::Rests && w.found && porch->runs(h.get()) && w.found > h->number && w.found != w.copied && News::says("found");      // a file: once it is seen to be there still
	const bool ready = now == Porch::Waits && w.found && News::says("ready"); const u32 what = w.found | (ready ? kReady : 0);
	const bool hung = w.hung != w.hungTold, tell = ready ? w.foundTold != what : newer && (w.foundTold & ~kReady) != w.found;
	if (newer) porchLamp(true);
	if (!hung && !tell) return;
	w.hungTold = w.hung; if (!hung) w.foundTold = what;
	if (!w.save()) return;
	if (hung) { hudNotice(0x5551, "Your DSi restarted", "Wi-Fi stopped working"); return; }
	char b[News::kBytes + 1]; b[News::kBytes] = 0; char *v = News::read(b) ? strchr(b, '\n') : nullptr; if (v) v = strchr(v + 1, '\n');
	if (v) sayFound(v + 1, ready);
}

void first(void) {
	porchOtherBack();
	doing = Look;
	if (!have()) return;
	if (access("sd:" PORCH_UPDATE "/mark.bin", F_OK)) { wifiSays(Porch::Rests); return; }      // never an update here: nothing is taken, and nothing but the note of a look is read
	static const char *const words[] = {"never", "at rest", "on trial", "the new version did not start well, the old one is back", "one waits for the next start", "one is ready and waits until no game does any more"};
	const Porch::Now now = porch->begin(); tells = now == Porch::OnTrial || now == Porch::CameBack; note(words[now]);
	if (now == Porch::Waits || now == Porch::Kept) doing = Over;
	porchLamp(now == Porch::Waits || now == Porch::Kept || now == Porch::CameBack);
	if (now == Porch::CameBack && News::told() != porch->refused()) {          // said once; the lamp stays
		const auto runs = room(), other = room();
		if (runs && other) {
			const bool a = porch->runs(runs.get()), b = porch->wordsOf(false, other.get());
			News::put("back", a ? runs.get() : nullptr, b ? other->version : "", "", porch->refused()); hudNotice(0x5550, "The update didn't work", "The old version is back");
		}
	}
	if (now != Porch::OnTrial) wifiSays(now);
	if (now == Porch::Rests && News::says("ready")) isGood();          // something was started from the page before it could say so
}
void look(void) {
	if (!search) {
		onCard.read();
		if (!(search = new (std::nothrow) Copied({"sd:", nullptr, nullptr}, kKeys, kKeyCount, porch ? porch->refused() : 0, onCard.no, 0))) { over(); return; }
	}
	if (search->step()) return;
	over(); drop();
}
} // namespace

static void porchUpdatesChosen(void);
static bool page;                               // it stood, at least for one picture
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
// What the page Your DSi says of an update, each time it comes: the note that is on the card, and only what still holds.
static bool newsForPage(YourDsi::Parts::News &to) {
	YourDsi::parts.server = kOnline && !access(kProgram, F_OK);
	char b[News::kBytes + 1]; b[News::kBytes] = 0; if (!News::read(b)) return false;
	const char *l[5]; char *at = b; for (const char *&one : l) { one = at; at = strchr(at, '\n'); if (!at) return false; *at++ = 0; }      // state, the version that runs, the other one; why, and how many MB
	PorchWifi w; const bool not_ = doing != Over && !strcmp(l[0], "found") && w.read() && w.no.number && w.no.number == w.found && w.found == w.copied;      // the program did not take it, and the card has not been looked at since
	if (!not_ && (!strcmp(l[0], "found") || !strcmp(l[0], "ready"))) {
		if (!porchLampIs() && doing == Over) return false;                 // an old note: that one is in, or its file is gone
		if (const auto h = room(); h && have() && porch->runs(h.get()) && !strcmp(h->version, l[2])) return false;      // it runs already, and has yet to prove itself: until then the note is the old version's
		to.version = Words::of(l[2]); to.file = l[2]; return !access(kProgram, F_OK);
	}
	if (!strcmp(l[0], "back")) { to.what = u"The update didn't work"; to.why = u"The old version is back"; return true; }
	if (!not_ && strcmp(l[0], "refused")) return false;
	char mb[12]; if (not_) { l[3] = Copied::word(w.no.why); snprintf(mb, sizeof mb, "%lu", (unsigned long)w.no.lack); l[4] = mb; }
	u32 no = Copied::Copy; while (no < Copied::Else && strcmp(l[3], Copied::word(no))) no++;
	const Words::Said &say = no == Copied::Copy ? Words::kBadCopy : no == Copied::Unreal ? Words::kNotReal : no == Copied::Computer ? Words::kComputer : no == Copied::Changed ? Words::kChanged : no == Copied::Room ? Words::kRoom
		: no == Copied::Starts ? ms().showMainMenu ? Words::kClassic : ms().autostartSlot1 ? Words::kSlot1 : Words::kGame : Words::kNotIn;
	to.what = say.what; to.why = Words::with(say.why, Words::of(l[4])); to.again = no != Copied::Copy && no != Copied::Unreal && !access(kProgram, F_OK);
	return true;
}
#endif
void porchUpdatesPass(int touched) {
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
	if (!page) { YourDsi::parts.updates = [] { return (int)ms().updates; }; YourDsi::parts.updatesChoose = [](int n) { ms().updates = n; porchUpdatesChosen(); }; YourDsi::parts.news = newsForPage; }      // the line "Automatic updates" of the page Your DSi, which saves
#endif
	page = true;
	if (seen == vblankCount) return;
	seen = vblankCount;
	if (touched) quiet = 0; else if (quiet < kQuiet) quiet++;
	if (doing == First && quiet >= 30) first();
	if (porch && porch->goes(ms_())) isGood();
	may = quiet >= kQuiet && !(porch && porch->now() == Porch::OnTrial) && (said || doing != Over);
}
static void piece(void) {
	if (said) { if (!porch->tidy()) said = false; return; }
	if (doing == First) first(); else if (doing == Look) look();
}
static u32 line(void) { const u32 l = REG_VCOUNT; return l >= 192 ? l - 192 : l + kLines - 192; }     // 0: the blank has just begun
// Everything of this picture is drawn, and the page would wait for the next one: that time is nobody's. A case that turns fills most of two pictures; four
// milliseconds of each taken from the page itself made it three every other time (emulator, 25 Dec: 23 new pictures a second and not 30).
void porchUpdatesSpare(void) {
	if (!may) return;
	may = false;
	if (coverLoadBusy()) return;            // its thread lives on the same time
	const u32 picture = vblankCount; u32 at = line();
	bool forced = picture - worked >= kWait;
	while ((said || doing != Over) && (forced || at + cost * 3 / 2 + kSpare < kLines)) {
		piece(); worked = vblankCount; forced = false;
		const u32 now = line(), took = (worked - picture) * kLines + now - at;     // over the end without the count knowing it yet: a huge number, and that is the end too
		if (took > cost) cost += took - cost < 32 ? (took - cost + 3) / 4 : 8; else cost -= (cost - took) / 4;     // one long write among many short steps must not hold them up
		if (worked != picture || now < at) return;
		at = now;
	}
}
static bool goesIn;                              // the next start is boot.nds, by us, so that it puts the version in
void porchUpdatesStart(void) {
	if (goesIn) { goesIn = false; return; }         // every start of a program comes through here, that one too: kept back once more it would never end
	if (doing == First) first();            // started before the page was still for a moment
	if (porch && porch->now() == Porch::Waits && porch->endsGames()) porch->keep();         // what starts now may be a game that waits by the next start, and nobody asks us then
	if (porch && page) porch->starts();     // whoever starts something from the page has a menu that works; what starts by itself before it proves nothing
	drop(); doing = Over; may = false;
}
int porchUpdatesOnTrial(void) {
	return !access("sd:" PORCH_UPDATE "/mark.bin", F_OK) && have() && porch->begin() == Porch::OnTrial;
}
// The menu has just begun and shows nothing yet: one that was kept back goes in now that no game waits. True: whoever asks starts boot.nds, which does it.
int porchUpdatesGoesIn(int asks) {
	return goesIn = asks && ms().updates == 2 && !access("sd:" PORCH_UPDATE "/mark.bin", F_OK) && have() && porch->begin() == Porch::Kept && !Games::waiting() && porch->letGo();
}
// The one question, on the second day, once ever: may Porchlight look for new versions. Until it is answered nothing asks the network.
#ifndef HOME_GUEST
// Has the person set up a connection in the console's own settings? One byte of each of the six places says whether it is in use; names and passwords are not read.
static bool wifiIsSetUp(void) {
	const u32 end = *(vu16 *)0x02FFFDA0 * 8; alignas(32) static u8 kind[32];              // where the console's own settings begin, as calico left it; the connections lie before them
	const auto in = [](u32 at) { kind[0] = 0xFF; return pmReadNvram(kind, at + 0xE7, 1) ? kind[0] : 0xFF; };
	if (end < 0xA00) return false;
	for (u32 i = 0; i < 3; i++) if (in(end - 0x400 + i * 0x100) == 0 || in(end - 0xA00 + i * 0x200) != 0xFF) return true;
	return false;
}
static enum : u8 { Unknown, Due, Never } due; static PorchWifi asks; static bool chose;       // chose: on the page Your DSi, since the last look here
static void porchUpdatesChosen(void) { chose = true; }
int porchUpdatesAsks(void) {
	PorchWifi &w = asks;
	if (chose) due = Unknown;
	if (!kOnline || due == Never || !page || quiet < kQuiet || said || doing != Over) return 0;
	if (due == Unknown) {
		due = Never;
		const u32 day = (u32)(time(nullptr) / 86400); w.read();
		const bool answered = !w.asked && (chose || ms().updates != 1); chose = false;
		if (answered) { ms().saveSettings(); mkdir("sd:" PORCH_UPDATE, 0777); if (w.make()) { w.asked = 1; w.save(); } return 0; }      // whoever has chosen need not be asked. In the question's order: first the choice, then this
		if (w.asked || ms().kioskMode || access(kProgram, F_OK) || tells || (have() && porch->now() == Porch::Waits)) return 0;
		if (!w.met) { mkdir("sd:" PORCH_UPDATE, 0777); w.met = day ? day : 1; if (w.make()) { w.met = day ? day : 1; w.save(); } return 0; }
		if (w.met == day || !wifiIsSetUp()) return 0;
		due = Due;
	}
	return 1;
}
void porchUpdatesQuestion(void) {
	PorchWifi &w = asks; due = Never;
	bool yes = false;
	{
		NavDialogInput keys(NavArb::CtxDialog);
		showdialogbox = true; dbox_showIcon = dbox_selectMenu = false;
		clearText(); updateText(false); bgOperations(true);
		printLarge(false, 0, 26, "Check for updates daily?", Alignment::center, FontPalette::dialog);
		printSmall(false, 0, 80, "It won't download anything\nwithout asking you.", Alignment::center, FontPalette::dialog);
		printSmall(false, 0, 157, "\uE000 Yes    \uE001 No thanks", Alignment::center, FontPalette::dialog);
		updateText(false); keys.shown();
		// Whoever was about to press for the page still does so as this comes up: no answer until it has stood for three quarters of a second.
		for (int stands = 0;; stands++) { const unsigned key = keys.take(); bgOperations(true); if (stands < 45) continue; if (key == NavArb::ActDialogCancel) break; if (key == NavArb::ActDialogOk) { yes = true; break; } }
		ms().updates = yes ? 1 : 0; ms().saveSettings();                  // first what it does, then that it was asked: with the power gone in between it is asked once more
		w.asked = 1; w.save(); note("asked, may it look: ", yes ? "yes" : "no");
		if (yes) snd().playSelect(); else snd().playBack();
		showdialogbox = false; clearText(); updateText(false);
		for (int i = 0; i < 12; i++) bgOperations(true);
	}
	quiet = 0;
}
#endif
// Asked when the lid shuts: does the page itself rest? In a sheet, while something starts, and as long as a change to files or folders is not done, it does not:
// then the lid is only a lid. Every sheet and every start begins with a press, and quiet stays 0 until the page has its next picture.
bool navBrowseWorks();
int porchUpdatesRests(void) { return page && quiet > 0 && vblankCount - seen < 30 && !navBrowseWorks(); }
// Is there something to do for the updates program? A copied file, if updates are automatic: the same one once a day, another one at once, whatever the network does.
// Or the look of the day. Reads two small files, writes nothing.
static const char *lidDue(PorchWifi &w) {
	if (!ms().updates || !page || (doing != Over && doing != Look) || access(kProgram, F_OK)) return nullptr;
	const int battery = sys().batteryStatus();                              // as the sign in the bar has it: calico's own word for it is not served by this menu's ARM7
	if (!have() || porch->now() == Porch::OnTrial || porch->now() == Porch::Waits || (!(battery & 0x80) && (battery & 0x7F) <= 3)) return nullptr;
	const u32 now = (u32)time(nullptr); const bool there = w.read(), day = PorchWifi::since(w.tried, now, PorchWifi::kDay), itself = ms().updates == 2;
	if (there && itself && fileWaits && (day || w.copiedTried != fileWaits) && !ms().autostartSlot1 && !ms().autorun && !ms().showMainMenu) { w.copiedTried = fileWaits; return "auto"; }
	return kOnline && there && w.asked && day && PorchWifi::since(w.hung, now, PorchWifi::kRest) ? itself ? "auto" : "quiet" : nullptr;
}
static PorchWifi atLid;                                                  // 512 bytes, and the lid shuts anywhere, also deep in a page: on no stack
static bool noNotes;                                                     // the card did not take the note (its switch is on lock): until the menu starts anew nothing here is due
int porchUpdatesLidDue(void) { return !noNotes && lidDue(atLid) != nullptr; }
// The lid is shut and both screens are black: the time to look for a new version, once a day, if the person has said yes to it. Called once a picture; not
// nullptr: the menu starts the updates program with this word (updates/arm9/source/main.cpp), which brings the menu back by itself.
const char *porchUpdatesLid(int pictures) {
	static bool no; if (pictures < 10 * 60) { no = false; return nullptr; }
	if (no) return nullptr;
	no = true;                                                              // asked once each time the lid is shut
	const char *const how = lidDue(atLid); if (!how) return nullptr;
	atLid.tried = (u32)time(nullptr); if (!atLid.save()) { noNotes = true; return nullptr; }    // a card that does not take it would send the menu round and round
	note("the lid is shut: starts the updates program"); return how;
}
