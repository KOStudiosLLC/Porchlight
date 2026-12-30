#include "themeGround.h"
#include <nds.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <unistd.h>
#include "common/inifile.h"
#include "common/pictureFile.h"
#include "common/pictureGround.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "pagePaper.h"

extern u16 *colorTable;

namespace {
// The built-in theme lies inside the menu's own program: tests/theme_ground.cpp works these three out from its files.
constexpr u16 InnerTop = 0xF39C, InnerTopPhoto = 0xEF7B, InnerBottom = 0xEF7B;
constexpr long Largest = 1024 * 1024;
constexpr int Rested = 10;      // pictures a choice has to stand: reading it takes seven, and whoever flips through the list must not wait for each

std::string opened, wanted;     // the themes: at the page's start, and the last one looked at
enum class Phase { Rests, Top, Bottom, Start, Works } phase = Phase::Rests;
std::string folder;             // of the theme; none: the built-in one
bool photo;
int still;
struct Work {
	u8 *file[2] = {nullptr, nullptr};
	u32 bytes[2] = {0, 0};
	u16 two[2] = {0, 0};
	volatile bool done = false;
	bool running = false;
} work;
Thread thread;
alignas(8) u8 stack[16384];

int unpack(void *) {
	u16 *const picture = new (std::nothrow) u16[PictureFile::Dots];
	const u16 key = (colorTable ? colorTable[0x7C1F] : 0x7C1F) & 0x7FFF;
	for (int i = 0; i < 2; ++i)
		if (work.file[i]) work.two[i] = picture && PictureFile::read(work.file[i], work.bytes[i], picture, colorTable) ? pictureGround(picture, key) : 0;
	delete[] picture;
	work.done = true;
	return 0;
}

void find() {
	const std::string at = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/dsimenu/themes/" + wanted;
	folder = access((at + "/theme.ini").c_str(), F_OK) == 0 ? at : access((at + "/" + wanted + "/theme.ini").c_str(), F_OK) == 0 ? at + "/" + wanted : "";
	photo = ms().showPhoto;
	if (photo && !folder.empty()) photo = CIniFile(folder + "/theme.ini").GetInt("THEME", "RenderPhoto", 1);
}

// Its file into memory; none of its own: the built-in theme's colour stands in.
void take(int i, const char *name, const char *other, u16 inner) {
	const char *const names[] = {name, other};
	const char *const ends[] = {".grf", ".png", ".bmp"};          // the menu's order
	work.two[i] = colorTable ? colorTable[inner & 0x7FFF] | 0x8000 : inner;
	for (const char *n : names) for (const char *end : ends) {
		if (folder.empty() || !n) continue;
		FILE *const f = fopen((folder + "/background/" + n + end).c_str(), "rb");
		if (!f) continue;
		fseek(f, 0, SEEK_END);
		const long bytes = ftell(f);
		fseek(f, 0, SEEK_SET);
		work.two[i] = 0;                                             // not to be read: nobody knows its colour
		if (bytes > 0 && bytes <= Largest && (work.file[i] = (u8 *)malloc(bytes))) {
			work.bytes[i] = bytes;
			if (fread(work.file[i], 1, bytes, f) != (size_t)bytes) work.bytes[i] = 0;
		}
		fclose(f);
		return;
	}
}

void clear() {
	for (u8 *&f : work.file) { free(f); f = nullptr; }
}

void reap() {
	threadJoin(&thread);
	work.running = false;
	clear();
	phase = Phase::Rests;
	if (ms().dsi_theme == wanted && (work.two[0] & work.two[1] & 0x8000)) pagePaperGround(work.two);
}
}   // namespace

void themeGroundBegin() { opened = wanted = ms().dsi_theme; }

void themeGroundStep() {
	if (work.running) {
		if (work.done) reap();
		return;
	}
	if (ms().dsi_theme != wanted) {
		clear();
		wanted = ms().dsi_theme;
		still = 0;
		pagePaperGround(nullptr);                                   // until it is known, and for the theme that was there
		phase = wanted != opened && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && pagePaperOpened() ? Phase::Top : Phase::Rests;
	}
	switch (phase) {
	case Phase::Top:
		if (++still < Rested) break;
		find();
		take(0, photo ? "top_photo" : "top", photo ? "top" : nullptr, photo ? InnerTopPhoto : InnerTop);
		phase = Phase::Bottom;
		break;
	case Phase::Bottom:
		take(1, "bottom", nullptr, InnerBottom);
		phase = Phase::Start;
		break;
	case Phase::Start:
		work.done = false;
		work.running = true;
		phase = Phase::Works;
		threadPrepare(&thread, unpack, nullptr, stack + sizeof(stack), MAIN_THREAD_PRIO + 8);
		threadAttachLocalStorage(&thread, nullptr);
		threadStart(&thread);
		break;
	default:
		break;
	}
}

void themeGroundSoon() {
	themeGroundStep();
	still = Rested;                 // the page is being left: at once
	for (int i = 0; i < 12 && phase != Phase::Rests; ++i) { swiWaitForVBlank(); themeGroundStep(); }
}

void themeGroundEnd() {
	if (work.running) { threadJoin(&thread); work.running = false; }
	clear();
	phase = Phase::Rests;
}
