#include "manotete/engine/platform/zip_container_writer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/raw_zlib.h"

// Field offsets of the two header records, kept as plain numbers so the checks
// around them read the same on every platform.
#define CDH_VERSION_MADE_OFS 4U
#define CDH_VERSION_NEEDED_OFS 6U
#define CDH_BIT_FLAG_OFS 8U
#define CDH_METHOD_OFS 10U
#define CDH_TIME_OFS 12U
#define CDH_DATE_OFS 14U
#define CDH_CRC32_OFS 16U
#define CDH_COMPRESSED_SIZE_OFS 20U
#define CDH_UNCOMPRESSED_SIZE_OFS 24U
#define CDH_NAME_LEN_OFS 28U
#define CDH_EXTRA_LEN_OFS 30U
#define CDH_COMMENT_LEN_OFS 32U
#define CDH_DISK_START_OFS 34U
#define CDH_INTERNAL_ATTRS_OFS 36U
#define CDH_EXTERNAL_ATTRS_OFS 38U
#define CDH_LOCAL_HEADER_OFS 42U

#define ECDH_THIS_DISK_OFS 4U
#define ECDH_CDIR_DISK_OFS 6U
#define ECDH_ENTRIES_DISK_OFS 8U
#define ECDH_ENTRIES_TOTAL_OFS 10U
#define ECDH_CDIR_SIZE_OFS 12U
#define ECDH_CDIR_OFS_OFS 16U
#define ECDH_COMMENT_LEN_OFS 20U

// A fixed 1980-01-01 00:00 timestamp keeps a written archive byte-identical
// across runs, which the package deduplication and the tests both rely on.
#define DOS_DATE (1U << 5U)
#define DOS_TIME 0U

// Version 2.0 with no host system bits: plain ZIP as every tool reads it.
#define VERSION_MADE_BY 20U

struct mano_zip_container_writer {
    mano_zip_writer_t *writer;
    // The central directory accumulates here while entries stream to the file,
    // because its records repeat fields only known once every entry is placed.
    uint8_t *directory;
    size_t directory_size;
    size_t directory_capacity;
    uint32_t count;
    bool finished;
};

static void put16(uint8_t *out, size_t offset, uint16_t value) {
    mano_bytes_put_u16_le(out + offset, value);
}

static void put32(uint8_t *out, size_t offset, uint32_t value) {
    mano_bytes_put_u32_le(out + offset, value);
}

// Appends `size` bytes to the growing directory block.
static mano_status_t append_directory(mano_zip_container_writer_t *container,
                                      const void *data, size_t size) {
    if (size > container->directory_capacity - container->directory_size) {
        if (container->directory_size > SIZE_MAX - size) {
            return MANO_ERR_RANGE;
        }

        const size_t needed = container->directory_size + size;

        const size_t grown =
            container->directory_capacity == 0U
                ? (needed < 512U ? 512U : needed)
                : (container->directory_capacity > SIZE_MAX / 2U
                       ? needed
                       : container->directory_capacity * 2U);

        const size_t target = grown < needed ? needed : grown;

        uint8_t *replaced = realloc(container->directory, target);

        if (replaced == NULL) {
            return MANO_ERR_ALLOC;
        }

        container->directory = replaced;
        container->directory_capacity = target;
    }

    memcpy(container->directory + container->directory_size, data, size);
    container->directory_size += size;
    return MANO_OK;
}

// @return True when any byte needs the UTF-8 flag so external tools decode the
// name instead of reading the local code page.
static bool needs_utf8_flag(const char *name, size_t name_size) {
    for (size_t index = 0U; index < name_size; ++index) {
        if ((unsigned char)name[index] >= 0x80U) {
            return true;
        }
    }

    return false;
}

mano_zip_container_writer_t *
mano_zip_container_writer_create(mano_zip_writer_t *writer) {
    if (writer == NULL || !mano_zip_writer_valid(writer)) {
        return NULL;
    }

    mano_zip_container_writer_t *container =
        calloc(1U, sizeof(mano_zip_container_writer_t));

    if (container == NULL) {
        return NULL;
    }

    container->writer = writer;
    return container;
}

void mano_zip_container_writer_destroy(mano_zip_container_writer_t *container) {
    if (container == NULL) {
        return;
    }

    free(container->directory);
    free(container);
}

static bool name_usable(const char *name, size_t name_size) {
    if (name == NULL || name_size == 0U ||
        name_size > MANO_ARCHIVE_MAX_NAME_BYTES) {
        return false;
    }

    return memchr(name, '\0', name_size) == NULL;
}

// Compresses `data` into a buffer the caller copies out and frees; an
// incompressible payload keeps its raw form because a stored entry is smaller
// than a deflated one.
static mano_status_t compress_entry(const uint8_t *data, size_t data_size,
                                    uint8_t **out_payload, size_t *out_size,
                                    uint16_t *out_method) {
    if (data_size == 0U) {
        *out_payload = NULL;
        *out_size = 0U;
        *out_method = MANO_ARCHIVE_METHOD_STORED;
        return MANO_OK;
    }

    const mano_bytes_result_t deflated = mano_raw_zlib_deflate(data, data_size);

    if (deflated.status != MANO_OK) {
        return deflated.status;
    }

    if (deflated.size >= data_size) {
        free(deflated.data);

        uint8_t *raw = malloc(data_size);

        if (raw == NULL) {
            return MANO_ERR_ALLOC;
        }

        memcpy(raw, data, data_size);
        *out_payload = raw;
        *out_size = data_size;
        *out_method = MANO_ARCHIVE_METHOD_STORED;
        return MANO_OK;
    }

    *out_payload = deflated.data;
    *out_size = deflated.size;
    *out_method = MANO_ARCHIVE_METHOD_DEFLATED;
    return MANO_OK;
}

// Writes one local header, its name and its payload, refusing any block that
// would push the archive past the 32-bit offsets plain ZIP records.
static mano_status_t write_local_entry(mano_zip_container_writer_t *container,
                                       const char *name, size_t name_size,
                                       const uint8_t *data, size_t data_size,
                                       uint32_t crc, uint16_t *out_method,
                                       uint64_t *out_payload_size) {
    uint8_t *payload = NULL;
    size_t payload_size = 0U;
    uint16_t method = MANO_ARCHIVE_METHOD_STORED;

    const mano_status_t compressed =
        compress_entry(data, data_size, &payload, &payload_size, &method);

    if (compressed != MANO_OK) {
        return compressed;
    }

    const uint64_t offset = mano_zip_writer_position(container->writer);

    const uint64_t header_size =
        (uint64_t)MANO_ARCHIVE_LOCAL_HEADER_LENGTH + (uint64_t)name_size;

    if (offset > MANO_ARCHIVE_MAX_ZIP32 ||
        header_size > MANO_ARCHIVE_MAX_ZIP32 - offset ||
        (uint64_t)payload_size >
            MANO_ARCHIVE_MAX_ZIP32 - offset - header_size) {
        free(payload);
        return MANO_ERR_RANGE;
    }

    uint8_t header[MANO_ARCHIVE_LOCAL_HEADER_LENGTH] = {0};

    const uint16_t flags =
        needs_utf8_flag(name, name_size) ? MANO_ARCHIVE_FLAG_UTF8 : 0U;

    put32(header, 0U, MANO_ARCHIVE_LOCAL_HEADER_SIGNATURE);
    put16(header, 4U, (uint16_t)MANO_ARCHIVE_VERSION);
    put16(header, 6U, flags);
    put16(header, 8U, method);
    put16(header, 10U, (uint16_t)DOS_TIME);
    put16(header, 12U, (uint16_t)DOS_DATE);
    put32(header, 14U, crc);
    put32(header, 18U, (uint32_t)payload_size);
    put32(header, 22U, (uint32_t)data_size);
    put16(header, 26U, (uint16_t)name_size);
    put16(header, 28U, 0U);

    const bool written =
        mano_zip_writer_write(container->writer, header, sizeof(header)) ==
            MANO_OK &&
        mano_zip_writer_write(container->writer, name, name_size) == MANO_OK &&
        (payload_size == 0U || mano_zip_writer_write(container->writer, payload,
                                                     payload_size) == MANO_OK);

    free(payload);

    if (!written) {
        return MANO_ERR_IO;
    }

    *out_method = method;
    *out_payload_size = (uint64_t)payload_size;
    return MANO_OK;
}

// Appends the central directory record that mirrors the local header just
// written, so a reader can trust the two to agree.
static mano_status_t
append_central_entry(mano_zip_container_writer_t *container, const char *name,
                     size_t name_size, uint64_t local_offset, uint64_t raw_size,
                     uint64_t payload_size, uint32_t crc, uint16_t method) {
    uint8_t record[MANO_ARCHIVE_CENTRAL_HEADER_LENGTH] = {0};

    const uint16_t flags =
        needs_utf8_flag(name, name_size) ? MANO_ARCHIVE_FLAG_UTF8 : 0U;

    put32(record, 0U, MANO_ARCHIVE_CENTRAL_HEADER_SIGNATURE);

    put16(record, CDH_VERSION_MADE_OFS, (uint16_t)VERSION_MADE_BY);

    put16(record, CDH_VERSION_NEEDED_OFS, (uint16_t)MANO_ARCHIVE_VERSION);

    put16(record, CDH_BIT_FLAG_OFS, flags);
    put16(record, CDH_METHOD_OFS, method);
    put16(record, CDH_TIME_OFS, (uint16_t)DOS_TIME);
    put16(record, CDH_DATE_OFS, (uint16_t)DOS_DATE);
    put32(record, CDH_CRC32_OFS, crc);
    put32(record, CDH_COMPRESSED_SIZE_OFS, (uint32_t)payload_size);
    put32(record, CDH_UNCOMPRESSED_SIZE_OFS, (uint32_t)raw_size);
    put16(record, CDH_NAME_LEN_OFS, (uint16_t)name_size);
    put16(record, CDH_EXTRA_LEN_OFS, 0U);
    put16(record, CDH_COMMENT_LEN_OFS, 0U);
    put16(record, CDH_DISK_START_OFS, 0U);
    put16(record, CDH_INTERNAL_ATTRS_OFS, 0U);
    put32(record, CDH_EXTERNAL_ATTRS_OFS, 0U);
    put32(record, CDH_LOCAL_HEADER_OFS, (uint32_t)local_offset);

    mano_status_t status = append_directory(container, record, sizeof(record));

    if (status == MANO_OK) {
        status = append_directory(container, name, name_size);
    }

    return status;
}

mano_status_t
mano_zip_container_writer_add(mano_zip_container_writer_t *container,
                              const char *name, size_t name_size,
                              const uint8_t *data, size_t data_size) {
    if (container == NULL || !name_usable(name, name_size)) {
        return MANO_ERR_INVALID;
    }

    if (data == NULL && data_size != 0U) {
        return MANO_ERR_INVALID;
    }

    if (container->finished) {
        return MANO_ERR_STATE;
    }

    // The entry-count field is 16 bits, so the count has to stay inside it.
    if (container->count >= MANO_ARCHIVE_MAX_WRITTEN_ENTRIES) {
        return MANO_ERR_UNSUPPORTED;
    }

    if ((uint64_t)data_size >= MANO_ARCHIVE_MAX_ZIP32) {
        return MANO_ERR_UNSUPPORTED;
    }

    const uint64_t offset = mano_zip_writer_position(container->writer);

    const uint32_t crc = mano_raw_zlib_crc32(0U, data, data_size);

    uint16_t method = MANO_ARCHIVE_METHOD_STORED;
    uint64_t payload_size = 0U;

    mano_status_t status =
        write_local_entry(container, name, name_size, data, data_size, crc,
                          &method, &payload_size);

    if (status != MANO_OK) {
        return status;
    }

    status = append_central_entry(container, name, name_size, offset, data_size,
                                  payload_size, crc, method);

    if (status != MANO_OK) {
        return status;
    }

    container->count += 1U;
    return MANO_OK;
}

// Writes the end record, the trailer that makes the archive findable from its
// tail.
static mano_status_t write_end_record(mano_zip_container_writer_t *container,
                                      uint64_t directory_offset) {
    uint8_t end[MANO_ARCHIVE_END_LENGTH] = {0};

    put32(end, 0U, MANO_ARCHIVE_END_SIGNATURE);
    put16(end, ECDH_THIS_DISK_OFS, 0U);
    put16(end, ECDH_CDIR_DISK_OFS, 0U);
    put16(end, ECDH_ENTRIES_DISK_OFS, (uint16_t)container->count);
    put16(end, ECDH_ENTRIES_TOTAL_OFS, (uint16_t)container->count);
    put32(end, ECDH_CDIR_SIZE_OFS, (uint32_t)container->directory_size);
    put32(end, ECDH_CDIR_OFS_OFS, (uint32_t)directory_offset);
    put16(end, ECDH_COMMENT_LEN_OFS, 0U);

    return mano_zip_writer_write(container->writer, end, sizeof(end)) == MANO_OK
               ? MANO_OK
               : MANO_ERR_IO;
}

mano_status_t
mano_zip_container_writer_finish(mano_zip_container_writer_t *container) {
    if (container == NULL) {
        return MANO_ERR_INVALID;
    }

    if (container->finished) {
        return MANO_ERR_STATE;
    }

    const uint64_t directory_offset =
        mano_zip_writer_position(container->writer);

    const uint64_t total = directory_offset +
                           (uint64_t)container->directory_size +
                           (uint64_t)MANO_ARCHIVE_END_LENGTH;

    if (directory_offset > MANO_ARCHIVE_MAX_ZIP32 ||
        total > MANO_ARCHIVE_MAX_ZIP32) {
        return MANO_ERR_RANGE;
    }

    if (container->directory_size > 0U &&
        mano_zip_writer_write(container->writer, container->directory,
                              container->directory_size) != MANO_OK) {
        return MANO_ERR_IO;
    }

    const mano_status_t status = write_end_record(container, directory_offset);

    if (status != MANO_OK) {
        return status;
    }

    if (mano_zip_writer_finish(container->writer) != MANO_OK) {
        return MANO_ERR_IO;
    }

    container->finished = true;
    return MANO_OK;
}
