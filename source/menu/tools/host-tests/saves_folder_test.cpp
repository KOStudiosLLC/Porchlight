#include "common/savesFolder.h"
#include <stdio.h>
#include <sys/stat.h>
#include <fstream>
#include <iterator>
static int bad = 0;
static void is(const char *folder, const char *name, const char *want) {
	const std::string got = nameInSavesFolder(folder, name);
	if (got != want) { ++bad; printf("%s + %s: %s, not %s\n", folder, name, got.c_str(), want); }
}
// Files under ./sd:/ stand for the card.
static const std::string all = "sd:/_nds/TWiLightMenu/saves/", one = "sd:/title/00030004/4b5a5145/content/00000000.app";
static void put(const std::string &path, const std::string &what) { std::ofstream(path, std::ios::binary) << what; }
static std::string get(const std::string &path) { std::ifstream f(path, std::ios::binary); return f ? std::string(std::istreambuf_iterator<char>(f), {}) : "none"; }
static void check(bool ok, const char *what) { if (!ok) { ++bad; puts(what); } }
static void taken() {
	for (const char *d : {"sd:", "sd:/_nds", "sd:/_nds/TWiLightMenu", "sd:/_nds/TWiLightMenu/saves", "sd:/roms", "sd:/roms/a folder with a long name", "sd:/roms/a folder with a long name/saves"}) mkdir(d, 0777);
	const std::string old = all + "00000000.pub", own = all + "00030004-4b5a5145-00000000.pub", data = std::string(70001, 'a') + "end";
	put(old, data);
	check(takeOverSharedSave(one, old) == SaveFile::Made::Whole && get(own) == data, "the one started last did not get its save");
	check(get(old) == data, "the shared one was touched"); check(get(own + ".new") == "none", "a part was left");
	put(own, "newer"); takeOverSharedSave(one, old); check(get(own) == "newer", "a save of its own was written over");
	put(own, ""); takeOverSharedSave(one, old); check(get(own) == data, "an empty one was taken for a save");
	remove(own.c_str()); put(own + ".new", std::string(90000, 'x')); takeOverSharedSave(one, old); check(get(own) == data && get(own + ".new") == "none", "what a power cut left was in the way");
	takeOverSharedSave(one, own); check(get(all + "00030004-4b5a5145-00030004-4b5a5145-00000000.pub") == "none", "its own name was taken for a shared one");
	remove(own.c_str()); takeOverSharedSave("sd:/roms/Game.nds", old); takeOverSharedSave("", old); takeOverSharedSave(one, ""); takeOverSharedSave(one, "sd:/roms/a folder with a long name/saves/00000000.pub");
	check(get(own) == "none", "taken over without a reason");
	put("sd:/roms/a folder with a long name/saves/00000000.pub", data); takeOverSharedSave(one, "sd:/roms/a folder with a long name/saves/00000000.pub"); check(get("sd:/roms/a folder with a long name/saves/00030004-4b5a5145-00000000.pub") == "none", "a save beside its game was copied");
	// What lies under the copy's name is moved aside (SaveFile::away) unless every name for that is taken as well.
	const auto gone = [&](int i) { return own + ".new.gone" + (i == 1 ? std::string() : std::to_string(i)); };
	for (int i = 1; i <= 9; ++i) put(gone(i), "x");
	mkdir((own + ".new").c_str(), 0777); put(own + ".new/in the way", "x"); check(takeOverSharedSave(one, old) != SaveFile::Made::Whole && get(own) == "none", "a copy that cannot be made was called done"); remove((own + ".new/in the way").c_str()); rmdir((own + ".new").c_str());
	for (int i = 1; i <= 9; ++i) { check(get(gone(i)) == "x", "a file that is not ours was taken away"); remove(gone(i).c_str()); }
	chmod("sd:/_nds/TWiLightMenu/saves", 0555); check(takeOverSharedSave(one, old) != SaveFile::Made::Whole, "a card that takes nothing was called done"); chmod("sd:/_nds/TWiLightMenu/saves", 0777);
	check(get(own) == "none" && get(own + ".new") == "none" && get(old) == data, "a failed copy left something");
	remove(old.c_str()); check(takeOverSharedSave(one, old) == SaveFile::Made::Whole && get(own) == "none", "a save came out of nothing");
}
// Said at the first start only, and only of an installed one.
static void first() {
	const std::string in = "sd:/title/00030004/4b5a5145/content", file = "00000000.app", pub = all + "f.pub", prv = all + "f.prv";
	check(firstSaveOfInstalled(in, file, pub, prv), "a first start says nothing");
	put(pub, ""); check(firstSaveOfInstalled(in, file, pub, prv), "an empty file was taken for a save");
	put(pub, "saved"); check(!firstSaveOfInstalled(in, file, pub, prv), "said again although there is a save"); remove(pub.c_str());
	put(prv, "saved"); check(!firstSaveOfInstalled(in, file, pub, prv), "said again although there is a private save"); remove(prv.c_str());
	check(!firstSaveOfInstalled("sd:/roms/nds", "Game.nds", pub, prv), "said of a game that is not installed");
}
int main() {
	taken(); first();
	// Installed: whose it is stands before the name; the same for each way a folder is written.
	is("sd:/title/00030004/4b5a5145/content", "00000000.pub", "00030004-4b5a5145-00000000.pub");
	is("sd:/title/00030004/4b5a5145/content/", "00000000.pub", "00030004-4b5a5145-00000000.pub");
	is("sd:/TITLE/00030004/4B5A5145/CONTENT", "00000000.app", "00030004-4b5a5145-00000000.app");
	is("fat:/title/00030005/484e4b45/content", "00000001.prv", "00030005-484e4b45-00000001.prv");
	// Two programs, and two of one number under different kinds.
	if (nameInSavesFolder("sd:/title/00030004/4b5a5145/content", "00000000.pub") == nameInSavesFolder("sd:/title/00030004/4b5a4145/content", "00000000.pub")) { ++bad; puts("two programs, one name"); }
	if (nameInSavesFolder("sd:/title/00030004/4b5a5145/content", "00000000.pub") == nameInSavesFolder("sd:/title/00030005/4b5a5145/content", "00000000.pub")) { ++bad; puts("two kinds, one name"); }
	// Everything else keeps its name: a save made before must be found again.
	for (const char *folder : {"sd:/roms/nds", "sd:/", "sd:", "", "/", "sd:/roms/content", "sd:/title", "sd:/title/00030004/4b5a5145", "sd:/title/00030004/4b5a5145/data",
	                           "sd:/roms/00030004/4b5a5145/content", "sd:/title/0003000g/4b5a5145/content", "sd:/title/00030004-4b5a5145/content", "sd:/mytitle/00030004/4b5a5145/content",
	                           "sd:/title/00030004/4b5a5145/content/more", "/content", "title/00030004/4b5a5145/content"})
		is(folder, "Game.sav", "Game.sav");
	puts(bad ? "names and the old shared save: FAIL" : "names and the old shared save: right");
	return bad != 0;
}
