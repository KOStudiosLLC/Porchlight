#include "theme_pack.h"
#include "home_crc32.h"

#include <string.h>

/* 1 (default): thpk_open reads every package byte once and gets the whole-package
 * CRC and the section CRCs from that one walk. 0: the two separate walks the reader
 * always had, with the same fast CRC. Both give the same result for every input;
 * the host proof runs them side by side against the original reader. */
#ifndef THPK_ONE_PASS
#define THPK_ONE_PASS 1
#endif

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int range_ok(uint32_t offset, uint32_t length, uint32_t total) {
    return offset <= total && length <= total - offset;
}

/* What one walk over the package learned about its sections. */
typedef struct thpk_walk {
    uint32_t have;                              /* bit i: section_crc[i] is filled in */
    uint32_t section_crc[THPK_MAX_SECTIONS];
} thpk_walk_t;

static uint32_t data_crc(const uint8_t *bytes, uint32_t size) {
    return home_crc32_update(0xFFFFFFFFu, bytes, size) ^ 0xFFFFFFFFu;
}

#if THPK_ONE_PASS
/* The whole-package CRC, with the header's own CRC field (bytes 28..31) read as
 * zero, and every section CRC the walk can give for free.
 *
 * The walk goes through the package front to back exactly once. `pos` is the next
 * byte the whole-package CRC has not seen. A table entry whose data lies at or
 * after `pos` and inside the package is taken as one piece: its CRC is computed
 * from a fresh register (that is the section CRC the entry has to match) and
 * joined onto the whole-package register by home_crc32_append, which gives the
 * register that reading those bytes again would give. The bytes between pieces
 * (the rest of the header, the table of contents, padding, anything no entry
 * claims) go into the whole-package register directly.
 *
 * The table of contents is not trusted here: it is read before the whole-package
 * CRC is known. An entry that does not fit the walk (out of range, zero length,
 * out of order, overlapping an earlier piece, or reaching into the first 32 bytes)
 * is simply not taken; its bytes still reach the whole-package register as
 * in-between bytes, and if validation ever asks for its CRC, validate_section
 * computes it directly, as it always did. So the walk can neither read outside
 * the package nor change any result: it only decides which section CRCs are
 * already known. The caller has checked 64 <= size, count <= THPK_MAX_SECTIONS
 * and that the whole table of contents lies inside the package. */
static uint32_t package_walk(const uint8_t *bytes, uint32_t size, uint16_t count,
                             uint32_t toc_offset, thpk_walk_t *walk) {
    static const uint8_t zero[4] = {0, 0, 0, 0};
    uint32_t whole = 0xFFFFFFFFu, pos = 32, fresh;
    uint16_t i;
    whole = home_crc32_update(whole, bytes, 28);
    whole = home_crc32_update(whole, zero, 4);
    for (i = 0; i < count; ++i) {
        const uint8_t *e = bytes + toc_offset + (uint32_t)i * THPK_ENTRY_BYTES;
        const uint32_t offset = rd32(e + 8), length = rd32(e + 12);
        if (!length || offset < pos || !range_ok(offset, length, size)) continue;
        whole = home_crc32_update(whole, bytes + pos, offset - pos);
        fresh = home_crc32_update(0xFFFFFFFFu, bytes + offset, length);
        whole = home_crc32_append(whole, fresh, length);
        walk->section_crc[i] = fresh ^ 0xFFFFFFFFu;
        walk->have |= (uint32_t)1 << i;
        pos = offset + length;
    }
    whole = home_crc32_update(whole, bytes + pos, size - pos);
    return whole ^ 0xFFFFFFFFu;
}
#else
static uint32_t package_walk(const uint8_t *bytes, uint32_t size, uint16_t count,
                             uint32_t toc_offset, thpk_walk_t *walk) {
    static const uint8_t zero[4] = {0, 0, 0, 0};
    uint32_t crc = 0xFFFFFFFFu;
    (void)count; (void)toc_offset; (void)walk;
    crc = home_crc32_update(crc, bytes, 28);
    crc = home_crc32_update(crc, zero, 4);
    crc = home_crc32_update(crc, bytes + 32, size - 32);
    return crc ^ 0xFFFFFFFFu;
}
#endif

static const uint8_t *entry_at(const thpk_package_t *package, uint16_t index) {
    return package->bytes + package->toc_offset + (uint32_t)index * THPK_ENTRY_BYTES;
}

static thpk_status_t decode_entry(const thpk_package_t *package, uint16_t index,
                                  thpk_section_t *section) {
    const uint8_t *e;
    if (!package || !section || index >= package->section_count) return THPK_BAD_ARGUMENT;
    e = entry_at(package, index);
    memset(section, 0, sizeof(*section));
    section->type = rd16(e + 0);
    section->format = rd16(e + 2);
    section->id = rd16(e + 4);
    section->flags = rd16(e + 6);
    section->offset = rd32(e + 8);
    section->length = rd32(e + 12);
    section->decoded_length = rd32(e + 16);
    section->width = rd16(e + 20);
    section->height = rd16(e + 22);
    section->stride = rd16(e + 24);
    section->item_count = rd16(e + 26);
    section->crc32 = rd32(e + 28);
    memcpy(section->name, e + 32, 16);
    section->name[16] = 0;
    /* Do not form an out-of-object pointer from an untrusted offset. */
    section->data = section->offset <= package->size ? package->bytes + section->offset : NULL;
    return THPK_OK;
}

static thpk_status_t validate_font(const thpk_section_t *section) {
    const uint8_t *p = section->data;
    uint16_t tile_size, count, replacement, record_size;
    uint32_t required, i;
    uint16_t prior = 0;
    if (section->length < 16) return THPK_BAD_FORMAT;
    tile_size = rd16(p + 2);
    count = rd16(p + 4);
    replacement = rd16(p + 6);
    record_size = rd16(p + 8);
    if (!p[0] || !p[1] || p[0] > 32 || p[1] > 32) return THPK_BAD_FORMAT;
    if (!tile_size || tile_size > 128 ||
        tile_size < ((uint32_t)p[0] * p[1] + 3u) / 4u) return THPK_BAD_FORMAT;
    if (!count || count > THPK_MAX_GLYPHS || replacement >= count) return THPK_BAD_FORMAT;
    if (record_size != (uint16_t)(8u + tile_size)) return THPK_BAD_FORMAT;
    required = 16u + (uint32_t)count * record_size;
    if (required != section->length || section->item_count != count) return THPK_BAD_FORMAT;
    for (i = 0; i < count; ++i) {
        const uint8_t *r = p + 16u + i * record_size;
        const uint16_t cp = rd16(r);
        if ((i && cp <= prior) || r[2] > p[0] || r[3] > p[0] || r[4] > 64 || r[5])
            return THPK_BAD_FORMAT;
        prior = cp;
    }
    return THPK_OK;
}

/* `walk_crc` is this section's CRC when the package walk already has it, else NULL. */
static thpk_status_t validate_section(const thpk_package_t *package,
                                      const thpk_section_t *section,
                                      const uint32_t *walk_crc) {
    uint32_t expected;
    size_t name_len = 0;
    if (!section->type || !section->format || !section->length ||
        section->length > THPK_MAX_SECTION_BYTES) return THPK_BAD_SECTION;
    if ((section->offset & 3u) || section->offset < package->payload_offset ||
        !range_ok(section->offset, section->length, package->size)) return THPK_BAD_SECTION;
    while (name_len < 16 && section->name[name_len]) ++name_len;
    if (!name_len || name_len == 16) return THPK_BAD_SECTION;
    if ((walk_crc ? *walk_crc : data_crc(section->data, section->length)) != section->crc32)
        return THPK_BAD_CHECKSUM;

    switch (section->format) {
    case THPK_FORMAT_RGB15:
        if (section->type != THPK_SECTION_BACKGROUND || !section->width || !section->height ||
            section->width > 256 || section->height > 256 ||
            section->stride != (uint16_t)(section->width * 2u) || section->item_count != 1)
            return THPK_BAD_FORMAT;
        expected = (uint32_t)section->stride * section->height;
        if (section->length != expected || section->decoded_length != expected) return THPK_BAD_FORMAT;
        break;
    case THPK_FORMAT_INDEX4:
        if (section->type != THPK_SECTION_SPRITE || !section->width || !section->height ||
            section->width > 256 || section->height > 256 ||
            section->stride != (uint16_t)((section->width + 1u) / 2u) ||
            section->flags != THPK_FLAG_INDEX0_TRANSPARENT || section->item_count != 1)
            return THPK_BAD_FORMAT;
        expected = 32u + (uint32_t)section->stride * section->height;
        if (section->length != expected || section->decoded_length != expected) return THPK_BAD_FORMAT;
        break;
    case THPK_FORMAT_NFTR_SUBSET:
        if (section->type != THPK_SECTION_FONT || section->width || section->height ||
            section->stride || section->flags || section->decoded_length != section->length)
            return THPK_BAD_FORMAT;
        return validate_font(section);
    case THPK_FORMAT_JSON:
        if (section->type != THPK_SECTION_METADATA || section->length > 16384u ||
            section->width || section->height || section->stride || section->flags ||
            section->item_count != 1 || section->decoded_length != section->length ||
            section->data[section->length - 1] != '\n') return THPK_BAD_FORMAT;
        break;
    default:
        return THPK_BAD_FORMAT;
    }
    return THPK_OK;
}

thpk_status_t thpk_open(thpk_package_t *package, const void *data, size_t supplied_size) {
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t size, toc_offset, toc_bytes, payload_offset, expected_crc;
    uint16_t count, i, j;
    thpk_package_t parsed;
    thpk_section_t a, b;
    thpk_walk_t walk;
    if (!package || !bytes) return THPK_BAD_ARGUMENT;
    memset(package, 0, sizeof(*package));
    if (supplied_size < THPK_HEADER_BYTES || supplied_size > THPK_MAX_BYTES ||
        supplied_size > UINT32_MAX) return THPK_BAD_SIZE;
    if (memcmp(bytes, "THPK", 4) != 0) return THPK_BAD_MAGIC;
    if (rd16(bytes + 4) != THPK_VERSION) return THPK_BAD_VERSION;
    if (rd16(bytes + 6) != THPK_HEADER_BYTES || rd16(bytes + 14) != THPK_ENTRY_BYTES)
        return THPK_BAD_HEADER;
    size = rd32(bytes + 8);
    count = rd16(bytes + 12);
    toc_offset = rd32(bytes + 16);
    toc_bytes = rd32(bytes + 20);
    payload_offset = rd32(bytes + 24);
    expected_crc = rd32(bytes + 28);
    if (size != supplied_size || !count || count > THPK_MAX_SECTIONS) return THPK_BAD_SIZE;
    if (toc_offset != THPK_HEADER_BYTES || toc_bytes != (uint32_t)count * THPK_ENTRY_BYTES ||
        payload_offset != toc_offset + toc_bytes || (payload_offset & 3u) ||
        payload_offset > size) return THPK_BAD_HEADER;
    walk.have = 0;
    if (package_walk(bytes, size, count, toc_offset, &walk) != expected_crc) return THPK_BAD_CHECKSUM;

    parsed.bytes = bytes;
    parsed.size = size;
    parsed.section_count = count;
    parsed.toc_offset = toc_offset;
    parsed.payload_offset = payload_offset;
    memcpy(parsed.manifest_sha256, bytes + 32, 32);
    for (i = 0; i < 32; ++i)
        if (parsed.manifest_sha256[i]) break;
    if (i == 32) return THPK_BAD_HEADER;

    for (i = 0; i < count; ++i) {
        if (decode_entry(&parsed, i, &a) != THPK_OK) return THPK_BAD_SECTION;
        {
            thpk_status_t status = validate_section(&parsed, &a,
                (walk.have >> i) & 1u ? &walk.section_crc[i] : NULL);
            if (status != THPK_OK) return status;
        }
        for (j = 0; j < i; ++j) {
            if (decode_entry(&parsed, j, &b) != THPK_OK) return THPK_BAD_SECTION;
            if (a.type == b.type && a.id == b.id) return THPK_BAD_SECTION;
            if (a.offset < b.offset + b.length && b.offset < a.offset + a.length)
                return THPK_BAD_SECTION;
        }
    }
    *package = parsed;
    return THPK_OK;
}

thpk_status_t thpk_get_section(const thpk_package_t *package, uint16_t index,
                               thpk_section_t *section) {
    if (!package || !package->bytes || !section || index >= package->section_count)
        return THPK_BAD_ARGUMENT;
    return decode_entry(package, index, section);
}

thpk_status_t thpk_find_section(const thpk_package_t *package, uint16_t type,
                                uint16_t id, thpk_section_t *section) {
    uint16_t i;
    thpk_section_t candidate;
    if (!package || !package->bytes || !section) return THPK_BAD_ARGUMENT;
    for (i = 0; i < package->section_count; ++i) {
        if (decode_entry(package, i, &candidate) != THPK_OK) return THPK_BAD_SECTION;
        if (candidate.type == type && candidate.id == id) {
            *section = candidate;
            return THPK_OK;
        }
    }
    return THPK_NOT_FOUND;
}

thpk_status_t thpk_font_info(const thpk_section_t *section, thpk_font_info_t *font) {
    if (!section || !font || section->format != THPK_FORMAT_NFTR_SUBSET ||
        validate_font(section) != THPK_OK) return THPK_BAD_FORMAT;
    font->tile_width = section->data[0];
    font->tile_height = section->data[1];
    font->tile_size = rd16(section->data + 2);
    font->glyph_count = rd16(section->data + 4);
    font->replacement_index = rd16(section->data + 6);
    font->record_size = rd16(section->data + 8);
    return THPK_OK;
}

thpk_status_t thpk_font_glyph(const thpk_section_t *section, uint16_t codepoint,
                              const uint8_t **record, uint16_t *record_index) {
    thpk_font_info_t font;
    thpk_status_t status;
    uint16_t lo = 0, hi;
    if (!record || !record_index) return THPK_BAD_ARGUMENT;
    status = thpk_font_info(section, &font);
    if (status != THPK_OK) return status;
    hi = font.glyph_count;
    while (lo < hi) {
        uint16_t mid = (uint16_t)(lo + (hi - lo) / 2u);
        const uint8_t *r = section->data + 16u + (uint32_t)mid * font.record_size;
        uint16_t cp = rd16(r);
        if (cp < codepoint) lo = (uint16_t)(mid + 1u);
        else hi = mid;
    }
    if (lo >= font.glyph_count ||
        rd16(section->data + 16u + (uint32_t)lo * font.record_size) != codepoint)
        lo = font.replacement_index;
    *record = section->data + 16u + (uint32_t)lo * font.record_size;
    *record_index = lo;
    return THPK_OK;
}

const char *thpk_status_string(thpk_status_t status) {
    static const char *const names[] = {
        "ok", "bad argument", "bad magic", "bad version", "bad header",
        "bad size", "bad checksum", "bad section", "bad format", "not found"
    };
    return (unsigned)status < sizeof(names) / sizeof(names[0]) ? names[status] : "unknown";
}
