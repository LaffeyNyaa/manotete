#include "manotete/engine/ui/font_bake_codec.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <freetype/freetype.h>
#include <ft2build.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/raw_zlib.h"
#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/types.h"

static const char BAKE_FORMAT_TAG[] = "manotetefontbake1";
static const uint32_t BAKE_FILE_MAGIC = 0x314B4642U;
static const uint32_t BAKE_FILE_FORMAT = 1U;
static const uint32_t BAKE_MAX_RAW_BYTES = 64U * 1024U * 1024U;
static const uint32_t BAKE_MAX_ENTRIES = 200000U;
static const uint32_t BAKE_MAX_TEXEL_SIDE = 1024U;
static const size_t BAKE_HEADER_SIZE = 24U;

typedef struct {
    uint8_t *data;
    size_t size;
    size_t capacity;
} mano_byte_writer_t;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t at;
} mano_byte_reader_t;

static void writer_release(mano_byte_writer_t *writer) {
    free(writer->data);
    writer->data = NULL;
    writer->size = 0U;
    writer->capacity = 0U;
}

static mano_status_t writer_append(mano_byte_writer_t *writer,
                                   const uint8_t *bytes, size_t size) {
    if (size == 0U) {
        return MANO_OK;
    }

    if (size > BAKE_MAX_RAW_BYTES - writer->size) {
        return MANO_ERR_RANGE;
    }

    const size_t needed = writer->size + size;

    if (needed > writer->capacity) {
        size_t grown = writer->capacity == 0U ? 4096U : writer->capacity;

        while (grown < needed) {
            grown *= 2U;
        }

        uint8_t *block = (uint8_t *)realloc(writer->data, grown);

        if (block == NULL) {
            return MANO_ERR_ALLOC;
        }

        writer->data = block;
        writer->capacity = grown;
    }

    memcpy(writer->data + writer->size, bytes, size);
    writer->size = needed;

    return MANO_OK;
}

static mano_status_t writer_u8(mano_byte_writer_t *writer, uint8_t value) {
    return writer_append(writer, &value, 1U);
}

static mano_status_t writer_u16(mano_byte_writer_t *writer, uint16_t value) {
    uint8_t bytes[2];
    mano_bytes_put_u16_le(bytes, value);
    return writer_append(writer, bytes, sizeof(bytes));
}

static mano_status_t writer_u32(mano_byte_writer_t *writer, uint32_t value) {
    uint8_t bytes[4];
    mano_bytes_put_u32_le(bytes, value);
    return writer_append(writer, bytes, sizeof(bytes));
}

static mano_status_t writer_u64(mano_byte_writer_t *writer, uint64_t value) {
    uint8_t bytes[8];
    mano_bytes_put_u64_le(bytes, value);
    return writer_append(writer, bytes, sizeof(bytes));
}

static mano_status_t writer_f32(mano_byte_writer_t *writer, float value) {
    uint32_t bits = 0U;
    memcpy(&bits, &value, sizeof(bits));
    return writer_u32(writer, bits);
}

static mano_status_t reader_take(mano_byte_reader_t *reader, size_t size,
                                 const uint8_t **out) {
    if (size > reader->size - reader->at) {
        return MANO_ERR_PARSE;
    }

    *out = reader->data + reader->at;
    reader->at += size;
    return MANO_OK;
}

static mano_status_t reader_u8(mano_byte_reader_t *reader, uint32_t *out) {
    const uint8_t *part = NULL;

    if (reader_take(reader, 1U, &part) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    *out = part[0];
    return MANO_OK;
}

static mano_status_t reader_u16(mano_byte_reader_t *reader, uint32_t *out) {
    const uint8_t *part = NULL;

    if (reader_take(reader, 2U, &part) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    *out = mano_bytes_get_u16_le(part);
    return MANO_OK;
}

static mano_status_t reader_u32(mano_byte_reader_t *reader, uint32_t *out) {
    const uint8_t *part = NULL;

    if (reader_take(reader, 4U, &part) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    *out = mano_bytes_get_u32_le(part);
    return MANO_OK;
}

static mano_status_t reader_u64(mano_byte_reader_t *reader, uint64_t *out) {
    const uint8_t *part = NULL;

    if (reader_take(reader, 8U, &part) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    *out = mano_bytes_get_u64_le(part);
    return MANO_OK;
}

static mano_status_t reader_f32(mano_byte_reader_t *reader, float *out) {
    uint32_t bits = 0U;

    if (reader_u32(reader, &bits) != MANO_OK) {
        return MANO_ERR_PARSE;
    }

    memcpy(out, &bits, sizeof(bits));
    return MANO_OK;
}

static uint64_t mix_number(uint64_t value, int64_t number) {
    return mano_hash_fnv1a_bytes(&number, sizeof(number), value);
}

static uint64_t mix_blob(uint64_t value, const mano_font_blob_t *blob) {
    if (blob == NULL) {
        return mix_number(value, -1);
    }

    const int64_t size = (int64_t)blob->size;
    value = mix_number(value, size);

    if (blob->bytes == NULL || blob->size == 0U) {
        return value;
    }

    return mano_hash_fnv1a_bytes(blob->bytes, blob->size, value);
}

static int compare_keys(const void *left, const void *right) {
    const uint64_t a = *(const uint64_t *)left;
    const uint64_t b = *(const uint64_t *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

static bool key_is_valid(uint64_t key) {
    const uint64_t face = key >> 32U;
    const uint32_t codepoint = (uint32_t)key;

    return face <= 1U && codepoint < 0x110000U &&
           (codepoint < 0xD800U || codepoint >= 0xE000U);
}

uint64_t mano_font_bake_fingerprint(const mano_font_set_t *fonts,
                                    const char *version) {
    uint64_t value =
        mano_hash_fnv1a_string(BAKE_FORMAT_TAG, sizeof(BAKE_FORMAT_TAG) - 1U);

    value = mano_hash_fnv1a_bytes(version, strlen(version), value);
    value = mix_number(value, FREETYPE_MAJOR);
    value = mix_number(value, FREETYPE_MINOR);
    value = mix_number(value, FREETYPE_PATCH);
    value = mix_number(value, MANO_BAKE_PIXELS_PER_EM);
    value = mix_number(value, MANO_SPREAD_TEXELS);

    if (fonts != NULL) {
        value = mix_blob(value, fonts->body);
        value = mix_blob(value, fonts->title);
        value = mix_blob(value, fonts->fallback);
    } else {
        value = mix_number(value, -1);
        value = mix_number(value, -1);
        value = mix_number(value, -1);
    }

    return value;
}

mano_bytes_result_t
mano_font_bake_encode(uint64_t fingerprint,
                      const mano_baked_glyph_table_t *entries) {
    mano_bytes_result_t result = {MANO_ERR_INVALID, NULL, 0U};

    if (entries == NULL) {
        return result;
    }

    const size_t capacity = mano_baked_glyph_table_capacity(entries);
    uint64_t *keys = (uint64_t *)malloc(capacity * sizeof(uint64_t));

    if (capacity != 0U && keys == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    size_t count = 0U;

    for (size_t index = 0U; index < capacity; ++index) {
        const mano_baked_glyph_entry_t *slot =
            mano_baked_glyph_table_at(entries, index);

        if (slot != NULL && slot->state == MANO_BAKED_GLYPH_SLOT_FILLED) {
            keys[count++] = slot->key;
        }
    }

    if (count == 0U || count > BAKE_MAX_ENTRIES) {
        free(keys);
        result.status = MANO_ERR_RANGE;
        return result;
    }

    qsort(keys, count, sizeof(uint64_t), compare_keys);

    mano_byte_writer_t raw = {NULL, 0U, 0U};
    bool ok = true;

    for (size_t index = 0U; index < count && ok; ++index) {
        const uint64_t key = keys[index];

        const mano_baked_glyph_t *glyph = mano_baked_glyph_table_find(
            (mano_baked_glyph_table_t *)entries, key);

        if (glyph == NULL) {
            ok = false;
            break;
        }

        const bool shows = glyph->visible;

        const bool texels_valid =
            !shows || (glyph->texel_width > 0 && glyph->texel_height > 0 &&
                       (uint32_t)glyph->texel_width <= BAKE_MAX_TEXEL_SIDE &&
                       (uint32_t)glyph->texel_height <= BAKE_MAX_TEXEL_SIDE);

        if (!key_is_valid(key) || !texels_valid) {
            ok = false;
            break;
        }

        const uint32_t texel_width = shows ? (uint32_t)glyph->texel_width : 0U;

        const uint32_t texel_height =
            shows ? (uint32_t)glyph->texel_height : 0U;

        ok = writer_u64(&raw, key) == MANO_OK &&
             writer_u8(&raw, shows ? 1U : 0U) == MANO_OK &&
             writer_u16(&raw, (uint16_t)texel_width) == MANO_OK &&
             writer_u16(&raw, (uint16_t)texel_height) == MANO_OK &&
             writer_f32(&raw, glyph->advance) == MANO_OK &&
             writer_f32(&raw, glyph->width) == MANO_OK &&
             writer_f32(&raw, glyph->height) == MANO_OK &&
             writer_f32(&raw, glyph->bearing_x) == MANO_OK &&
             writer_f32(&raw, glyph->bearing_y) == MANO_OK;

        if (ok && shows) {
            const size_t texels = (size_t)texel_width * (size_t)texel_height;

            ok = glyph->texels != NULL && texels == glyph->texel_size &&
                 writer_append(&raw, glyph->texels, texels) == MANO_OK;
        }
    }

    free(keys);

    if (!ok || raw.size > BAKE_MAX_RAW_BYTES) {
        writer_release(&raw);
        result.status = MANO_ERR_RANGE;
        return result;
    }

    const uint32_t raw_size = (uint32_t)raw.size;

    mano_bytes_result_t compressed = mano_raw_zlib_deflate(raw.data, raw.size);

    writer_release(&raw);

    if (compressed.status != MANO_OK) {
        return compressed;
    }

    if (compressed.data == NULL) {
        return (mano_bytes_result_t){MANO_ERR_ALLOC, NULL, 0U};
    }

    mano_byte_writer_t file = {NULL, 0U, 0U};

    ok = writer_u32(&file, BAKE_FILE_MAGIC) == MANO_OK &&
         writer_u32(&file, BAKE_FILE_FORMAT) == MANO_OK &&
         writer_u64(&file, fingerprint) == MANO_OK &&
         writer_u32(&file, (uint32_t)count) == MANO_OK &&
         writer_u32(&file, raw_size) == MANO_OK &&
         writer_append(&file, compressed.data, compressed.size) == MANO_OK;

    free(compressed.data);

    if (!ok) {
        writer_release(&file);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    result.status = MANO_OK;
    result.data = file.data;
    result.size = file.size;

    return result;
}

mano_status_t mano_font_bake_decode(uint64_t fingerprint, const uint8_t *data,
                                    size_t size,
                                    mano_baked_glyph_table_t *out) {
    if (out == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (size < BAKE_HEADER_SIZE) {
        return MANO_ERR_PARSE;
    }

    mano_byte_reader_t header = {data, size, 0U};
    uint32_t magic = 0U;
    uint32_t format = 0U;
    uint64_t stored = 0U;
    uint32_t count = 0U;
    uint32_t raw_size = 0U;

    if (reader_u32(&header, &magic) != MANO_OK || magic != BAKE_FILE_MAGIC ||
        reader_u32(&header, &format) != MANO_OK || format != BAKE_FILE_FORMAT ||
        reader_u64(&header, &stored) != MANO_OK || stored != fingerprint ||
        reader_u32(&header, &count) != MANO_OK || count == 0U ||
        count > BAKE_MAX_ENTRIES || reader_u32(&header, &raw_size) != MANO_OK ||
        raw_size == 0U || raw_size > BAKE_MAX_RAW_BYTES) {
        return MANO_ERR_PARSE;
    }

    const mano_bytes_result_t raw =
        mano_raw_zlib_inflate(data + header.at, size - header.at, raw_size);

    if (raw.status != MANO_OK || raw.data == NULL) {
        return MANO_ERR_PARSE;
    }

    mano_byte_reader_t rows = {raw.data, raw.size, 0U};
    uint64_t previous = 0U;
    mano_baked_glyph_table_t table;
    mano_baked_glyph_table_init(&table);
    bool ok = true;
    bool alloc_failed = false;

    for (uint32_t index = 0U; index < count && ok; ++index) {
        uint64_t key = 0U;
        uint32_t visible = 0U;
        uint32_t width = 0U;
        uint32_t height = 0U;
        float advance = 0.0F;
        float glyph_width = 0.0F;
        float glyph_height = 0.0F;
        float bearing_x = 0.0F;
        float bearing_y = 0.0F;

        ok = reader_u64(&rows, &key) == MANO_OK &&
             reader_u8(&rows, &visible) == MANO_OK &&
             reader_u16(&rows, &width) == MANO_OK &&
             reader_u16(&rows, &height) == MANO_OK &&
             reader_f32(&rows, &advance) == MANO_OK &&
             reader_f32(&rows, &glyph_width) == MANO_OK &&
             reader_f32(&rows, &glyph_height) == MANO_OK &&
             reader_f32(&rows, &bearing_x) == MANO_OK &&
             reader_f32(&rows, &bearing_y) == MANO_OK;

        const uint64_t face = key >> 32U;
        const uint32_t codepoint = (uint32_t)key;
        const bool shows = visible == 1U;

        if (!ok || (index > 0U && key <= previous) || !key_is_valid(key) ||
            visible > 1U || shows != (width != 0U) || shows != (height != 0U) ||
            (shows &&
             (width > BAKE_MAX_TEXEL_SIDE || height > BAKE_MAX_TEXEL_SIDE))) {
            ok = false;
            break;
        }

        const uint8_t *texels = NULL;
        const size_t texel_count = (size_t)width * (size_t)height;

        if (shows && reader_take(&rows, texel_count, &texels) != MANO_OK) {
            ok = false;
            break;
        }

        mano_baked_glyph_t *slot =
            mano_baked_glyph_table_claim(&table, key, NULL);

        if (slot == NULL) {
            alloc_failed = true;
            ok = false;
            break;
        }

        slot->face = (mano_font_face_t)face;
        slot->codepoint = codepoint;
        slot->visible = shows;
        slot->advance = advance;
        slot->width = glyph_width;
        slot->height = glyph_height;
        slot->bearing_x = bearing_x;
        slot->bearing_y = bearing_y;
        slot->texel_width = (int)width;
        slot->texel_height = (int)height;
        slot->texel_size = texel_count;

        if (shows) {
            slot->texels = (uint8_t *)malloc(texel_count);

            if (slot->texels == NULL) {
                alloc_failed = true;
                ok = false;
                break;
            }

            memcpy(slot->texels, texels, texel_count);
        }

        previous = key;
    }

    free(raw.data);

    if (ok && rows.at != rows.size) {
        ok = false;
    }

    if (!ok) {
        mano_baked_glyph_table_release(&table);
        return alloc_failed ? MANO_ERR_ALLOC : MANO_ERR_PARSE;
    }

    *out = table;
    return MANO_OK;
}
