// Pages that open one out of another (tilePages.h).
#ifdef WIDE_TILES
#include "tilePages.h"
#include <algorithm>
#include <utility>
namespace {
struct Level { std::unique_ptr<TileSheet> page; int line = 0, lines = 0; } levels[TilePages::Deep];
int depth = 0, left = 0, leftLine = 0, rested = -1; bool due = false;    // due: words have changed, and nobody has been asked for them yet

bool stand(int dir) {                                  // the top page, on its line
	Level &l = levels[depth - 1]; l.page->comes();
	l.lines = l.page->lines(); l.line = std::clamp(l.line, 0, std::max(0, l.lines - 1)); rested = -1; due = false;
	return TileHost::pageOpen(*l.page, l.page->icon == TileSheet::AsBefore ? -1 : l.page->icon, l.line, dir);
}
bool push(std::unique_ptr<TileSheet> p, int line) {
	if (!p || depth == TilePages::Deep) return false;
	if (p->icon == TileSheet::AsBefore && depth) p->icon = levels[depth - 1].page->icon;
	levels[depth].page = std::move(p); levels[depth++].line = line;
	return true;
}
bool stays = false;                                    // it stands for the screens' cover, and nobody asks it anything any more (TileGo::under)
bool leaving = false; int leavesWith = 0;              // the page that stands is on its way back to the row, and what is said then
void pop() { --depth; levels[depth].page.reset(); }
void end(int why) { while (depth) pop(); left = why; }
void again() { if (!stand(0)) { TileHost::pageClose(); end(-1); } }      // the page that stands, written anew
} // namespace

bool TilePages::isOpen() { return depth; }
int TilePages::out() { return left; }
int TilePages::outLine() { return leftLine; }
void TilePages::drop() { leaving = stays = false; if (depth) { TileHost::pageClose(); end(0); } }
bool TilePages::leaves() { return leaving && !leavesWith; }
int TilePages::goes() { return leaving ? leavesWith : 0; }
bool TilePages::home() {
	if (depth && !leaving) { leavesWith = 0; if (!(leaving = TileHost::pageLeaves())) drop(); }
	return depth;
}
bool TilePages::open(std::unique_ptr<TileSheet> p, int line) { return open(std::move(p), line, nullptr, 0); }
bool TilePages::open(std::unique_ptr<TileSheet> p, int line, std::unique_ptr<TileSheet> over, int overLine) {
	if (depth && stays) { left = 0; return change(std::move(p), line, 1); }      // it stood for whoever covers the screens (TileGo::under), and that one has a question first
	if (depth || !push(std::move(p), line)) return false;
	left = 0; if (over) push(std::move(over), overLine);
	if (stand(1)) return true;
	while (depth) pop();
	return false;
}
void TilePages::tap() { if (depth && !leaving && !stays) levels[depth - 1].page->tapped(); }
bool TilePages::change(std::unique_ptr<TileSheet> p, int line, int dir) {
	if (!depth) return open(std::move(p), line);
	if (!p || leaving || TilePage::turning()) return false;
	Level before[Deep]; const int had = depth; for (int i = 0; i < had; ++i) std::swap(before[i], levels[i]);      // they go when the new one has come
	depth = 0; push(std::move(p), line);
	if (stand(dir)) { stays = false; return true; }
	pop(); for (int i = 0; i < had; ++i) std::swap(before[i], levels[i]);
	depth = had; due = true; return false;
}
bool TilePages::over(std::unique_ptr<TileSheet> p, int line) {
	if (!depth || leaving || stays || !TilePage::stands()) return false;
	levels[depth - 1].line = TilePage::line();
	if (!push(std::move(p), line)) return false;
	if (stand(1)) return true;
	pop(); TilePage::again(); return false;
}
bool TilePages::pass() {
	if (!depth || stays) return false;
	if (leaving) { TileHost::pagePass(); if (TileHost::pageLeaves()) return true; leaving = false; TileHost::pageClose(); end(leavesWith); return false; }
	Level &l = levels[depth - 1]; TileSheet &p = *l.page; TileGo go; bool words = p.pass() || due;
	const TileEvent e = TileHost::pagePass();
	const bool on = e.line >= 0 && e.line < l.lines;    // a message has none
	TileLine what; if (on && (e.did == TileDid::Press || e.did == TileDid::Less || e.did == TileDid::More)) p.line(e.line, what);
	const auto turn = [&](int by) { if (!p.turn(e.line, by)) return false; TileHost::sound(TileDid::More); return words = true; };
	switch (e.did) {
	case TileDid::Step: case TileDid::Bump: TileHost::sound(e.did); break;
	case TileDid::Press:
		if (!on || what.pale || what.does.empty()) { TileHost::sound(TileDid::Bump); break; }
		if (what.turns) { turn(1); break; }
		if (!p.quiet) TileHost::sound(TileDid::Press); go = p.press(e.line); words = true; break;
	case TileDid::Less: case TileDid::More: if (on && !what.pale) turn(e.did == TileDid::Less ? -1 : 1); break;
	case TileDid::Back: if (!p.quiet) TileHost::sound(TileDid::Back); go = p.closes(); break;
	case TileDid::Key: go = p.key(e.keys, on ? e.line : -1); words = true; break;
	default: break;
	}
	if (e.did == TileDid::Nothing && TilePage::stands() && !TilePage::turning()) go = p.goes();
	switch (go.way) {
	case TileGo::Stay:
		if (words && TilePage::turning()) due = true;        // when it has come
		else if (words) { due = false; if (p.lines() != l.lines) { l.line = TilePage::line(); again(); } else TilePage::again(); }
		else if (l.lines && TilePage::stands() && TilePage::line() != rested) p.rests(rested = TilePage::line());
		break;
	case TileGo::Open:
		l.line = TilePage::line();
		if (!push(std::move(go.page), go.line)) { TilePage::again(); break; }
		if (!stand(1)) { pop(); TilePage::again(); }
		break;
	case TileGo::Instead: {
		if (!go.page) { TilePage::again(); break; }
		if (go.page->icon == TileSheet::AsBefore) go.page->icon = p.icon;
		const int line = TilePage::line(); std::swap(l.page, go.page); l.line = go.line;
		if (!stand(1)) { std::swap(l.page, go.page); l.line = line; TilePage::again(); }
		break; }
	case TileGo::Back: {
		if (depth == 1) { leavesWith = 0; if ((leaving = TileHost::pageLeaves())) break; TileHost::pageClose(); pop(); break; }
		const std::unique_ptr<TileSheet> gone = std::move(levels[--depth].page);      // it goes when the one before it has come
		if (!stand(-1)) again();
		break; }
	case TileGo::Out: l.line = TilePage::line(); leftLine = levels[0].line; leavesWith = go.out;
		if (go.stands) { left = go.out; stays = true; return false; }
		if (go.home && (leaving = TileHost::pageLeaves())) break;
		TileHost::pageClose(); end(go.out); break;
	}
	return depth;
}
#endif
