#include "manotete/engine/gpu/gl_program_cache.h"

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/format.h"
#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_api_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"

#include "locales_embedded.h"
#include "shaders_embedded.h"

struct mano_gl_program_cache {
    char *directory;
    size_t directory_size;
};

static bool is_space(char character) {
    return character == ' ' || character == '\t' || character == '\n' ||
           character == '\r';
}

// Reads one unsigned integer in the given base from the counted text starting
// at `*cursor`, skipping leading whitespace; on success `*cursor` advances
// past the digits. Parsing the meta by hand keeps the file format independent
// of locale and of a trailing terminator.
static mano_status_t read_number(const char *source, size_t source_size,
                                 size_t *cursor, unsigned base,
                                 uint64_t *value) {
    size_t at = *cursor;

    while (at < source_size && is_space(source[at])) {
        ++at;
    }

    if (at >= source_size) {
        return MANO_ERR_PARSE;
    }

    uint64_t result = 0U;
    size_t digits = 0U;

    while (at < source_size) {
        const char character = source[at];
        unsigned digit = 0U;

        if (character >= '0' && character <= '9') {
            digit = (unsigned)(character - '0');
        } else if (base == 16U && character >= 'a' && character <= 'f') {
            digit = (unsigned)(character - 'a') + 10U;
        } else if (base == 16U && character >= 'A' && character <= 'F') {
            digit = (unsigned)(character - 'A') + 10U;
        } else {
            break;
        }

        if (digit >= base) {
            break;
        }

        result = (result * base) + digit;
        ++at;
        ++digits;
    }

    if (digits == 0U) {
        return MANO_ERR_PARSE;
    }

    *cursor = at;
    *value = result;
    return MANO_OK;
}

uint64_t mano_gl_program_cache_fingerprint(const mano_gl_api_t *api,
                                           const char *vertex_source,
                                           size_t vertex_source_size,
                                           const char *fragment_source,
                                           size_t fragment_source_size) {
    const char *raw_version = NULL;
    const char *raw_renderer = NULL;

    if (api != NULL && api->get_string != NULL) {
        raw_version = api->get_string(MANO_GL_VERSION);
        raw_renderer = api->get_string(MANO_GL_RENDERER_NAME);
    }

    // A NULL GL string hashes as an empty text, so a context that exposes no
    // version still yields a stable fingerprint instead of failing.
    const char *version = raw_version == NULL ? "" : raw_version;
    const char *renderer = raw_renderer == NULL ? "" : raw_renderer;

    const char *const marker = MANO_GL_PROGRAM_CACHE_FORMAT;
    const size_t marker_size = sizeof(MANO_GL_PROGRAM_CACHE_FORMAT) - 1U;

    uint64_t hash =
        mano_hash_fnv1a_bytes(marker, marker_size, MANO_HASH_FNV1A_OFFSET);

    hash = mano_hash_fnv1a_bytes(vertex_source == NULL ? "" : vertex_source,
                                 vertex_source_size, hash);

    hash = mano_hash_fnv1a_bytes(fragment_source == NULL ? "" : fragment_source,
                                 fragment_source_size, hash);

    hash = mano_hash_fnv1a_bytes(version, strlen(version), hash);

    hash = mano_hash_fnv1a_bytes(renderer, strlen(renderer), hash);
    return hash;
}

bool mano_gl_program_cache_parse_meta(const char *meta, size_t meta_size,
                                      uint64_t identity, uint32_t *format,
                                      int *length) {
    if (format == NULL || length == NULL) {
        return false;
    }

    const char *const marker = MANO_GL_PROGRAM_CACHE_FORMAT;
    const size_t marker_size = sizeof(MANO_GL_PROGRAM_CACHE_FORMAT) - 1U;

    if (meta == NULL || meta_size < marker_size ||
        memcmp(meta, marker, marker_size) != 0) {
        return MANO_ERR_PARSE;
    }

    size_t cursor = marker_size;
    uint64_t stored = 0U;
    uint64_t parsed_format = 0U;
    uint64_t parsed_length = 0U;

    if (read_number(meta, meta_size, &cursor, 16U, &stored) != MANO_OK ||
        read_number(meta, meta_size, &cursor, 10U, &parsed_format) != MANO_OK ||
        read_number(meta, meta_size, &cursor, 10U, &parsed_length) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    if (stored != identity || parsed_length == 0U ||
        parsed_length > (uint64_t)INT32_MAX) {
        return MANO_ERR_PARSE;
    }

    *format = (uint32_t)parsed_format;
    *length = (int)parsed_length;
    return MANO_OK;
}

mano_gl_program_cache_t *mano_gl_program_cache_create(const char *directory,
                                                      size_t directory_size) {
    mano_gl_program_cache_t *cache =
        calloc(1U, sizeof(mano_gl_program_cache_t));

    if (cache == NULL) {
        return NULL;
    }

    char *copy = malloc(directory_size + 1U);

    if (copy == NULL) {
        free(cache);
        return NULL;
    }

    if (directory_size > 0U && directory != NULL) {
        memcpy(copy, directory, directory_size);
    }

    copy[directory_size] = '\0';
    cache->directory = copy;
    cache->directory_size = directory_size;
    return cache;
}

void mano_gl_program_cache_destroy(mano_gl_program_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    free(cache->directory);
    free(cache);
}

static bool cache_enabled(const mano_gl_program_cache_t *cache) {
    return cache != NULL && cache->directory != NULL &&
           cache->directory_size > 0U;
}

// Reads `program.meta` and validates it against `identity`.
static mano_status_t read_meta(const mano_gl_program_cache_t *cache,
                               uint64_t identity, uint32_t *format,
                               int *length) {
    const size_t name_size = sizeof(MANO_GL_PROGRAM_CACHE_META_NAME) - 1U;

    const mano_text_result_t path =
        mano_file_join(cache->directory, cache->directory_size,
                       MANO_GL_PROGRAM_CACHE_META_NAME, name_size);

    if (path.status != MANO_OK || path.text == NULL) {
        free(path.text);
        return MANO_ERR_NOT_FOUND;
    }

    const mano_text_result_t meta =
        mano_file_io_read_text(path.text, strlen(path.text));

    bool parsed = false;

    if (meta.status == MANO_OK && meta.text != NULL) {
        parsed = mano_gl_program_cache_parse_meta(meta.text, strlen(meta.text),
                                                  identity, format, length);
    }

    free(meta.text);
    free(path.text);
    return parsed ? MANO_OK : MANO_ERR_STATE;
}

mano_gl_program_cache_load_result_t
mano_gl_program_cache_load(mano_gl_program_cache_t *cache,
                           const mano_gl_api_t *api) {
    mano_gl_program_cache_load_result_t result = {
        .status = MANO_ERR_NOT_FOUND,
        .program = 0U,
    };

    if (!cache_enabled(cache) || api == NULL || api->create_program == NULL) {
        return result;
    }

    const uint64_t identity = mano_gl_program_cache_fingerprint(
        api, mano_engine_shaders_ui_vert.data, mano_engine_shaders_ui_vert.size,
        mano_engine_shaders_ui_frag.data, mano_engine_shaders_ui_frag.size);

    uint32_t format = 0U;
    int length = 0;

    if (read_meta(cache, identity, &format, &length) != MANO_OK) {
        result.status = MANO_ERR_STATE;
        return result;
    }

    const size_t name_size = sizeof(MANO_GL_PROGRAM_CACHE_BINARY_NAME) - 1U;

    const mano_text_result_t path =
        mano_file_join(cache->directory, cache->directory_size,
                       MANO_GL_PROGRAM_CACHE_BINARY_NAME, name_size);

    if (path.status != MANO_OK || path.text == NULL) {
        free(path.text);
        result.status = MANO_ERR_STATE;
        return result;
    }

    const mano_bytes_result_t binary =
        mano_file_io_read(path.text, strlen(path.text));

    free(path.text);

    if (binary.status != MANO_OK || binary.data == NULL ||
        binary.size != (size_t)length) {
        free(binary.data);
        result.status = MANO_ERR_STATE;
        return result;
    }

    const uint32_t program = api->create_program();

    if (program == 0U) {
        free(binary.data);
        result.status = MANO_ERR_STATE;
        return result;
    }

    api->program_binary(program, format, binary.data, length);

    free(binary.data);

    int status = 0;

    api->get_program_iv(program, MANO_GL_LINK_STATUS, &status);

    if (status == 0) {
        api->delete_program(program);
        result.status = MANO_ERR_STATE;
        return result;
    }

    result.status = MANO_OK;
    result.program = program;
    return result;
}

// Writes the binary under its cache name when the join succeeds.
static void store_binary(const mano_gl_program_cache_t *cache,
                         const uint8_t *binary, size_t binary_size) {
    const size_t name_size = sizeof(MANO_GL_PROGRAM_CACHE_BINARY_NAME) - 1U;

    const mano_text_result_t path =
        mano_file_join(cache->directory, cache->directory_size,
                       MANO_GL_PROGRAM_CACHE_BINARY_NAME, name_size);

    if (path.status == MANO_OK && path.text != NULL) {
        (void)mano_file_io_write(path.text, strlen(path.text), binary,
                                 binary_size);
    }

    free(path.text);
}

// Writes `program.meta` naming the driver format, the exported length and the
// fingerprint; the 16-digit hex identity is emitted as two zero-padded 32-bit
// halves so the renderer's `%08x` conversions stay exact.
static void store_meta(const mano_gl_program_cache_t *cache,
                       const mano_gl_api_t *api, uint32_t format, int written) {
    const size_t name_size = sizeof(MANO_GL_PROGRAM_CACHE_META_NAME) - 1U;

    const mano_text_result_t path =
        mano_file_join(cache->directory, cache->directory_size,
                       MANO_GL_PROGRAM_CACHE_META_NAME, name_size);

    if (path.status != MANO_OK || path.text == NULL) {
        free(path.text);
        return;
    }

    const uint64_t identity = mano_gl_program_cache_fingerprint(
        api, mano_engine_shaders_ui_vert.data, mano_engine_shaders_ui_vert.size,
        mano_engine_shaders_ui_frag.data, mano_engine_shaders_ui_frag.size);

    const mano_text_result_t meta = mano_format_render(
        "%s %08x%08x %u %u\n", MANO_GL_PROGRAM_CACHE_FORMAT,
        (unsigned int)(identity >> 32), (unsigned int)(identity & 0xFFFFFFFFU),
        (unsigned int)format, (unsigned int)written);

    if (meta.status == MANO_OK && meta.text != NULL) {
        (void)mano_file_io_write_text(path.text, strlen(path.text), meta.text,
                                      strlen(meta.text));
    }

    free(meta.text);
    free(path.text);
}

void mano_gl_program_cache_store(mano_gl_program_cache_t *cache,
                                 const mano_gl_api_t *api, uint32_t program) {
    if (!cache_enabled(cache) || api == NULL || api->create_program == NULL ||
        program == 0U) {
        return;
    }

    int binary_formats = 0;

    api->get_integerv(MANO_GL_NUM_PROGRAM_BINARY_FORMATS, &binary_formats);

    if (binary_formats <= 0) {
        mano_log_message(MANO_LOG_LEVEL_INFO,
                         mano_i18n_embedded_key_logGlNoProgramBinary);

        return;
    }

    int length = 0;

    api->get_program_iv(program, MANO_GL_PROGRAM_BINARY_LENGTH, &length);

    if (length <= 0) {
        return;
    }

    uint8_t *binary = malloc((size_t)length);

    if (binary == NULL) {
        return;
    }

    uint32_t format = 0U;
    int written = 0;

    api->get_program_binary(program, length, &written, &format, binary);

    if (written <= 0) {
        free(binary);
        return;
    }

    store_binary(cache, binary, (size_t)written);
    store_meta(cache, api, format, written);
    free(binary);
}

#else

extern int mano_gl_program_cache_stub;

#endif
