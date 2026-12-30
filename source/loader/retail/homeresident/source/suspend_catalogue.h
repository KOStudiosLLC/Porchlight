#ifndef SUSPEND_CATALOGUE_H
#define SUSPEND_CATALOGUE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHC_VERSION 1u
#define SHC_HEADER_BYTES 64u
#define SHC_ENTRY_BYTES 24u
#define SHC_PAGE_ENTRIES 8u
#define SHC_MAX_ENTRIES 4096u
#define SHC_MAX_STRING_BYTES (2u * 1024u * 1024u)
#define SHC_MAX_FILE_BYTES (SHC_HEADER_BYTES + SHC_MAX_ENTRIES * SHC_ENTRY_BYTES + SHC_MAX_STRING_BYTES)
#define SHC_PATH_BYTES 512u
#define SHC_LABEL_BYTES 128u
#define SHC_LABEL_CODEPOINTS 31u
#define SHC_CRC_SCRATCH_BYTES 128u
#define SHC_BROWSE_ALL_LABEL "Browse All"

typedef enum shc_status {
    SHC_OK = 0,
    SHC_ERR_ARGUMENT = -1,
    SHC_ERR_READ = -2,
    SHC_ERR_TRUNCATED = -3,
    SHC_ERR_FORMAT = -4,
    SHC_ERR_CRC = -5,
    SHC_ERR_RANGE = -6,
    SHC_ERR_TEXT = -7,
    SHC_ERR_PATH = -8,
    SHC_ERR_IDENTITY = -9
} shc_status_t;

/* Return 0 only after copying exactly `length` bytes. */
typedef int (*shc_read_at_fn)(void *context, uint32_t offset, void *destination, uint32_t length);

typedef struct shc_catalogue {
    shc_read_at_fn read_at;
    void *context;
    uint32_t file_bytes;
    uint32_t entry_count;
    uint32_t index_offset;
    uint32_t string_offset;
    uint32_t string_bytes;
    uint64_t catalogue_id;
} shc_catalogue_t;

typedef struct shc_page_item {
    uint64_t identity;
    uint32_t catalogue_index;
    char game_id[5];
    char label[SHC_LABEL_BYTES];
} shc_page_item_t;

typedef struct shc_page {
    uint32_t page_index;
    uint32_t page_count;
    uint32_t item_count;
    shc_page_item_t items[SHC_PAGE_ENTRIES];
} shc_page_t;

/* Allocation-free. CRC scanning uses SHC_CRC_SCRATCH_BYTES of stack. */
shc_status_t shc_open(shc_catalogue_t *catalogue, shc_read_at_fn read_at,
                      void *context, uint32_t file_bytes);

uint32_t shc_page_count(const shc_catalogue_t *catalogue);

/* Reads at most eight labels. The caller owns the approximately 1.2 KiB page. */
shc_status_t shc_read_page(const shc_catalogue_t *catalogue, uint32_t page_index,
                           shc_page_t *page);

/* Fetches and authenticates only the selected entry's relative ROM path. */
shc_status_t shc_read_path(const shc_catalogue_t *catalogue, uint32_t catalogue_index,
                           char path[SHC_PATH_BYTES]);

const char *shc_status_string(shc_status_t status);

#ifdef __cplusplus
}
#endif

#endif
