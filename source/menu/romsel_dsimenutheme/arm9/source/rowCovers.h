#pragma once
#include <nds/ndstypes.h>
#include <string.h>
#include "navGameIdentity.h"
/*
 * THE ROW'S COVERS. While the row runs, a step has some six refreshes, and the artwork file of a case is 70 KB behind a folder of
 * hundreds. So every cover lies a second time in one file: front and spine at their full size, in 246 colours, 37 sectors each at a
 * known place. One is one request of the card's background reader (cardRun.h), and eight of them stay in memory: those round the
 * frame, most of them on the way the row goes. On the box they cannot be told from the artwork file, which is read once the row
 * rests and takes over without being seen.
 *
 * tools/row-covers/make.py makes the file and says how it is laid out. Without it, off the console's own card, or where the
 * background reader is not to be had, on() stays false and the row does what it did: plain paper, and the cover runs over that.
 */
namespace RowCovers {
constexpr unsigned Flat = 8;                                   // in Cover::form: made from a game's flat cover, a front alone
constexpr int Colours = 246, Front = 128 * 128, Spine = 16 * 128, Sectors = 37, Slots = 8, KeySize = 10;
struct alignas(32) Cover { u16 colour[Colours]; char key[KeySize]; u16 form; u32 source, own; u8 front[Front], spine[Spine]; };   // form: 1 front, 4 spine
static_assert(sizeof(Cover) == Sectors * 512, "whole sectors: the card writes them there itself");

// A name in the file has nine characters at most. The case of a game in English ("en/A2DE", "en/A2DE-2542") goes by "A2DE+" and "A2DE+2542" there: a cover
// is of one language, and the other one's must never stand for it.
struct Name {
	char is[KeySize] = {};
	Name() = default;
	Name(const char *key) {
		const char *const plain = NavGameIdentity::keptId(key);
		strncpy(is, plain, KeySize - 1);
		if (plain != key && is[3]) is[4] = '+';
	}
	operator const char *() const { return is; }
};

bool opens();                                                  // at rest: a step of finding the file, its table, its sectors. True: the card was used
bool on();                                                     // its covers can be read
void polls();                                                  // often: a cover that has come is taken, and the reader has its place back
bool absent();                                                 // there is no such file here, and none is being opened
const Cover *have(const Name &key);                            // null: not in memory
bool mayCome(const Name &key);                                 // not in memory, but it lies in the file or nobody has looked yet
// Once a pass: what has come is taken, and the first of `keys` that is not here yet is asked for (nothing while `may` is false). What
// none of them names makes room for it. `room`: so much memory may be taken for it, if none does.
void step(const Name *keys, int count, bool may, u32 room);
u32 roomStill();                                               // so much Home has to leave for them: they lie in one block, and that is taken when the first one comes
void paint(const Cover &cover, u16 *front, u16 *spine);
// WHAT THE FILE LACKS the menu makes, a small step a pass while the row rests, and only where it may write. `key` is taken up when nothing is being made;
// its artwork file is at `path`. True: a step was made, and the card may have been used. A place is named in the table only once its cover lies there whole,
// and a cover says itself whether it is: the power may go at any time.
bool lacks(const Name &key);
bool inFile(const Name &key);                                  // it has a place there
// A game without an artwork file may have a flat cover. wantsFlat(): it was looked for, there is none, and the file has nothing for it. The caller decodes it.
bool wantsFlat(const Name &key);
bool makesFlat(const Name &key, const u16 *front, u32 room);
bool flatSeen(const Name &key, const u16 *front);              // that cover as it was just decoded. True: the file has another picture, and it is made again
void changed(const Name &key, const u16 *front, const u16 *spine);   // its artwork as it was just read (spine: null if it has none): is the cover still that one's?
bool makes(const Name &key, const char *path, u32 room);
bool making();
bool makesOnCard();                                             // its next step is one at the card: the menu is held up for some refreshes
void drop();                                                   // the memory goes back; the table stays
}
