#ifndef SUSPEND_HOME_THEME_PACK_H
#define SUSPEND_HOME_THEME_PACK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define THPK_VERSION 1u
#define THPK_HEADER_BYTES 64u
#define THPK_ENTRY_BYTES 48u
#define THPK_MAX_BYTES (768u * 1024u)
#define THPK_MAX_SECTIONS 32u
#define THPK_MAX_SECTION_BYTES (128u * 1024u)
#define THPK_MAX_GLYPHS 256u

enum {
    THPK_SECTION_BACKGROUND = 1,
    THPK_SECTION_SPRITE = 2,
    THPK_SECTION_FONT = 3,
    THPK_SECTION_METADATA = 4
};

enum {
    THPK_FORMAT_RGB15 = 1,
    THPK_FORMAT_INDEX4 = 2,
    THPK_FORMAT_NFTR_SUBSET = 3,
    THPK_FORMAT_JSON = 4
};

enum { THPK_FLAG_INDEX0_TRANSPARENT = 1u };

enum {
    THPK_BACKGROUND_TOP = 0,
    THPK_BACKGROUND_BOTTOM = 1,
    THPK_BACKGROUND_BOTTOM_BUBBLE = 2,
    THPK_BACKGROUND_BOTTOM_MOVING = 3
};

enum {
    THPK_SPRITE_BOX = 0,
    THPK_SPRITE_START_BORDER = 1,
    THPK_SPRITE_START_TEXT = 2,
    THPK_SPRITE_SMALL_CART = 3,
    THPK_SPRITE_FOLDER = 4,
    THPK_SPRITE_MOVING_ARROW = 5,
    THPK_SPRITE_BUBBLE = 6,
    THPK_SPRITE_BIPS = 7
};

typedef enum thpk_status {
    THPK_OK = 0,
    THPK_BAD_ARGUMENT,
    THPK_BAD_MAGIC,
    THPK_BAD_VERSION,
    THPK_BAD_HEADER,
    THPK_BAD_SIZE,
    THPK_BAD_CHECKSUM,
    THPK_BAD_SECTION,
    THPK_BAD_FORMAT,
    THPK_NOT_FOUND
} thpk_status_t;

typedef struct thpk_package {
    const uint8_t *bytes;
    uint32_t size;
    uint16_t section_count;
    uint32_t toc_offset;
    uint32_t payload_offset;
    uint8_t manifest_sha256[32];
} thpk_package_t;

typedef struct thpk_section {
    uint16_t type;
    uint16_t format;
    uint16_t id;
    uint16_t flags;
    uint32_t offset;
    uint32_t length;
    uint32_t decoded_length;
    uint16_t width;
    uint16_t height;
    uint16_t stride;
    uint16_t item_count;
    uint32_t crc32;
    char name[17];
    const uint8_t *data;
} thpk_section_t;

typedef struct thpk_font_info {
    uint8_t tile_width;
    uint8_t tile_height;
    uint16_t tile_size;
    uint16_t glyph_count;
    uint16_t replacement_index;
    uint16_t record_size;
} thpk_font_info_t;

/* Opens an already-resident package. It allocates nothing and performs no I/O. */
thpk_status_t thpk_open(thpk_package_t *package, const void *bytes, size_t size);
thpk_status_t thpk_get_section(const thpk_package_t *package, uint16_t index,
                               thpk_section_t *section);
thpk_status_t thpk_find_section(const thpk_package_t *package, uint16_t type,
                                uint16_t id, thpk_section_t *section);
thpk_status_t thpk_font_info(const thpk_section_t *section, thpk_font_info_t *font);
thpk_status_t thpk_font_glyph(const thpk_section_t *section, uint16_t codepoint,
                              const uint8_t **record, uint16_t *record_index);
const char *thpk_status_string(thpk_status_t status);

#ifdef __cplusplus
}
#endif

#endif
