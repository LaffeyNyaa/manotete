#include "manotete/engine/platform/zip_container_reader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/raw_zlib.h"

#define MANO_ZIP_CONTAINER_READER_DIRECTORY_CHUNK 4096U
#define MANO_ZIP_CONTAINER_READER_RAW_CHUNK 65536U

// Central directory header field offsets, kept on plain numbers so the checks
// around them read the same on every platform.
#define CDH_VERSION_NEEDED_OFS 6U
#define CDH_BIT_FLAG_OFS 8U
#define CDH_METHOD_OFS 10U
#define CDH_CRC32_OFS 16U
#define CDH_COMPRESSED_SIZE_OFS 20U
#define CDH_UNCOMPRESSED_SIZE_OFS 24U
#define CDH_NAME_LEN_OFS 28U
#define CDH_EXTRA_LEN_OFS 30U
#define CDH_COMMENT_LEN_OFS 32U
#define CDH_DISK_START_OFS 34U
#define CDH_LOCAL_HEADER_OFS 42U

// Local header field offsets.
#define LDH_BIT_FLAG_OFS 6U
#define LDH_METHOD_OFS 8U
#define LDH_CRC32_OFS 14U
#define LDH_NAME_LEN_OFS 26U
#define LDH_EXTRA_LEN_OFS 28U

// End of central directory record offsets.
#define ECDH_THIS_DISK_OFS 4U
#define ECDH_CDIR_DISK_OFS 6U
#define ECDH_ENTRIES_DISK_OFS 8U
#define ECDH_ENTRIES_TOTAL_OFS 10U
#define ECDH_CDIR_SIZE_OFS 12U
#define ECDH_CDIR_OFS_OFS 16U
#define ECDH_COMMENT_LEN_OFS 20U

struct mano_zip_container_reader {
    mano_zip_reader_t *source;
    // The central directory stays in one heap block for the reader's whole
    // life; offsets point inside it.
    uint8_t *directory;
    size_t directory_size;
    uint32_t *entries;
    uint32_t count;
};

static size_t field16(const uint8_t *header, size_t offset) {
    return (size_t)mano_bytes_get_u16_le(header + offset);
}

// Reads `size` bytes from the archive at `offset`, refusing any range that
// leaves the stream.
static bool read_at(const mano_zip_reader_t *source, uint64_t offset,
                    void *data, size_t size) {
    const uint64_t archive_size = mano_zip_reader_size(source);

    if (offset > archive_size || (uint64_t)size > archive_size - offset) {
        return false;
    }

    return mano_zip_reader_seek((mano_zip_reader_t *)source, offset) ==
               MANO_OK &&
           mano_zip_reader_read((mano_zip_reader_t *)source, data, size) ==
               MANO_OK;
}

// Finds the end record by scanning back no further than the longest legal
// trailing comment, so a signature byte pair inside file data cannot be
// mistaken for the record.
static bool locate_end_record(const mano_zip_reader_t *source,
                              uint64_t *out_offset) {
    const uint64_t archive_size = mano_zip_reader_size(source);

    if (archive_size < MANO_ARCHIVE_END_LENGTH) {
        return false;
    }

    uint64_t window = archive_size < MANO_ARCHIVE_END_SEARCH_BYTES
                          ? archive_size
                          : MANO_ARCHIVE_END_SEARCH_BYTES;

    uint8_t *tail = malloc((size_t)window);

    if (tail == NULL) {
        return false;
    }

    const uint64_t start = archive_size - window;

    if (!read_at(source, start, tail, (size_t)window)) {
        free(tail);
        return false;
    }

    bool located = false;

    for (size_t index = (size_t)window - MANO_ARCHIVE_END_LENGTH + 1U;
         index > 0U; --index) {
        const size_t at = index - 1U;

        if (mano_bytes_get_u32_le(tail + at) != MANO_ARCHIVE_END_SIGNATURE) {
            continue;
        }

        // The record's own comment length has to account for every trailing
        // byte, or this signature was data that merely looked like one.
        const size_t remaining = (size_t)window - at;
        const size_t comment = field16(tail + at, ECDH_COMMENT_LEN_OFS);

        if (remaining != MANO_ARCHIVE_END_LENGTH + comment) {
            continue;
        }

        *out_offset = start + at;
        located = true;
        break;
    }

    free(tail);
    return located;
}

// Rejects a record whose fields cannot describe a whole archive inside this
// stream, before any entry is trusted.
static mano_status_t directory_fields_valid(const uint8_t *end,
                                            uint64_t archive_size,
                                            uint32_t *out_count,
                                            uint64_t *out_offset,
                                            uint32_t *out_size) {
    const size_t entries_on_disk = field16(end, ECDH_ENTRIES_DISK_OFS);
    const size_t entries_total = field16(end, ECDH_ENTRIES_TOTAL_OFS);

    const uint32_t directory_size =
        mano_bytes_get_u32_le(end + ECDH_CDIR_SIZE_OFS);

    const uint64_t directory_offset =
        (uint64_t)mano_bytes_get_u32_le(end + ECDH_CDIR_OFS_OFS);

    // A non-zero or mismatched disk number marks a spanned archive, which
    // plain ZIP reading never supports.
    const size_t this_disk = field16(end, ECDH_THIS_DISK_OFS);
    const size_t directory_disk = field16(end, ECDH_CDIR_DISK_OFS);

    if (this_disk != 0U || directory_disk != 0U ||
        entries_on_disk != entries_total) {
        return MANO_ERR_UNSUPPORTED;
    }

    // The all-ones count marks the ZIP64 end record, which this reader never
    // looks up.
    if (entries_total == MANO_ARCHIVE_MAX_WRITTEN_ENTRIES ||
        directory_size == MANO_ARCHIVE_MAX_ZIP32 ||
        directory_offset == MANO_ARCHIVE_MAX_ZIP32) {
        return MANO_ERR_UNSUPPORTED;
    }

    if (entries_total > MANO_ARCHIVE_MAX_ENTRIES) {
        return MANO_ERR_RANGE;
    }

    // Every record carries a fixed header before its name and optional
    // fields, so a directory too small for the declared count cannot be real.
    if ((uint64_t)directory_size <
        (uint64_t)entries_total * MANO_ARCHIVE_CENTRAL_HEADER_LENGTH) {
        return MANO_ERR_PARSE;
    }

    if (directory_offset > archive_size ||
        (uint64_t)directory_size > archive_size - directory_offset) {
        return MANO_ERR_PARSE;
    }

    *out_count = (uint32_t)entries_total;
    *out_offset = directory_offset;
    *out_size = directory_size;
    return MANO_OK;
}

static mano_status_t index_directory(mano_zip_container_reader_t *reader,
                                     uint32_t count, uint32_t directory_size) {
    if (count == 0U) {
        return MANO_OK;
    }

    reader->entries = malloc((size_t)count * sizeof(uint32_t));

    if (reader->entries == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t cursor = 0U;

    for (uint32_t index = 0U; index < count; ++index) {
        const uint8_t *header = reader->directory + cursor;

        if (directory_size - cursor < MANO_ARCHIVE_CENTRAL_HEADER_LENGTH ||
            mano_bytes_get_u32_le(header) !=
                MANO_ARCHIVE_CENTRAL_HEADER_SIGNATURE) {
            return MANO_ERR_PARSE;
        }

        const size_t name_size = field16(header, CDH_NAME_LEN_OFS);
        const size_t extra_size = field16(header, CDH_EXTRA_LEN_OFS);
        const size_t comment_size = field16(header, CDH_COMMENT_LEN_OFS);

        const size_t whole = MANO_ARCHIVE_CENTRAL_HEADER_LENGTH + name_size +
                             extra_size + comment_size;

        if (whole > directory_size - cursor) {
            return MANO_ERR_PARSE;
        }

        // Bit 13 marks a masked local header whose real sizes live in a data
        // descriptor this reader never interprets.
        if ((field16(header, CDH_BIT_FLAG_OFS) &
             (MANO_ARCHIVE_FLAG_ENCRYPTED | 0x2000U)) != 0U) {
            return MANO_ERR_UNSUPPORTED;
        }

        // A field holding the all-ones ZIP64 marker needs an extended record
        // this format never reads.
        if (mano_bytes_get_u32_le(header + CDH_COMPRESSED_SIZE_OFS) ==
                MANO_ARCHIVE_MAX_ZIP32 ||
            mano_bytes_get_u32_le(header + CDH_UNCOMPRESSED_SIZE_OFS) ==
                MANO_ARCHIVE_MAX_ZIP32 ||
            mano_bytes_get_u32_le(header + CDH_LOCAL_HEADER_OFS) ==
                MANO_ARCHIVE_MAX_ZIP32) {
            return MANO_ERR_UNSUPPORTED;
        }

        reader->entries[index] = (uint32_t)cursor;
        cursor += whole;
    }

    return MANO_OK;
}

mano_status_t
mano_zip_container_reader_open(mano_zip_reader_t *source,
                               mano_zip_container_reader_t **out_reader) {
    if (source == NULL || out_reader == NULL) {
        return MANO_ERR_INVALID;
    }

    if (!mano_zip_reader_valid(source)) {
        return MANO_ERR_INVALID;
    }

    const uint64_t archive_size = mano_zip_reader_size(source);

    uint64_t end_offset = 0U;

    if (!locate_end_record(source, &end_offset)) {
        return MANO_ERR_PARSE;
    }

    uint8_t end[MANO_ARCHIVE_END_LENGTH] = {0};

    if (!read_at(source, end_offset, end, sizeof(end))) {
        return MANO_ERR_IO;
    }

    uint32_t count = 0U;
    uint64_t directory_offset = 0U;
    uint32_t directory_size = 0U;

    const mano_status_t fields = directory_fields_valid(
        end, archive_size, &count, &directory_offset, &directory_size);

    if (fields != MANO_OK) {
        return fields;
    }

    mano_zip_container_reader_t *reader =
        calloc(1U, sizeof(mano_zip_container_reader_t));

    if (reader == NULL) {
        return MANO_ERR_ALLOC;
    }

    reader->source = source;
    reader->count = count;

    if (directory_size > 0U) {
        reader->directory = malloc(directory_size);

        if (reader->directory == NULL) {
            mano_zip_container_reader_destroy(reader);
            return MANO_ERR_ALLOC;
        }

        reader->directory_size = directory_size;

        if (!read_at(source, directory_offset, reader->directory,
                     directory_size)) {
            mano_zip_container_reader_destroy(reader);
            return MANO_ERR_IO;
        }
    }

    const mano_status_t status = index_directory(reader, count, directory_size);

    if (status != MANO_OK) {
        mano_zip_container_reader_destroy(reader);
        return status;
    }

    *out_reader = reader;
    return MANO_OK;
}

void mano_zip_container_reader_destroy(mano_zip_container_reader_t *reader) {
    if (reader == NULL) {
        return;
    }

    free(reader->directory);
    free(reader->entries);
    free(reader);
}

uint32_t
mano_zip_container_reader_count(const mano_zip_container_reader_t *reader) {
    return reader == NULL ? 0U : reader->count;
}

// Resolves the central directory block of entry `index`.
static const uint8_t *entry_header(const mano_zip_container_reader_t *reader,
                                   uint32_t index) {
    return reader->directory + reader->entries[index];
}

mano_status_t
mano_zip_container_reader_stat(const mano_zip_container_reader_t *reader,
                               uint32_t index,
                               mano_zip_container_entry_record_t *out) {
    if (reader == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (index >= reader->count) {
        return MANO_ERR_RANGE;
    }

    const uint8_t *header = entry_header(reader, index);

    out->uncompressed_size =
        (uint64_t)mano_bytes_get_u32_le(header + CDH_UNCOMPRESSED_SIZE_OFS);

    out->compressed_size =
        (uint64_t)mano_bytes_get_u32_le(header + CDH_COMPRESSED_SIZE_OFS);

    out->local_header_offset =
        (uint64_t)mano_bytes_get_u32_le(header + CDH_LOCAL_HEADER_OFS);

    out->bit_flag = mano_bytes_get_u16_le(header + CDH_BIT_FLAG_OFS);

    out->method = mano_bytes_get_u16_le(header + CDH_METHOD_OFS);

    out->encrypted = (out->bit_flag & MANO_ARCHIVE_FLAG_ENCRYPTED) != 0U;

    return MANO_OK;
}

mano_status_t
mano_zip_container_reader_name(const mano_zip_container_reader_t *reader,
                               uint32_t index, char **out_name,
                               size_t *out_size) {
    if (reader == NULL || out_name == NULL || out_size == NULL) {
        return MANO_ERR_INVALID;
    }

    if (index >= reader->count) {
        return MANO_ERR_RANGE;
    }

    const uint8_t *header = entry_header(reader, index);
    const size_t name_size = field16(header, CDH_NAME_LEN_OFS);

    if (name_size == 0U) {
        return MANO_ERR_PARSE;
    }

    char *name = malloc(name_size + 1U);

    if (name == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(name, header + MANO_ARCHIVE_CENTRAL_HEADER_LENGTH, name_size);

    name[name_size] = '\0';

    *out_name = name;
    *out_size = name_size;
    return MANO_OK;
}

bool mano_zip_container_reader_local_header_matches(
    const mano_zip_container_reader_t *reader,
    const mano_zip_container_entry_record_t *record, const char *expected_name,
    size_t expected_size) {
    if (reader == NULL || record == NULL ||
        (expected_name == NULL && expected_size != 0U)) {
        return false;
    }

    const uint64_t archive_size = mano_zip_reader_size(reader->source);

    if (record->local_header_offset > archive_size ||
        archive_size - record->local_header_offset <
            MANO_ARCHIVE_LOCAL_HEADER_LENGTH) {
        return false;
    }

    uint8_t header[MANO_ARCHIVE_LOCAL_HEADER_LENGTH] = {0};

    if (!read_at(reader->source, record->local_header_offset, header,
                 sizeof(header))) {
        return false;
    }

    if (mano_bytes_get_u32_le(header) != MANO_ARCHIVE_LOCAL_HEADER_SIGNATURE) {
        return false;
    }

    const size_t name_size = field16(header, LDH_NAME_LEN_OFS);
    const size_t extra_size = field16(header, LDH_EXTRA_LEN_OFS);

    if ((field16(header, LDH_BIT_FLAG_OFS) & MANO_ARCHIVE_FLAG_ENCRYPTED) !=
            0U ||
        mano_bytes_get_u16_le(header + LDH_METHOD_OFS) != record->method ||
        name_size != expected_size) {
        return false;
    }

    const uint64_t name_offset =
        record->local_header_offset + MANO_ARCHIVE_LOCAL_HEADER_LENGTH;

    const uint64_t data_offset =
        name_offset + (uint64_t)name_size + (uint64_t)extra_size;

    if (data_offset > archive_size ||
        record->compressed_size > archive_size - data_offset) {
        return false;
    }

    char *local_name = malloc(name_size + 1U);

    if (local_name == NULL) {
        return false;
    }

    bool matches = false;

    if (read_at(reader->source, name_offset, local_name, name_size)) {
        matches = memcmp(local_name, expected_name, name_size) == 0;
    }

    free(local_name);
    return matches;
}

// Streams the deflated payload of one entry into `out`, checking the sizes the
// headers promised and the CRC the result must hash to.
static mano_status_t inflate_entry(const mano_zip_container_reader_t *reader,
                                   uint64_t data_offset,
                                   uint64_t compressed_size,
                                   uint32_t expected_crc, uint8_t *out,
                                   size_t out_size) {
    mano_raw_zlib_t *pump = mano_raw_zlib_create();

    if (pump == NULL) {
        return MANO_ERR_ALLOC;
    }

    // One buffer serves every chunk: zlib copies what it needs into its own
    // window before the next block replaces it.
    uint8_t *chunk = malloc(MANO_ZIP_CONTAINER_READER_RAW_CHUNK);

    mano_status_t status = chunk == NULL ? MANO_ERR_ALLOC : MANO_OK;

    uint64_t consumed = 0U;
    size_t written = 0U;
    bool ended = false;
    bool opened = false;

    while (status == MANO_OK && !ended) {
        const uint64_t left = compressed_size - consumed;

        const size_t want = left < MANO_ZIP_CONTAINER_READER_RAW_CHUNK
                                ? (size_t)left
                                : (size_t)MANO_ZIP_CONTAINER_READER_RAW_CHUNK;

        // A deflated entry always holds at least the final block, so running
        // out of promised bytes before the stream ends means truncation.
        if (want == 0U) {
            status = MANO_ERR_PARSE;
            break;
        }

        if (!read_at(reader->source, data_offset + consumed, chunk, want)) {
            status = MANO_ERR_IO;
            break;
        }

        status = opened ? mano_raw_zlib_feed(pump, chunk, want)
                        : mano_raw_zlib_start_inflate(pump, chunk, want);

        opened = true;

        if (status != MANO_OK) {
            break;
        }

        consumed += (uint64_t)want;

        // One attached chunk can fill the output window many times over, so
        // the inner loop drains the pump before the next chunk is read.
        for (;;) {
            const uint8_t *window_data = NULL;
            size_t window_size = 0U;

            status =
                mano_raw_zlib_step(pump, &window_data, &window_size, &ended);

            if (status != MANO_OK) {
                break;
            }

            if (window_size > out_size - written) {
                status = MANO_ERR_RANGE;
                break;
            }

            if (window_size > 0U) {
                memcpy(out + written, window_data, window_size);
                written += window_size;
            }

            if (ended || mano_raw_zlib_wants_more_input(pump)) {
                break;
            }
        }
    }

    // The stream has to end exactly where the record promised: no unread
    // compressed byte, no unwritten output byte, no attached byte zlib never
    // looked at.
    if (status == MANO_OK &&
        (!ended || written != out_size || consumed != compressed_size ||
         mano_raw_zlib_has_unconsumed_input(pump))) {
        status = MANO_ERR_PARSE;
    }

    if (status == MANO_OK &&
        mano_raw_zlib_crc32(0U, out, out_size) != expected_crc) {
        status = MANO_ERR_PARSE;
    }

    free(chunk);
    mano_raw_zlib_destroy(pump);
    return status;
}

mano_status_t
mano_zip_container_reader_extract(const mano_zip_container_reader_t *reader,
                                  mano_zip_container_extract_request_t request,
                                  uint8_t **out, size_t *out_size) {
    if (reader == NULL || out == NULL || out_size == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_zip_container_entry_record_t record = {0U, 0U, 0U, 0U, 0U, false};

    mano_status_t status =
        mano_zip_container_reader_stat(reader, request.index, &record);

    if (status != MANO_OK) {
        return status;
    }

    if (record.encrypted) {
        return MANO_ERR_UNSUPPORTED;
    }

    if (record.method != MANO_ARCHIVE_METHOD_STORED &&
        record.method != MANO_ARCHIVE_METHOD_DEFLATED) {
        return MANO_ERR_UNSUPPORTED;
    }

    if (request.expected_size != record.uncompressed_size) {
        return MANO_ERR_INVALID;
    }

    if (record.uncompressed_size >= MANO_ARCHIVE_MAX_ZIP32 ||
        record.compressed_size >= MANO_ARCHIVE_MAX_ZIP32 ||
        record.local_header_offset >= MANO_ARCHIVE_MAX_ZIP32) {
        return MANO_ERR_RANGE;
    }

    char *name = NULL;
    size_t name_size = 0U;

    status = mano_zip_container_reader_name(reader, request.index, &name,
                                            &name_size);

    if (status != MANO_OK) {
        return status;
    }

    const bool matches = mano_zip_container_reader_local_header_matches(
        reader, &record, name, name_size);

    free(name);

    if (!matches) {
        return MANO_ERR_PARSE;
    }

    uint8_t header[MANO_ARCHIVE_LOCAL_HEADER_LENGTH] = {0};

    if (!read_at(reader->source, record.local_header_offset, header,
                 sizeof(header))) {
        return MANO_ERR_IO;
    }

    // The central directory owns the CRC; a stream written with a trailing data
    // descriptor leaves the local copy zeroed, so the local header is trusted
    // only for the name and extra lengths that locate the payload.
    const uint32_t crc = mano_bytes_get_u32_le(
        entry_header(reader, request.index) + CDH_CRC32_OFS);

    const uint64_t data_offset = record.local_header_offset +
                                 MANO_ARCHIVE_LOCAL_HEADER_LENGTH +
                                 (uint64_t)field16(header, LDH_NAME_LEN_OFS) +
                                 (uint64_t)field16(header, LDH_EXTRA_LEN_OFS);

    const size_t size = (size_t)record.uncompressed_size;
    uint8_t *bytes = size == 0U ? NULL : malloc(size);

    if (size != 0U && bytes == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (record.method == MANO_ARCHIVE_METHOD_STORED) {
        if (record.compressed_size != record.uncompressed_size) {
            free(bytes);
            return MANO_ERR_PARSE;
        }

        if (size > 0U && !read_at(reader->source, data_offset, bytes, size)) {
            free(bytes);
            return MANO_ERR_IO;
        }

        if (mano_raw_zlib_crc32(0U, bytes, size) != crc) {
            free(bytes);
            return MANO_ERR_PARSE;
        }
    } else {
        status = inflate_entry(reader, data_offset, record.compressed_size, crc,
                               bytes, size);

        if (status != MANO_OK) {
            free(bytes);
            return status;
        }
    }

    *out = bytes;
    *out_size = size;
    return MANO_OK;
}
