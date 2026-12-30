/*
 * homeSettingsRecord.h - fixed-size per-game Home settings record codec.
 *
 * Pure, freestanding C99: stdint.h/stddef.h only, no allocations, no library
 * calls, no filesystem, no struct casts, no unaligned or host-endian reads.
 * All multi-byte fields are little-endian on the wire by explicit byte ops.
 *
 * Record layout (512 bytes fixed):
 *   [  0..   3] uint32 LE magic  0x31534748 ("HGS1")
 *   [  4..   7] uint32 LE generation   (valid: 1..0xFFFFFFFE)
 *   [  8..  11] uint32 LE valid-fields mask (nonzero, low 29 bits only)
 *   [ 12..  15] uint32 LE CRC32 (IEEE/zlib poly 0xEDB88320 reflected) over
 *               all 512 bytes with the CRC word itself treated as zero
 *   [ 16.. 271] 256-byte key field: raw key bytes 1..255, NUL-terminated,
 *               zero-padded to 256
 *   [272.. 387] 29 x int32 LE values
 *   [388.. 511] reserved, all zero
 */
#ifndef HGS_HOME_SETTINGS_RECORD_H
#define HGS_HOME_SETTINGS_RECORD_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HGS_RECORD_SIZE   512u
#define HGS_MAGIC         0x31534748u
#define HGS_OFF_GEN       4u
#define HGS_OFF_MASK      8u
#define HGS_OFF_CRC       12u
#define HGS_OFF_KEY       16u
#define HGS_KEY_FIELD_LEN 256u
#define HGS_OFF_VALUES    272u
#define HGS_NUM_VALUES    29u
#define HGS_OFF_RESERVED  388u
#define HGS_GEN_MAX       0xFFFFFFFEu
#define HGS_MASK_BITS     0x1FFFFFFFu /* low 29 bits */

/* IEEE/zlib CRC-32 (reflected, init 0xFFFFFFFF, final invert). */
static inline uint32_t hgsCrc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    unsigned b;
    if (!data) { return 0u; }
    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (b = 0; b < 8u; b++) {
            uint32_t neg = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & neg);
        }
    }
    return ~crc;
}

/* CRC over the whole record with the stored CRC word treated as zero. */
static inline uint32_t hgsRecordCrc(const uint8_t *r)
{
    uint32_t crc = 0xFFFFFFFFu;
    unsigned i;
    unsigned b;
    for (i = 0; i < HGS_RECORD_SIZE; i++) {
        uint8_t byte = (i >= HGS_OFF_CRC && i < HGS_OFF_CRC + 4u)
                     ? (uint8_t)0 : r[i];
        crc ^= (uint32_t)byte;
        for (b = 0; b < 8u; b++) {
            uint32_t neg = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & neg);
        }
    }
    return ~crc;
}

static inline void hgsPutU32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline uint32_t hgsGetU32(const uint8_t *p)
{
    return ((uint32_t)p[0])
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static inline void hgsPutI32(uint8_t *p, int32_t v)
{
    /* Negative-to-unsigned conversion is modular and well defined in C99. */
    hgsPutU32(p, (uint32_t)v);
}

static inline int32_t hgsGetI32(const uint8_t *p)
{
    uint32_t u = hgsGetU32(p);
    if (u <= 0x7FFFFFFFu) { return (int32_t)u; }
    /* Portable two's-complement reconstruction, no impl-defined cast. */
    return (int32_t)(u - 0x80000000u) - 2147483647 - 1;
}

/* Accept a C-string key: 1..255 raw bytes, NUL-terminated, no ASCII control
 * (0..31, 127), no '/', '\\', ':', and not exactly "." or "..". */
static inline int hgsKeyOk(const char *key)
{
    unsigned i = 0u;
    if (!key) { return 0; }
    while (i < 256u && key[i] != 0) {
        unsigned char c = (unsigned char)key[i];
        if (c < 32u || c == 127u) { return 0; }
        if (c == '/' || c == '\\' || c == ':') { return 0; }
        i++;
    }
    if (i >= 256u) { return 0; } /* no NUL within 255 bytes => too long */
    if (i == 1u && key[0] == '.') { return 0; }
    if (i == 2u && key[0] == '.' && key[1] == '.') { return 0; }
    return 1;
}

/* Validate the 256-byte key field inside a record, incl. zero padding. */
static inline int hgsKeyFieldOk(const uint8_t *r)
{
    const uint8_t *f = r + HGS_OFF_KEY;
    int len = -1;
    unsigned i;
    for (i = 0u; i < HGS_KEY_FIELD_LEN; i++) {
        uint8_t c = f[i];
        if (c == 0u) { len = (int)i; break; }
        if (c < 32u || c == 127u) { return 0; }
        if (c == '/' || c == '\\' || c == ':') { return 0; }
    }
    if (len < 0) { return 0; }                 /* missing NUL */
    if (len == 0) { return 0; }                /* empty key */
    if (len == 1 && f[0] == (uint8_t)'.') { return 0; }
    if (len == 2 && f[0] == (uint8_t)'.' && f[1] == (uint8_t)'.') { return 0; }
    for (i = (unsigned)len + 1u; i < HGS_KEY_FIELD_LEN; i++) {
        if (f[i] != 0u) { return 0; }          /* padding must be zero */
    }
    return 1;
}

/* Per-index value ranges. Indices 0..16 explicit, 17..28 are [0,11]. */
static inline int hgsValueInRange(unsigned i, int32_t v)
{
    int32_t lo, hi;
    if (i >= 17u) { lo = 0; hi = 11; }
    else {
        switch (i) {
            case 0u:  lo = 0;  hi = 1;  break;
            case 1u:  lo = -1; hi = 2;  break;
            case 2u:  lo = -1; hi = 1;  break;
            case 3u:  lo = -2; hi = 7;  break;
            case 4u:  lo = -2; hi = 5;  break;
            case 5u:  lo = 0;  hi = 9;  break;
            case 6u:  lo = -1; hi = 9;  break;
            case 15u: lo = -1; hi = 2;  break;
            default:  lo = -1; hi = 1;  break; /* 2,7,8,9,10,11,12,13,14,16 */
        }
    }
    return (v >= lo && v <= hi);
}

static inline int hgsGenerationOk(uint32_t gen)
{
    return (gen != 0u && gen <= HGS_GEN_MAX);
}

static inline int hgsMaskOk(uint32_t mask)
{
    return (mask != 0u && (mask & ~HGS_MASK_BITS) == 0u);
}

/* Build a record. Returns 1 on success, 0 on failure; on failure (and when
 * `out` is non-NULL) the output is left all zero. */
static inline int hgsRecordBuild(uint8_t out[HGS_RECORD_SIZE],
                                 const char *key,
                                 uint32_t generation,
                                 uint32_t mask,
                                 const int32_t values[HGS_NUM_VALUES])
{
    unsigned i;
    if (!out) { return 0; }
    for (i = 0u; i < HGS_RECORD_SIZE; i++) { out[i] = 0u; }
    if (!hgsKeyOk(key)) { return 0; }
    if (!values) { return 0; }
    if (!hgsGenerationOk(generation)) { return 0; }
    if (!hgsMaskOk(mask)) { return 0; }
    for (i = 0u; i < HGS_NUM_VALUES; i++) {
        if (mask & (1u << i)) {
            if (!hgsValueInRange(i, values[i])) { return 0; }
        } else if (values[i] != 0) {
            return 0; /* unmasked values must be zero */
        }
    }
    hgsPutU32(out + 0u, HGS_MAGIC);
    hgsPutU32(out + HGS_OFF_GEN, generation);
    hgsPutU32(out + HGS_OFF_MASK, mask);
    for (i = 0u; key[i] != 0; i++) { out[HGS_OFF_KEY + i] = (uint8_t)key[i]; }
    /* NUL + padding + reserved already zero from the initial wipe. */
    for (i = 0u; i < HGS_NUM_VALUES; i++) {
        hgsPutI32(out + HGS_OFF_VALUES + 4u * i, values[i]);
    }
    hgsPutU32(out + HGS_OFF_CRC, hgsRecordCrc(out));
    return 1;
}

static inline int hgsRecordValid(const uint8_t r[HGS_RECORD_SIZE])
{
    unsigned i;
    uint32_t gen, mask;
    if (!r) { return 0; }
    if (hgsGetU32(r) != HGS_MAGIC) { return 0; }
    gen = hgsGetU32(r + HGS_OFF_GEN);
    if (!hgsGenerationOk(gen)) { return 0; }
    mask = hgsGetU32(r + HGS_OFF_MASK);
    if (!hgsMaskOk(mask)) { return 0; }
    if (hgsGetU32(r + HGS_OFF_CRC) != hgsRecordCrc(r)) { return 0; }
    if (!hgsKeyFieldOk(r)) { return 0; }
    for (i = 0u; i < HGS_NUM_VALUES; i++) {
        int32_t v = hgsGetI32(r + HGS_OFF_VALUES + 4u * i);
        if (mask & (1u << i)) {
            if (!hgsValueInRange(i, v)) { return 0; }
        } else if (v != 0) {
            return 0;
        }
    }
    for (i = HGS_OFF_RESERVED; i < HGS_RECORD_SIZE; i++) {
        if (r[i] != 0u) { return 0; }
    }
    return 1;
}

/* 1 iff record is valid, key is a valid key string, and the stored key
 * equals `key`. 0 for invalid record or invalid/NULL key. */
static inline int hgsRecordKeyEq(const uint8_t r[HGS_RECORD_SIZE],
                                 const char *key)
{
    unsigned i;
    if (!hgsRecordValid(r)) { return 0; }
    if (!hgsKeyOk(key)) { return 0; }
    for (i = 0u; ; i++) {
        if (r[HGS_OFF_KEY + i] != (uint8_t)key[i]) { return 0; }
        if (key[i] == 0) { return 1; }
    }
}

/* Raw getters; they do not imply validity. */
static inline uint32_t hgsRecordGeneration(const uint8_t r[HGS_RECORD_SIZE])
{
    return r ? hgsGetU32(r + HGS_OFF_GEN) : 0u;
}

static inline uint32_t hgsRecordMask(const uint8_t r[HGS_RECORD_SIZE])
{
    return r ? hgsGetU32(r + HGS_OFF_MASK) : 0u;
}

static inline int32_t hgsRecordValue(const uint8_t r[HGS_RECORD_SIZE],
                                     unsigned index)
{
    if (!r || index >= HGS_NUM_VALUES) { return 0; }
    return hgsGetI32(r + HGS_OFF_VALUES + 4u * index);
}

/* Arbitrate two slot contents. -1: neither valid. 0/1: newest valid
 * generation. -2: both valid but different keys, or same generation with
 * unequal bytes. Identical records choose 0. */
static inline int hgsRecordChoose(const uint8_t a[HGS_RECORD_SIZE],
                                  const uint8_t b[HGS_RECORD_SIZE])
{
    int va, vb;
    uint32_t ga, gb;
    unsigned i;
    va = hgsRecordValid(a);
    vb = hgsRecordValid(b);
    if (!va && !vb) { return -1; }
    if (va && !vb) { return 0; }
    if (!va && vb) { return 1; }
    for (i = HGS_OFF_KEY; i < HGS_OFF_KEY + HGS_KEY_FIELD_LEN; i++) {
        if (a[i] != b[i]) { return -2; } /* different keys */
    }
    ga = hgsGetU32(a + HGS_OFF_GEN);
    gb = hgsGetU32(b + HGS_OFF_GEN);
    if (ga > gb) { return 0; }
    if (gb > ga) { return 1; }
    for (i = 0u; i < HGS_RECORD_SIZE; i++) {
        if (a[i] != b[i]) { return -2; } /* same gen, unequal bytes */
    }
    return 0; /* identical */
}

#ifdef __cplusplus
}
#endif

#endif /* HGS_HOME_SETTINGS_RECORD_H */
