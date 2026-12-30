#ifndef HGH_HIO_H
#define HGH_HIO_H
#include <stdint.h>
void hp(const char *fmt, ...);                 /* one no$gba print; end lines with \n */
void crc_init(void);
uint32_t crc32_update(uint32_t crc, const volatile void *p, uint32_t n);   /* zlib crc32() */
uint32_t crc32_words(const volatile uint32_t *p, uint32_t words);           /* same, word reads */
void dcache_clean_invalidate_all(void);
#endif
