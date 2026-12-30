#include "navHomebrewTitle.h"
#include <cassert>
#include <cstdio>
using namespace NavHomebrewTitle;
static void is(const char16_t *banner, const char *title, const char *author, const char *words) {
	const Said s = read(banner);
	if (s.title != title || s.author != author || s.words != words) { std::printf("%s | %s | %s\n", s.title.c_str(), s.author.c_str(), s.words.c_str()); assert(!"another reading"); }
}
int main() {
	// The banners of fourteen programs people have.
	is(u"GodMode9i\nRocket Robz", "GodMode9i", "Rocket Robz", "");
	is(u"nesDS\nVersion 2.1\nEnjoy yourself!", "nesDS", "", "Enjoy yourself!");
	is(u"GameYob v0.5.2\nA Gameboy emulator for DS\nAuthor: Drenn", "GameYob v0.5.2", "Drenn", "A Gameboy emulator for DS");
	is(u"DSi camera test\nPk11", "DSi camera test", "Pk11", "");
	is(u"NGPDS\nNeoGeo Pocket Emulator\ngithub.com/FluBBaOfWard", "NGPDS", "FluBBaOfWard", "NeoGeo Pocket Emulator");
	is(u"SKYJO DS\nMade by Warioware64\ngithub.com/Warioware64", "SKYJO DS", "Warioware64", "");
	is(u"NitrousTracker\nv0.7.0b2\n(debug build)", "NitrousTracker", "", "");
	is(u"NitrousTracker\nv0.7.0b2", "NitrousTracker", "", "");
	is(u"JamClown\nLorenzo Langlois", "JamClown", "Lorenzo Langlois", "");
	is(u"DS-Craft\nMinecraft demake for Nintendo DS\nVersion beta1.7.1", "DS-Craft", "", "Minecraft demake for Nintendo DS");
	is(u"ftpd classic\nv3.2.1\n(c) 2024 mtheall", "ftpd classic", "mtheall", "");
	is(u"Delve v2.5.1\nAn endless descent\nMichal Pandyra", "Delve v2.5.1", "Michal Pandyra", "An endless descent");
	is(u"ColecoDS 11.2\nwavemotion-dave\nhttps://github.com/wavemotion-dave/ColecoDS", "ColecoDS 11.2", "wavemotion-dave", "");
	// Bare, blank and odd ones.
	is(nullptr, "", "", ""); is(u"", "", "", ""); is(u" \n\n ", "", "", ""); is(u"\n Tool \r\n", "Tool", "", ""); is(u"Tool\n(c) 2010-2024 A. B.\ngithub.com/", "Tool", "A. B.", "");
	is(u"ひみつ\nだれか", "ひみつ", "だれか", ""); is(u"Tool\n©2019", "Tool", "2019", ""); is(u"Tool\nv\n3.1", "Tool", "", "v");
	std::u16string full(128, u'x'); assert(read(full.c_str()).title.size() == 128);
	assert(withoutVersion("GameYob v0.5.2") == "GameYob" && withoutVersion("ColecoDS 11.2") == "ColecoDS" && withoutVersion("Sonic 2") == "Sonic 2" && withoutVersion("v1.0") == "v1.0" && withoutVersion("Vim") == "Vim" && withoutVersion("Big Vim") == "Big Vim" && withoutVersion("Tool ") == "Tool " && withoutVersion("").empty());
	assert(factsName("nesDS") == "homebrew nesDS" && factsName("").empty());
	std::puts("PASS homebrew banners: name, author and words of fourteen programs and of bare ones");
}
