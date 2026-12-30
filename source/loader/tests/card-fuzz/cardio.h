#pragma once
// A card that fails: every call of the readers for a file goes through these (the target says
// "link: $CARDIO"). What the console's card library does otherwise than this machine's: a folder is no file, an empty file has
// no place (st_ino 0), fclose(NULL) is harmless, a file marked read-only cannot be opened for writing, some letters are not
// allowed in names.
#include "card.h"
namespace CardIo {
extern bool on;          // off: this machine's own calls
extern long readsGood;   // so many reads work, then every one fails; -1: all work
extern long readsBad;    // so many fail after that, then they work again; -1: all from there on
extern long writesGood;  // the same for writes
extern std::string unread, unwritten;   // the reads, the writes of the file with this name fail
extern long long room;   // bytes still free on the card; -1: enough
extern unsigned long reads, writes;   // done in this run
extern long long passed;              // bytes that were read
extern std::vector<std::string> gone; // what was removed or renamed away
extern std::string said;              // what stands on the screen
void start();            // a card without faults, counters at 0
}
