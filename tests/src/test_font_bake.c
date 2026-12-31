#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/font_bake_codec.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/text_rasterizer_types.h"
#include "manotete/tests/test_harness.h"

static bool add_glyph(mano_baked_glyph_table_t *table, mano_font_face_t face,
                      uint32_t codepoint, bool visible, float advance,
                      int texel_width, int texel_height, uint8_t seed) {
    const uint64_t key = mano_glyph_key(face, codepoint);
    mano_baked_glyph_t *slot = mano_baked_glyph_table_claim(table, key, NULL);

    if (slot == NULL) {
        return false;
    }

    slot->face = face;
    slot->codepoint = codepoint;
    slot->visible = visible;
    slot->advance = advance;

    if (!visible) {
        return true;
    }

    const size_t texel_size = (size_t)texel_width * (size_t)texel_height;
    uint8_t *texels = (uint8_t *)malloc(texel_size);

    if (texels == NULL) {
        return false;
    }

    for (size_t index = 0U; index < texel_size; ++index) {
        texels[index] = (uint8_t)(seed + (unsigned)(index * 13U));
    }

    slot->width = 0.5F;
    slot->height = 0.25F;
    slot->bearing_x = -0.125F;
    slot->bearing_y = 0.375F;
    slot->texel_width = texel_width;
    slot->texel_height = texel_height;
    slot->texel_size = texel_size;
    slot->texels = texels;
    return true;
}

static void check_texels(const mano_baked_glyph_t *glyph, int width, int height,
                         uint8_t seed) {
    MANO_CHECK(glyph != NULL);

    if (glyph == NULL) {
        return;
    }

    MANO_CHECK_EQ_INT(width, glyph->texel_width);
    MANO_CHECK_EQ_INT(height, glyph->texel_height);
    MANO_CHECK_EQ_UINT((size_t)width * (size_t)height, glyph->texel_size);

    if (width == 0 || height == 0) {
        MANO_CHECK(glyph->texels == NULL);
        return;
    }

    MANO_CHECK(glyph->texels != NULL);

    if (glyph->texels == NULL) {
        return;
    }

    const size_t count = (size_t)width * (size_t)height;
    bool matches = true;

    for (size_t index = 0U; index < count; ++index) {
        if (glyph->texels[index] != (uint8_t)(seed + (unsigned)(index * 13U))) {
            matches = false;
        }
    }

    MANO_CHECK(matches);
}

static void check_round_trip(void) {
    const uint64_t fingerprint = 0x0123456789ABCDEFULL;
    const size_t encoded_entry_size = 33U;
    mano_baked_glyph_table_t source;
    mano_baked_glyph_table_init(&source);

    const bool added =
        add_glyph(&source, MANO_FONT_FACE_BODY, 'A', true, 0.75F, 4, 3, 7U) &&
        add_glyph(&source, MANO_FONT_FACE_BODY, ' ', false, 0.35F, 0, 0, 0U) &&
        add_glyph(&source, MANO_FONT_FACE_TITLE, 0x4E2DU, true, 1.0F, 2, 2,
                  91U);

    MANO_REQUIRE(added);

    const mano_bytes_result_t encoded =
        mano_font_bake_encode(fingerprint, &source);

    MANO_REQUIRE(encoded.status == MANO_OK);
    MANO_REQUIRE(encoded.data != NULL);

    MANO_CHECK(encoded.size > 24U);
    MANO_CHECK_EQ_UINT(0x314B4642U, mano_bytes_get_u32_le(encoded.data));
    MANO_CHECK_EQ_UINT(1U, mano_bytes_get_u32_le(encoded.data + 4U));
    MANO_CHECK_EQ_UINT(fingerprint, mano_bytes_get_u64_le(encoded.data + 8U));
    MANO_CHECK_EQ_UINT(3U, mano_bytes_get_u32_le(encoded.data + 16U));
    MANO_CHECK_EQ_UINT(3U * encoded_entry_size + 12U + 4U,
                       mano_bytes_get_u32_le(encoded.data + 20U));

    const mano_bytes_result_t again =
        mano_font_bake_encode(fingerprint, &source);

    MANO_CHECK(again.status == MANO_OK && again.data != NULL);

    if (again.data != NULL) {
        MANO_CHECK_EQ_UINT(encoded.size, again.size);
        MANO_CHECK(again.size == encoded.size &&
                   memcmp(encoded.data, again.data, encoded.size) == 0);
    }

    free(again.data);

    mano_baked_glyph_table_t decoded;
    mano_baked_glyph_table_init(&decoded);

    const mano_status_t status = mano_font_bake_decode(
        fingerprint, encoded.data, encoded.size, &decoded);

    MANO_CHECK(status == MANO_OK);

    if (status == MANO_OK) {
        MANO_CHECK_EQ_UINT(3U, decoded.count);

        const mano_baked_glyph_t *title = mano_baked_glyph_table_find(
            &decoded, mano_glyph_key(MANO_FONT_FACE_TITLE, 0x4E2DU));

        MANO_CHECK(title != NULL);

        if (title != NULL) {
            MANO_CHECK(title->face == MANO_FONT_FACE_TITLE);
            MANO_CHECK_EQ_UINT(0x4E2DU, title->codepoint);
            MANO_CHECK(title->visible);
            MANO_CHECK(title->advance == 1.0F);
            MANO_CHECK(title->width == 0.5F);
            MANO_CHECK(title->height == 0.25F);
            MANO_CHECK(title->bearing_x == -0.125F);
            MANO_CHECK(title->bearing_y == 0.375F);
            check_texels(title, 2, 2, 91U);
        }

        const mano_baked_glyph_t *body = mano_baked_glyph_table_find(
            &decoded, mano_glyph_key(MANO_FONT_FACE_BODY, 'A'));

        MANO_CHECK(body != NULL);

        if (body != NULL) {
            MANO_CHECK(body->face == MANO_FONT_FACE_BODY);
            MANO_CHECK_EQ_UINT('A', body->codepoint);
            MANO_CHECK(body->visible);
            MANO_CHECK(body->advance == 0.75F);
            MANO_CHECK(body->width == 0.5F);
            MANO_CHECK(body->height == 0.25F);
            MANO_CHECK(body->bearing_x == -0.125F);
            MANO_CHECK(body->bearing_y == 0.375F);
            check_texels(body, 4, 3, 7U);
        }

        const mano_baked_glyph_t *space = mano_baked_glyph_table_find(
            &decoded, mano_glyph_key(MANO_FONT_FACE_BODY, ' '));

        MANO_CHECK(space != NULL);

        if (space != NULL) {
            MANO_CHECK(space->face == MANO_FONT_FACE_BODY);
            MANO_CHECK_EQ_UINT(' ', space->codepoint);
            MANO_CHECK(!space->visible);
            MANO_CHECK(space->advance == 0.35F);
            MANO_CHECK(space->width == 0.0F);
            MANO_CHECK(space->height == 0.0F);
            check_texels(space, 0, 0, 0U);
        }
    }

    mano_baked_glyph_table_release(&decoded);
    free(encoded.data);
    mano_baked_glyph_table_release(&source);
}

static void check_encode_guards(void) {
    mano_baked_glyph_table_t empty;
    mano_baked_glyph_table_init(&empty);

    MANO_CHECK(mano_font_bake_encode(1U, NULL).status == MANO_ERR_INVALID);
    MANO_CHECK(mano_font_bake_encode(1U, &empty).status == MANO_ERR_RANGE);

    mano_baked_glyph_table_t oversized;
    mano_baked_glyph_table_init(&oversized);

    MANO_REQUIRE(add_glyph(&oversized, MANO_FONT_FACE_BODY, 'A', true, 0.5F,
                           1025, 1, 3U));

    const mano_bytes_result_t result = mano_font_bake_encode(1U, &oversized);

    MANO_CHECK(result.status == MANO_ERR_RANGE);
    MANO_CHECK(result.data == NULL);
    free(result.data);
    mano_baked_glyph_table_release(&oversized);

    mano_baked_glyph_table_t bad_key;
    mano_baked_glyph_table_init(&bad_key);

    const uint64_t invalid_key = (2ULL << 32U) | (uint64_t)'A';
    mano_baked_glyph_t *slot =
        mano_baked_glyph_table_claim(&bad_key, invalid_key, NULL);

    MANO_REQUIRE(slot != NULL);

    slot->face = MANO_FONT_FACE_BODY;
    slot->codepoint = 'A';
    slot->visible = false;
    slot->advance = 0.5F;

    const mano_bytes_result_t rejected = mano_font_bake_encode(1U, &bad_key);

    MANO_CHECK(rejected.status == MANO_ERR_RANGE);
    free(rejected.data);
    mano_baked_glyph_table_release(&bad_key);
}

static void check_rejections(void) {
    const uint64_t fingerprint = 0xA5A5A5A5A5A5A5A5ULL;
    const uint32_t max_raw_size = 64U * 1024U * 1024U;
    mano_baked_glyph_table_t source;
    mano_baked_glyph_table_init(&source);

    MANO_REQUIRE(
        add_glyph(&source, MANO_FONT_FACE_BODY, 'B', true, 0.6F, 3, 2, 17U));

    const mano_bytes_result_t encoded =
        mano_font_bake_encode(fingerprint, &source);

    MANO_REQUIRE(encoded.status == MANO_OK);
    MANO_REQUIRE(encoded.data != NULL);

    mano_baked_glyph_table_t untouched;
    mano_baked_glyph_table_init(&untouched);

    MANO_CHECK(mano_font_bake_decode(fingerprint, encoded.data, encoded.size,
                                     NULL) == MANO_ERR_INVALID);
    MANO_CHECK(mano_font_bake_decode(fingerprint, NULL, 0U, &untouched) ==
               MANO_ERR_PARSE);
    MANO_CHECK(mano_font_bake_decode(fingerprint, NULL, 24U, &untouched) ==
               MANO_ERR_INVALID);
    MANO_CHECK(mano_font_bake_decode(fingerprint, encoded.data, 10U,
                                     &untouched) == MANO_ERR_PARSE);
    MANO_CHECK(mano_font_bake_decode(fingerprint ^ 1ULL, encoded.data,
                                     encoded.size,
                                     &untouched) == MANO_ERR_PARSE);
    MANO_CHECK(untouched.items == NULL);
    MANO_CHECK_EQ_UINT(0U, untouched.capacity);
    MANO_CHECK_EQ_UINT(0U, untouched.count);

    MANO_CHECK(mano_font_bake_decode(fingerprint, encoded.data,
                                     encoded.size - 1U,
                                     &untouched) == MANO_ERR_PARSE);

    uint8_t *broken = (uint8_t *)malloc(encoded.size + 1U);

    MANO_REQUIRE(broken != NULL);

    memcpy(broken, encoded.data, encoded.size);
    broken[encoded.size] = 0U;

    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size + 1U,
                                     &untouched) == MANO_ERR_PARSE);

    memcpy(broken, encoded.data, encoded.size);
    mano_bytes_put_u32_le(broken + 20U, 0U);
    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size,
                                     &untouched) == MANO_ERR_PARSE);

    memcpy(broken, encoded.data, encoded.size);
    mano_bytes_put_u32_le(broken + 20U, max_raw_size + 1U);
    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size,
                                     &untouched) == MANO_ERR_PARSE);

    memcpy(broken, encoded.data, encoded.size);
    mano_bytes_put_u32_le(broken, 0U);
    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size,
                                     &untouched) == MANO_ERR_PARSE);

    memcpy(broken, encoded.data, encoded.size);
    mano_bytes_put_u32_le(broken + 4U, 0U);
    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size,
                                     &untouched) == MANO_ERR_PARSE);

    memcpy(broken, encoded.data, encoded.size);
    mano_bytes_put_u32_le(broken + 16U, 0U);
    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size,
                                     &untouched) == MANO_ERR_PARSE);

    memcpy(broken, encoded.data, encoded.size);
    mano_bytes_put_u64_le(broken + 8U, fingerprint ^ 1ULL);
    MANO_CHECK(mano_font_bake_decode(fingerprint, broken, encoded.size,
                                     &untouched) == MANO_ERR_PARSE);

    MANO_CHECK(untouched.items == NULL);
    MANO_CHECK_EQ_UINT(0U, untouched.count);

    free(broken);
    free(encoded.data);
    mano_baked_glyph_table_release(&source);
}

void mano_tests_font_bake(void) {
    check_round_trip();
    check_encode_guards();
    check_rejections();
}
