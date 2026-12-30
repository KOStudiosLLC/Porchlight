#pragma once
#include <nds/ndstypes.h>
#include <cstdint>
#include "navFolderContents.h"

// Top-screen objects for folders, the parent entry and non-game applications.
// State and painting live in navObjectMotion.h; this is the platform glue.
// Entry kinds as fileBrowse classifies them. Games never become objects.
enum NavObjectKind { NavObjectNone = 0, NavObjectFolder = 1, NavObjectBack = 2, NavObjectApp = 3, NavObjectHeld = 4 };
enum NavObjectAction { NavObjectEnter = 0, NavObjectReturn = 1 };

// Which object a row entry gets. Games and other-console ROMs never do; the
// preview and cover paths belong to them alone. Used by fileBrowse and tested
// on the host as-is.
static inline int navObjectKindFor(bool isDirectory, bool isParentEntry, int bnrRomType, bool isHomebrew, bool isTwlm) {
    if (isDirectory) return isParentEntry ? NavObjectBack : NavObjectFolder;
    if (bnrRomType == 0 && (isHomebrew || isTwlm)) return NavObjectApp;
    return NavObjectNone;
}
// Ownership of this row's presentation during ordinary browsing - the SINGLE
// shared decision every entry path that could paint something over this
// menu's own object must consult, rather than each guessing independently.
// True for a commercial game or other-console ROM (unaffected by this
// policy); false for a folder, the parent entry or an application, which own
// their row's presentation exclusively while browsing.
//
// History: the native c3 rejection found gameCase.cpp's own admission check
// did not know about App/Folder/Back kinds at all, so a homebrew utility was
// briefly overtaken by a generic 3D case fallback (gameCaseBrowsingEligible
// fixed that). A follow-up native review (v2) then found the SAME object
// still got silently replaced later, mid-selection, by a large static cover
// - the entry's own explicitly-named PNG lookup (_nds/TWiLightMenu/boxart/
// <entry name>.png) had been left unconditionally enabled for every kind on
// the reasoning that a matching filename proves the user chose that
// presentation for this exact row. Native evidence showed that reasoning
// does not hold: hiya.dsi.png was a generic, stock DSiWare cover incidental
// to the row, not evidence of an intentional choice to replace the object -
// "a filename is not proof of intentionally selected presentation." Once
// object ownership is the product's own baseline expectation for ordinary
// browsing, NEITHER the generic/TID-keyed content (case, ring/catalogue, TID
// fallback) NOR a same-named PNG gets to silently take over an owned row's
// presentation after the fact; both are gated the same way here. The file
// itself is untouched and unspecial-cased - it is simply not consulted for
// an owned row's ordinary-browsing presentation. A future, EXPLICITLY
// requested alternate presentation (a deliberate user action, not a filename
// match) is a different, not-yet-built feature this policy leaves room for
// without needing to change again.
//
// Deliberately separate from gameCase.cpp's nativeSelection(), which gates
// Details and quick-launch (inspection/launch eligibility) and is left
// untouched by this policy - changing what counts as "native" for ordinary
// browsing must never silently change what counts as inspectable/launchable
// too; those are two different questions this menu can answer differently.
static inline bool navObjectOwnsBrowsingRow(bool isDirectory, bool isParentEntry, int bnrRomType, bool isHomebrew, bool isTwlm) {
    return navObjectKindFor(isDirectory, isParentEntry, bnrRomType, isHomebrew, isTwlm) != NavObjectNone;
}
// The actual plan updateBoxArt() and moveCursor() both act on for a given
// row - not a boolean each call site has to interpret consistently on its
// own. Both fields are false whenever the object owns this row: neither the
// entry's own same-named PNG (tryExplicit) nor the ring/catalogue/TID/case
// path (tryGenericFallback) may draw anything for it during ordinary
// browsing - see navObjectOwnsBrowsingRow's own history above for why
// tryExplicit is no longer unconditional. Kept as two separate fields
// (rather than one bool) because they answer two different questions that a
// future explicitly-requested alternate presentation could one day set
// apart again, not because they differ today.
struct NavObjectBoxArtPlan { bool tryExplicit; bool tryGenericFallback; };
static inline NavObjectBoxArtPlan navObjectBoxArtPlan(bool isDirectory, bool isParentEntry, int bnrRomType, bool isHomebrew, bool isTwlm) {
    const bool ownsRow = navObjectOwnsBrowsingRow(isDirectory, isParentEntry, bnrRomType, isHomebrew, isTwlm);
    return { !ownsRow, !ownsRow };
}
// Stable identity of an entry in the current directory (name plus folder).
uint32_t navObjectIdentity(const char *name);
// The colours of a folder with this picture (nullptr: none) as the upper screen makes it: board and inside, 0..31, and how dark the theme is, 0..1.
bool navObjectPaper(const unsigned char *icon, const unsigned short *palette, uint32_t folder, float *board, float *inside, float &night);
uint32_t navObjectHereIdentity();   // the open folder, as its own tile in the row above has it
// The selection changed. `iconSlot` is the row slot whose banner icon bytes are
// the entry's own art; `flatArtShown` means ordinary top-screen art was drawn.
// The held game's card (navHeldCard.h). navHeldSelect: the selection is on it (repeatable, like every announce).
// navHeldLand: it stands at the opening stroke's last pose at once. navHeldStep: the way the selection moved.
void navObjectRowComes(int slot);   // navFolderPop.h, rowComes()
void navObjectGamesVBlank();
// The picture on a tile as it is this moment: a program's or a game's icon, a folder's own art (false: it has none).
struct NavObjectFace { const u8 *tiles; const u16 *palette; bool flipX, flipY; };
bool navObjectTileFace(int slot, NavObjectFace &face);
void navHeldSelect(const u16 *other = nullptr);      // other: the card of another open game, its last picture at 128 x 96; it stays where it is
void navHeldLand(const u16 *other = nullptr, bool whole = false);
void navHeldDrop();   // a visit without a picture: no card, and none wanted
void navHeldStep(bool right);
void navHeldVertical(bool down);
void navHeldGoes();                                     // ... and it leaves at once, or the folder does: the other row stands on something else
bool navHeldOnStage();
void navHeldRideEnds();                               // they no longer go by themselves: what comes next has the upper screen, or the memory
bool navHeldMoves();                                  // cards of paused games are on their way above: nothing is read ahead beside them, a read of the card takes the time of a picture
bool navHeldPainted();   // it has been painted since it landed (with this visit's picture)
bool navHeldComes();                                     // on its way in, not yet about where it will stand: nothing is done ahead beside it
bool navHeldLeaves();                                    // on its way off the stage, the selection is on something else
bool navHeldStands();                                    // it is there, whole and still
void navHeldWhole(u16 *frame, u8 *alpha);                // before the arena itself is shown or read: its shadow is put there too
bool navObjectStandsWhole();           // a game's block stands at rest, all of it
int navHeldSide();                                       // the side the selection's last step went to: +1 right
void navObjectSelect(int kind, uint32_t id, int iconSlot, bool customIcon, bool flatArtShown);
// The generation our own staging/current slot has assigned to `id` right now
// (0 if neither slot currently wants it as a Folder). Call this immediately
// after navObjectSelect() to learn the exact generation to hand to
// NavFolderContentsCoordinator::announce() - generation, not id alone, is
// what keeps a folder-contents sample bound to the specific selection that
// asked for it, across a retarget away and back to the same id.
uint32_t navObjectGenerationFor(uint32_t id);
// Publish a folder's own immediate children (navFolderContents.h) as an
// owned snapshot. A sample that has not finished (`!sample.ready`) is
// ignored - never a partial result published as if it were complete.
// Applied ONLY if `id` AND `generation` still match whichever of our two
// slots (staging or current) currently wants it and is a Folder - matching
// by id alone would let a sample meant for an EARLIER selection of the same
// id (the user left this folder and came back) land as if it were the
// current one's own; the generation navObjectGenerationFor() returned at
// announce time is what tells them apart. `device` is accepted for the same
// reason the accessor takes one (see navFolderContents.h/
// NavFolderContentsCoordinator) - this menu only ever browses one device at
// a time, so it is not part of the match today, but the caller's real
// ms().secondaryDevice should always be threaded through rather than a
// hardcoded value, so a future multi-device caller does not silently reuse
// this signature's old, single-device assumption.
void navObjectPrepare();
bool navObjectFolderStands();   // it feels the row's end (one sound for both, fileBrowse.cpp)
bool navObjectFolderPops();   // folders are navFolderPop.h's: on the way back's tile, too, leaving is told at the press
bool navObjectFolderAwaited(uint32_t id);                       // the folder just left, whose own picture the top screen does not know yet
void navObjectFolderBegins();   // the row is on its way after A on a folder
bool navObjectFolderReturns();   // B a moment ago: it comes back up by itself, beside whatever the menu does
bool navObjectFolderOpens();   // A on a folder a moment ago: it is on its way open and out
bool navObjectFolderHolds();   // the first part of that, until the row inside stands: nothing is read for a game in it yet
bool navObjectFolderBrings();  // the rest of it, as long as nobody has pressed anything: what its first game shows is made ready
bool navObjectFolderWanted();                                  // the row stands on a folder and the top screen shows it
void navObjectRenamed(uint32_t from, uint32_t to);   // the same folder has another name now: before its next navObjectSelect()
void navObjectReceive(const NavFolderContents::Sample &what);   // set down on the folder that the top screen shows next
void navObjectBring(const NavFolderContents::Sample &row);   // before a return: the first tiles of the folder that is left
void navObjectAttachChildren(int device, uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample);
// A commit fileBrowse is about to act on, bound to the identity at its press edge.
void navObjectCommit(int action, uint32_t id);
// True while a Back's crouch is still playing (navObjectMotion.h, Crouch*). The
// browser draws those few frames itself before it starts the parent listing,
// which would otherwise leave the object only one frame in four.
bool navObjectCrouching();
// True when the top-screen object will stay still (idle sway aside) for at
// least `ticks` ticks. The browser's card writers wait for it.
bool navObjectQuietFor(int ticks);
// No object is wanted (a game or nothing is selected).
void navObjectRelease();
// Another owner took the top screen: explicit cleanup.
void navObjectReset();
void navObjectTaken();     // its picture went by itself (topBox.h): off the stage and no longer wanted, the stage's backdrop still there
void navObjectRepaint();   // the stage has to be drawn again as a whole
// True while something of ours is on the stage (visible or clearing).
bool navObjectOnStage();
bool navObjectWanted();   // one is there or on its way in
bool navObjectLeaving();
bool navObjectStands();    // whole and at rest
struct TopBoxShape;
bool navObjectFolderShape(TopBoxShape &s);   // the outline of the folder that stands there (navBurst.h); false: none does
bool navObjectMoves();     // it leaves, or a folder is on its way (it flies by itself between the menu's own pictures)
void navObjectThemeCame();   // before the repaint: another theme
bool navObjectDressed();     // and what stands there wears it
// One main-loop tick; paints when the picture changed. Returns true while the
// object owns the shared arena this tick.
bool navObjectTick(int elapsed, u16 *frame, u8 *alpha);
// POWER tapped with nothing paused: the object on stage looks toward the POWER
// button (navObjectLook.h), held for `holdTicks` after this tap. Returns false
// when there is no object or it is busy (the reply's "?" then goes alone).
bool navObjectLook(int holdTicks);
// True while a look is still moving or held (the reply layer waits for it).
bool navObjectLooking();
// The lid went black: the look lets go of its hold (navObjectLook.h, Look::release).
void navObjectLookRelease();
// The carry (reordering) reached a beat (NavObject::CarryEvent, navObjectCarry.h):
// the object on stage - the carried entry's own - answers it. Never waits.
// `arg`: -1/+1 for a beat with a direction, the tile's lift height (px) for a
// lift or a set-down.
bool navObjectCarryBeat(int event, int arg);
