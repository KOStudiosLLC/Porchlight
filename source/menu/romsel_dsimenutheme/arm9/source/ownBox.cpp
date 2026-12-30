// A cold page (ownBoxPage.h). Compiled as ARM code throughout (Makefile): the compiler breaks down over a mixture here, and a picture is a million dots.
#include "ownBoxPage.h"
#include "navBeadInside.h"
#include "navOwnBox.h"
#include "navPng.h"
#include <cstdio>
#include <new>
#include <sys/stat.h>

namespace OwnBox::Page {
namespace {
struct Work { NavPng::Reader png; NavOwnBox::Fit fit; NavOwnBox::Whole whole; bool all = false; u8 dots[NavPng::Most * 3]; };
struct Shape { u8 wide, tall, shapeW, shapeH; };
constexpr Shape Shapes[] = {{128, 128, 128, 115}, {128, 128, 128, 115}, {16, 128, 16, 115}, {NavBeads::Sticker::W, NavBeads::Sticker::H, NavBeads::Sticker::W, NavBeads::Sticker::H}};
bool some(void *of, uint32_t at, void *to, uint32_t size) { FILE *f = static_cast<FILE *>(of); return !fseek(f, at, SEEK_SET) && fread(to, 1, size, f) == size; }
u32 lengthOf(FILE *f) { struct stat s; return fstat(fileno(f), &s) == 0 && s.st_size > 0 ? s.st_size : 0; }
}
struct Reader::Parts {
	NavOwnBox::Where side[4], box; Booklet manual; int made = 0;
	bool besideFront = false;
	std::string program, beside;
	FILE *file = nullptr; bool ofBeside = false; u32 left = 0;   // the program stays open from the look to its last picture: to open it again takes longer than to read one
	Side now = Side::Front;
	std::unique_ptr<Work> work;
	~Parts() { close(); }
	void close() { if (file) fclose(file); file = nullptr; }
	bool at(bool besideIt, u32 place) {
		if (file && ofBeside != besideIt) close();
		if (!file) { file = fopen((besideIt ? beside : program).c_str(), "rb"); ofBeside = besideIt; }
		return file && !fseek(file, place, SEEK_SET);
	}
	static int more(void *of, uint8_t *to, int most) {
		Parts &p = *static_cast<Parts *>(of);
		const u32 n = p.left < u32(most) ? p.left : most;
		if (!n || fread(to, 1, n, p.file) != n) return 0;
		p.left -= n;
		return n;
	}
};
Reader::Reader() = default;
Reader::~Reader() = default;
Reader *make() { return new (std::nothrow) Reader; }
void drop(Reader *reader) { delete reader; }

bool twice(const std::string &path) {
	FILE *const f = fopen(path.c_str(), "rb");
	if (!f) return false;
	bool both = false;
	std::unique_ptr<NavOwnBox::Program> program(new (std::nothrow) NavOwnBox::Program(some, f, lengthOf(f)));
	if (program && program->open()) {
		const NavOwnBox::Found found = program->look();
		for (const NavOwnBox::Part part : {NavOwnBox::Front, NavOwnBox::Label, NavOwnBox::Manual}) both |= found.own[part] && found.english[part];
	}
	fclose(f);
	return both;
}

bool Reader::look(const From &from) {
	parts.reset(new (std::nothrow) Parts);
	if (!parts) return false;
	parts->program = from.program; parts->beside = from.beside;
	if (parts->at(false, 0)) {
		FILE *const f = parts->file;
		std::unique_ptr<NavOwnBox::Program> program(new (std::nothrow) NavOwnBox::Program(some, f, lengthOf(f)));
		if (program && program->open()) {
			const NavOwnBox::Found found = program->look();
			if (const NavOwnBox::Where *sides = found.sides(!from.original)) {
				for (int i = 0; i < 3; ++i) parts->side[i] = sides[i];
				parts->box = sides[NavOwnBox::Box]; parts->made = NavOwnBox::Finished::of(some, f, parts->box, sides);
			}
			parts->side[3] = found.one(NavOwnBox::Label, !from.original);
			if (const NavOwnBox::Where m = found.one(NavOwnBox::Manual, !from.original)) {
				NavOwnBox::Booklet b; u8 h[NavOwnBox::Booklet::Head];
				if (some(f, m.at, h, sizeof(h)) && b.head(h, m.size)) parts->manual = {from.program, m.at, m.size, b.covers, b.pages};
			}
		}
	}
	if (!from.beside.empty()) if (FILE *f = fopen(from.beside.c_str(), "rb")) {
		const u32 n = lengthOf(f);
		fclose(f);
		// A cover beside the program is the whole box: the other sides would be another picture's.
		if (n && n <= NavOwnBox::LargestFile) { parts->besideFront = true; parts->side[0] = {0, n}; parts->side[1] = parts->side[2] = {}; parts->made = 0; }
	}
	const bool pictures = has(Side::Front) || has(Side::Label);
	if (!pictures) parts->close();
	return pictures || parts->manual;
}
int Reader::made() const { return parts ? parts->made : 0; }
Now Reader::read(u16 *pixels) {
	using NavOwnBox::Finished;
	if (!made()) return Now::Broken;
	Parts &p = *parts;
	if (!p.left) {
		p.left = Finished::Bytes;
		if (!p.at(false, p.box.at + Finished::Pixels)) { p.left = 0; p.close(); return Now::Broken; }
	}
	if (!Parts::more(&p, reinterpret_cast<uint8_t *>(pixels) + Finished::Bytes - p.left, 8192)) { p.left = 0; p.close(); return Now::Broken; }
	if (p.left) return Now::Busy;
	p.close();
	return Now::Done;
}
Booklet Reader::booklet() const { return parts ? parts->manual : Booklet{}; }
bool Reader::has(Side side) const { return parts && parts->side[int(side)]; }

bool Reader::size(Side side, int &width, int &height, bool &room) {
	room = true;
	if (!has(side)) return false;
	Parts &p = *parts; const NavOwnBox::Where at = p.side[int(side)];
	if (!p.work) p.work.reset(new (std::nothrow) Work);
	if (!p.work) { room = false; return false; }
	p.left = at.size; p.now = side;
	if (!p.at(side == Side::Front && p.besideFront, at.at) || !p.work->png.begin(Parts::more, &p)) { p.close(); return false; }
	width = p.work->png.width; height = p.work->png.height;
	return true;
}
bool Reader::begin(Side side, u16 *pixels, int across, bool &room) {
	int w, h;
	if (!size(side, w, h, room)) return false;
	const Shape &s = Shapes[int(side)];
	parts->work->all = false;
	return parts->work->fit.begin(w, h, s.wide, s.tall, s.shapeW, s.shapeH, pixels, across);
}
void Reader::whole(u16 *pixels, bool half) { Work &w = *parts->work; w.all = true; w.whole.begin(w.png.width, w.png.height, half, pixels); }
Now Reader::lines(int most) {
	if (!parts || !parts->file) return Now::Broken;
	Work &w = *parts->work;
	for (; most > 0 && w.png.y < w.png.height; --most) {
		const bool numbers = !w.all && w.png.dots() && w.fit.even();   // 256 colours: straight from the numbers of its dots
		const u8 *const line = numbers ? w.png.raw() : w.png.next(w.dots);
		if (!line) { parts->close(); return Now::Broken; }
		if (w.all) w.whole.line(line); else if (numbers) w.fit.line(line, w.png.packed); else w.fit.line(line);
	}
	if (w.png.y < w.png.height) return Now::Busy;
	if (w.all || parts->now == Side::Label) parts->close();
	return w.all || w.fit.end() ? Now::Done : Now::Broken;
}
size_t Reader::share(size_t of) const { return parts && parts->work ? size_t(uint64_t(of) * parts->work->png.y / parts->work->png.height) : 0; }
u16 Reader::rim() const { return parts && parts->work ? parts->work->fit.around() : 0xFFFF; }
}
