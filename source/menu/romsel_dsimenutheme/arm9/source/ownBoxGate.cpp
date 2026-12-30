#include "ownBoxPage.h"
#include "coldPages.h"
#include "navOwnBox.h"
#include <sys/stat.h>

// ownBox.h: the gate to ownBox.cpp, a cold page, and what of it is small and asked all the time. A page that cannot be loaded: the program brings nothing.
namespace OwnBox {
void markOf(const std::string &beside, u32 mark[2]) {
	struct stat s;
	mark[0] = mark[1] = 0;
	if (!beside.empty() && stat(beside.c_str(), &s) == 0) { mark[0] = s.st_size; mark[1] = s.st_mtime; }
}

static bool some(void *of, uint32_t at, void *to, uint32_t size) { FILE *f = static_cast<FILE *>(of); return !fseek(f, at, SEEK_SET) && fread(to, 1, size, f) == size; }
bool Booklet::cover(FILE *open, u32 done, void *to, u32 most) const { return open && done <= Covers && most <= Covers - done && some(open, at + covers + done, to, most); }
FILE *Booklet::page(int page, FILE *open, u32 &from, u32 &bytes) const {
	FILE *const f = open ? open : pages ? fopen(program.c_str(), "rb") : nullptr;
	if (!f) return nullptr;
	NavOwnBox::Booklet b; b.pages = pages; b.size = size; b.covers = covers; u8 two[8]; NavOwnBox::Where w;
	if (page >= 0 && page < pages && some(f, at + b.entry(page), two, 8)) w = b.page(two);
	if (!w || fseek(f, at + w.at, SEEK_SET)) { fclose(f); return nullptr; }
	from = at + w.at; bytes = w.size;
	return f;
}

COLD_GATE bool twice(const std::string &program) { return coldPageEnsure(ColdPageOwnBox) && Page::twice(program); }
COLD_GATE Reader::~Reader() { if (in) Page::drop(in); }
COLD_GATE bool Reader::look(const From &from) { if (!in && coldPageEnsure(ColdPageOwnBox)) in = Page::make(); return in && in->look(from); }
COLD_GATE bool Reader::has(Side side) const { return in && in->has(side); }
COLD_GATE int Reader::made() const { return in ? in->made() : 0; }
COLD_GATE Now Reader::read(u16 *pixels) { return in ? in->read(pixels) : Now::Broken; }
COLD_GATE Booklet Reader::booklet() const { return in ? in->booklet() : Booklet{}; }
COLD_GATE bool Reader::begin(Side side, u16 *pixels, int across, bool &room) { room = true; return in && in->begin(side, pixels, across, room); }
COLD_GATE bool Reader::size(Side side, int &width, int &height, bool &room) { room = true; return in && in->size(side, width, height, room); }
COLD_GATE void Reader::whole(u16 *pixels, bool half) { if (in) in->whole(pixels, half); }
COLD_GATE Now Reader::lines(int most) { return in ? in->lines(most) : Now::Broken; }
COLD_GATE size_t Reader::share(size_t of) const { return in ? in->share(of) : 0; }
COLD_GATE u16 Reader::rim() const { return in ? in->rim() : 0xFFFF; }
}
