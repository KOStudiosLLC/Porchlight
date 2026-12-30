#ifndef HOME_CATALOGUE_CLIENT_H
#define HOME_CATALOGUE_CLIENT_H
#include <stdint.h>
#include <stdbool.h>
#define HOME_CATALOGUE_PENDING (-1)
/* Call only after ARM7 has consumed REDY. While pending, do not send another
 * mailbox command, leave the IGM, or change the metadata's shared cache line.
 * There is no unsafe timeout that lets Resume race an outstanding SD read. */
bool homeCatalogueReadStart(uint32_t offset, uint16_t length);
int homeCatalogueReadPoll(void *destination, uint16_t capacity, uint16_t *copied);
void homeCatalogueProbe(void);
#endif
