// A folder's page (pageFolder.h).
#ifdef WIDE_TILES
#include "pageFolder.h"
#include "pageWords.h"
#include "../language.h"
#include <new>
namespace {
struct Page final : TileSheet {
	FolderPage::Left what[4]; int count = 0; FolderSays says;
	void comes() override {
		says = FolderSays(); FolderPage::says(says);
		title = says.name; name = says.holds; back = pageWords(STR_BACK); counted = false;
		count = 0; what[count++] = FolderPage::Open;
		if (says.rename) what[count++] = FolderPage::Rename;
		if (says.hide) what[count++] = FolderPage::Hide;
		if (says.remove) what[count++] = FolderPage::Remove;
	}
	int lines() override { return count; }
	std::u16string word(FolderPage::Left l) const {
		switch (l) {
		case FolderPage::Rename: return pageWords(STR_RN_RENAME);
		case FolderPage::Hide: return pageWords(says.hidden ? STR_FO_SHOW : STR_FO_HIDE);
		case FolderPage::Remove: return pageWords(STR_FO_DELETE);
		default: return pageWords(STR_TP_OPEN);
		}
	}
	void line(int i, TileLine &to) override {
		to.word = word(what[i]);
		to.does = to.word;
	}
	TileGo press(int i) override {
		const FolderPage::Left l = what[i];
		if (l == FolderPage::Rename) if (auto page = FolderPage::rename()) return TileGo::open(std::move(page));
		if (l == FolderPage::Remove) return TileGo::open(FolderPage::question());
		return TileGo::leave(l, l != FolderPage::Rename);
	}
};
} // namespace
std::unique_ptr<TileSheet> folderPage() { return std::unique_ptr<TileSheet>(new (std::nothrow) Page); }
#endif
