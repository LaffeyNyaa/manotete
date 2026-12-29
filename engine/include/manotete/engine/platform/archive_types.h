#ifndef MANO_ENGINE_PLATFORM_ARCHIVE_TYPES_H
#define MANO_ENGINE_PLATFORM_ARCHIVE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// One named byte payload stored in a package archive. Both buffers are owned:
/// `name` is NUL-terminated and `data` holds `data_size` raw bytes.
typedef struct mano_archive_entry {
    char *name;
    size_t name_size;
    uint8_t *data;
    size_t data_size;
} mano_archive_entry_t;

/// The central-directory numbers of one ZIP entry, mirrored out of the parsed
/// directory so the checks around them stay written on plain numbers.
typedef struct mano_zip_container_entry_record {
    uint64_t uncompressed_size;
    uint64_t compressed_size;
    uint64_t local_header_offset;
    uint16_t bit_flag;
    uint16_t method;
    bool encrypted;
} mano_zip_container_entry_record_t;

/// One extraction request: the entry index and the uncompressed size its
/// central-directory record promised, bundled so the two numbers cannot be
/// swapped.
typedef struct mano_zip_container_extract_request {
    uint32_t index;
    uint64_t expected_size;
} mano_zip_container_extract_request_t;

#endif // MANO_ENGINE_PLATFORM_ARCHIVE_TYPES_H
