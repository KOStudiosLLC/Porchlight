// What a folder's page says is in it, counted name by name while the row rests (pages/folderCount.h), against the look that is taken before a folder goes (navFileOps.h): folders made at random.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include "../../romsel_dsimenutheme/arm9/source/pages/folderCount.h"
using namespace NavFileOps;
struct Card : Io {      // folders that can only be read
	std::map<std::string, std::vector<DirEntry>> in;
	bool info(const std::string &p, Info &o) override { o = Info(); o.exists = o.dir = isRoot(p) || in.count(p); return true; }
	bool list(const std::string &f, std::vector<DirEntry> &o) override { o.clear(); auto i = in.find(f); if (i != in.end()) o = i->second; return i != in.end(); }
	bool read(const std::string &, std::string &) override { return false; }
	bool freeBytes(uint64_t &o) override { o = ~0ull; return true; }
	Err makeDir(const std::string &) override { return Err::Locked; }
	Err removeDir(const std::string &) override { return Err::Locked; }
	Err rename(const std::string &, const std::string &) override { return Err::Locked; }
	Err remove(const std::string &) override { return Err::Locked; }
	Err setHidden(const std::string &, bool) override { return Err::Locked; }
	Err create(const std::string &, const std::string &) override { return Err::Locked; }
	Err overwrite(const std::string &, uint32_t, const std::string &) override { return Err::Locked; }
};
int main() {
	std::mt19937 dice(7); const auto one = [&](int n) { return int(dice() % n); };
	static const char *const names[] = {"A.nds", "b.NDS", "Long name (USA) (En,Fr).nds", ".hidden.nds", "._A.nds", "._gone.nds", ".DS_Store", "A.sav", "A.sav1", "other.sav", "notes.txt", "nds", ".nds", "C.gba", "pack.nds.zip", "D.srl"},
	                         *const folders[] = {"Racing", "saves", "SAVES", "ramdisks", ".trash", "x.nds"}, *const besides[] = {"A.sav", "A.sav2", "._A.sav", ".DS_Store", "z.sav"};
	Context ctx; ctx.gameExtensions = {".nds", ".gba", ".srl"}; ctx.files = NoteFiles::on("sd:");
	int said = 0, silent = 0;
	for (int n = 0; n < 4000; ++n) {
		Card card; card.in["sd:/"] = {{"Sub", true, false}}; auto &sub = card.in["sd:/Sub"]; FolderCount count; bool saves = false, ram = false;
		const int games = one(3), dirs = one(3);
		for (const char *f : names) if (one(4) < games) sub.push_back({f, false, one(4) == 0});
		for (const char *f : folders) {
			if (one(4) >= dirs) continue;
			bool &twice = sameName(f, SavesFolder) ? saves : ram; const bool own = sameName(f, SavesFolder) || sameName(f, RamdisksFolder);
			if (own && twice) continue;
			if (own) twice = true;
			sub.push_back({f, true, one(4) == 0}); auto &to = card.in[std::string("sd:/Sub/") + f];
			for (const char *b : besides) if (one(3) == 0) to.push_back({b, false, false});
		}
		for (const DirEntry &e : sub) count.entry(ctx, e.name, e.dir, e.hidden);
		const auto whole = Planner(card, ctx).deleteFolder("sd:/", "Sub"); const Contents &c = whole.refusal.contents;
		const bool full = whole.refusal.why == Why::NotEmpty;
		if ((whole.refusal && !full) || (count.says() && !full) || c.games != count.in.games || c.hiddenGames != count.in.hiddenGames || c.folders != count.in.folders) {
			printf("FAILED folder %d: %d %d %d against %d %d %d, why %d\n", n, count.in.games, count.in.hiddenGames, count.in.folders, c.games, c.hiddenGames, c.folders, int(whole.refusal.why)); return 1;
		}
		++(count.says() ? said : silent);
	}
	if (said < 500 || silent < 100) { printf("FAILED: the dice made %d folders with something and %d without\n", said, silent); return 1; }
	printf("ok, %d with games or folders, %d without\n", said, silent);
}
