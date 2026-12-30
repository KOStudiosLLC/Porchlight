#pragma once
#include <string>
// Everything kept by ID, by kind. Each is asked for by itself, so a changed copy may bring its own box and still have the
// original's words.
enum class Kept : uint8_t { Case /* caseart, coverart */, Inside /* caseinside, manuals */, Cover /* boxart */, Text /* gameinfo */, Clip /* preview */, Sound /* gamesfx */ };
// What the slot's game finds that kind under: its ID; "ID-sum" for a changed copy that has its own there, for a file that
// only borrows the ID, and for the case of a game with a cover beside it; "" for homebrew, which has only what is kept
// under its file name. Valid until the next call. May read a little from the card the first time it is asked about a game.
const char *navGameKey(int slot, Kept what);
// Asking the card who a game is takes as long as a whole step of the row. While the row moves (navRowMoves, fileBrowse.cpp) a game not
// asked about yet is taken at its word, for Kept::Case only: was the last answer such a guess? Once the row rests the same question says it right.
bool navGameGuessed();
// Is there certainly no art of its own for the slot's game? Out of what is known by heart, never from the card. key: its case's, as asked above.
bool navGameWithoutArt(int slot, const char *key);
// Is an English flat cover wished for the slot's game, and may there be one? For a step of the row: only out of what is known by heart, never from
// the card, so not who the game is either: one under its ID or under "ID-sum" says yes, and so does a folder whose names are not known yet.
bool navCoverMayBeEnglish(int slot);
bool navRowMoves();
bool navRowMayRun();   // a step's key is still down: a clip that began now would be gone with the next step
// The answers are kept, a slot each. Forgotten when a slot, the page or the order changes: an answer may rest on a neighbour. And with
// every write that could change one: a file moved, renamed or deleted, something laid down for a game (navFsHooks.cpp; null: unknown).
void navGameForget();
// A game the row may land on (navPageAhead.h): what the card has to be asked for is asked now. True: the card was used.
bool navGameAhead(const char *id, uint16_t sum);
// Who the games of the page are, before the row comes to them: from slot `from` outwards, `way` (1, -1) first, as far as `reach` tiles, for about
// `us` microseconds; one record at least. Asked for singly, each in two files that had to be found first, a game cost more than a step of the row, so a
// held run came to games nobody knew, and they went by in plain paper. True: the card was used. The menu's only.
bool navGameNamesAhead(int from, int way, int reach, uint32_t us);
void navGameNoteChange(const char *path);
// Is it a changed copy? The words kept by ID are then about it, but the title there is another's.
bool navGameChanged(int slot);
// The same for a game file that is in no slot (Home's held game). `title`: what its banner calls it. Both: NavGameIdentity::KeySize bytes.
void navGameKeyOf(const std::string &path, const std::string &title, char *box, char *inside);
// The facts file (navFacts.h), by `id` unless it is empty, then by `title`.
namespace NavFacts { struct Record; }
bool navFactsAsk(const std::string &id, const std::string &title, NavFacts::Record &out);
// The slot's file name; empty while the slot is not filled, and for a folder. And where it lies.
std::string navSlotFile(int slot);
std::string navSlotPath(int slot);
// The path of a file beside that game (navBeside.h: Details, Cover or Preview); empty when there is none. After a
// listing nobody has read by name (Recent) it is only where one would be.
std::string navSlotBeside(int slot, uint8_t kind);
// The n-th place where the slot's game could have a flat cover, in the order the row looks for one; empty: not there. Past the last (3): empty.
std::string navFlatCover(int slot, int n);
bool navFlatCoverComes();              // the row's own is being decoded: there is one loader, and who begins another there takes it away from the row
bool navSlotBesideUnread(int slot);   // it is such a listing's
