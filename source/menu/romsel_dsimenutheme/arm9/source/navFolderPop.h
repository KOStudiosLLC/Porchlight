#pragma once
// THE FOLDER ON THE TOP SCREEN, of 24 December 2026: cardboard with the games standing in it. A opens it like a mouth, the games jump out
// to their tiles, it drops away behind them; B brings it back up and the games drop into it.
#include "navFolderSwitch.h"
#if NAV_FOLDER_POP
#include <cstddef>
#include <cstdint>
#include "navFolderContents.h"
#include "navObjectMotion.h"
struct TopBoxShape;
namespace NavFolderPop {
bool here();                                                   // there is memory for it: folders are its own
#if NAV_FOLDER_SMALL
// Its room for a while (a manual is read in Home): bytes of it, or nullptr when it has less or a folder is on the stage. Not
// to be freed: giveBack(), and folders are drawn afresh.
void *lend(size_t bytes);
void giveBack();
#endif
void select(uint32_t id, const NavObject::Source &src, bool within = false, int sheets = 0, int system = 0);   // the row stands on this folder; sheets: it has no picture of its own, src.icon is the one its tile borrows from inside, on so many (system: that system's icon instead); within: on the way back, in this folder: it stands open, its games are on their tiles
void unwant();                                                 // on something else that has nothing to show yet
void release();                                                // something else asks for the stage
void vanish(bool cleared = false);                             // the stage was taken: off, at once. cleared: it is given back without anything on it
// The line below the stage, which the folder may reach over. under(): it is put up anew at once, from a picture of it without the folder. Free: the folder is not there. Laid: it lies round the folder.
// Later: the folder is just being drawn, let it be. lineOpens(), lineCloses(): round whoever draws it anew in the main loop, from its first row; false: nothing to close.
enum class Line : uint8_t { Free, Laid, Later };
Line under(uint16_t *screen, const uint16_t *line, int rows);
bool lineOpens(const uint16_t *first, const uint16_t *second);
void lineCloses(uint16_t *first, uint16_t *second);   // before it is sent ...
void lineSent();                                        // ... and right after
void lineDrawn();                                       // it is sent, and lineOpens() had said no: what flies need not wait any longer
void repaint();                                                // what stood there is no longer there
void themeCame();                                              // the menu has another theme: what a folder is made of is read again
bool dressed();                                                // the one that stands is made for it, or none stands
void enter(uint32_t id);                                       // A on it
void begins();                                                 // the row is on its way: the first picture of the opening is made at once, not with the next refresh
bool byItself();                                               // it moves with every refresh, whatever the menu does
void bring(uint32_t folder, const NavFolderContents::Sample &row);   // the row that is left: the first games of this folder, as it comes back
void back(uint32_t folder);                                    // B: out of this folder, whose tile the row above will stand on
void renamed(uint32_t from, uint32_t to);                       // the same folder has another name: it stays as it stands
void receive(const NavFolderContents::Sample &what);           // set down on the folder that is shown next: they jump into it
uint32_t generation(uint32_t id);                              // 0: not this one's
bool children(uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample);
bool updateIcon(uint32_t id, const uint8_t *bytes, const uint16_t *palette, bool flipX, bool flipY);   // its tile shows another picture
struct Face { bool updateIcon(uint32_t id, const uint8_t *b, const uint16_t *p, bool x, bool y) { return NavFolderPop::updateIcon(id, b, p, x, y); } };   // what navFolderFace.h gives it to
// The same folder where one stands in it (navInFolder.h): its board, its inside, how dark the theme is (0..1). Colours 0..31.
struct Paper { float board[3], inside[3], night; };
bool paper(const NavObject::Source &src, uint32_t id, Paper &to);
bool onStage();
bool shape(TopBoxShape &s);                                    // where it is in the picture as it stands, in whatever way it stands there
bool stands();                                                 // it is seen, and at rest but for its games: it feels the row's end
bool awaited(uint32_t id);   // it was left a moment ago and has not been seen from outside yet: it wants its picture as soon as its tile has it
bool wanted();
bool givesWay();                                                // memory is asked for: what only makes it quicker goes. false: there was nothing
bool comesBack();                                              // out of it with B, and it comes back by itself: a short read of the card does not hold it up
bool holds();                                                  // of that, the part in which the menu owes it something: until the row of its games stands. From there it goes on by itself, and so do they
bool brings();                                                 // and the rest of it, as long as nobody has pressed anything: its first game's clip or box is made ready, to come when the folder has gone
bool opens();                                                  // A on it a moment ago: it opens, throws its games out and goes. The card is left alone for what nobody waits for
bool still();                                                  // nothing of it moves but its slow sway
bool look(bool drawn, int holdTicks);
bool looking();
void lookRelease();
bool carry(NavObject::CarryEvent e, int arg);
bool carried();
void rowComes(int slot);                                       // another list is on the row, before it is drawn: the slot of its first entry, -1: that one is on another page
void gamesVBlank();                                            // the refresh interrupt: the games over the lower screen
void awaits(int elapsed);                                      // the stage is not ready yet: its pictures are made in the meantime
void prepare();                                                // one pass while nothing of it stands there: one piece of the folder that is come out of
// One pass of the main loop. bare: nothing else stands on the stage. True: the stage is its own.
bool tick(int elapsed, uint16_t *frame, uint8_t *alpha, bool bare);
}
#endif
