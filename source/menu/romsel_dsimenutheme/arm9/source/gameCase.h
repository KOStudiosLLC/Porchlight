#pragma once
#include <nds/ndstypes.h>
#include <cstdio>

// Build switch for comparing the case renderer with the ordinary cover path.
#ifndef TWL_ENABLE_GAME_CASES
#define TWL_ENABLE_GAME_CASES 1
#endif
constexpr bool gameCaseAvailable() { return TWL_ENABLE_GAME_CASES != 0; }
#ifdef HOME_GUEST
// One synchronous cover transaction, shared by Browse, Details and all PNG
// fallback paths. The last complete sleeve stays visible; its unfinished loan
// is released before decode, and no case tick may borrow it during this scope.
class GameCaseCoverScope {
public:
    GameCaseCoverScope();
    ~GameCaseCoverScope();
    GameCaseCoverScope(const GameCaseCoverScope &) = delete;
    GameCaseCoverScope &operator=(const GameCaseCoverScope &) = delete;
};
#endif
void gameCaseTick();
#ifdef HOME_GUEST_HW
bool gameCaseWentLate(unsigned long passVb);   // after the tick that began in refresh `passVb`: its picture came a little after its blank and went by itself
#endif
#if defined(HOME_GUEST) || QUICK_SWAP
// The stage's arena and the case's drawing, lent to the scene that ends the held game (homeEnding.cpp). The case and
// the objects draw nothing until gameCasePausePaint(false).
namespace GameCaseInteriorRaster { struct Scene; }
struct GameCaseStage { u16 *pixels; u8 *alpha; GameCaseInteriorRaster::Scene *scene; };
GameCaseStage gameCaseStageTake();
#ifndef HOME_GUEST
bool gameCaseStandsFrom(const char *id, const u16 *pixels, bool whole);
#endif
#endif
#ifdef HOME_GUEST
bool gameCaseRestsWhole();            // the shut box stands at rest on the row's stage, all of it, and nothing else does
void gameCaseMask();                   // `alpha` of that stage says where it is
bool gameCaseStands(s16 *left, s16 *right);   // the closed box rests there: its solid dots, a pair for each of the arena's rows
bool gameCaseBoxDrawn();   // the selected game's box is a drawn one, and so is its card
bool gameCaseHoldSquare(int size);   // the cartridge in hand turns square, its case goes; false: none in hand
bool gameCaseHeldSquare();
#endif
bool gameCaseUsedCard();
void gameCaseCoverVBlank();   // at the refresh handler's end: the game's own cover comes a strip further over its box
void gameCaseSetDetails(bool active);
void gameCasePausePaint(bool paused);
void gameCasePrepare();      // the open case's own rooms, at the start of the menu
bool gameCaseEnabled();
void gameCaseToHeld();   // Home: Details of a paused game is left, and its box becomes its picture where it stands
bool gameCaseToClip(const unsigned char *clip, const unsigned short *colours);      // the clip's first picture, 256 x 192 dots of one byte, is there: the box that stands becomes it
void gameCaseAsks(bool ofDetails);   // true: what is asked until false is answered as in Details, where every game shows its box; nothing is drawn meanwhile
bool gameCaseInDetails();
bool gameCaseManual();
bool gameCaseBackVisible();
void gameCaseTurn(int direction, bool held);
void gameCasePen(bool down, int dots);         // the pen has hold of what stands above, and went so far to the right since; not down: it has let go
void gameCaseZoom(int direction);
void gameCaseAuto();
int gameCaseInteriorView(); // 0 closed, 1 contents, 2 extracted item
// After A the page keeps what it says until this is false: the lid has begun to move. That is at once, but for a case that comes round from its back first.
bool gameCaseChoicesWait();
// One more whenever a picture with the lid just fallen open, or just shut, goes to the screen; -1: the lid moves as before.
int gameCaseLidTaps();
bool gameCaseShutting();    // closed by the player, the lid still on its way
int gameCaseSelectedItem();
unsigned gameCaseManualPages();
bool gameCaseNoManual();   // looked for, and there is none
bool gameCaseItemAvailable(int item = -1);
bool gameCaseCardHasFace();     // the game card shows a label: a scan, the cover's or the drawn box's
bool gameCaseContentsLoading();
bool gameCaseItemSelectable(int item = -1);
bool gameCaseTake(); // true opens the selected manual reader
bool gameCaseBack(); // true consumes B by returning/closing
bool gameCaseChoose(int item);
bool gameCaseRidesEarly(int way);   // a quick step that way: the case stays and becomes the next game's (asked by the refresh that takes the press; changes nothing)
bool gameCaseRides(int way);        // the same, made: false: gameCaseLeave()
bool gameCaseStepIsQuick();         // asked before the two above: the last step was only just made
void gameCaseStepped(bool quick);   // at a step's end: on tiles that are still read from the card one step follows the other, and the case gets its turn here
bool gameCaseRowOnly();             // the case stands there for the row that runs only: the game has a clip, and no cover of it is wanted
bool gameCaseRowCovers();      // the row has covers of its own (rowCovers.h): no flat ones need to be read ahead
bool gameCaseCoversStep();     // once a pass of the row: they are read ahead. True: the card was used
// Their memory goes back (150 KB in Home, in one piece): before a page or a question that needs it and runs its own loop. The row's own loop takes it
// again. A read that is under way is waited for: the card writes there until it is done.
void gameCaseCoversGive();
bool gameCaseCoversMake();     // at rest, where the card may be written: one the file lacks is made, a step a pass. True: the card may have been used
bool gameCaseHasRowCover();    // the selected game's box stands with one
void gameCaseLeave(bool step = false, int side = 0);   // step: the selection moves on, so a folder's or a program's picture goes the same way; side: the row went left (-1) or right (1)
bool gameCaseFront(const u16 *a, const u16 *b, int width, int height);
bool gameCaseOnStage();    // the stage's pixels are the case's (showing, arriving or leaving): no clearBoxArt() over it
bool gameCaseSlidesIn();       // Home: a case is on its way in from the side, a picture a pass
bool gameCaseComesWithStep();   // the selected game's box is due with the step just made, and not on its way yet
bool gameCaseEntered();    // its artwork is whole and it is on its way in, or stands
bool gameCaseStandsHere();   // it is the selected game's, whole, with nothing left to read: Details takes it over as it is
bool gameCaseStandsWhole();
bool gameCaseReadAhead();       // read whole for Details before its turn on the stage has come, or sure to be
bool gameCaseBehindClip(bool pageMoves = true);   // pageMoves: the page is on its way by itself already
struct TopBoxShape;
void gameCaseGone();                      // it bursts where it stands (navBurst.h): gone, with no way out of its own
bool gameCaseShape(TopBoxShape &shape);   // its outline as it stands there, by the picture last drawn (navBurst.h)
#ifndef HOME_GUEST
void gameCaseInHand();
void gameCaseOutline();
#else
static inline void gameCaseInHand() {}
static inline void gameCaseOutline() {}
#endif
bool gameCaseFileWhole(const char *id);   // its artwork file is there, and as long as it should be
void gameCaseKeep();            // after Details: the box stands on until the game's own preview comes over it
bool gameCaseHasStage();   // as gameCaseOnStage(), in Details too
void gameCaseEnterAgain();
#ifdef HOME_GUEST
bool gameCaseShowHeld(const char *id);
bool gameCaseStandsFrom(const char *id, const u16 *pixels, bool whole);   // the shut box of the closing scene is the row's from here on
void gameCaseShowHeldMade(const char *id, const u16 *pixels, bool whole);   // its box, made while the question stands
bool gameCaseBehindHeld();   // Details of the held game: its box is read while its picture still stands
bool gameCaseAnyBehindHeld();   // the same for one without an artwork file: updateBoxArt() finds what box it has
bool gameCaseHeldWaits();
void gameCaseHeldStays();
void gameCaseHeldMakesWay();   // the question is over, on another tile
bool gameCaseWanted();  // a box stands, or comes
bool gameCaseSwaps();   // what stands there stays until the next box is whole
void gameCaseDrawnDrop();
void gameCaseMemoryGive();   // what a box keeps besides its picture, for who has not enough memory without it
bool gameCaseRecall(const char *id);
#endif
void gameCaseViewRests(int view, int slot);   // the game selected in Browse (0) or Recent (1), its box as a key
bool gameCaseStaysAcross();   // both views have the same game selected and its box stands: up/down leaves it where it is
void gameCaseStayAcross();    // and it is kept until the preview of the other row's selection has spoken
bool gameCaseLeaving();    // told to leave and not gone yet
// While there is one the menu is held up, by the card and nothing else: a box that stands on the row goes on swaying, drawn by a thread above the menu.
// Nothing may be changed meanwhile that a picture of the box is drawn from. A key ends it: what is left to write is done as fast as ever.
struct GameCaseSways { explicit GameCaseSways(bool may = true); ~GameCaseSways(); GameCaseSways(const GameCaseSways &) = delete; };
bool gameCaseArrives();   // a closed case is on its way in, or its artwork is
bool gameCaseMoves();      // on its way in or out
void gameCaseThemeCame();  // the stage has another theme's picture: what stood there stands on it again
bool gameCaseFirstFromFile();   // its artwork file is there and open: no cover is needed
void gameCaseFirstBegins();     // the same for a stage that has just become free (a clip has gone): the box comes in its own artwork, not in plain paper first
bool gameCaseFirstReads();      // its artwork is being read: no cover is read beside it
bool gameCaseFirst();     // a folder has just been opened, and its first game's box is looked for, read or on its way in
#ifdef HOME_GUEST
void gameCaseGiveStage();  // off the stage at once: the next paint is another object's, over all of it
void gameCaseUnseen(bool on);   // on: nothing of it is drawn but the stage's background
bool gameCaseFromFileNow();     // the selected game's own artwork, whole, in this call
#endif
bool gameCaseMayGo();      // a start takes the box off the stage: it is drawn and can go,
bool gameCaseGoes();       // it goes,
void gameCaseLeaveSoon();  // or its place is laid bare
void gameCaseLeaveNow();   // a further step while it leaves: gone at the next tick, the rest of the leave unplayed
bool gameCaseTakesCover();
// The selected program has no art at all: its box, drawn from its icon and title, comes in. False: it is not drawn yet, and
// the row's object stands there until it is (awaited; gameCaseTick draws it), or it has none.
bool gameCaseDrawn();
bool gameCaseMadeOfBeside();   // the picture beside the selected program is its box's front, not a cover of its own on the stage
bool gameCaseDrawnReady();     // it could come in at once
bool gameCaseDrawnWanted();   // a box may be drawn for a program without art, here and now
bool gameCaseBare();           // the selected program has no art of its own (fileBrowse knows): true: it comes in plain paper, or stands in it, and its drawn box runs over that
bool gameCasePaperComes();      // the selected game stands in plain paper, or that comes with the step: nothing else stands in for its box
bool gameCaseDrawnAwaited();
#ifndef HOME_GUEST
bool gameCaseBoxComes();       // the selected one's box is drawn, or will be: no icon's block before it
#endif
bool gameCaseFromFile();   // the selected game has no cover picture: its case from the artwork file alone. False: no such file   // the selected row's cover would go to the case as its front, not flat onto the screen

// Cartridge launch is a reversible visual transaction until it seats.
bool gameCaseCartridgeReady();
bool gameCaseCartridgeSettled();
void gameCasePrepareLaunch();
void gameCaseLaunchReady();
void gameCaseLaunchCancel();
bool gameCaseLaunchActive();
bool gameCaseLaunchFinished();
bool gameCaseLaunchCommitted();
bool gameCaseLaunchClick();
int gameCaseLaunchSlot();        // the card is on its way down into the console: 1, at double speed (out of its case): 2; else 0
bool gameCaseLaunchFromCase();   // the quick launch takes the card out of the case that stands on the stage

// POWER tapped with nothing paused: the case (or the piece held out of it in
// Details) looks toward the POWER button (navObjectLook.h), held `holdTicks`
// after this tap. False when there is no case or it is busy.
bool gameCaseLook(int holdTicks);
bool gameCaseLooking();
// The carry (reordering) reached a beat (NavObject::CarryEvent, navObjectCarry.h):
// the closed case on show - the carried game's - answers it. Never waits.
bool gameCaseCarryBeat(int event, int arg);
// Set by a carry (fileBrowse.cpp): while it says so, gameCaseTick() leaves its
// paint - the case's and the object's - to a later pass. Null: never.
extern bool (*gameCaseYield)();
// The lid went black: the case's look lets go of its hold (Look::release).
void gameCaseLookRelease();
// The box of the object or case on the stage, on screen, shadow included
// (MENU_POWER_TAP_REPLY builds): where the reply's "?" goes. False: none.
bool gameCaseStageBounds(int &x0, int &y0, int &x1, int &y1);
// What owns the top screen as far as the case knows (Details, a paused
// renderer, quick launch, a launch), as bits; MENU_POWER_TAP_REPLY builds.
uint32_t gameCaseOwnerKey();

// The booklet in the hand goes over into the page that is read, and comes back from it (gameCover.cpp, manualFlight.h): its covers,
// the stage as it stands without it, its turn and size. False: it is not wholly in the hand, or there is no such picture.
struct GameCaseBooklet { const uint16_t *front = nullptr, *back = nullptr, *bare = nullptr; int yaw = 0, zoom = 4096; };
bool gameCaseBooklet(GameCaseBooklet &b);
FILE *gameCaseFaceFile(const char *key, bool back);      // that side of a game's closed box, 128 x 128 dots, as its file has it, open at the first; null: it has none
const uint16_t *gameCaseFace(const char *key, bool back);     // the same from the box itself while it stands above: a box drawn just now has no file yet. null: another one is there, or none
bool gameCaseBookletRests();         // it is in the hand, and wholly out
#ifdef HOME_GUEST
// Home: the reader gets the room of the open case's inside (homeRoom.h) from here on; and it may be read again, for a case that lies open.
void gameCaseReaderTakes();
void gameCaseReaderGives();
#endif
void gameCaseBookletFaces();          // it came back with its front to the player

bool gameCaseBeginQuickLaunch();
bool gameCaseLaunchStands();                           // no box is in the hand: the start may take its place
uint16_t *gameCaseLaunchStore();      // 96 KB for a start (graphics/launchCard.h), or null; what the case kept in it is forgotten
bool gameCaseLaunchHandComes();       // it is chosen and still on its way into the hand, or its label is being read
bool gameCaseLaunchHand();            // the same from Details: the card in the hand is on its way; false: it is not in the hand
void gameCaseLaunchHandHome();        // it was called back (launchCardHoming): the picture it goes home to
void gameCaseLaunchHandOver();        // it lies in the hand again, or the start failed: what it had borrowed goes back
bool gameCaseLaunchLabel();           // the label of the game that starts, whole, into its last 32 KB; false: there is none to be had
void gameCaseCancelQuickLaunch();
bool gameCaseQuickLaunchSettled();
bool gameCaseQuickLaunchReturning();
void gameCaseEndQuickLaunch(bool committed);
