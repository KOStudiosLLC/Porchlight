#pragma once
#include <string>

// Explicit original-art inspection owns the whole top screen until dismissed.
bool gameCoverActive();
void gameCoverPath(char *path, size_t size, const std::string &id, bool back);      // where a side's scan lies: in English, if there is one
void gameCoverTakes(bool);                     // with a page of its own below (pages/coverAbove.cpp)
void gameCoverMemoryReport(void *output);
// The sides of a game's cover the card has an original scan of: 1 the front, 2 the back. A side without one gets no page.
unsigned gameCoverSides(const std::string &id);
void gameCoverInspect(const std::string &id, bool back, unsigned sides);

// `words` writes the booklet's own sheet: it is asked for again on the way back when the reader has had to say something on that sheet.
struct GameManualWords { void (*write)(void *of); void *of; void (*under)() = nullptr; };      // under: writes what stands below the booklet when no sheet comes over it
unsigned gameManualPages(const std::string &id);   // how many pages the manual has, as the case finds it; 0: there is none. It asks the card
void gameManualInspect(const std::string &id, unsigned pages, GameManualWords words);
void gameManualVBlank(bool first);             // the page on the lower screen, in the vertical blank: before the picture above is copied, and after
bool gameManualTurns();                        // in the vertical blank: a leaf goes over that page in this one,
void gameManualBeside(int to);                 // down to this row, beside the copy of the picture above
void gameManualAhead(const std::string &id);   // a small step of what reading will need, while the booklet is in the hand; no name: it is not

// The manual's two page-turn pictures are taken only where room stays in the heap (gameCover.cpp, at its end).
#ifndef HOME_GUEST
bool gameCoverPageTurnRoom();            // asks, and keeps the answer
extern bool gameCoverTurnRoomAnswer;
#define GAME_COVER_TURN_ROOM(pages) ((pages) && gameCoverPageTurnRoom())
#define GAME_COVER_TURN_ROOM_AGAIN(pages) ((pages) && gameCoverTurnRoomAnswer)
#endif   // Home: ReaderRoom, gameCover.cpp
