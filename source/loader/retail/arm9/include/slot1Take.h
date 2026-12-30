#ifndef SLOT1TAKE_H
#define SLOT1TAKE_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The card in the slot -> SLOT1_FILE (slot1_file.h), the card left ready for its game. 0: done; else what is wrong. */
enum { SLOT1_OK, SLOT1_EMPTY, SLOT1_UNREAD, SLOT1_FILE_FAILED, SLOT1_NO_KEYS };
int slot1Take(bool dsi, const char* other);	/* dsi: with the DSi half of a card that has one, the card left in its DSi mode; other: SLOT1_OTHER */

#ifdef __cplusplus
}
#endif
#endif
