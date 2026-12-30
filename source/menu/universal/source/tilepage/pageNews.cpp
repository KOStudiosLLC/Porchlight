// "What's new" and "Version history" (pageNews.h). Words: "new interface L", UPDATES.md 3b to 3d and TILES.md part 5; the damaged one: MENU.md, a manual's page.
#ifdef WIDE_TILES
#include "pageNews.h"
#include "tileTextPage.h"
#include "porchNews.h"
#include <algorithm>
#include <new>
using namespace PorchPack;
namespace {
std::u16string plain(const char *t) { std::u16string o; for (; *t; ++t) o += u8(*t) < 0x80 ? char16_t(*t) : u'?'; return o; }      // a version's number
std::u16string day(uint32_t d) {                       // 20261212: "Dec 12, 2026". A wrong one is not said
	static constexpr const char16_t *const months[] = {u"Jan ", u"Feb ", u"Mar ", u"Apr ", u"May ", u"Jun ", u"Jul ", u"Aug ", u"Sep ", u"Oct ", u"Nov ", u"Dec "};
	const uint32_t y = d / 10000, m = d / 100 % 100, n = d % 100;
	if (y < 2000 || y > 9999 || m < 1 || m > 12 || n < 1 || n > 31) return {};
	std::u16string o = months[m - 1];
	if (n > 9) o += char16_t(u'0' + n / 10);
	o += char16_t(u'0' + n % 10); o += u", ";
	for (uint32_t k = 1000; k; k /= 10) o += char16_t(u'0' + y / k % 10);
	return o;
}
// heads: each version has its heading; else the title box says which one it is. Nothing to read, or no memory: nothing
std::unique_ptr<TileSheet> sheetText(const char *text, uint32_t bytes, bool heads, std::u16string title, std::u16string under) {
	bool news = false; for (uint32_t i = 0; i < bytes && !news; ++i) news = (!i || text[i - 1] == '\n') && text[i] != '#' && u8(text[i]) > ' ';
	if (!news) return nullptr;
	std::unique_ptr<TileTextSheet> p(new (std::nothrow) TileTextSheet);
	if (!p || !p->read.take(text, bytes, heads ? u"Porchlight " : nullptr)) return nullptr;
	p->title = std::move(title); p->name = std::move(under); p->back = u"Back"; p->second = !heads; p->icon = -1;
	return p;
}
struct Damaged final : TileSheet {                     // a message
	int lines() override { return 0; }
	void line(int, TileLine &) override {}
};
struct Past final : TileSheet {
	std::unique_ptr<History::Version[]> all; int count = 0; std::string file, runs;
	int lines() override { return count; }
	void line(int i, TileLine &to) override {
		const History::Version &v = all[i];
		to.word = plain(v.name); to.does = u"Open"; to.on = runs == v.name; to.value = to.on ? std::u16string(u"Installed") : day(v.date);
	}
	TileGo press(int i) override {
		const History::Version &v = all[i]; std::unique_ptr<char[]> text(new (std::nothrow) char[History::kMostText + 1]);
		if (!text) return {};
		const uint32_t n = History::text(file.c_str(), v, text.get(), History::kMostText + 1);
		if (n) return TileGo::open(sheetText(text.get(), n, false, plain(v.name), day(v.date)));
		std::unique_ptr<TileSheet> p(new (std::nothrow) Damaged);
		if (p) { p->title = plain(v.name); p->name = u"This page is damaged"; p->back = u"Back"; p->icon = -1; }
		return TileGo::open(std::move(p));
	}
};
} // namespace

std::unique_ptr<TileSheet> sheetNews(std::string file, std::string runs, std::string offered) {
	std::unique_ptr<char[]> all(new (std::nothrow) char[kMostTextBytes + 1]);
	if (!all) return nullptr;
	const uint32_t n = WhatsNew::read(file.c_str(), all.get(), kMostTextBytes + 1);
	const WhatsNew::Part p = offered.empty() ? WhatsNew::upTo(all.get(), n, runs.c_str()) : WhatsNew::newer(all.get(), n, runs.c_str(), offered.c_str());
	return sheetText(p.at, p.bytes, true, u"What's new", {});
}
std::unique_ptr<TileSheet> sheetHistory(std::string file, std::string runs) {
	const uint32_t n = std::min(History::count(file.c_str()), History::kMost);
	std::unique_ptr<Past> p(n ? new (std::nothrow) Past : nullptr);
	if (!p || !(p->all.reset(new (std::nothrow) History::Version[n]), p->all)) return nullptr;
	p->count = int(History::list(file.c_str(), p->all.get(), n));
	if (!p->count) return nullptr;
	p->title = u"Version history"; p->back = u"Back"; p->second = false; p->icon = -1; p->file = std::move(file); p->runs = std::move(runs);
	return p;
}
#endif
