#include "manotete/tools/embed/common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MANO_EMBED_LINE_BYTES 16U

mano_embed_bytes_result_t mano_embed_read_file(const char *path) {
    FILE *stream = fopen(path, "rb");

    if (stream == NULL) {
        return (mano_embed_bytes_result_t){MANO_EMBED_IO, NULL, 0U};
    }

    size_t size = 0U;
    uint8_t *data = NULL;

    for (;;) {
        const size_t chunk = 65536U;
        uint8_t *grown = realloc(data, size + chunk + 1U);

        if (grown == NULL) {
            free(data);
            (void)fclose(stream);
            return (mano_embed_bytes_result_t){MANO_EMBED_ALLOC, NULL, 0U};
        }

        data = grown;
        const size_t read = fread(data + size, 1U, chunk, stream);
        size += read;

        if (read < chunk) {
            break;
        }
    }

    const int failed = ferror(stream) != 0;

    (void)fclose(stream);

    if (failed) {
        free(data);
        return (mano_embed_bytes_result_t){MANO_EMBED_IO, NULL, 0U};
    }

    data[size] = 0U;
    return (mano_embed_bytes_result_t){MANO_EMBED_OK, data, size};
}

mano_embed_status_t mano_embed_write_if_changed(const char *path,
                                                const char *data, size_t size) {
    const mano_embed_bytes_result_t existing = mano_embed_read_file(path);

    if (existing.status == MANO_EMBED_OK && existing.size == size &&
        memcmp(existing.data, data, size) == 0) {
        free(existing.data);
        return MANO_EMBED_OK;
    }

    free(existing.data);

    FILE *stream = fopen(path, "wb");

    if (stream == NULL) {
        return MANO_EMBED_IO;
    }

    const size_t written = fwrite(data, 1U, size, stream);
    const int failed = fclose(stream) != 0 || written != size;

    return failed ? MANO_EMBED_IO : MANO_EMBED_OK;
}

mano_deflate_status_t mano_embed_append_c_string(mano_deflate_buffer_t *out,
                                                 const char *text) {
    if (mano_deflate_buffer_append_byte(out, (uint8_t)'"') != MANO_DEFLATE_OK) {
        return MANO_DEFLATE_ALLOC;
    }

    for (const char *cursor = text; *cursor != '\0'; ++cursor) {
        if (*cursor == '\\' || *cursor == '"') {
            if (mano_deflate_buffer_append_byte(out, (uint8_t)'\\') !=
                    MANO_DEFLATE_OK ||
                mano_deflate_buffer_append_byte(out, (uint8_t)*cursor) !=
                    MANO_DEFLATE_OK) {
                return MANO_DEFLATE_ALLOC;
            }
        } else {
            if (mano_deflate_buffer_append_byte(out, (uint8_t)*cursor) !=
                MANO_DEFLATE_OK) {
                return MANO_DEFLATE_ALLOC;
            }
        }
    }

    if (mano_deflate_buffer_append_byte(out, (uint8_t)'"') != MANO_DEFLATE_OK) {
        return MANO_DEFLATE_ALLOC;
    }

    return MANO_DEFLATE_OK;
}

mano_deflate_status_t mano_embed_append_byte_array(mano_deflate_buffer_t *out,
                                                   const uint8_t *data,
                                                   size_t size) {
    static const char MANO_EMBED_HEX[] = "0123456789abcdef";

    if (size == 0U) {
        return mano_deflate_buffer_append_text(out, "    0x00,\n");
    }

    for (size_t start = 0U; start < size; start += MANO_EMBED_LINE_BYTES) {
        if (mano_deflate_buffer_append_text(out, "    ") != MANO_DEFLATE_OK) {
            return MANO_DEFLATE_ALLOC;
        }

        const size_t end = size - start < MANO_EMBED_LINE_BYTES
                               ? size
                               : start + MANO_EMBED_LINE_BYTES;

        for (size_t index = start; index < end; ++index) {
            if (index != start &&
                mano_deflate_buffer_append_text(out, " ") != MANO_DEFLATE_OK) {
                return MANO_DEFLATE_ALLOC;
            }

            // Each byte carries its own comma; the row separator is a single
            // space, matching the reference embedder's ", ".join(...)+",".
            if (mano_deflate_buffer_append_text(out, "0x") != MANO_DEFLATE_OK ||
                mano_deflate_buffer_append_byte(
                    out, (uint8_t)MANO_EMBED_HEX[data[index] >> 4U]) !=
                    MANO_DEFLATE_OK ||
                mano_deflate_buffer_append_byte(
                    out, (uint8_t)MANO_EMBED_HEX[data[index] & 0x0FU]) !=
                    MANO_DEFLATE_OK ||
                mano_deflate_buffer_append_text(out, ",") != MANO_DEFLATE_OK) {
                return MANO_DEFLATE_ALLOC;
            }
        }

        if (mano_deflate_buffer_append_text(out, "\n") != MANO_DEFLATE_OK) {
            return MANO_DEFLATE_ALLOC;
        }
    }

    return MANO_DEFLATE_OK;
}

mano_embed_bytes_result_t mano_embed_compress(const uint8_t *source,
                                              size_t size) {
    mano_deflate_buffer_t compressed;

    mano_deflate_buffer_init(&compressed);

    if (mano_deflate_compress(source, size, &compressed) != MANO_DEFLATE_OK) {
        mano_deflate_buffer_free(&compressed);
        return (mano_embed_bytes_result_t){MANO_EMBED_ALLOC, NULL, 0U};
    }

    mano_deflate_buffer_t restored;

    mano_deflate_buffer_init(&restored);

    const mano_deflate_status_t inflated =
        mano_deflate_decompress(compressed.data, compressed.size, &restored);

    if (inflated != MANO_DEFLATE_OK || restored.size != size ||
        (size != 0U && memcmp(restored.data, source, size) != 0)) {
        mano_deflate_buffer_free(&compressed);
        mano_deflate_buffer_free(&restored);
        return (mano_embed_bytes_result_t){MANO_EMBED_CORRUPT, NULL, 0U};
    }

    mano_deflate_buffer_free(&restored);

    return (mano_embed_bytes_result_t){MANO_EMBED_OK, compressed.data,
                                       compressed.size};
}
