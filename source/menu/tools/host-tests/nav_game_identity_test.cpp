#include "navGameIdentity.h"
#include <cassert>
#include <cstdio>
using namespace NavGameIdentity;
static std::string keyOf(const char *id, uint16_t sum, bool homebrew, Is is, bool apart = false) { char k[KeySize]; key(k, id, sum, homebrew, is, apart); return k; }
int main() {
	const uint32_t sdk2[] = {0xE3A0C301, 0xE58CC208, 0xEB000001, 0xE3A00000}, sdk4[] = {0xEA000012, 0xE58CC208, 0xEAFFFFFF, 0xE1DC00B6}, home[] = {0xE3A00301, 0xE5800208, 0xE3A00013, 0xE129F000}, odd[] = {0xE3A0C301, 0xE58CC208, 0, 0};
	assert(commercial(sdk2, "ASPE") && commercial(sdk4, "ASPE") && !commercial(home, "AMCE") && commercial(home, "HNAE") && !commercial(odd, "HNAE"));
	assert((words("Mario & Luigi") == std::vector<std::string>{"mario", "and", "luigi"}) && words("A&B") == words("a and b") && words("& x &").size() == 3);
	assert(foreign(words("Mario & Luigi"), words("Mario and Luigi")) == 0);
 // Changed copies that say so in their title.
 assert(namesAnother("A2DE", "New Super Mario Bros.", "Newer Super Mario Bros. DS"));
 assert(namesAnother("ACBE", "Castlevania: Portrait of Ruin", "Castlevania Rondo of Ruin"));
 assert(namesAnother("YR9E", "Castlevania: Order of Ecclesia", "Contravania Ecclesia Edition+"));
 // Real games whose own title is shorter, longer, abbreviated or accented.
 for (const auto &g : {std::pair{"Grand Theft Auto: Chinatown Wars", "GTA: Chinatown Wars"}, {"Final Fantasy Crystal Chronicles: Echoes of Time", "FFCC Echoes of Time"},
  {"Harvest Moon DS Cute", "HM DS CUTE"}, {"The Wizard of Oz: Beyond the Yellow Brick Road", "THE WIZARD OF OZ: Beyond the YBR"}, {"Tamagotchi Connection: Corner Shop", "TAMAGOTCHI CNT Corner Shop"},
  {"Broken Sword: Shadow of the Templars: The Director's Cut", "Broken Sword - SotT The Director's Cut"}, {"Ratatouille", "Disney • Pixar Ratatouille"}, {"Chronos Twin", "CHRONOS TWIN One Hero in Two Times"},
  {"Pokemon: Platinum Version", "Pokémon Platinum"}, {"WarioWare: Touched!", "Wario Ware Touched"}, {"LEGO Rock Band", "LEGO® Rock Band™ Warner Bros."}, {"Mario & Luigi", "Mario and Luigi"}})
  assert(!namesAnother("AAAE", g.first, g.second));
 // An edition in another language is honestly called something else.
 assert(!namesAnother("YFQJ", "Nanashi no Geemu", "The Nameless Game") && !namesAnother("ADED", "The Settlers", "Die Siedler"));
 assert(!namesAnother("AAAE", "Some Game", u8"しんかんせん") && !namesAnother("AAAE", "", "Anything") && !namesAnother("AAAE", "Anything", ""));

 // Another title: the original's icon decides, and without one to compare, half of the original's title.
 assert(borrowed("Castlevania: Order of Ecclesia", "Contravania Ecclesia Edition+", 0x1234, 0x1234) == Is::Copy);
 assert(borrowed("New Super Mario Bros.", "Newer Super Mario Bros. DS", 0x1234, 0x4321) == Is::Other);
 assert(borrowed("Mega Man Star Force: Pegasus", "Mega Man Star Force DX", 0x1234, 0) == Is::Copy && borrowed("Animal Crossing: Wild World", "Animal Something", 0, 0x4321) == Is::Other);
 uint8_t icon[IconBytes] = {}; const uint16_t blank = iconSum(icon); icon[IconBytes - 1] = 1; assert(iconSum(icon) != blank && blank);

 List l;
 l.line("A2DE 2542 copy  Newer Super Mario Bros. DS"); l.line("YHNE 0b1c own\r"); l.line("# A2DE 1111 copy"); l.line("a2de 1111 copy"); l.line("A2DE 11x1 copy"); l.line("A2DE 1111"); l.line("");
 assert(l.size() == 2 && l.find("A2DE", 0x2542) == Is::Copy && l.find("YHNE", 0x0B1C) == Is::Own && l.find("A2DE", 0xAE78) == Is::Unknown);
 l.set("A2DE", 0x2542, Is::Own); assert(l.size() == 2 && l.find("A2DE", 0x2542) == Is::Own);
 for (int i = 0; i < 2000; ++i) l.set("ZZZE", i, Is::Copy);
 assert(l.size() == List::Most);
 List m;
 m.line("CPUE 312D copy Renegade"); assert(!m.icon("CPUE"));
 m.line("CPUE A0B1 own 5C3D\r"); m.line("A2DE 2542 other Newer"); m.line("YHNE 0b1c own"); m.line("ASPE 0001 own wxyz");
 assert(m.icon("CPUE") == 0x5C3D && m.find("A2DE", 0x2542) == Is::Other && !m.icon("A2DE") && !m.icon("YHNE") && m.find("ASPE", 1) == Is::Own && !m.icon("ASPE"));

 assert(keyOf("A2DE", 0xAE78, false, Is::Unknown) == "A2DE" && keyOf("A2DE", 0xAE78, false, Is::Own) == "A2DE");
 assert(keyOf("A2DE", 0x02F0, false, Is::Copy) == "A2DE" && keyOf("A2DE", 0x02F0, false, Is::Copy, true) == "A2DE-02F0" && keyOf("A2DE", 0x02F0, false, Is::Other) == "A2DE-02F0");
 assert(keyOf("AMCE", 1, true, Is::Unknown).empty() && keyOf("AMCE", 1, true, Is::Other, true).empty() && keyOf("####", 1, false, Is::Unknown).empty() && keyOf("zq4e", 1, false, Is::Unknown).empty());
 assert(plainName("Super Princess Peach (USA) (Rev 1).nds") == "Super Princess Peach  " && plainName("a [b] c.d.nds") == "a  c.d");
 // Two files, one ID: the changed copy's file name says more than the record does.
 const auto r = words("Sample: Silver Version");
 assert(foreign(words(plainName("Sample - Silver Version (USA) (Rev 1).nds")), r) < foreign(words(plainName("Sample Renegade Silver v1.3.0.nds")), r));
 puts("PASS who a file is: homebrew, listed copies, titles, keys");
}
