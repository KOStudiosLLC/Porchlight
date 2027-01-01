// updates.srldr - Porchlight looks for a new version of itself and puts it together: out of an update file somebody copied to the card, or over Wi-Fi. A program
// of its own, so the menu needs no radio, and this work has the console to itself. A file comes first; then nothing of Wi-Fi is asked for or switched on.
//   argument 1: "page"   somebody opened it: it looks at once and shows how it goes
//               "take"   the same, and "Update now" was pressed in the menu already, under the news: what it finds is fetched at once
//               "quiet"  the menu started it with the lid shut: black pages, one look, back to the menu. Opened lid: the ordinary start of Porchlight at once
//               "auto"   the same, and what it finds is fetched too; it goes in at the next start
//               ("quiet" does not look at files: the menu knows of them already)
// It changes nothing but what lies below update/ (porchUpdate.h) and one digit of the settings, when the person turns automatic updates on or off here.
// Every way out leads through Fetch::leave(): no program is started, and this one does not end, beside a radio that has not said that it is off.
#include <nds.h>
#include <fat.h>
#include <dswifi9.h>
#include <wfc.h>
#include <calico/nds/wlmgr.h>
#include <calico/dev/blk.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cerrno>
#include <ctime>
#include <utility>
#include "common/nds_loader_arm9.h"
#include "porchFetch.h"
#include "porchCopied.h"
#include "porchSays.h"
#include "porchNews.h"
#include "porchName.h"
#include "porchMenu.h"
#include "porchKeys.h"
#include "porchWifi.h"
#include "page.h"
#include "tileOwn.h"
#include "pageUpdate.h"
#include "pageNews.h"
#include "tileAsk.h"
#include "restart.h"
#include "updateWords.h"
#include "alone.h"
using namespace PorchUpdate;

#ifndef UPDATES_PAGE
#define UPDATES_PAGE ""                 /* no address has been chosen: without one it asks nobody and says so */
#endif
#ifndef UPDATES_PORT
#define UPDATES_PORT 80
#endif
int *removeLauncherPatchesPtr; const char *charUnlaunchBg = "";         // the loader's, for a file this program never starts

namespace {
#if UPDATES_LOG
FILE *trace;
void note(const char *f, ...) { char l[200]; va_list a; va_start(a, f); vsnprintf(l, sizeof l, f, a); va_end(a); nocashMessage(l); nocashMessage("\n"); if (trace) { fprintf(trace, "%s\n", l); fflush(trace); fsync(fileno(trace)); } }
#else
#define note(...) ((void)0)
#endif
uint32_t ms(void) { return (uint32_t)(tickGetCount() * 1000ull / ticksFromUsec(1000000)); }

// ---- the console's side of Wi-Fi. Its network settings are the library's business alone: no name and no password is read here.
struct Sockets : Line {
	int s = -1, name = -1; NameQuestion q; uint8_t numbers[4]{}; bool known = false; uint32_t askedAt = 0; unsigned asked = 0;
	void question(void) {           // the two servers the network named take turns
		in_addr gate, mask, one, two; Wifi_GetIPInfo(&gate, &mask, &one, &two);
		sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr = asked++ & 1 && two.s_addr ? two : one;
		askedAt = ms(); sendto(name, q.b, (size_t)q.size, 0, (sockaddr *)&a, sizeof a);
	}
	bool call(void) {
		s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return false;
		unsigned long on = 1; ioctl(s, FIONBIO, &on);
		sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(UPDATES_PORT); memcpy(&a.sin_addr, numbers, 4);
		return !connect(s, (sockaddr *)&a, sizeof a) || errno == EINPROGRESS;
	}
	bool dial(void) override {
		in_addr to; if (!known && inet_aton(UPDATES_PAGE, &to)) { memcpy(numbers, &to, 4); known = true; }
		if (known) return call();
		if (!q.ask(UPDATES_PAGE, (uint16_t)(tickGetCount() ^ tickGetCount() >> 16))) return false;
		name = socket(AF_INET, SOCK_DGRAM, 0); if (name < 0) return false;
		unsigned long on = 1; ioctl(name, FIONBIO, &on); asked = 0; question(); return true;
	}
	int up(void) override {
		if (name >= 0) {
			uint8_t a[NameQuestion::kMost]; sockaddr_in from{}; socklen_t f = sizeof from; const int n = (int)recvfrom(name, a, sizeof a, 0, (sockaddr *)&from, &f), r = n > 0 && from.sin_port == htons(53) ? q.answer(a, n, numbers) : 0;
			if (!r) { if (ms() - askedAt > 2000) question(); return 0; }
			closesocket(name); name = -1; known = r == 1; return known && call() ? 0 : -1;
		}
		sockaddr_in p; socklen_t l = sizeof p; return getpeername(s, (sockaddr *)&p, &l) == 0;
	}
	int send(const char *t, int n) override { return (int)::send(s, t, (size_t)n, 0); }
	int recv(uint8_t *to, int n) override { const int k = (int)::recv(s, to, (size_t)n, 0); return k > 0 ? k : k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1; }
	void hang(void) override { if (s >= 0) closesocket(s); if (name >= 0) closesocket(name); s = name = -1; }
	uint32_t ms(void) override { return ::ms(); }
};
bool wifi(void) { static int is; if (!is) { is = Wifi_InitDefault(INIT_ONLY) ? 1 : -1; if (is > 0) wfcLoadFromNvram(); } return is > 0; }
const RadioHands kRadio = {
	[](void *) {
#if UPDATES_STUCK                               // a trial of the way out: from 3 seconds on the manager never again says that it is off
		if (ms() > 3000) return Manager::Between;
#endif
		const WlMgrState s = wlmgrGetState(); return s == WlMgrState_Stopped ? Manager::Stopped : s == WlMgrState_Starting || s == WlMgrState_Stopping ? Manager::Between : Manager::Started; },
	[](void *) { return wifi() && wfcBeginAutoConnect(); }, [](void *) { wlmgrStop(); },
	[](void *) { return Wifi_AssocStatus() == ASSOCSTATUS_ASSOCIATED; }, [](void *) { return Wifi_AssocStatus() == ASSOCSTATUS_CANNOTCONNECT; }, nullptr};

// ---- the card
uint32_t lackMb;
bool readRaw(void *, uint32_t sector, uint32_t count, void *to) { return blkDevReadSectors(BlkDevice_TwlSdCard, to, sector, count); }
bool room(void *, uint32_t bytes) {
	struct statvfs v; if (statvfs("sd:/", &v)) { lackMb = 0; return false; }
	const uint64_t is = (uint64_t)v.f_bsize * v.f_bavail, need = (uint64_t)bytes + (16u << 20);
	lackMb = is < need ? (uint32_t)((need - is + 0xFFFFF) >> 20) : 0; return !lackMb;
}
bool settle(void *) {           // what the card library still holds has to reach the card: reads from more places than it keeps push it out
	FILE *f = fopen("sd:/_nds/TWiLightMenu/manual.srldr", "rb"); long step = 0; if (f) { setvbuf(f, nullptr, _IONBF, 0); fseek(f, 0, SEEK_END); step = settleStep(ftell(f)); } bool ok = step;
	for (int i = 0; ok && i < 300; i++) { uint8_t b[4]; ok = !fseek(f, i * step, SEEK_SET) && fread(b, 1, 4, f) == 4; }
	if (f) fclose(f);
	return ok;
}
Porch *porch; Radio *radio; Fetch *fetch;

// ---- what the menu and Settings read afterwards: update/news.txt (porchSays.h) and update/wifi.bin (porchWifi.h).
PorchWifi wifiNote; Head have, ready;                      // ready: the version that lies on the card and waits for a start, or for the games that wait
void news(const Head &h, const char *state) { News::place(); News::put(state, have.number ? &have : nullptr, h); }
// "What's new" of every version up to that one, for the page here and in Settings (porchNews.h). None came, or it was not right: what lies there stays.
char textOf[kMostTextBytes + 1];
void whatsNew(void) { if (const uint32_t n = fetch->textHas()) WhatsNew::write("sd:/_nds/TWiLightMenu/update/whatsnew.bin", (const uint8_t *)textOf, n); }
// "UPDATES = 1": 0 off, 1 ask first, 2 by itself. One digit in place; without that line nothing is changed.
// And whether the console opens something else before the menu: a new version could then never say that it is good, and would be taken back (porchUpdates.cpp, first()).
long digitAt = -1; int choice = 1; const Words::Said *first;
void choiceRead(void) {
	FILE *f = fopen("sd:/_nds/TWiLightMenu/settings.ini", "rb"); if (!f) return;
	char l[256]; long at = 0;
	while (fgets(l, sizeof l, f)) {
		char *p = strchr(l, '='); const size_t n = strcspn(l, " =");
		if (p) {
			p++; while (*p == ' ') p++;
			const auto is = [&](const char *w) { return n == strlen(w) && !strncmp(l, w, n); }; const bool on = *p >= '1' && *p <= '9';
			if (is("UPDATES") && *p >= '0' && *p <= '2') { digitAt = at + (p - l); choice = *p - '0'; }
			else if (on && is("SHOW_MAIN_MENU")) first = &Words::kClassic; else if (on && is("AUTORUNSLOT1")) first = &Words::kSlot1; else if (on && is("AUTORUNGAME")) first = &Words::kGame;
		}
		at = ftell(f);
	}
	fclose(f);
}
bool choiceWrite(int c) {
	FILE *f = digitAt >= 0 ? fopen("sd:/_nds/TWiLightMenu/settings.ini", "r+b") : nullptr; if (!f) return false;
	const bool ok = !fseek(f, digitAt, SEEK_SET) && fputc('0' + c, f) != EOF; if (fclose(f) || !ok) return false;
	choice = c; return true;
}

// ---- the flow
const Head &newer(void) { return ready.number ? ready : fetch->new_(); }
unsigned games; bool sure, compared;     // so many wait and would not come back; the person has said that they may end; this time they were counted already
enum Mode { Page, Quietly, ByItself } mode;
enum View { Looking, There, Asks, OnWay, Done, Newest, Sorry } view;
// Start: BOOT.NDS, whose picture stands while the menu is read. Menu: straight to it, four seconds of black, for behind a shut lid.
enum Out { Stay, Start, Menu, PowerOff } out; bool woken, takes;         // woken: the lid was opened before the work was done; takes: "Update now" was pressed before this began
int want; uint32_t viewAt, wantSince, tookAt; Fetch::Say why; bool lowBattery, notFirst, came;
Copied *search; bool searching, nobody; FileSource *copied;              // the update files on the card; copied: the one that is read, else the page. nobody: there is no file, and no server was built in

const Words::Said &sorry(void) {
	if (lowBattery) return Words::kBattery;
	if (notFirst) return *first;
	if (nobody) return Words::kNoFile;
	switch (why) {
		case Fetch::NotSetUp: return Words::kNotSetUp; case Fetch::NoPage: return came ? Words::kNoRest : Words::kNoPage; case Fetch::NotReal: return Words::kNotReal; case Fetch::Tried: return Words::kTried;
		case Fetch::Changed: return Words::kChanged; case Fetch::Computer: return Words::kComputer; case Fetch::Room: if (lackMb) return Words::kRoom; [[fallthrough]];
		case Fetch::CardBad: return copied ? Words::kNotIn : Words::kCardBad; case Fetch::BadCopy: return Words::kBadCopy; default: return Words::kNoWifi;
	}
}
bool canTryAgain(void) { return lowBattery || (!notFirst && !nobody && ( why == Fetch::NoPage || why == Fetch::NoWifi || why == Fetch::CardBad || why == Fetch::NotReal)); }
unsigned minutes(uint32_t ms_) { return (unsigned)((ms_ + 30000) / 60000); }
unsigned minutesLeft(void) {           // a time that only gets shorter; 0: not known, or less than one
	static uint32_t least = ~0u; const uint32_t gone = ms() - tookAt; const unsigned p = fetch->far();
	if (gone < 6000 || p < 30) { least = ~0u; return 0; }
	const uint32_t now = (uint32_t)((uint64_t)gone * (1000 - p) / p); if (now < least) least = now;
	return least < 45000 ? 0 : minutes(least);
}
void turnTo(View v) { view = v; viewAt = ms(); if (v == Done) pageLight(1000); else if (v != OnWay) pageLight(0); }
// They end only when the person says so. Nothing is fetched and nothing goes in while it is asked.
bool asks(bool ends) {
	if (sure || !ends || !(games = Games::waiting())) return false;
	note("%u games wait and would end", games); if (porch->now() == Porch::Waits) porch->keep();
	want = 0; fetch->stop(ms()); turnTo(Asks); return true;
}
void go(bool take) {
	compared = false;
	lowBattery = notFirst = nobody = false; came = take;
	if (take && (porch->now() == Porch::Waits || (ready.number && (mode == Page || ready.number == fetch->new_().number)))) {            // one lies ready already: that one first, at this restart
		if (mode != Page) { out = Menu; return; }
		if (asks(porch->endsGames())) return;
		if (!porch->letGo()) { why = porch->now() == Porch::Kept ? Fetch::Computer : Fetch::CardBad; ready = {}; turnTo(Sorry); return; }
		if (sure) Games::waiting(true);
		turnTo(Done); return;
	}
	if (take && first) { notFirst = true; turnTo(Sorry); return; }
	if (take) { const unsigned b = pmGetBatteryState(); if (!(b & PM_BATT_CHARGING) && PM_BATT_LEVEL(b) <= 3) { lowBattery = true; turnTo(Sorry); return; } }
	Alone::put("UP at %s", take ? "fetching" : "looking");
	want = take ? 2 : 1; wantSince = ms(); if (take) tookAt = wantSince; turnTo(take ? OnWay : Looking);
}
// A version that came back is not fetched or put in again by itself. A person may: perhaps only the battery died at its first start, and if not, it comes back once more.
uint32_t cameBack(void) { return mode == Page ? 0 : porch->refused(); }
// Everything begins here, also when it is tried again: is there a file on the card? A person may try one again that was refused; by itself only if it was for want of
// room, or for a card that did not take it. A damaged copy is left alone until it is another one.
void begin(void) {
	fetch->from(nullptr); delete copied; copied = nullptr; delete search; search = nullptr; lowBattery = notFirst = nobody = false; wantSince = ms(); turnTo(Looking);
	sure = false; if (mode == Page && ready.number) { searching = false; turnTo(There); if (std::exchange(takes, false)) go(true); return; }
	const unsigned again = Copied::only(Copied::Room) | Copied::only(Copied::Else) | (mode == Page ? Copied::only(Copied::Computer) | Copied::only(Copied::Changed) : 0);
	if (mode != Quietly) search = new (std::nothrow) Copied({"sd:", room, nullptr}, kKeys, kKeyCount, cameBack(), wifiNote.no, again);
	searching = true;
}
bool outOfFile(void) {
	if (!search || !search->best().number || !(copied = new (std::nothrow) FileSource(search->best().file))) return false;
	note("out of the file %s", search->best().file); fetch->from(copied); go(false); return true;
}
void searched(void) {                   // the newest wins, and with the same number the card
	searching = false; note("the card was looked at after %lu ms", (unsigned long)(ms() - wantSince));
	if (search && search->best().number >= wifiNote.found && outOfFile()) return;
	if (*UPDATES_PAGE) { go(false); return; }
	if (outOfFile()) return;
	nobody = true; turnTo(Sorry); if (mode != Page) out = Menu;
}
// It was not taken. That has to be known at the next start, or the same file would be offered again and again. A person has read it here; else the menu says it.
void refused(void) {
	uint32_t no; switch (why) { case Fetch::BadCopy: no = Copied::Copy; break; case Fetch::NotReal: no = Copied::Unreal; break; case Fetch::Computer: no = Copied::Computer; break; case Fetch::Changed: no = Copied::Changed; break; case Fetch::Room: no = Copied::Room; break; default: no = Copied::Else; }
	Refused &r = wifiNote.no; r = {}; r.number = fetch->new_().number; r.runs = have.number; r.why = no; r.lack = no == Copied::Room ? lackMb : 0;
	if (no == Copied::Copy) { fetch->bad(r.at, r.bytes); r.sum = Copied::pieceOf(*copied, r.at, r.bytes); }
	wifiNote.save(); note("refused: %s, at %lu, %lu bytes", Copied::word(no), (unsigned long)r.at, (unsigned long)r.bytes);
	if (mode == Page) { News::place(); News::refused(&have, fetch->new_().version, r.why, r.lack); }
}
void over(void) {
	why = fetch->say(); note("over: %d after %lu ms, fetched %lu of %lu", why, (unsigned long)(ms() - wantSince), (unsigned long)fetch->fetched(), (unsigned long)fetch->toFetch());
	if (copied) {
		if (why == Fetch::Found && wifiNote.found != fetch->new_().number) { wifiNote.found = wifiNote.copied = fetch->new_().number; wifiNote.save(); }
	} else if (view == Looking && (why == Fetch::Found || why == Fetch::Newest)) { wifiNote.looked = (uint32_t)time(nullptr); wifiNote.found = why == Fetch::Found ? fetch->new_().number : 0; wifiNote.save(); }
	Alone::put("UP: said %d after %lu ms, %lu of %lu bytes, new %.16s", why, (unsigned long)(ms() - wantSince), (unsigned long)fetch->fetched(), (unsigned long)fetch->toFetch(), why == Fetch::Found || why == Fetch::Ready ? fetch->new_().version : "-");
	if (!copied && view == Looking && why != Fetch::Nothing && (why != Fetch::Found || (search && search->best().number > fetch->new_().number)) && outOfFile()) return;              // nobody answers, or has nothing newer: the file it is
	if (copied && why >= Fetch::NotSetUp) refused();
	switch (why) {
		case Fetch::Nothing: break;                                     // stopped by a key: whoever stopped it has said what comes next
		case Fetch::Found: if (porch->now() != Porch::Waits && ready.number != fetch->new_().number) { news(fetch->new_(), "found"); whatsNew(); } turnTo(There); if (std::exchange(takes, false) || Alone::is || (mode == ByItself && !first)) go(true); else if (mode != Page) out = Menu; break;
		case Fetch::Newest: turnTo(Newest); break;
		case Fetch::Ready: news(fetch->new_(), "ready"); whatsNew(); if (mode == Page && porch->now() == Porch::Kept) { ready = fetch->new_(); if (!asks(true)) go(true); break; }          // it was here before anybody could be asked
			turnTo(Done); break;
		default: turnTo(Sorry); break;
	}
	if (mode != Page && view != OnWay && view != Looking) out = Menu;
}
void flow(uint64_t begin) {              // begin: this picture's first moment
	const uint64_t most = ticksFromUsec(mode == Page && !copied ? 9000 : 13000);            // of 16.7 ms; the radio wants its share
	if (searching) { while (search && search->step()) if (tickGetCount() - begin >= most) return; searched(); return; }
	const uint32_t t = ms(); bool went = fetch->goesOn(); const Fetch::Say was = fetch->say();
	fetch->picture(t);
	if (want && radio->now() == Radio::Off) { const bool take = want == 2; want = 0; if (!(take ? fetch->take(t) : fetch->look(t))) { over(); return; } went = true; }          // out of a file it can be over in this same picture
	else if (want && t - wantSince > Radio::kPatience) { want = 0; why = Fetch::NoWifi; turnTo(Sorry); if (mode != Page) out = Menu; return; }
	while (fetch->step(ms()) && tickGetCount() - begin < most) {}
	if (went && !fetch->goesOn()) { over(); return; }
	if (view == OnWay && mode == Page && !compared && fetch->endsGames()) { compared = true; if (asks(true)) return; }
	if (fetch->say() != was) { note("say %d at %lu ms", fetch->say(), (unsigned long)(ms() - wantSince)); }
#if UPDATES_LOG
	{ static uint32_t at; uint32_t n[6]; if (view == OnWay && t - at >= 1000) { at = t; fetch->parts(n); note("%lu: read %lu/%lu made %lu/%lu came %lu/%lu, light %u", (unsigned long)(t - tookAt), (unsigned long)n[0] >> 10, (unsigned long)n[1] >> 10, (unsigned long)n[2] >> 10, (unsigned long)n[3] >> 10, (unsigned long)n[4] >> 10, (unsigned long)n[5] >> 10, fetch->far()); } }
#endif
	if (Alone::is && view == OnWay) { static unsigned next = 100; if (fetch->far() >= next) { Alone::put("UP at %u%%", fetch->far() / 10); next = fetch->far() / 100 * 100 + 100; } }
	if (view == OnWay) pageLight(fetch->far());
}
// ---- the lower screen (pageUpdate.h): what it asks, and what its keys do
constexpr const char *kNewsText = "sd:/_nds/TWiLightMenu/update/whatsnew.bin";
struct Work final : UpdateWork {
	std::unique_ptr<TileSheet> text; uint32_t textOf_ = 0;          // text: read from the card once for each version, then again only when it is opened again
	UpdateStep step() override { switch (view) { case Looking: return UpdateStep::Looking; case There: return UpdateStep::There; case Asks: return UpdateStep::Asks; case OnWay: return UpdateStep::Loading; case Done: return UpdateStep::Restarting; case Newest: return UpdateStep::Newest; default: return UpdateStep::Sorry; } }
	std::u16string version() override { return u"Porchlight " + Words::of(view == There || view == OnWay || view == Done ? newer().version : have.version); }
	bool joining() override { return !searching && !::copied && fetch->say() != Fetch::Asking; }
	bool copied() override { return ::copied; }
	int minutes() override { return 0; }                                    // nobody knows how fast the way is before it has been gone
	int choice() override { return digitAt >= 0 ? ::choice : -1; }
	std::unique_ptr<TileSheet> read() { return sheetNews(kNewsText, have.version, newer().version); }
	bool hasNews() override { if (textOf_ != newer().number) { textOf_ = newer().number; text = read(); there = (bool)text; } return there; }
	std::unique_ptr<TileSheet> news() override { return text ? std::move(text) : read(); }
	Said sorry() override {
		const Words::Said &w = ::sorry();
		return {Words::with(w.what, u"Porchlight " + Words::of(newer().version)), Words::with(w.why, Words::number(lackMb)), canTryAgain()};
	}
	bool choose(int c) override { return choiceWrite(c); }
	void take() override { go(true); }
	int games() override { return (int)::games; }
	void sure(bool yes) override { ::sure = yes; if (yes) take(); else turnTo(There); }
	void stop() { want = 0; ::sure = false; fetch->stop(ms()); turnTo(There); }
	void look() override { begin(); }
	bool there = false;
} work;
// The lower screen: the pages while there is something to choose, the porch while the version comes in. false: back to the menu.
std::string saidLeft, saidRight;
void railing(void) {
	static uint32_t was, movedAt; static View of = Looking; uint32_t n[6]; fetch->parts(n); const uint32_t all = n[0] + n[2] + n[4], t = ms();
	if (all != was || of != view) { was = all; of = view; movedAt = t; }
	const unsigned m = minutesLeft(); const bool slow = view == OnWay && t - movedAt > 20000;
	saidLeft = slow ? "Taking longer than usual" : "Updating to " + Words::called(newer().version);
	saidRight = slow || view == Done || !m ? "" : std::to_string(m) + " min";
	pageSays(saidLeft.c_str(), saidRight.c_str(), view == OnWay); pageWaits(view == OnWay && !fetch->far());
}
bool lower(void) {
	const bool porch = view == OnWay || view == Done;
	if (pageLower() == PageLower::Moves) { tilesPad(); return true; }
	if (porch) {
		if (pageLower() == PageLower::Tiles) { tilesPad(); pageWaits(view == OnWay); pageFalls(updatePagesDrop); return true; }
		if (pageLower() == PageLower::Porch) { railing(); if (view == OnWay && tilesStop(tilesPad())) work.stop(); return true; }
		pageRises(); return true;                                          // a key while the page was still coming back: up with it, then down again
	} else if (pageLower() == PageLower::Porch) { pageReturns(); pageSays("", "", false); }
	const UpdatePage p = updatePages(work); const unsigned k = tilesPad();
	if (pageLower() == PageLower::Waits && (p != UpdatePage::Stands || TilePage::stands())) pageRises();
	return p != UpdatePage::Back && !(p == UpdatePage::NoMemory && (k & KEY_B));          // without memory for a page B still leads out
}
void lowerInit(void) { tilesInit("sd:/_nds/TWiLightMenu/extras/look.bin"); }
// Which program the console starts after a reset. Unlaunch looks here; without a name in it a reset has ended in Unlaunch's own list on a real console.
// Where a restart is meant, that is BOOT.NDS: only that puts a version in that waits. Else the name every way back out of a game gives (home_close.h, HOME_CLOSE_RETURN_PATH).
// The block is the title program's (unlaunchRomBoot).
void nameTheStart(void) {
#ifdef __arm__                                                              // the desk tests have no such memory
	static const char kId[] = "AutoLoadInfo"; const char *const kWay = out == Start && !access("sd:/boot.nds", F_OK) ? "sdmc:/boot.nds" : "sdmc:/_nds/TWiLightMenu/main.srldr";
	vu8 *const id = (vu8 *)0x02000800; vu16 *const h = (vu16 *)0x0200080C, *const name = (vu16 *)0x02000838; vu32 *const w = (vu32 *)0x02000810;
	for (int i = 0; i < 0x3F0 / 4; i++) w[i] = 0;
	w[0] = BIT(0) | BIT(1);                                                 // the name below; the colours: both screens black
	for (int i = 0; kWay[i]; i++) name[i] = kWay[i];
	h[0] = 0x3F0; h[1] = swiCRC16(0xFFFF, (void *)w, 0x3F0);
	for (int i = 0; i < 12; i++) id[i] = kId[i];
	DC_FlushRange((void *)0x02000800, 0x400);
#endif
}
[[noreturn]] void reset(void) {
	nameTheStart();
	pxiSend(UPDATES_RESTART_CHANNEL, UPDATES_RESTART);
	for (int i = 0; i < 120; i++) swiWaitForVBlank();
	pageTiles(); if (!tilesThere()) lowerInit();
	updatePagesDrop(); std::unique_ptr<TileSheet> last = tileSay(Words::kHang.what, Words::kHang.why); if (last) last->back.clear();          // there is no way back
	TilePages::open(std::move(last)); tilesShow(true); pageDark(false); pageShow(true);
	for (;;) { swiWaitForVBlank(); TilePages::pass(); }
}
// The console restarts, whatever the radio does. The next start of Porchlight finds the mark and says so once.
[[noreturn]] void force(bool hung = false) {
	note("restarts the console, hung: %d", hung); if (hung) { wifiNote.hung = (uint32_t)time(nullptr) | 1; wifiNote.save(); }
	Alone::end(hung ? "restart, the radio hung" : "restart, nothing could be started");
	reset();
}
void leave(void) {
	note("leaves for %d", out); Radio::Start s;
	const auto picture = [] { swiWaitForVBlank(); pmMainLoop(); fetch->picture(ms()); };
	if (woken) { pagePorch(); pageShow(true); while ((s = fetch->leave(ms())) == Radio::Wait || (s == Radio::Go && !pageStands())) picture(); }      // the porch at once, while the radio goes off
	pageShow(false);
	while ((s = fetch->leave(ms())) == Radio::Wait || (s == Radio::Go && !pageStands())) picture();
	if (s == Radio::Never) force(true);
	note("radio off, goes");
#if UPDATES_LOG
	if (trace) { fclose(trace); trace = nullptr; }
#endif
	Alone::end(out == PowerOff ? "off" : out == Menu ? "menu" : view == Done ? "restart into the new version" : "restart");
	if (out == PowerOff) return;
	// BOOT.NDS never straight out of this program: on a console it stood for good on its first page, with the radio's lamp lit (26 Dec 2026). Only a reset puts every chip back.
	if (out == Start) reset();
	pageTiles(); updatePagesDrop();
	pageLeave();                                                            // the interrupt stays on: the start of a program waits with it for keys that are down
	const char *const menu = "sd:/_nds/TWiLightMenu/dsimenu.srldr"; const char *p = menu; runNdsFile(p, 1, &p, true, true, false, false, true, true, false, -1);
	force();                                                                // not there, or it cannot be read: the console's own start
}
} // namespace

int main(int argc, char **argv) {
	mode = argc > 1 && !strcmp(argv[1], "auto") ? ByItself : argc > 1 && !strcmp(argv[1], "quiet") ? Quietly : Page; takes = argc > 1 && !strcmp(argv[1], "take");
	tickInit(); pmSetSleepAllowed(false); setCpuClock(true); pageInit();
	if (!fatInitDefault()) force();                                          // no card: the console's own start
#if UPDATES_LOG
	trace = fopen("sd:/updates.txt", "a"); note("---- updates, mode %d, %d arguments", mode, argc);
#endif
	static Porch p({"sd:", readRaw, settle, nullptr}); porch = &p; const Porch::Now now = p.begin(); p.runs(&have); mkdir("sd:" PORCH_UPDATE, 0777); wifiNote.make(); if (mode == Page && !Alone::is && !wifiNote.asked) { wifiNote.asked = 1; wifiNote.save(); } choiceRead(); note("the mark: %d, choice %d at %ld", now, choice, digitAt);
	if ((now == Porch::Waits || now == Porch::Kept) && !porch->wordsOf(false, &ready)) ready = {};
	Alone::begin(have.version);
	static Radio r(kRadio); radio = &r; static Sockets line; static HttpSource page(line, UPDATES_PAGE, 10000);          // silent for so long: dialled anew, a few times
	static Fetch f(r, page, {"sd:", room, nullptr}, kKeys, kKeyCount, {
		[](void *) { return wifi() && wfcGetNumSlots() > 0; }, [](void *) { return porch->prepare(); }, [](void *, Update &u) {
			if (!porch->handOver(u, !sure && u.endsGames() && Games::waiting())) return false;
			if (sure && u.endsGames()) Games::waiting(true);
			return true; }, [](void *) { return cameBack(); }, nullptr});
	fetch = &f; f.textTo((uint8_t *)textOf, kMostTextBytes);
	if (mode == Page) { lowerInit(); tilesShow(true); }          // behind a shut lid nobody sees the lower screen: it stays dark, and its pages are not made
	begin(); pageShow(mode == Page);
	for (int pictures = 0; !out; pictures++) {
		swiWaitForVBlank(); const uint64_t begun = tickGetCount();
		if (!pmMainLoop()) { out = PowerOff; break; }
		scanKeys(); const bool lid = keysHeld() & KEY_LID;
		if (mode == Page) {
			pageDark(lid); if (!lower()) { out = Start; break; }
		}
		else if (pictures > 10 && !lid) { note("the lid was opened"); out = Start; woken = true; break; }     // the keypad's other half answers after a few pictures
		if (view == Done) { static int stood; if (pageLower() == PageLower::Porch && pageLit() && ++stood > 40) out = Start; continue; }      // the light is there, and seen
		if (Alone::is && (view == Newest || view == Sorry || view == There || view == Asks) && ms() - viewAt > 5000) { if (view == Sorry) Alone::put("UP: sorry %d, battery %d, first %d", why, lowBattery, notFirst); out = Menu; }          // nobody is there to press B
		if (out) break;
		if (mode == Page && view == OnWay && pageLower() != PageLower::Porch) continue;      // the first look at the card is half a second of work: not between the key and what it does
		flow(begun);
	}
	leave();
	return 0;
}
