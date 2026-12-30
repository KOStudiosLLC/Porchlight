// What the large cover above is read into in Home (coverAbove.cpp, inside its namespace). A game waits, and there is no room for a whole scan: what is seen is there in full, the rest in
// half (coverPieces.h), and the other side as the one picture that comes when it is turned. A scan's rows may be asked for again at any time, so its file stays open.
[[maybe_unused]] u32 mostLeft() { uint32_t left = 0; hgHeapSpare(0, &left); return left; }
// Out of a hole of the heap, or of memory not touched yet while enough of it stays for all else.
u16 *spare(u32 dots) {
	uint32_t left = 0; const int from = hgHeapSpare(dots * 2, &left);
	return from == HG_SPARE_NONE || left < (from == HG_SPARE_HOLE ? 64 * 1024u : 128 * 1024u) ? nullptr : new (std::nothrow) u16[dots];
}
// A side's picture, eight rows at a time: a scan's file, or the PNG a program brings itself, which is only to be had from its beginning on.
struct Rows {
	static constexpr int Many = CoverPieces::High;
	FILE *file = nullptr; std::unique_ptr<OwnBox::Reader> box; std::unique_ptr<u16[]> dots; bool back = false; int width = 0, height = 0, at = 0;
	explicit operator bool() const { return file || box; }
	void ends() { box.reset(); if (file) fclose(file); file = nullptr; dots.reset(); }
	Rows() = default; Rows(const Rows &) = delete; ~Rows() { ends(); }
	void takes(Rows &o) { ends(); file = std::exchange(o.file, nullptr); box = std::move(o.box); dots = std::move(o.dots); back = o.back; width = o.width; height = o.height; at = o.at; }
	bool begins(bool &memory) { at = 0; return box->size(back ? OwnBox::Side::Back : OwnBox::Side::Front, width, height, memory); }
	bool opens(const std::string &key, bool b, const char *&error) {
		ends(); back = b; at = 0;
		if (GameCaseDrawn::is(key.c_str())) {
			bool memory = true; box.reset(new (std::nothrow) OwnBox::Reader);
			if (!box || !box->look(GameCaseDrawn::from(CURPOS)) || !begins(memory)) { error = !box || !memory ? SCAN_NO_MEMORY_TEXT : Damaged; ends(); return false; }
		} else if (!(file = scanFile(key, back, width, height, error))) return false;
		dots.reset(new (std::nothrow) u16[width * Many]); if (dots) return true;
		error = SCAN_NO_MEMORY_TEXT; ends(); return false;
	}
	int many(int row) const { return std::min(Many, height - row); }
	// Those from `row` on into `dots`, or the next ones on the way there: says which. -1: damaged.
	int next(int row, const char *&error) {
		bool good = true;
		if (file) { if (at != row) fseek(file, 32 + row * width * 2, SEEK_SET); good = int(fread(dots.get(), width * 2, many(row), file)) == many(row); }
		else {
			bool memory = true; if (row < at) good = begins(memory);
			row = at; if (good) { box->whole(dots.get(), false); good = box->lines(many(row)) == (row + many(row) == height ? OwnBox::Now::Done : OwnBox::Now::Busy); }
		}
		if (!good) { error = Damaged; ends(); return -1; }
		ManualTiles::seen(dots.get(), width * many(row), colorTable); at = row + many(row); return row;
	}
};
// The side that is not seen: what comes when it is turned. At first the front, as it is seen first; once both have been seen, the other one as it was left.
struct Look {
	std::string of; bool back = false; Rows from; const char *error = nullptr; std::unique_ptr<u16[]> picture; int width = 0, height = 0, row = 0, rows = 0;
	void begins(const std::string &key, bool b) { if (of == key && back == b) return; from.ends(); error = nullptr; of = key; back = b; width = height = row = rows = 0; }      // (the picture's room stays)
	void ends() { from.ends(); error = nullptr; picture.reset(); of.clear(); width = height = row = rows = 0; }
	bool opened() const { return bool(from); }
	bool ready() const { return picture && rows && row == rows; }
	bool wants() const { return !of.empty() && !error && !ready(); }
	void step() {
		if (!picture) { picture.reset(spare(Dots)); if (!picture) error = SCAN_NO_MEMORY_TEXT; return; }
		if (!from) {
			if (!from.opens(of, back, error)) return;
			width = from.width; height = from.height; rows = std::min(height, 192); if (height < 192) std::fill_n(picture.get(), Dots, CoverPaint::Beside);
			return;
		}
		const int is = from.next(row, error); if (is < 0) return;
		const auto at = CoverPaint::Place::of(firstView(width, height));
		CoverPaint::part(from.dots.get() - is * width, width, height, at, picture.get(), 0, 256, is - at.top, is - at.top + from.many(is)); row = is + from.many(is);
	}
} look;
bool wanted = false;
CoverPaint::Place laid;                                      // what of the scan the upper screen holds; scale 0: something else

struct Scan;
// All the memory for the side that is seen: the room a clip keeps, that of the row's covers, and what is spare.
struct Room {
	std::unique_ptr<CoverPieces> in; const Scan *of = nullptr; bool clip = false, art = false, heap = false; int lent = 0, tries = 0;
	~Room() { if (in) for (int i = 0; i < in->blocks; ++i) if (own[i]) delete[] in->block[i]; if (clip) HomeRoom::give(HomeRoom::Reader); if (art) navRingReturnArt(); }
	bool room(int w, int h) {                                    // true: enough to begin with
		constexpr u32 One = CoverPieces::BlockBytes; const int wish = CoverPieces::wish(w, h);
		if (!in) { in.reset(new (std::nothrow) CoverPieces); if (!in) return false; }
		if (!clip && in->blocks < wish && tries < 120) { ++tries; if (gamePreviewGiveRoom() && HomeRoom::room && HomeRoom::take(HomeRoom::Reader)) clip = true, heap = false, lends(static_cast<u8 *>(HomeRoom::room), HomeRoom::Bytes, wish); }      // (it may still be on its way out)
		if (!art && in->blocks < wish) for (u32 n = std::min(wish - in->blocks, 16); n && !art; --n) { u32 all = 0; if (u8 *const at = navRingBorrowArt(n * One, &all)) art = true, lends(at, all, wish); }
		while (!heap && in->blocks < wish) { u16 *const b = spare(CoverPieces::BlockDots); if (!b) { heap = true; break; } own[in->blocks] = true; in->more(b); }
		return in->blocks >= CoverPieces::halves(w, h) + 1;
	}
private:
	bool own[CoverPieces::Halves + CoverPieces::Fine] = {};
	void lends(u8 *at, u32 bytes, int wish) { for (; bytes >= CoverPieces::BlockBytes && in->blocks < wish; at += CoverPieces::BlockBytes, bytes -= CoverPieces::BlockBytes) in->more(reinterpret_cast<u16 *>(at)), ++lent; }
};
struct Scan {
	Room *room = nullptr; Rows from; const char *error = nullptr; int width = 0, height = 0; View view; bool rough = false;      // rough: some of what is seen came out of the half
	bool here() const { return room && room->of == this; }
	bool wants() const { return !error && (!here() || room->in->next(view) >= 0); }
	bool holds(const View &v) const { return here() && room->in->can(v); }      // everything that view shows
	bool whole() const { return here() && !room->in->left; }
	bool better() const { return rough && here() && room->in->fine(view); }
	void takes(Look &l) { from.takes(l.from); if (!width) width = l.width, height = l.height, view = firstView(width, height); }
	void step(const std::string &key, bool back, Room &r) {
		room = &r;
		if (!here()) { if (r.room(width, height)) { r.in->begins(width, height); r.of = this; } else if (r.clip || r.tries >= 120) error = SCAN_NO_MEMORY_TEXT; return; }
		if (const int was = r.in->slots; !r.clip) r.room(width, height), rough |= r.in->slots > was;      // more room: more of it can be there in full
		const int band = r.in->next(view); if (band < 0 || (!from && !from.opens(key, back, error))) return;
		const int is = from.next(CoverPieces::rowOf(band), error); if (is >= 0) r.in->put(is / CoverPieces::High, from.dots.get(), view);
	}
	void paint(u16 *out) {
		const auto p = CoverPaint::Place::of(view); const bool good = room->in->fine(view); if (laid.scale != p.scale || (rough && good)) laid.scale = 0, rough = false;
		CoverPaint::paint([&](int x0, int x1, int y0, int y1) { rough |= room->in->part(p, out, x0, x1, y0, y1); }, p, out, laid);
		if (good) rough = false;                                  // it does not get better, with the room there is
	}
};
// The other side comes, and in its room lies what was seen of this one. One that has been left comes back as it was.
void turns(Look &l, Scan &goes, Scan &comes, u16 *out) {
	for (u16 *a = l.picture.get(), *const e = a + Dots; a < e; a += 256, out += 256) { u16 row[256]; tonccpy(row, out, 512); tonccpy(out, a, 512); tonccpy(a, row, 512); }
	goes.from.ends(); comes.takes(l); l.back = !l.back; l.error = nullptr; l.width = goes.width; l.height = goes.height; l.row = l.rows = 1;
	laid = CoverPaint::Place::of(comes.view);
}
