#pragma once
#include <nds/ndstypes.h>
#include <cstddef>
#include <cstdio>
#include <string>

// The pictures a program brings along for its box (include/navOwnBox.h: a folder "gamebox" in the program), or that lie beside it
// (navBeside.h: Program.menu.png, which comes before the program's own), read a few lines at a time and brought to a case's faces.
// Everything is held in memory only while a picture is being read, about 65 KB.
namespace OwnBox {
enum class Side : u8 { Front, Back, Spine, Label };
// Where to look. A program of ours is one without a game code: only those are asked.
struct From { std::string program, beside; bool original = false; };   // original: its box as it was made, where it brings an English one too (navArtwork.h)
// The manual a program brings: which file it lies in, and where.
struct Booklet {
	std::string program; u32 at = 0, size = 0, covers = 0; int pages = 0;
	explicit operator bool() const { return pages > 0; }
	// A piece of its two covers, as they lie in the case (Covers bytes): `most` bytes from `done` on.
	static constexpr u32 Covers = 128 * 128 * 2 * 2;
	bool cover(FILE *open, u32 done, void *to, u32 most) const;
	// One page, the first is 0: the file, standing where the page begins, and how long the page is. `open`: that file, if it is open already; it is closed where the page is not to be had.
	FILE *page(int page, FILE *open, u32 &from, u32 &bytes) const;
};
// Does it bring anything twice, as it was made and in English?
bool twice(const std::string &program);
// Size and date of the picture beside it, for the kept box to say what it was made from; 0: none.
void markOf(const std::string &beside, u32 mark[2]);

enum class Now { Busy, Done, Broken, NoRoom };
namespace Page { class Reader; }
class Reader {
public:
	using Now = OwnBox::Now;
	Reader() = default; ~Reader(); Reader(const Reader &) = delete; Reader &operator=(const Reader &) = delete;
	// Which of them there are: a front, and what comes with it, a label, a manual. False: none, or the program cannot be read.
	bool look(const From &from);
	bool has(Side side) const;
	// Does it bring front, back and spine finished as well (navOwnBox.h: box.bin)? Which of them have a picture: 1, 2, 4. Then they are read into `pixels`, a piece a call.
	int made() const;
	Now read(u16 *pixels);
	Booklet booklet() const;
	// One of them into `pixels`, `across` texels a row: a face 128 x 128, the spine 16 x 128, the label as large as the card's sticker.
	bool begin(Side side, u16 *pixels, int across, bool &room);
	// Or as large as it is, for looking at it closely: first how large, then where to; half: half as wide and high, for want of room.
	bool size(Side side, int &width, int &height, bool &room);
	void whole(u16 *pixels, bool half);
	Now lines(int most);
	size_t share(size_t of) const;   // how much of the picture has been read, out of `of`
	u16 rim() const;   // the colour round the picture that was read last
private:
	Page::Reader *in = nullptr;   // ownBox.cpp, a cold page; there from the first look on
};
}
