#pragma once
#include <nds/ndstypes.h>
#include <cstddef>
#include <memory>
#include <string>
#include "casePlain.h"
#include "ownBox.h"

// The box of a program nothing is kept for: the pictures it brings along (ownBox.h), or else drawn once from its own icon and title (navBeads.h, navBeadPrint.h), a few rows at a
// time, and kept on the card in the shape of an artwork file. Its key is "~" and eight hex digits of icon, title and the
// drawing's version, so a changed icon or title is another box and nothing has to be thrown away in time.
// The case never waits for a drawing: until the box is there the row keeps its object. The menu draws ahead in its quiet
// moments (service); Home draws only the selected program's, into memory, and never writes.
namespace GameCaseDrawn {
constexpr char Mark = '~';
constexpr size_t KeySize = 13, FacePixels = 128 * 128, TexturePixels = FacePixels * 2 + 16 * 128;
inline bool is(const char *key) { return key && key[0] == Mark; }
// The row's key, or "": no program for this machine, its icon and title not read yet, or no light map to draw with.
const char *keyFor(int slot);
// The same for a program that is in no row (Home's held game): what its banner calls it, or its file's name; KeySize bytes.
// own: ownSum() of a program that may bring its own box (ownBox.h), so that another build of it, another picture beside it, or its box in the other language
// (original: navArtwork.h) is another box; 0: any other.
u32 ownSum(u16 header, const std::string &beside, bool original);
void keyOf(const std::string &title, const u8 *icon, const u16 *palette, char *key, u32 own);
// The letters its box shows in place of an icon, at once: 32 x 32 colours, bit 15 where there is one.
bool letters(int slot, uint16_t *icon);
// What stands for its box until that is drawn (casePlain.h, Ground): its colour, and into `icon` the icon as it will be laid. false: not known at once.
bool ground(int slot, uint16_t *icon, CasePlain::Ground &to);
// Where the artwork file of any key lies: a drawn one in the cache, every other in caseart.
void path(char *out, size_t size, const char *key);

// The row's box can be shown at once. Asks the card once for each row's program.
bool ready(int slot);
// Which sides of it the program brings itself (1 front, 2 back), once it is ready. pictures(): the same as the program says it, so before its box is drawn, too:
// those can be looked at closely (ownBox.h). It is looked into once, with its manual (bookletFor). from(): where they are.
unsigned brings(int slot);
unsigned pictures(int slot);
OwnBox::From from(int slot);
// Its pixels (TexturePixels: front, back, spine) while they are still in memory; null: read the file. taken(): the case has them.
const u16 *inHand(const char *key);
void taken();
// Pictures the program brings take their time: its front and spine are in hand first (ready, inHand), its back is plain until that has been read, too.
// frontAlone(): that is so now. goesOn(): `us` more of it, where service() does not run: in Details and in Home.
bool frontAlone(const char *key);
void goesOn(int us);
// Its box is being made now, or its front is there already.
bool begun(const char *key);
// Home: whoever needs much of its heap while the row stands (the closing scene, the quick swap) says so first. Every box made or read ahead goes, and none comes before the next step.
// The selected program's own stays, half made too: what comes next may show it.
void drop();
void forget(const char *but = "");   // only what is being made or just made and in no case yet, unless it is this one's
// A finished box has still to go to the card (service): the next one would take its place in memory. Home writes none.
bool unwritten();
// Its file is there and cannot be read: it is drawn again.
void spoiled(const char *key);

// The selected row's box comes first: about `us` microseconds of work on it, one row of beads (under 2 KB read) at least.
enum class Draw { On, There, No /* no memory now, or it cannot be drawn */ };
Draw draw(int slot, int us);
// With flat covers: the front the row's program brings, as a flat picture, 128 x 115 dots of four bytes. to: null until There. No: it brings none (its box is drawn from its icon).
constexpr int FlatWidth = 128, FlatHeight = 115;
Draw flat(int slot, int us, u8 *to);
// The same for a program in no row (the closing scene's game). There: inHand(key) has it, until taken(). While it is drawn a
// row's own box waits; letGo(): it is not wanted any more.
Draw drawFor(const char *key, const std::string &title, const u8 *icon, const u16 *palette, const OwnBox::From &from, int us);
void letGo();
// One small step for the rest, only where the menu's readers and writers may use the card: a finished box goes to the card, a
// row's box is drawn, or the next row is looked at. look(slot, n): the n-th place where art of its own could be (Look).
enum class Look { Art, Nothing, NoMore };
bool service(bool quiet, int selected, Look (*look)(int slot, int n));   // true: it used the card
bool writesNext();                                             // a finished one goes on the card: the next service() does nothing else

// The game card in its opened case (navBeadInside.h), 128 x 128, out of its icon alone, box or no box. The manual is one the program brings (ownBox.h),
// or its place stays empty: none is ever made up.
// openCase(): of this program, from here on; false: not for this one, or no memory. inside(): `rows` rows more; true when whole, and then it is over.
// shutCase(): not wanted any more.
// Two can be open at a time: the menu's case, and the one of the question before a start (homeEnding.cpp).
enum class Whose { Menu, Question };
bool openCase(int slot);
bool openCase(int slot, Whose whose);
bool openCase(const std::string &title, const u8 *icon, const u16 *palette, const OwnBox::From &from, Whose whose);
bool inside(u16 *card, int rows, Whose whose);
void shutCase(Whose whose);
// The manual of the program whose case the menu opened last, by its key; it holds while its pages are read. No pages: it brings none.
const OwnBox::Booklet &booklet(const char *key);
const OwnBox::Booklet &bookletFor(int slot);   // the same for a program whose case has not been opened; it may read the program
}
