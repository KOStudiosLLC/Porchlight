#include <sys/iosupport.h>
#include <unistd.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

/*
 * Short (8.3) names of files on the card. nds-bootstrap hands a DSi-only title the paths of
 * its program and of its saves in this form, 61 characters at most.
 *
 * libfat is libdvm now, with FatFs inside. FatFs reads the short name together with the long
 * one, but nothing in the public headers passes it on, so its f_stat is declared here as
 * libdvm 2.1 has it (its own stat() calls it the same way: volume + 12, path after the colon).
 * Every answer is checked against the name that was asked for. If a later library lays this
 * out differently, the check fails and there is no alias, rather than a wrong one.
 */
typedef struct {
	uint32_t size;
	uint32_t cluster;
	uint16_t date;
	uint16_t time;
	uint8_t attrib;
	char shortName[13];	// empty when the name itself is a short one
	char name[256];
} DvmFileInfo;

_Static_assert(offsetof(DvmFileInfo, shortName) == 13 && offsetof(DvmFileInfo, name) == 26, "not libdvm's file information");

extern int f_stat (void* fs, const char* path, DvmFileInfo* info);

#define DVM_VOLUME_FS 12
#define ALIAS_MAX 61	// what nds-bootstrap takes; the callers' buffers hold one more

void fatGetAliasPath (const char* path, char *alias) {
	alias[0] = '\0';

	const char* colon = strchr(path, ':');
	if (!colon || colon[1] != '/' || strlen(path) >= PATH_MAX || access(path, F_OK) != 0)
		return;

	const devoptab_t* device = GetDeviceOpTab(path);
	if (!device || !device->deviceData)
		return;
	void* fs = (char*)device->deviceData + DVM_VOLUME_FS;

	char out[ALIAS_MAX + 1];
	size_t len = colon + 1 - path;
	if (len > ALIAS_MAX)
		return;
	memcpy(out, path, len);

	char part[PATH_MAX];
	strcpy(part, colon + 1);

	// One step per folder: the path up to there, then only its last name
	for (char* at = part; *at == '/'; ) {
		char* name = at + 1;
		char* end = name + strcspn(name, "/");
		const char next = *end;
		*end = '\0';
		if (end == name)	// "//", or a slash at the end
			return;

		DvmFileInfo info;
		if (f_stat(fs, part, &info) != 0 || strcasecmp(info.name, name) != 0)
			return;

		const char* shortName = info.shortName[0] ? info.shortName : info.name;
		const size_t shortLen = strnlen(shortName, 13);
		if (shortLen == 0 || shortLen > 12 || len + 1 + shortLen > ALIAS_MAX)
			return;
		out[len++] = '/';
		memcpy(out + len, shortName, shortLen);
		len += shortLen;

		*end = next;
		at = end;
	}

	out[len] = '\0';
	strcpy(alias, out);
}
