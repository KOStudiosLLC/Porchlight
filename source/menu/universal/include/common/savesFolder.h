// What a program's save is called in the one folder for all saves (_nds/TWiLightMenu/saves). There the file's name alone tells whose
// it is, and every installed program has the same: title/00030004/4b5a5145/content/00000000.app. The numbers of its folder go before
// it, or the second one started writes over the first one's save. Plain C++, no libnds: tools/host-tests/saves_folder_test runs exactly this.
#pragma once
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include "common/saveFile.h"

inline std::string nameInSavesFolder(std::string folder, const std::string &name) {
	while (!folder.empty() && folder.back() == '/') folder.pop_back();
	static const char content[] = "/content";
	const size_t end = sizeof content - 1, numbers = 8 + 1 + 8, title = 7;   // "/title/"
	if (folder.size() < title + numbers + end || strcasecmp(folder.c_str() + folder.size() - end, content)) return name;
	const size_t at = folder.size() - end - numbers;
	if (strncasecmp(folder.c_str() + at - title, "/title/", title)) return name;
	std::string whose = folder.substr(at, numbers);
	for (size_t i = 0; i < numbers; ++i) {
		if (i == 8 ? whose[i] != '/' : !isxdigit((unsigned char)whose[i])) return name;
		whose[i] = i == 8 ? '-' : (char)tolower((unsigned char)whose[i]);
	}
	return whose + "-" + name;
}

// An installed program that has no save of ours yet: what it saved when the console's own menu started it lies elsewhere and is not used
// here, so it begins anew. True only until that first save is made.
inline bool firstSaveOfInstalled(const std::string &folder, const std::string &name, const std::string &pub, const std::string &prv) {
	return nameInSavesFolder(folder, name) != name && SaveFile::look(pub.c_str()).empty() && SaveFile::look(prv.c_str()).empty();
}

// A save from the time when they all shared one name. Nothing in it tells whose it is, but the settings do: they keep the installed
// program started last (`program`) and where its save lay (`save`). It is copied to that program's own name, unless there is one; the
// shared one stays as it is. Whole: nothing to do, or done.
inline SaveFile::Made takeOverSharedSave(const std::string &program, const std::string &save) {
	using namespace SaveFile;
	static const char all[] = "/_nds/TWiLightMenu/saves";
	const size_t file = program.rfind('/'), at = save.rfind('/'), end = sizeof all - 1;
	if (file == std::string::npos || at == std::string::npos || at < end || strncasecmp(save.c_str() + at - end, all, end)) return Made::Whole;
	const std::string name = save.substr(at + 1), own = nameInSavesFolder(program.substr(0, file), name);
	const size_t numbers = own.size() - name.size();
	if (!numbers || !strncasecmp(name.c_str(), own.c_str(), numbers)) return Made::Whole;   // no installed one, or its own name already
	const std::string to = save.substr(0, at + 1) + own;
	const Look there = look(to.c_str());
	if (look(save.c_str()).empty() || !there.empty()) return Made::Whole;   // (one that cannot be read is not written over: the start itself says so)
	if (there.is == Look::There) remove(to.c_str());   // an empty one
	return copy(save.c_str(), to.c_str());
}
