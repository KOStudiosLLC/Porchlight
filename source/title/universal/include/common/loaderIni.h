#pragma once
// nds-bootstrap starts what its .ini on the card says, not what was chosen here. One that could not be saved still asks for the
// start before: another game, with that one's save. So every start through it goes on only after saved().
// Plain stdio: tools/host-tests/loader_ini_test runs exactly this.
#include <errno.h>
#include <stdio.h>
#include <strings.h>
#include "common/inifile.h"

namespace LoaderIni {

// The program, its saves and what it is given: what makes two starts the same one.
inline bool sameStart(CIniFile &a, CIniFile &b) {
	if (a.GetString("NDS-BOOTSTRAP", "HOMEBREW", "0") != b.GetString("NDS-BOOTSTRAP", "HOMEBREW", "0")) return false;   // an older file has none
	for (const char *key : {"NDS_PATH", "APP_PATH", "SAV_PATH", "PRV_PATH", "HOMEBREW_ARG", "RAM_DRIVE_PATH"})
		if (strcasecmp(a.GetString("NDS-BOOTSTRAP", key, "").c_str(), b.GetString("NDS-BOOTSTRAP", key, "").c_str()) != 0) return false;   // to the card roms/nds and ROMS/NDS are one folder
	return true;
}

// False: no start. A card or a file nobody may write to is that on purpose: it holds what it held, and the start is right when
// that is this very one. After any other failure nothing the file says counts, it may be half written.
inline bool saved(CIniFile &ini, const char *path) {
	if (ini.SaveIniFile(path) || ini.SaveIniFile(path)) return true;   // a single write can fail on a good card
	errno = 0;
	if (FILE *f = fopen(path, "r+b")) {
		fclose(f);
		return false;
	}
	if (errno != EROFS && errno != EACCES) return false;
	CIniFile there(path);
	return !there.GetString("NDS-BOOTSTRAP", "NDS_PATH", "").empty() && sameStart(ini, there);
}

} // namespace LoaderIni
