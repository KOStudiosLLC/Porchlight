// A question and a message as pages of wide tiles (tileAsk.h).
#ifdef WIDE_TILES
#include "tileAsk.h"
#include <new>
#include <utility>
namespace {
struct Ask final : TileSheet {
	std::u16string tile[2]; int count = 0; std::function<TileGo()> then;       // `then` belongs to the last tile
	int lines() override { return count; }
	void line(int i, TileLine &to) override { to.word = tile[i]; to.does = TileHost::wordOk(); }
	TileGo press(int i) override { return i == count - 1 && then ? then() : TileGo::back(); }
	TileGo closes() override { return back.empty() ? TileGo() : TileGo::back(); }
};
std::unique_ptr<TileSheet> make(std::u16string &one, std::u16string &two, std::function<TileGo()> &then, std::u16string &a, std::u16string *b = nullptr) {
	std::unique_ptr<Ask> p(new (std::nothrow) Ask);
	if (!p) return nullptr;
	p->title = std::move(one); p->name = std::move(two); p->then = std::move(then); p->back = TileHost::wordBack();
	if (!a.empty()) p->tile[p->count++] = std::move(a);
	if (b) p->tile[p->count++] = std::move(*b);
	return p;
}
} // namespace

std::unique_ptr<TileSheet> tileAsk(std::u16string question, std::u16string reason, std::u16string keep, std::u16string deed, std::function<TileGo()> then) {
	return make(question, reason, then, keep, &deed);
}
std::unique_ptr<TileSheet> tileSay(std::u16string what, std::u16string why, std::u16string wayOut, std::function<TileGo()> then) {
	return make(what, why, then, wayOut);
}
std::u16string tileNamed(std::u16string_view sentence, std::u16string_view name, int room) {
	const size_t at = sentence.find(u"%s");
	if (at == sentence.npos) return std::u16string(sentence);
	const std::u16string_view before = sentence.substr(0, at), after = sentence.substr(at + 2);
	const auto with = [&](std::u16string_view n, bool cut) { std::u16string s(before); s += n; if (cut) s += u"..."; s += after; return s; };
	std::u16string s = with(name, false);
	while (!name.empty() && TileHost::wide(s, true) > room) {
		name.remove_suffix(1);
		while (!name.empty() && (std::u16string_view(u" :,-").find(name.back()) != name.npos || (name.back() >= 0xD800 && name.back() < 0xDC00))) name.remove_suffix(1);     // no half letter; nothing hangs before the points
		s = with(name, true);
	}
	return s;
}
#endif
