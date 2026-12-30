#include "themeLive.h"
#ifndef HOME_GUEST
#include <malloc.h>
#include <nds.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <memory>
#include <utility>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "graphics/ThemeConfig.h"
#include "graphics/ThemeTextures.h"
#include "graphics/themeCircle.h"
#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "graphics/themePackIo.h"
#include "graphics/themefilenames.h"
#include "gamePreview.h"
#include "gameSfx.h"
#include "language.h"
#include "navCatalogue.h"
#include "navRing.h"
#include "navTrace.h"
#include "navTransition.h"
#include "navSelectSheetView.h"
#include "gameCase.h"
#include "gameCaseDrawn.h"
#include "gameOverview.h"
#include "graphics/navFooter.h"
#include "navEarly.h"
#include "navInput.h"
#include "navInFolder.h"
#include "navObjectScene.h"
#include "sound.h"
#include "graphics/themeLook.h"

extern volatile u32 vblankCount;
extern bool dboxInFrame;
void navRenameThemeCame();   // navRenamePrototype.cpp: the folder's sheet

static bool otherCard();
static u32 changedAt = 0;
static bool s_coloured = false;        // the prepared one's own colour has been looked for
static bool toSettle = false;          // the files and the covers' store have not settled since the last change

#ifdef THEME_TRIAL
// What happened, in few characters: the notes' queue holds 32 lines. "t" is refreshes since the press.
static char s_did[230];
static u32 s_didFrom = 0;
void themeDid(const char *what, unsigned long n) { const size_t at = strlen(s_did); snprintf(s_did + at, sizeof s_did - at, " %s %lu", what, n); }
void themeDidAt(const char *what) { themeDid(what, vblankCount - s_didFrom); }
#endif

static bool ownSound() { return access((tfn().uiDirectory() + "/sound").c_str(), F_OK) == 0; }

// Compressed music is unpacked beside itself the first time, which takes many seconds: a start does that and says so.
static bool musicToUnpack() {
	const auto packed = [](const std::string &wav, const std::string &raw) {
		struct stat st;
		if (stat(raw.c_str(), &st) == 0 && st.st_size > 0) return false;
		FILE *const f = fopen(wav.c_str(), "rb");
		if (!f) return false;
		const bool is = fseek(f, 0x14, SEEK_SET) == 0 && fgetc(f) == 0x11;   // as loadStream() asks
		fclose(f);
		return is;
	};
	return packed(TFN_SOUND_BG, TFN_SOUND_BG_CACHE) || packed(TFN_START_SOUND_BG, TFN_START_SOUND_BG_CACHE);
}

// What the menu had drawn ahead of a press, in the last theme's letters and on its wallpaper.
static void forgetAhead() {
	navTransitionThemeCame();
	navFooterThemeCame();
	navSelectViewThemeCame();
	navRenameThemeCame();
	gameOverviewThemeCame();
	GameCaseDrawn::letGo();
}

// What is left of a change once the new look is up: the sounds, the old music has eased out by itself in the meantime. One piece in a
// pass in which nothing is pressed. Then the covers' store has its room again.
static struct {
	bool on = false, sounds = false, music = false;     // music: no change of theme, only the stream is exchanged
	int step = 0, longestIn = 0;
	u16 at[4] = {};                     // when the bank, the silence, the open file and the music's beginning were there
	u32 from = 0, page = 0, seen = 0, longest = 0;
} s_rest;
static bool s_music = false;           // and that is still to be begun (themeLiveMusic)
static void restEnds() {
	if (!s_rest.on) return;
	s_rest.on = false;
	if (s_rest.music) { s_rest.music = false; s_music |= s_rest.sounds; return; }      // a theme came in the middle of it: once more after that
#ifdef THEME_TRIAL
	for (size_t at = 0; at < strlen(s_did); at += 140) navLogNote((std::string("theme did:") + std::string(s_did + at).substr(0, 140)).c_str());
	s_did[0] = 0;
#endif
	snd().sfxDataDrop();                // another theme came before all of it was read
	navStoreBack(themePackHeld() + snd().sfxDataLeaving());
	char note[160];
	const struct mallinfo m = mallinfo();
	snprintf(note, sizeof note, "theme there: page %lu seen %lu sounds %lu (%u %u %u %u) longest %lu us in %d | used %lu free %lu", (unsigned long)s_rest.page, (unsigned long)s_rest.seen,
	         (unsigned long)(vblankCount - s_rest.from), s_rest.at[0], s_rest.at[1], s_rest.at[2], s_rest.at[3], (unsigned long)s_rest.longest, s_rest.longestIn, (unsigned long)m.uordblks, (unsigned long)m.fordblks);
	navLogNote(note);
	changedAt = vblankCount;
	toSettle = true;
}
enum { Effects = 3 };
static void restStep() {
	const u32 t = navTicks();
	const auto read = [&](auto step) {      // nothing is pressed: a refresh or two at a time
		do if (step(8 * 1024)) return true; while (navTicksToUs(navTicks() - t) < 16000);
		return false;
	};
	// The music first, it begins with the new look; it plays on while the rest of it and the effects are read.
	const int does = s_rest.step;
	const bool had = s_rest.sounds;         // then the letters wait for the next step
	struct Seen { const int was; ~Seen() { if (s_rest.step != was && was < 4) s_rest.at[was] = vblankCount - s_rest.from; } } seen{does};
	if (s_rest.sounds) switch (does) {
		case 0:
			if (ms().dsiMusic == 0 && !s_rest.music) { s_rest.step = Effects; break; }   // the stream has no music in it: it runs on
			if (!snd().streamLidSilent() && vblankCount - s_rest.from < 60) return;
			snd().unloadStream();
			++s_rest.step;
			break;
		case 1:
			snd().loadStream(false, true);
			++s_rest.step;
			break;
		case 2:
			if (!read([](u32 bytes) { return snd().streamStep(bytes) || snd().streamEnough(); })) break;
			snd().beginStream(true);
			s_rest.step = s_rest.music ? Effects + 1 : Effects;
			break;
		case Effects:                           // the press that chose the theme may still sound: the old ones play to their end
			if (!read([](u32 bytes) { return snd().sfxDataStep(bytes, true); })) break;
			++s_rest.step;
			break;
		default: if (ms().dsiMusic == 0 || read([](u32 bytes) { return snd().streamStep(bytes); })) s_rest.sounds = false;
	}
	const u32 us = navTicksToUs(navTicks() - t);
	if (us > s_rest.longest) { s_rest.longest = us; s_rest.longestIn = does; }
	if (s_rest.sounds) return;
	if (!had) fontHoldStep();
	if (!fontHoldOwes()) restEnds();
}
// Off is a stream too, one without a note, since the clips' sound rides on it: so either way the one that runs goes and another comes.
void themeLiveMusic() { s_music = true; }
static void musicBegins() {
	s_music = false;
	if (ms().dsiMusic == 3 && musicToUnpack()) return;      // that takes many seconds: the next start does it and says so
	gamePreviewRelease(false);
	gameSfxRelease();
	snd().easeOutStream(ms().dsiMusic ? 60 : 300);
	s_rest.on = s_rest.sounds = s_rest.music = true; s_rest.step = 0; s_rest.from = vblankCount; s_rest.longest = 0;
}
// The clip waits for the theme's sounds, and then for its copy to be on the card: beside a clip there would never be the time.
bool themeLiveBusy() { return themeCircleOn() || s_rest.on || (toSettle && vblankCount - changedAt < 300 && !otherCard()); }
static bool s_changes = false, s_under = false;     // in themeLiveChange(), between its two halves; themeUseNow() has been, the page has not
// The themes' own colours that are known by now: of the next one, from its copy, and of all that have been here.
static struct {
	std::vector<std::pair<std::string, u16>> all;
	u16 of(const std::string &name, u16 is = 0) {
		for (const auto &c : all) if (c.first == name) return c.second;
		if (is) all.emplace_back(name, is);
		return is;
	}
} s_colours;
void themeLiveLower() {
	s_rest.page = vblankCount - s_rest.from;
	if (themeCircleOn()) themeCircleOpens(false);
}
void themeLiveShow() {
	tex().bgRelease();
	s_rest.seen = vblankCount - s_rest.from;
	s_under = false;
	if (!themeCircleOn()) return;
	themeCircleOpens(true);
	while (s_rest.on && s_rest.sounds && s_rest.step < Effects && !navInputPending() && vblankCount - s_rest.from - s_rest.seen < 14) restStep();   // the circle needs nobody
}
bool themeLiveUnder() { return s_under; }
void themeLiveUnseen() {
	if (!s_changes) return;
	themeCircleShut();
	if (!themeCircleKnows()) themeCircleColour(s_colours.of(ms().dsi_theme, tex().mainColour()));
	fontColours();
}

// What has to be known of a theme before it can come: its names, what it says of itself, its sounds. Each costs some refreshes: a
// page that says themeAhead() has them done one at a time, a change nobody spoke of does them at once.
struct Candidate {
	std::string name;
	std::unique_ptr<ThemeFilenames> files;
	ThemeConfig places;                 // what it does not say is the menu's own, not the last theme's
	bool own = false, unpack = false;
	int done = 0;
	explicit Candidate(const std::string &name) : name(name) {}
	bool pending() const { return done < 3; }
	void step() {
		if (!done) files = std::make_unique<ThemeFilenames>(name);
		else {
			std::swap(tfn(), *files);
			if (done == 1) { places.loadConfig(); fontFilesLook(); }
			else { own = ownSound(); unpack = musicToUnpack(); }
			std::swap(tfn(), *files);
		}
		++done;
	}
	bool sounds() const { return (ms().dsiMusic == 3 || ms().dsiMusic == 0) && (own || ownSound()); }   // else what sounds is not the theme's: it goes on; 0: the music is off, not the theme's effects
	// Whether the row can stand beside it, and its music is ready to play.
	bool fits() const { return ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && navThemeFits(places) && !(unpack && ms().dsiMusic == 3 && sounds()); }
};
static std::unique_ptr<Candidate> s_next;
static Candidate &candidate(const std::string &name) {
	if (!s_next || s_next->name != name) { s_next = std::make_unique<Candidate>(name); s_coloured = false; }
	return *s_next;
}

// A theme's files are named without their card, and the page puts the one it lists in front (chdir()): beside the menu's own card nothing
// is prepared and nothing changes in here. The restart finds them.
static bool otherCard() { return ms().secondaryDevice == sys().isRunFromSD(); }

void themeAhead(const std::string &name) {
	if (name == ms().dsi_theme || (otherCard() && !name.empty())) return;
	if (name.empty()) s_next.reset();
	else {
#ifdef WIDE_TILES
		themeLookDrop(false);                             // it needs the memory, and asks for it without making anybody give way
#endif
		candidate(name);
	}
	themePackAhead(name);
}

int themeFits(const std::string &name) {
	if (name == ms().dsi_theme) return 1;
	if (otherCard()) return 0;
	return !s_next || s_next->name != name || s_next->pending() ? -1 : s_next->fits();
}

bool themeFitsNow(const std::string &name) {
	if (name == ms().dsi_theme) return true;
	if (otherCard()) return false;
	while (candidate(name).pending()) s_next->step();
	return s_next->fits();
}

static u16 plainGround() { u16 two[2]; return tex().ground(two) ? two[1] : RGB15(16, 16, 16); }
static void colourAhead() {
	if (s_coloured || !s_next || s_next->pending() || (s_coloured = s_colours.of(s_next->name))) return;
	const bool whole = themePackAheadOf(s_next->name) == ThemeAhead::Ready;    // then this is the one try
	std::swap(tfn(), *s_next->files);
	s_coloured = s_colours.of(s_next->name, themePackAheadColour(s_next->name)) || whole;
	std::swap(tfn(), *s_next->files);
}

#ifdef THEME_TRIAL
static u32 s_passes, s_free;
#endif
static bool themeLiveChange(const std::string &name, bool again = false) {      // again: the one that is set, for other settings
	if (name == ms().dsi_theme && !again) return false;
	const u32 from = vblankCount;
#ifdef THEME_TRIAL
	s_didFrom = from;
	themeDid("| A: state", (unsigned long)themePackAheadOf(name)); themeDid("does", themePackAheadDoes()); themeDid("passes", s_passes); themeDid("free", s_free); themeDid("KB", mallinfo().fordblks >> 10);
#endif
	const u16 its = s_colours.of(name), old = s_colours.of(ms().dsi_theme);
	const bool circle = !again && themeCircleCloses(its ? its : old ? old : plainGround(), its);     // it needs nobody from here on
	if (circle && ms().dsiMusic != 0) snd().easeOutStream(300);
	themePackHurry();
#ifdef WIDE_TILES
	themeLookDrop();
#endif
	const std::string before = ms().dsi_theme;
	// What the new theme says of itself comes first: where the row cannot stand beside it, it needs the restart and nothing has been touched.
	while (candidate(name).pending()) s_next->step();
	const std::unique_ptr<Candidate> next = std::move(s_next);
	const bool owed = s_rest.on && s_rest.sounds;    // the last theme's own have not come yet
	const bool can = next->fits(), sounds = can && ((!again && next->sounds()) || owed);
	if (can) {                          // before the store looks what is in use: a clip that plays or is being read comes back when the row has rested
		restEnds();
		gamePreviewRelease(false);
		gameSfxRelease();
		themePackAheadPhoto(ms().showPhoto && next->places.renderPhoto());
		static const std::string *is;
		is = &name;
		themePackStill(name, [] { if (!themeCircleKnows()) themeCircleColour(s_colours.of(*is, themePackMadeColour())); });   // there is always a copy: one that is still being made is made to its end now
		themeDidAt("copy");
		if (themePackAheadOf(name) != ThemeAhead::Ready) navStoreLends();   // no room for one: its pictures are there twice until it is made of them (themePackKeep)
	}
	if (!can || !navStoreBegin(themePackHeld() + snd().sfxDataLeaving())) {   // what lies between navStoreBegin() and navStoreBack() counts for the new theme
		navLogNote("theme: refused, it needs the restart");
		s_rest.on = s_rest.on || owed || fontHoldOwes();
		if (circle) { themeCircleOpens(true); snd().resumeStreamFromLid(); }
		return false;
	}
	if (circle && !sounds) snd().resumeStreamFromLid();   // it is not the theme's music: it goes on
	if (!circle && sounds && ms().dsiMusic != 0) snd().easeOutStream(330);   // its buffers last six seconds and nobody has to serve them
	const u32 quiet = vblankCount;
	navEarlyDisarm();                   // what a press would put up at once is drawn in the old theme: it waits for the page
	const bool held = tex().bgHold(!circle);   // what is on the screens stays there until themeLiveShow(), or until the circle has closed over it
	ThemeTextures::stageChanged();      // nothing flies over the stage by itself from here on (navFolderToss.h)
	graphicsTexturesRest();
	swiWaitForVBlank();                 // a handler that had begun is through
	tex().releaseAll();
	ms().dsi_theme = name;
	std::swap(tfn(), *next->files);
	tc() = next->places;
	const bool newLetters = !fontsStay();
	if (newLetters) fontsLetGo();
	{
		// The large pieces to come: letters, the sounds beside the old ones, wallpapers and what their files are unpacked in.
		u32 pieces[] = {0, 0, 192 * 1024, 98304, 98304, 98304, 98304, 98304, 65536, 65536, 65536, 65536};
		if (newLetters) fontFileBytes(pieces[0], pieces[1]);
		struct stat st;
		if (!stat(std::string(TFN_SOUND_EFFECTBANK).c_str(), &st)) pieces[2] = st.st_size;
		navStoreFit(pieces, sizeof pieces / sizeof *pieces);
	}
	const u32 room = vblankCount;
	themeDidAt("room");
	themePackLive(true);
	themePackBegin();
	fontInit(true);
	themeDidAt("fonts");
	langThemeCame(newLetters);
	const u32 letters = vblankCount;
	themeDidAt("held");
	s_changes = true;
	themeTexturesLoad();
	s_changes = false;
	const u32 pictures = vblankCount;
	themeDid("record KB", themePackHeld() >> 10);
	themePackEnd();
	themePackLive(false);
	forgetAhead();
	themeDidAt("forgot");
	graphicsThemeCame();
	themeDidAt("graphics");
	navObjectThemeCame();
	themeDidAt("object");
	navInFolderThemeCame();             // before the row is drawn: that happens once
	graphicsTexturesReady();
	themeDidAt("ready");
	gameCaseThemeCame();
	char note[200];
	snprintf(note, sizeof note, "theme: %.40s at %lu: held %d quiet %lu room %lu letters %lu pictures %lu up %lu | %lu taken %lu missing", name.c_str(),
	         (unsigned long)from, held, (unsigned long)(quiet - from), (unsigned long)(room - from), (unsigned long)(letters - from), (unsigned long)(pictures - from),
	         (unsigned long)(vblankCount - from), (unsigned long)themePackLastLoad.textures, (unsigned long)themePackLastLoad.missed);
	navLogNote(note);
	s_rest.on = true; s_rest.sounds = sounds; s_rest.step = 0; s_rest.from = from; s_rest.longest = 0;
	return true;
}

void themeLiveService(bool cardFree, bool keysUp, bool quiet, bool beside) {
#ifdef THEME_TRIAL
	++s_passes; s_free += cardFree;
#endif
	static u32 begun = 0;
	static ThemeAhead was = ThemeAhead::Nothing;
	if (s_music && !s_rest.on && cardFree && !otherCard()) musicBegins();
	if (s_rest.on) {
		if (cardFree && keysUp) restStep();
		return;
	}
	if (cardFree && !otherCard()) {
		if (toSettle) themePackKeep();
		const bool asks = s_next && s_next->pending();
		const int does = asks ? 3 + s_next->done : themePackAheadDoes();
		const u32 t = navTicks();
		if (asks) {
			s_next->step();
			themePackAheadPhoto(ms().showPhoto && s_next->places.renderPhoto());
		}
		const ThemeAhead now = asks ? ThemeAhead::Works : themePackAheadStep();
		colourAhead();
		static u32 longest = 0, steps = 0;
		static int longestDoes = 0;
		if (now == ThemeAhead::Works || was == ThemeAhead::Works) {
			if (was != ThemeAhead::Works) { begun = vblankCount; longest = steps = 0; }
			const u32 us = navTicksToUs(navTicks() - t);
			if (us > longest) { longest = us; longestDoes = does; }
			++steps;
#ifdef THEME_TRIAL
			static struct { u16 n; u32 us; } by[40];   // steps and time by what they did (themePackAheadDoes())
			if (steps == 1) memset(by, 0, sizeof by);
			++by[does].n; by[does].us += us;
			if (now != ThemeAhead::Works) {
				char line[150];
				int n = snprintf(line, sizeof line, "theme steps");
				for (int i = 0; i < 40 && n < 130; ++i) if (by[i].n) n += snprintf(line + n, sizeof line - n, " %d:%d/%lu", i, by[i].n, (unsigned long)(by[i].us / 1000));
				navLogNote(line);
			}
#endif
			if (now != ThemeAhead::Works) {
				themeDid("ahead", (unsigned long)now * 1000 + (vblankCount - begun));
				char note[96];
				snprintf(note, sizeof note, "theme: ahead state %d in %lu refreshes, %lu steps, longest %lu us in %d", (int)now, (unsigned long)(vblankCount - begun), (unsigned long)steps, (unsigned long)longest, longestDoes);
				navLogNote(note);
			}
		}
		was = now;
#ifdef WIDE_TILES
		if ((quiet || beside) && !toSettle && !navStoreOwes() && themePackRests()) themeLookStep(quiet);     // the last to come: nobody waits for it but a page of wide tiles, and that one can (themeLookNow())
#endif
	}
	if (quiet && vblankCount - changedAt > 30 && (toSettle || navStoreOwes()) && themePackRests()) {
		toSettle = false;
		const u32 at = vblankCount;
		themePackSettle();
		snd().sfxDataLeft();
		navStoreGrow();
		char note[64];
		snprintf(note, sizeof note, "theme: put away in %lu refreshes", (unsigned long)(vblankCount - at));
		navLogNote(note);
		themeDid("put", vblankCount - at);
	}
}

#ifdef THEME_TRIAL
static void trial() {
	static struct { u32 at; char name[64]; } todo[40];
	static int count = -1, next = 0, ahead = 120;
	if (count < 0) {
		count = 0;
		if (FILE *f = fopen("sd:/_nds/theme-trial.txt", "rb")) {
			char line[96];
			while (count < 40 && fgets(line, sizeof line, f))
				if (sscanf(line, "ahead %d", &ahead) == 1) continue;
				else if (sscanf(line, "%lu %63[^\r\n]", (unsigned long *)&todo[count].at, todo[count].name) == 2) ++count;
			fclose(f);
		}
	}
	if (next < count && vblankCount + ahead >= todo[next].at) {
		static int told = -1;
		if (told != next && themeFits(todo[next].name) >= 0) {
			told = next;
			char note[80];
			snprintf(note, sizeof note, "theme: %.40s fits %d", todo[next].name, themeFits(todo[next].name));
			navLogNote(note);
		}
		themeAhead(todo[next].name);
	}
	if (next < count && vblankCount >= todo[next].at) themeUse(todo[next++].name);
}
#endif

static std::string wanted;
static u32 wantedAt = 0;
static bool s_again = false;
void themeLookAhead(bool other) {
	s_next.reset();
	if (!other || otherCard()) { themePackAhead(""); return; }
#ifdef WIDE_TILES
	themeLookDrop(false);
#endif
	candidate(ms().dsi_theme);
	themePackAnew();
}
bool themeLookFits() {
	if (otherCard()) return false;
	while (candidate(ms().dsi_theme).pending()) s_next->step();
	return s_next->fits();
}
void themeLookAnew() { s_again = true; wantedAt = vblankCount; }
bool themeUseNow(const std::string &name) {
	if (!themeCircleCan() || otherCard() || name == ms().dsi_theme || !themeLiveChange(name)) return false;
	wanted.clear();
	return s_under = true;
}
void themeUse(const std::string &name) { wanted = name; wantedAt = vblankCount; }
bool themeLiveDue() {
#ifdef THEME_TRIAL
	trial();
#endif
	if ((wanted.empty() && !s_again) || otherCard()) return false;
	if (s_again && wanted.empty() && s32(vblankCount - wantedAt) < 0) return false;
	if ((dboxInFrame || gameCaseMoves() || navObjectMoves()) && vblankCount - wantedAt < 90) return false;   // a sheet that still leaves, too: the hold would stop it half way
	const std::string name = std::move(wanted);
	wanted.clear();
	if (!name.empty()) {
		s_again = false;                    // it comes with the settings as they are
		return themeLiveChange(name);
	}
	if (themeLiveChange(ms().dsi_theme, true)) return !(s_again = false);
	wantedAt = vblankCount + 60;            // something of the row's is lent just now
	return false;
}
#endif
