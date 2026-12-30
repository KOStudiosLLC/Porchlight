// What the keyboard asks of the menu when a folder gets a new name (writePageMenu.h).
#ifdef WIDE_TILES
#include "writePageMenu.h"
#include "writePage.h"
#include "../language.h"
#include "common/twlmenusettings.h"
#include "navFileOpsMenu.h"
#include "navRenameModel.h"
#include <algorithm>
#include <new>
namespace {
struct CardNames final : WriteName::Source {
	std::vector<NavFileOps::DirEntry> in, by;              // the games in the folder; everything beside it, hidden things too: they have their names as well
	int inside() override { return in.size(); }
	std::string_view insideName(int i) override { return in[i].name; }
	int beside() override { return by.size(); }
	std::string_view besideName(int i) override { return by[i].name; }
	bool drawn(char16_t c) override { return TileHost::has(c); }
	int wide(std::u16string_view t) override { return TileHost::wide(t, true); }
};
} // namespace
std::unique_ptr<TileSheet> writeFolderPage(const std::string &parent, const std::string &folder, std::function<std::u16string(const std::string &)> keep) {
	auto names = std::unique_ptr<CardNames>(new (std::nothrow) CardNames);
	if (!names) return nullptr;
	NavFileOps::Io &card = navFileOpsIo(); card.list(parent, names->by); card.list(NavFileOps::join(parent, folder), names->in);      // unread: no words are offered, and the renaming itself still looks
	auto &in = names->in; int longest = 0; std::vector<std::string> titles, endings;
	in.erase(std::remove_if(in.begin(), in.end(), [](const NavFileOps::DirEntry &e) { return e.dir || e.hidden || !NavFileOps::isGame(navFileOpsContext(), e.name); }), in.end());
	for (const auto &e : in) { longest = std::max(longest, int(e.name.size())); if (titles.size() < 16) { titles.push_back(NavFileOps::baseOf(e.name)); endings.push_back(NavFileOps::extOf(e.name)); } }
	WriteName::Start s; s.name = folder; s.usual = STR_TP_FOLDER_WORDS; s.language = ms().getGuiLanguageString(); s.room = WriteName::roomFor(parent, false, longest);
	s.whole = NavRename::suggestions(folder, titles, endings, STR_RN_FAVOURITES);
	return std::unique_ptr<TileSheet>(new (std::nothrow) WriteSheet(std::move(names), s, std::move(keep)));
}
#endif
