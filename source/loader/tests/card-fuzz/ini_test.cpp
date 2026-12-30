// The settings library: nds-bootstrap.ini (its own and the menu's settings.ini). (The other loader, hb, has the same files.)
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp tests/card-fuzz/cardio.cpp
// include: retail/arm9/libeasysave/include
// link: $CARDIO
#include "cardio.h"
#include <easysave/ini.hpp>
const unsigned headerBytes = 24;
void seeds(const Add &add) {
	add("[NDS-BOOTSTRAP]\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH= \"sd:/a b.sav\" \r\n;NDS_PATH = no\n\nLANGUAGE = -1\n[ZZZE]\nX=1\n[NDS-BOOTSTRAP]\nQUIT_PATH=sd:/x\n");
	add("[NDS-BOOTSTRAP]\nNDS_PATH = \n = \n=\n[]\nLANGUAGE =   \nREGION = \"\n[\n]=[\n");
	add("NDS_PATH = sd:/\xe3\x83\x9d\xe3\x82\xb1.nds");
	std::string s = "[NDS-BOOTSTRAP]\nNDS_PATH = sd:/" + std::string(5000, 'n') + "\nLANGUAGE = 2\n"; add(s);
	s.clear(); for (int i = 0; i < 30000; ++i) s += "[" + std::to_string(i) + "]\n"; add(s);
	s.clear(); for (int i = 0; i < 60000; ++i) s += "a=\n"; add(s);
	add(std::string(1000, '\0'));
	add("size");
}
void one(const uint8_t *data, size_t size) {
	if (size == 4 && !memcmp(data, "size", 4)) {   // another file of that name, 40 MB in one line
		static bool made; Card::counting(false); if (!made) Card::put("sd:/large.ini", std::string(40 << 20, char(120))); made = true; Card::counting(true);
	} else Card::put("sd:/s.ini", data, size);
	CardIo::start();
	{
		easysave::ini file(size == 4 && !memcmp(data, "size", 4) ? "sd:/large.ini" : "sd:/s.ini");
		for (const char *key : {"NDS_PATH", "SAV_PATH", "LANGUAGE", "REGION", "QUIT_PATH", "", "a"})
			for (const char *section : {"NDS-BOOTSTRAP", "ZZZE", "default"}) { const std::string v = file.fetch(section, key, "-1"); Card::touch(v.data(), v.size()); }
		if (size > 100 && !memcmp(data, "[NDS-BOOTSTRAP]\nNDS_PATH = sd:/roms/nds/Game.nds\nSAV_PATH= \"sd:/a b.sav\" \r\n;", 75)) {
			Card::must(file.fetch("NDS-BOOTSTRAP", "NDS_PATH") == "sd:/roms/nds/Game.nds", "a good path is not read");
			Card::must(file.fetch("NDS-BOOTSTRAP", "SAV_PATH") == "sd:/a b.sav", "a good path in quotes is not read");
		}
	}
	CardIo::on = false;
}
