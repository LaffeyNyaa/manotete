#include "manotete/engine/platform/archive.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_api_adapter.h"
#include "manotete/engine/platform/zip_container_reader.h"
#include "manotete/engine/platform/zip_container_writer.h"
#include "manotete/engine/platform/zip_reader.h"
#include "manotete/engine/platform/zip_writer.h"

#define MANO_ARCHIVE_INITIAL_CAPACITY 8U

struct mano_archive_entry_list {
    mano_archive_entry_t *items;
    size_t count;
    size_t capacity;
};

// The device names Windows resolves no matter which directory holds them, so a
// file named after one would never reach the path an archive promised.
static bool reserved_device(const char *part, size_t part_size) {
    static const char *const DEVICES[] = {
        "con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
        "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
        "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
    };

    size_t base_size = part_size;

    for (size_t index = 0U; index < part_size; ++index) {
        if (part[index] == '.') {
            base_size = index;
            break;
        }
    }

    for (size_t index = 0U; index < sizeof(DEVICES) / sizeof(DEVICES[0]);
         ++index) {
        const char *device = DEVICES[index];

        if (base_size != strlen(device)) {
            continue;
        }

        bool same = true;

        for (size_t at = 0U; at < base_size; ++at) {
            if (mano_utf8_ascii_lower(part[at]) != device[at]) {
                same = false;
                break;
            }
        }

        if (same) {
            return true;
        }
    }

    return false;
}

static bool rejected_segment(const char *part, size_t part_size) {
    if (part_size == 0U) {
        return true;
    }

    if ((part_size == 1U && part[0] == '.') ||
        (part_size == 2U && part[0] == '.' && part[1] == '.')) {
        return true;
    }

    if (memchr(part, ':', part_size) != NULL) {
        return true;
    }

    // Windows silently drops a trailing dot or space, so a name carrying one
    // would resolve to a different entry than the one an archive listed.
    const char last = part[part_size - 1U];

    if (last == '.' || last == ' ') {
        return true;
    }

    for (size_t index = 0U; index < part_size; ++index) {
        const unsigned char byte = (unsigned char)part[index];

        if (byte < 0x20U || byte == 0x7FU) {
            return true;
        }
    }

    return reserved_device(part, part_size);
}

bool mano_archive_safe_relative(const char *value, size_t value_size) {
    if (value == NULL || value_size == 0U) {
        return false;
    }

    if (value[0] == '/' || value[0] == '\\') {
        return false;
    }

    size_t start = 0U;

    while (start <= value_size) {
        size_t end = value_size;

        // Both separators split segments: a backslash names a directory on
        // Windows, so leaving it inside a segment would carry a traversal past
        // this check.
        for (size_t index = start; index < value_size; ++index) {
            if (value[index] == '/' || value[index] == '\\') {
                end = index;
                break;
            }
        }

        if (rejected_segment(value + start, end - start)) {
            return false;
        }

        if (end == value_size) {
            break;
        }

        start = end + 1U;
    }

    return true;
}

mano_archive_entry_list_t *mano_archive_entry_list_create(void) {
    return calloc(1U, sizeof(mano_archive_entry_list_t));
}

void mano_archive_entry_list_destroy(mano_archive_entry_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].name);
        free(list->items[index].data);
    }

    free(list->items);
    free(list);
}

size_t mano_archive_entry_list_count(const mano_archive_entry_list_t *list) {
    return list == NULL ? 0U : list->count;
}

const mano_archive_entry_t *
mano_archive_entry_list_at(const mano_archive_entry_list_t *list,
                           size_t index) {
    if (list == NULL || index >= list->count) {
        return NULL;
    }

    return &list->items[index];
}

// Grows the item array so one more entry fits, keeping ownership in the list.
static mano_status_t reserve_one(mano_archive_entry_list_t *list) {
    if (list->count < list->capacity) {
        return MANO_OK;
    }

    if (list->count > SIZE_MAX / sizeof(mano_archive_entry_t) / 2U) {
        return MANO_ERR_RANGE;
    }

    const size_t grown = list->capacity == 0U ? MANO_ARCHIVE_INITIAL_CAPACITY
                                              : list->capacity * 2U;

    mano_archive_entry_t *replaced =
        realloc(list->items, grown * sizeof(mano_archive_entry_t));

    if (replaced == NULL) {
        return MANO_ERR_ALLOC;
    }

    list->items = replaced;
    list->capacity = grown;
    return MANO_OK;
}

// Stores one entry whose name and data buffers already belong to the list.
static void store_owned(mano_archive_entry_list_t *list, char *name,
                        size_t name_size, uint8_t *data, size_t data_size,
                        size_t *index) {
    mano_archive_entry_t *slot = &list->items[list->count];

    slot->name = name;
    slot->name_size = name_size;
    slot->data = data;
    slot->data_size = data_size;

    if (index != NULL) {
        *index = list->count;
    }

    list->count += 1U;
}

static bool name_usable(const char *name, size_t name_size) {
    if (name == NULL || name_size == 0U ||
        name_size > MANO_ARCHIVE_MAX_NAME_BYTES) {
        return false;
    }

    return memchr(name, '\0', name_size) == NULL;
}

mano_status_t mano_archive_entry_list_append(mano_archive_entry_list_t *list,
                                             const char *name, size_t name_size,
                                             const uint8_t *data,
                                             size_t data_size, size_t *index) {
    if (list == NULL || !name_usable(name, name_size)) {
        return MANO_ERR_INVALID;
    }

    if (data == NULL && data_size != 0U) {
        return MANO_ERR_RANGE;
    }

    const mano_status_t reserved = reserve_one(list);

    if (reserved != MANO_OK) {
        return reserved;
    }

    char *name_copy = malloc(name_size + 1U);

    if (name_copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(name_copy, name, name_size);
    name_copy[name_size] = '\0';

    uint8_t *data_copy = NULL;

    if (data_size > 0U) {
        data_copy = malloc(data_size);

        if (data_copy == NULL) {
            free(name_copy);
            return MANO_ERR_ALLOC;
        }

        memcpy(data_copy, data, data_size);
    }

    store_owned(list, name_copy, name_size, data_copy, data_size, index);
    return MANO_OK;
}

// @return True for text that decodes to whole code points, the form every
// archive name has to hold.
static bool valid_utf8(const char *value, size_t value_size) {
    size_t offset = 0U;

    while (offset < value_size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(value, value_size, offset);

        if (decoded.code == 0xFFFDU && decoded.length == 1U) {
            return false;
        }

        offset += decoded.length;
    }

    return true;
}

// Validates the entry's record and extracts it, handing the name and data
// buffers to `list` once both exist.
static mano_status_t read_entry(mano_zip_container_reader_t *container,
                                mano_archive_entry_list_t *list, uint32_t index,
                                uint64_t *total_uncompressed) {
    mano_zip_container_entry_record_t record = {0U, 0U, 0U, 0U, 0U, false};

    const mano_status_t stat_status =
        mano_zip_container_reader_stat(container, index, &record);

    if (stat_status != MANO_OK) {
        return stat_status;
    }

    if ((record.bit_flag & MANO_ARCHIVE_FLAG_ENCRYPTED) != 0U ||
        record.encrypted ||
        (record.method != MANO_ARCHIVE_METHOD_STORED &&
         record.method != MANO_ARCHIVE_METHOD_DEFLATED)) {
        return MANO_ERR_UNSUPPORTED;
    }

    if (record.uncompressed_size >= MANO_ARCHIVE_MAX_ZIP32 ||
        record.compressed_size >= MANO_ARCHIVE_MAX_ZIP32 ||
        record.local_header_offset >= MANO_ARCHIVE_MAX_ZIP32) {
        return MANO_ERR_RANGE;
    }

    if (record.uncompressed_size > MANO_ARCHIVE_MAX_UNCOMPRESSED_BYTES ||
        *total_uncompressed >
            MANO_ARCHIVE_MAX_UNCOMPRESSED_BYTES - record.uncompressed_size) {
        return MANO_ERR_RANGE;
    }

    *total_uncompressed += record.uncompressed_size;

    char *name = NULL;
    size_t name_size = 0U;

    const mano_status_t name_status =
        mano_zip_container_reader_name(container, index, &name, &name_size);

    if (name_status != MANO_OK) {
        return name_status;
    }

    if (memchr(name, '\0', name_size) != NULL || !valid_utf8(name, name_size) ||
        !mano_zip_container_reader_local_header_matches(container, &record,
                                                        name, name_size)) {
        free(name);
        return MANO_ERR_PARSE;
    }

    const mano_zip_container_extract_request_t request = {
        index, record.uncompressed_size};

    uint8_t *data = NULL;
    size_t data_size = 0U;

    const mano_status_t extract_status = mano_zip_container_reader_extract(
        container, request, &data, &data_size);

    if (extract_status != MANO_OK) {
        free(name);
        return extract_status;
    }

    const mano_status_t reserved = reserve_one(list);

    if (reserved != MANO_OK) {
        free(name);
        free(data);
        return reserved;
    }

    store_owned(list, name, name_size, data, data_size, NULL);
    return MANO_OK;
}

static mano_status_t read_entries(mano_zip_container_reader_t *container,
                                  mano_archive_entry_list_t *list) {
    const uint32_t total = mano_zip_container_reader_count(container);

    if (total > MANO_ARCHIVE_MAX_ENTRIES) {
        return MANO_ERR_RANGE;
    }

    uint64_t total_uncompressed = 0U;

    for (uint32_t index = 0U; index < total; ++index) {
        const mano_status_t status =
            read_entry(container, list, index, &total_uncompressed);

        if (status != MANO_OK) {
            return status;
        }
    }

    return MANO_OK;
}

mano_status_t mano_archive_read(const char *path, size_t path_size,
                                mano_archive_entry_list_t **out_list) {
    if (path == NULL || path_size == 0U || out_list == NULL) {
        return MANO_ERR_INVALID;
    }

    SDL_IOStream *stream = mano_file_api_open_input(path, path_size);

    if (stream == NULL) {
        return errno == ENOENT || errno == ENOTDIR ? MANO_ERR_NOT_FOUND
                                                   : MANO_ERR_IO;
    }

    mano_archive_entry_list_t *list = mano_archive_entry_list_create();

    mano_zip_reader_t *source = mano_zip_reader_create(stream);

    mano_zip_container_reader_t *container = NULL;

    mano_status_t status =
        list == NULL || source == NULL ? MANO_ERR_ALLOC : MANO_OK;

    if (status == MANO_OK) {
        status = mano_zip_container_reader_open(source, &container);
    }

    if (status == MANO_OK) {
        status = read_entries(container, list);
    }

    if (status == MANO_OK) {
        *out_list = list;
        list = NULL;
    }

    mano_archive_entry_list_destroy(list);
    mano_zip_container_reader_destroy(container);
    mano_zip_reader_destroy(source);
    (void)mano_file_api_close(stream);
    return status;
}

// Writes every entry into the staged archive and seals it, leaving the staged
// path in the caller's hands for the rename.
static mano_status_t write_entries(SDL_IOStream *stream,
                                   const mano_archive_entry_list_t *list) {
    if (list->count > MANO_ARCHIVE_MAX_WRITTEN_ENTRIES) {
        return MANO_ERR_UNSUPPORTED;
    }

    mano_zip_writer_t *writer = mano_zip_writer_create(stream);

    if (writer == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (!mano_zip_writer_valid(writer)) {
        mano_zip_writer_destroy(writer);
        return MANO_ERR_IO;
    }

    mano_zip_container_writer_t *container =
        mano_zip_container_writer_create(writer);

    if (container == NULL) {
        mano_zip_writer_destroy(writer);
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = MANO_OK;

    for (size_t index = 0U; index < list->count && status == MANO_OK; ++index) {
        const mano_archive_entry_t *item = &list->items[index];

        status = mano_zip_container_writer_add(container, item->name,
                                               item->name_size, item->data,
                                               item->data_size);
    }

    if (status == MANO_OK) {
        status = mano_zip_container_writer_finish(container);
    }

    mano_zip_container_writer_destroy(container);
    mano_zip_writer_destroy(writer);

    return status;
}

mano_status_t mano_archive_write(const char *path, size_t path_size,
                                 const mano_archive_entry_list_t *list) {
    if (path == NULL || path_size == 0U || list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count > MANO_ARCHIVE_MAX_WRITTEN_ENTRIES) {
        return MANO_ERR_UNSUPPORTED;
    }

    const mano_text_result_t staged = mano_file_temp_path(path, path_size);

    if (staged.status != MANO_OK) {
        return staged.status;
    }

    const size_t staged_size = strlen(staged.text);

    SDL_IOStream *stream = mano_file_api_open_output(staged.text, staged_size);

    mano_status_t status = MANO_OK;

    if (stream == NULL) {
        status = errno == ENOENT || errno == ENOTDIR ? MANO_ERR_NOT_FOUND
                                                     : MANO_ERR_IO;
    } else {
        status = write_entries(stream, list);

        // Closing flushes the last block, so a failed close is an I/O failure
        // in its own right and has to be merged into the write's outcome.
        if (mano_file_api_close(stream) != MANO_OK && status == MANO_OK) {
            status = MANO_ERR_IO;
        }
    }

    if (status == MANO_OK) {
        status =
            mano_file_api_rename(staged.text, staged_size, path, path_size);
    }

    if (status != MANO_OK) {
        (void)mano_file_api_remove(staged.text, staged_size);
    }

    free(staged.text);
    return status;
}
