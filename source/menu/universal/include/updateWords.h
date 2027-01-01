#pragma once
// The words the updates program gives to its pages, and the menu to its own page of the same trouble (universal/source/tilepage/pageUpdate.cpp has the rest). what: the title box's first line; why: its second, about 36 letters.
#include <string>
namespace Words {
struct Said { const char16_t *what, *why; };
constexpr Said
	kNotSetUp = {u"Wi-Fi isn't set up", u"Set it up in DSi System Settings"},
	kNoWifi = {u"Couldn't connect to Wi-Fi", u"Move closer to your router"},
	kNoPage = {u"Couldn't check for updates", u"The server isn't responding"},
	kNoRest = {u"Couldn't finish the download", u"The server isn't responding"},
	kBadCopy = {u"Update file is damaged", u"Copy it to your SD card again"},
	kNoFile = {u"No update on your SD card", u"Copy one from your computer"},
	kNotReal = {u"Unofficial update", u"It wasn't installed"},
	kTried = {u"%s didn't start", u"Wait for the next update"},                     // the new version's name
	kChanged = {u"Files were changed", u"Run Porchlight Setup on a computer"},
	kComputer = {u"Needs a computer", u"Use Porchlight Setup"},
	kRoom = {u"SD card full", u"Free up %s MB"},
	kCardBad = {u"Couldn't save the update", u"Check your SD card"},
	kNotIn = {u"Couldn't install update", u""},
	kBattery = {u"Battery low", u"Plug in your charger"},
	kClassic = {u"Can't install yet", u"Turn off \"Start with DS Classic Menu\""},          // the names as Settings has them
	kSlot1 = {u"Can't install yet", u"Turn off \"Auto-start game card\""},
	kGame = {u"Can't install yet", u"Turn off \"Auto-start last game\""},
	kHang = {u"Hold POWER to turn off", u"Wi-Fi stopped working"};
inline std::u16string number(unsigned n) { std::u16string o; do o.insert(o.begin(), char16_t(u'0' + n % 10)); while (n /= 10); return o; }
// A version as people read it. Files and addresses are called "Beta-5" (porchPack.h), a screen says "Beta 5".
inline std::string called(const char *t) { std::string o; for (; *t && *t != '\n'; ++t) o += *t == '-' ? ' ' : *t; return o; }
inline std::u16string of(const char *t) { std::u16string o; for (char c : called(t)) o += (unsigned char)c < 0x80 ? char16_t(c) : u'?'; return o; }
inline std::u16string with(std::u16string t, const std::u16string &in) { const size_t at = t.find(u"%s"); return at == t.npos ? t : t.replace(at, 2, in); }
}
