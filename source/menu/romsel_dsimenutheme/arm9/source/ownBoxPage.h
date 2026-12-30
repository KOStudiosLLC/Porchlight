#pragma once
#include "ownBox.h"
#include <memory>

// Reading a program's own pictures lies in a cold page (coldPages.h): Home's image has no room for what is only needed now and then. The page is all of ownBox.cpp;
// ownBox.h is its gate (ownBoxGate.cpp), nobody else calls it. What each function does stands in ownBox.h.
namespace OwnBox::Page {
bool twice(const std::string &program);
class Reader {
public:
	Reader(); ~Reader();
	bool look(const From &from);
	bool has(Side side) const;
	int made() const;
	Now read(u16 *pixels);
	Booklet booklet() const;
	bool begin(Side side, u16 *pixels, int across, bool &room);
	bool size(Side side, int &width, int &height, bool &room);
	void whole(u16 *pixels, bool half);
	Now lines(int most);
	size_t share(size_t of) const;
	u16 rim() const;
private:
	struct Parts; std::unique_ptr<Parts> parts;
};
Reader *make(); void drop(Reader *reader);
}
