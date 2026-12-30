/* hio.c - no$gba debug prints (0x04FFFA10, raw string) and CRC-32 (zlib). */
#include <stdarg.h>
#include "hio.h"

static char pbuf[320];

static char *putnum(char *o, char *end, uint32_t v, int base, int width, char pad, int neg)
{
    char tmp[12];
    int n = 0;
    do {
        uint32_t d = v % (uint32_t)base;
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v /= (uint32_t)base;
    } while (v);
    if (neg) tmp[n++] = '-';
    while (n < width && o < end) { *o++ = pad; width--; }
    while (n && o < end) *o++ = tmp[--n];
    return o;
}

void hp(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *o = pbuf, *end = pbuf + sizeof(pbuf) - 1;
    for (; *fmt && o < end; fmt++) {
        if (*fmt != '%') { *o++ = *fmt; continue; }
        fmt++;
        char pad = ' ';
        int width = 0;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        switch (*fmt) {
        case 's': { const char *s = va_arg(ap, const char *); while (*s && o < end) *o++ = *s++; break; }
        case 'c': *o++ = (char)va_arg(ap, int); break;
        case 'u': o = putnum(o, end, va_arg(ap, uint32_t), 10, width, pad, 0); break;
        case 'd': { int32_t v = va_arg(ap, int32_t); o = putnum(o, end, v < 0 ? (uint32_t)-v : (uint32_t)v, 10, width, pad, v < 0); break; }
        case 'x': o = putnum(o, end, va_arg(ap, uint32_t), 16, width, pad, 0); break;
        case '%': *o++ = '%'; break;
        default: *o++ = '?'; break;
        }
    }
    *o = 0;
    va_end(ap);
    /* the emulator reads the string straight from RAM: write the buffer back */
    dcache_clean_invalidate_all();
    *(volatile uint32_t *)0x04FFFA10 = (uint32_t)pbuf;
}

static uint32_t crcTable[256];

void crc_init(void)
{
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crcTable[i] = c;
    }
}

uint32_t crc32_update(uint32_t crc, const volatile void *p, uint32_t n)
{
    const volatile uint8_t *b = (const volatile uint8_t *)p;
    crc = ~crc;
    while (n--)
        crc = crcTable[(crc ^ *b++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

uint32_t crc32_words(const volatile uint32_t *p, uint32_t words)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (words--) {
        uint32_t w = *p++;
        for (int k = 0; k < 4; k++, w >>= 8)
            crc = crcTable[(crc ^ w) & 0xFF] ^ (crc >> 8);
    }
    return ~crc;
}

/* the compiler may call these for struct copies */
void *memcpy(void *d, const void *s, unsigned int n)
{
    uint8_t *o = d;
    const uint8_t *i = s;
    while (n--) *o++ = *i++;
    return d;
}

void *memset(void *d, int c, unsigned int n)
{
    uint8_t *o = d;
    while (n--) *o++ = (uint8_t)c;
    return d;
}
