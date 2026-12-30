// A folder's entries with what the card says along with each name: the hidden bit, the size and the time. readdir() reads all
// of it and hands on the name alone; asking again by name (FAT_getAttr, stat) walks the folder from its start for every entry,
// twice: 7.6 ms an entry on the console (navIoDelay). The size and the time come by the public way (the device's own
// dirnext_r). The attributes have none: they are read where the library keeps the entry it has just read, and only while
// that holds up: the name beside them is the entry's, the size is the one just given, and the first entry of every walk is
// asked again by name. One disagreement, and every walk asks by name from then on.
#pragma once
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fat.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <string>

class NavDirWalk {
public:
	struct Extra { bool known = false; int attrs = -1; uint32_t size = 0, time = 0; };
	// `here`: the folder is the working directory, so a name alone finds its entries. Any other folder is believed once one
	// here has held up.
	// `path` (with its slash): then an entry of that folder is asked again by its whole name, when none has been yet.
	explicit NavDirWalk(DIR *dir, bool here = true, const std::string &path = {}) : dir(dir), here(here), path(path) {}
	// As readdir(): nullptr at the end with errno 0, or with the error. `x` is filled where the entry's own words can be trusted.
	dirent *next(Extra &x) {
		x = Extra();
		const devoptab_t *const device = devoptab_list[dir->dirData->device];
		if (!device || !device->dirnext_r) return readdir(dir);
		struct stat st;
		errno = 0;
		_REENT->deviceData = device->deviceData;
		dirent &entry = dir->fileData;
		if (device->dirnext_r(_REENT, dir->dirData, entry.d_name, &st) != 0) {
			if (errno == ENOENT) errno = 0;
			return nullptr;
		}
		dir->position++;
		entry.d_ino = st.st_ino;
		entry.d_type = S_ISDIR(st.st_mode) ? DT_DIR : DT_REG;
		if (off() || (entry.d_name[0] == '.' && (!entry.d_name[1] || (entry.d_name[1] == '.' && !entry.d_name[2])))) return &entry;
		if (strcmp(device->name, "sd") && strcmp(device->name, "fat")) return &entry;
		const uint8_t *const kept = static_cast<const uint8_t *>(dir->dirData->dirStruct);
		uint32_t size;
		memcpy(&size, kept + SizeAt, sizeof size);
		if (strcmp(reinterpret_cast<const char *>(kept) + NameAt, entry.d_name) || size != (uint32_t)st.st_size) { off() = true; return &entry; }
		x.attrs = kept[AttrsAt]; x.size = (uint32_t)st.st_size; x.time = (uint32_t)st.st_mtime;
		if (!here && (proven() || path.empty())) { x.known = proven(); return &entry; }
		const std::string whole = path + entry.d_name;
		if (!asked) {
			asked = true;
			struct stat again;
			if (FAT_getAttr(whole.c_str()) != x.attrs || stat(whole.c_str(), &again) != 0
			    || (uint32_t)again.st_size != x.size || (uint32_t)again.st_mtime != x.time) { off() = true; errno = 0; x = Extra(); return &entry; }
			proven() = true;
		}
		x.known = true;
		return &entry;
	}
private:
	static constexpr int SizeAt = 48, AttrsAt = 60, NameAt = 74;   // libfat's dirStruct: FatFs's DIR, then its FILINFO
	static bool &off() { static bool o = false; return o; }
	static bool &proven() { static bool p = false; return p; }
	DIR *dir;
	bool here, asked = false;
	std::string path;
};
