#pragma once
#ifndef HOME_GUEST
// The copy of a theme that has never been shown, made beside the running menu (themePackIo.cpp asks for it when themePackAhead()
// finds none), so that the first change to it is as quick as every later one. A picture depends on nothing but its three names:
// the ones the theme on screen has asked for are asked for again in the other theme's folder. The card is read here, in the menu's
// thread, 16 KB a step; a thread below it unpacks and collects. What cannot be done this way is left out: the change finds it
// missing and reads that one from its file, as before. A picture is kept under its names, so a wrong name can only be missing.
#include <calico.h>
#include <memory>
#include <string>
#include <vector>
#include "themePack.h"
#include "themeColour.h"
#include "themefilenames.h"

class ThemeMaker {
public:
	enum class State : uint8_t { Works, Whole, Failed, NoRoom };

	// asked: the names, as themeWishAdd() wrote them. photo: this theme shows the photo, whatever the one on screen does. The key and the stamp the copy will carry.
	ThemeMaker(const std::string &theme, const std::string &asked, bool photo, uint64_t key, uint32_t stamp);
	// What a change has decoded already: only the copy is made of it.
	ThemeMaker(ThemePack::Recorder &&rec, uint64_t key, uint32_t stamp);
	~ThemeMaker();                                    // only when idle()
	State step();                                     // the menu's thread
	void hurry();                                     // the change waits for it: a step stays until the thread below is through
	uint16_t colour() const { return seen_ == 3 ? own_.colour() : 0; }   // the theme's, as soon as both wallpapers are in
	bool idle() const { return !running_ || done_; }  // the thread below has nothing of ours
	uint8_t *take(uint32_t &bytes);                   // Whole: the copy as it lies on the card, the caller's now (free)
	uint32_t held() const;                            // bytes in use; only when idle()
	int does() const { return (int)phase_; }          // for the notes of a test build

private:
	enum class Phase : uint8_t { Words, SmallFont, LargeFont, FontHead, FontRead, FontDone, Next, Find, Read, Unpack, Packed, Over };
	enum class Work : uint8_t { Picture, Font, Pack };
	State ends(State s);
	bool room();                                      // enough is free to go on
	bool next();                                      // the next picture's names; false: that was the last
	enum class Found : uint8_t { Yes, No, Later };    // Later: enough for this step
	Found find(uint32_t from);
	void launch(Work work);
	bool some(uint32_t of);                           // the next piece of f_ into in_, up to `of` bytes there; false: it cannot be read
	State leaveOut(Phase then);
	static int below(void *self);

	ThemeFilenames files_;
	const std::string asked_;
	const bool photo_;
	const uint64_t key_;
	const uint32_t stamp_;
	ThemePack::Recorder rec_;
	size_t at_ = 0;
	std::string name_[3];
	int which_ = 0;                                   // of the nine files a picture can be: three names, three kinds
	FILE *f_ = nullptr;
	uint8_t *in_ = nullptr, *out_ = nullptr;
	uint32_t bytes_ = 0, got_ = 0, room_ = 0;
	uint32_t from_ = 0;                               // of a font: in_ has the first Head bytes and those from here on
	bool large_ = false, lent_ = false;               // lent_: the covers have been asked for room
	bool plain_ = false;                              // the wallpaper without the photo has been asked for
	Phase phase_ = Phase::Words;
	State state_ = State::Works;
	// The thread's from launch() until done_.
	Work work_ = Work::Picture;
	bool running_ = false, known_ = false, good_ = false, hurry_ = false;
	ThemeColour own_;
	volatile uint8_t seen_ = 0;                       // the upper wallpaper, the lower one
	volatile bool done_ = false;
	Thread thread_;
	std::unique_ptr<uint8_t[]> stack_;
};

void themeWishAdd(std::string &asked, const std::string &a, const std::string &b, const std::string &c);   // for the theme on screen
#endif
