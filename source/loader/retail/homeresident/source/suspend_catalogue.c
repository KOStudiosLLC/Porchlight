#include "suspend_catalogue.h"
#include "home_crc32.h"

#include <string.h>

enum {
    H_VERSION = 4,
    H_HEADER_BYTES = 6,
    H_ENTRY_BYTES = 8,
    H_PAGE_ENTRIES = 10,
    H_ENTRY_COUNT = 12,
    H_INDEX_OFFSET = 16,
    H_INDEX_BYTES = 20,
    H_STRING_OFFSET = 24,
    H_STRING_BYTES = 28,
    H_TOTAL_BYTES = 32,
    H_DATA_CRC = 36,
    H_HEADER_CRC = 40,
    H_CATALOGUE_ID = 44,
    H_RESERVED = 52,
    E_PATH_OFFSET = 0,
    E_LABEL_OFFSET = 4,
    E_PATH_LENGTH = 8,
    E_LABEL_LENGTH = 10,
    E_GAME_ID = 12,
    E_IDENTITY = 16
};

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64(const uint8_t *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

static uint32_t crc32(const uint8_t *data, uint32_t length) {
    return ~home_crc32_update(0xFFFFFFFFu, data, length);
}

static int bounded(uint32_t offset, uint32_t length, uint32_t begin, uint32_t end) {
    return begin <= end && offset >= begin && offset <= end && length <= end - offset;
}

static shc_status_t read_exact(const shc_catalogue_t *c, uint32_t offset,
                               void *destination, uint32_t length) {
    if (!c || !c->read_at || !destination) return SHC_ERR_ARGUMENT;
    if (!bounded(offset, length, 0, c->file_bytes)) return SHC_ERR_TRUNCATED;
    return c->read_at(c->context, offset, destination, length) == 0 ? SHC_OK : SHC_ERR_READ;
}

static int valid_game_id(const uint8_t id[4]) {
    unsigned i;
    for (i = 0; i < 4; ++i)
        if (!((id[i] >= 'A' && id[i] <= 'Z') || (id[i] >= '0' && id[i] <= '9')))
            return 0;
    return 1;
}

static shc_status_t utf8(const uint8_t *text, uint32_t length, uint32_t max_points,
                         int reject_path_controls) {
    uint32_t i = 0, points = 0;
    while (i < length) {
        uint32_t cp, need, j;
        const uint8_t first = text[i];
        if (first == 0) return SHC_ERR_TEXT;
        if (first < 0x80) { cp = first; need = 1; }
        else if (first >= 0xC2 && first <= 0xDF) { cp = first & 0x1Fu; need = 2; }
        else if (first >= 0xE0 && first <= 0xEF) { cp = first & 0x0Fu; need = 3; }
        else if (first >= 0xF0 && first <= 0xF4) { cp = first & 0x07u; need = 4; }
        else return SHC_ERR_TEXT;
        if (need > length - i) return SHC_ERR_TEXT;
        for (j = 1; j < need; ++j) {
            if ((text[i + j] & 0xC0u) != 0x80u) return SHC_ERR_TEXT;
            cp = (cp << 6) | (text[i + j] & 0x3Fu);
        }
        if ((need == 3 && cp < 0x800) || (need == 4 && cp < 0x10000) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return SHC_ERR_TEXT;
        if (cp < 0x20 || cp == 0x7F || (reject_path_controls && cp == '\\'))
            return SHC_ERR_TEXT;
        ++points;
        if (points > max_points) return SHC_ERR_TEXT;
        i += need;
    }
    return points ? SHC_OK : SHC_ERR_TEXT;
}

static uint64_t identity(const uint8_t game_id[4], const uint8_t *path, uint32_t length) {
    uint64_t hash = UINT64_C(14695981039346656037);
    uint32_t i;
    for (i = 0; i < 4; ++i) { hash ^= game_id[i]; hash *= UINT64_C(1099511628211); }
    hash *= UINT64_C(1099511628211); /* the zero separator */
    for (i = 0; i < length; ++i) { hash ^= path[i]; hash *= UINT64_C(1099511628211); }
    return hash;
}

static shc_status_t record(const shc_catalogue_t *c, uint32_t index, uint8_t out[SHC_ENTRY_BYTES]) {
    uint32_t relative;
    if (!c || !out) return SHC_ERR_ARGUMENT;
    if (index >= c->entry_count) return SHC_ERR_RANGE;
    if (index > (UINT32_MAX - c->index_offset) / SHC_ENTRY_BYTES) return SHC_ERR_RANGE;
    relative = index * SHC_ENTRY_BYTES;
    return read_exact(c, c->index_offset + relative, out, SHC_ENTRY_BYTES);
}

static shc_status_t record_sane(const shc_catalogue_t *c, const uint8_t entry[SHC_ENTRY_BYTES]) {
    const uint32_t path_offset = rd32(entry + E_PATH_OFFSET);
    const uint32_t label_offset = rd32(entry + E_LABEL_OFFSET);
    const uint32_t path_length = rd16(entry + E_PATH_LENGTH);
    const uint32_t label_length = rd16(entry + E_LABEL_LENGTH);
    if (!valid_game_id(entry + E_GAME_ID) || rd64(entry + E_IDENTITY) == 0) return SHC_ERR_FORMAT;
    if (path_length == 0 || path_length >= SHC_PATH_BYTES ||
        label_length == 0 || label_length >= SHC_LABEL_BYTES) return SHC_ERR_RANGE;
    if (!bounded(path_offset, path_length, 0, c->string_bytes) ||
        !bounded(label_offset, label_length, 0, c->string_bytes)) return SHC_ERR_RANGE;
    return SHC_OK;
}

shc_status_t shc_open(shc_catalogue_t *c, shc_read_at_fn read_at,
                      void *context, uint32_t file_bytes) {
    uint8_t header[SHC_HEADER_BYTES], copy[SHC_HEADER_BYTES];
    uint8_t scratch[SHC_CRC_SCRATCH_BYTES];
    uint32_t entry_count, index_offset, index_bytes, string_offset, string_bytes;
    uint32_t total_bytes, data_crc, expected_header_crc, at, crc, chunk, i;
    shc_catalogue_t input;
    if (!c || !read_at) return SHC_ERR_ARGUMENT;
    memset(c, 0, sizeof(*c));
    if (file_bytes < SHC_HEADER_BYTES) return SHC_ERR_TRUNCATED;
    if (file_bytes > SHC_MAX_FILE_BYTES) return SHC_ERR_RANGE;
    memset(&input, 0, sizeof(input));
    input.read_at = read_at; input.context = context; input.file_bytes = file_bytes;
    if (read_exact(&input, 0, header, sizeof(header)) != SHC_OK) return SHC_ERR_READ;
    if (memcmp(header, "SHC1", 4) != 0 || rd16(header + H_VERSION) != SHC_VERSION ||
        rd16(header + H_HEADER_BYTES) != SHC_HEADER_BYTES ||
        rd16(header + H_ENTRY_BYTES) != SHC_ENTRY_BYTES ||
        rd16(header + H_PAGE_ENTRIES) != SHC_PAGE_ENTRIES) return SHC_ERR_FORMAT;
    for (i = H_RESERVED; i < SHC_HEADER_BYTES; ++i) if (header[i] != 0) return SHC_ERR_FORMAT;
    entry_count = rd32(header + H_ENTRY_COUNT);
    index_offset = rd32(header + H_INDEX_OFFSET);
    index_bytes = rd32(header + H_INDEX_BYTES);
    string_offset = rd32(header + H_STRING_OFFSET);
    string_bytes = rd32(header + H_STRING_BYTES);
    total_bytes = rd32(header + H_TOTAL_BYTES);
    data_crc = rd32(header + H_DATA_CRC);
    expected_header_crc = rd32(header + H_HEADER_CRC);
    if (entry_count > SHC_MAX_ENTRIES || string_bytes > SHC_MAX_STRING_BYTES ||
        index_offset != SHC_HEADER_BYTES || index_bytes != entry_count * SHC_ENTRY_BYTES ||
        string_offset != index_offset + index_bytes || total_bytes != file_bytes ||
        string_bytes != total_bytes - string_offset) return SHC_ERR_RANGE;
    memcpy(copy, header, sizeof(copy));
    memset(copy + H_HEADER_CRC, 0, 4);
    if (crc32(copy, sizeof(copy)) != expected_header_crc) return SHC_ERR_CRC;
    crc = 0xFFFFFFFFu;
    at = index_offset;
    while (at < total_bytes) {
        chunk = total_bytes - at;
        if (chunk > sizeof(scratch)) chunk = sizeof(scratch);
        if (input.read_at(context, at, scratch, chunk) != 0) return SHC_ERR_READ;
        crc = home_crc32_update(crc, scratch, chunk);
        at += chunk;
    }
    if (~crc != data_crc) return SHC_ERR_CRC;
    c->read_at = read_at;
    c->context = context;
    c->file_bytes = file_bytes;
    c->entry_count = entry_count;
    c->index_offset = index_offset;
    c->string_offset = string_offset;
    c->string_bytes = string_bytes;
    c->catalogue_id = rd64(header + H_CATALOGUE_ID);
    return SHC_OK;
}

uint32_t shc_page_count(const shc_catalogue_t *c) {
    return c ? (c->entry_count + SHC_PAGE_ENTRIES - 1) / SHC_PAGE_ENTRIES : 0;
}

shc_status_t shc_read_page(const shc_catalogue_t *c, uint32_t page_index, shc_page_t *page) {
    uint8_t entry[SHC_ENTRY_BYTES];
    uint32_t first, count, i, length, offset;
    shc_status_t status;
    if (!c || !page) return SHC_ERR_ARGUMENT;
    memset(page, 0, sizeof(*page));
    if (page_index >= shc_page_count(c)) return SHC_ERR_RANGE;
    first = page_index * SHC_PAGE_ENTRIES;
    count = c->entry_count - first;
    if (count > SHC_PAGE_ENTRIES) count = SHC_PAGE_ENTRIES;
    page->page_index = page_index;
    page->page_count = shc_page_count(c);
    page->item_count = count;
    for (i = 0; i < count; ++i) {
        shc_page_item_t *item = &page->items[i];
        status = record(c, first + i, entry);
        if (status != SHC_OK) return status;
        status = record_sane(c, entry);
        if (status != SHC_OK) return status;
        length = rd16(entry + E_LABEL_LENGTH);
        offset = rd32(entry + E_LABEL_OFFSET);
        status = read_exact(c, c->string_offset + offset, item->label, length);
        if (status != SHC_OK) return status;
        status = utf8((const uint8_t *)item->label, length, SHC_LABEL_CODEPOINTS, 0);
        if (status != SHC_OK) return status;
        item->label[length] = 0;
        memcpy(item->game_id, entry + E_GAME_ID, 4);
        item->game_id[4] = 0;
        item->identity = rd64(entry + E_IDENTITY);
        item->catalogue_index = first + i;
    }
    return SHC_OK;
}

static shc_status_t valid_path(const uint8_t *path, uint32_t length) {
    uint32_t i = 0, segment = 0, segment_start = 0;
    shc_status_t status = utf8(path, length, UINT32_MAX, 1);
    if (status != SHC_OK) return status;
    if (length < 10 || memcmp(path, "roms/", 5) != 0 || path[length - 4] != '.' ||
        !((path[length - 3] | 0x20) == 'n' && (path[length - 2] | 0x20) == 'd' &&
          (path[length - 1] | 0x20) == 's')) return SHC_ERR_PATH;
    if (path[0] == '/' || path[length - 1] == '/') return SHC_ERR_PATH;
    while (i <= length) {
        if (i == length || path[i] == '/') {
            segment = i - segment_start;
            if (segment == 0 || (segment == 1 && path[segment_start] == '.') ||
                (segment == 2 && path[segment_start] == '.' && path[segment_start + 1] == '.'))
                return SHC_ERR_PATH;
            segment_start = i + 1;
        } else if (path[i] == ':' || path[i] == '\\') return SHC_ERR_PATH;
        ++i;
    }
    return SHC_OK;
}

shc_status_t shc_read_path(const shc_catalogue_t *c, uint32_t index,
                           char path[SHC_PATH_BYTES]) {
    uint8_t entry[SHC_ENTRY_BYTES];
    uint32_t length, offset;
    shc_status_t status;
    if (!path) return SHC_ERR_ARGUMENT;
    path[0] = 0;
    status = record(c, index, entry);
    if (status != SHC_OK) return status;
    status = record_sane(c, entry);
    if (status != SHC_OK) return status;
    length = rd16(entry + E_PATH_LENGTH);
    offset = rd32(entry + E_PATH_OFFSET);
    status = read_exact(c, c->string_offset + offset, path, length);
    if (status != SHC_OK) return status;
    status = valid_path((const uint8_t *)path, length);
    if (status != SHC_OK) { path[0] = 0; return status; }
    path[length] = 0;
    if (identity(entry + E_GAME_ID, (const uint8_t *)path, length) != rd64(entry + E_IDENTITY)) {
        path[0] = 0;
        return SHC_ERR_IDENTITY;
    }
    return SHC_OK;
}

const char *shc_status_string(shc_status_t status) {
    switch (status) {
        case SHC_OK: return "ok";
        case SHC_ERR_ARGUMENT: return "argument";
        case SHC_ERR_READ: return "read";
        case SHC_ERR_TRUNCATED: return "truncated";
        case SHC_ERR_FORMAT: return "format";
        case SHC_ERR_CRC: return "crc";
        case SHC_ERR_RANGE: return "range";
        case SHC_ERR_TEXT: return "text";
        case SHC_ERR_PATH: return "path";
        case SHC_ERR_IDENTITY: return "identity";
    }
    return "unknown";
}
