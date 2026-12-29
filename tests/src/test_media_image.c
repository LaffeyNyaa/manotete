#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/media/image_resizer.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/tests/test_harness.h"

// A 2x2 RGBA8 PNG written by a standard encoder: (255,0,0,255), (0,255,0,128),
// (0,0,255,255), (255,255,255,0), rows top to bottom.
static const uint8_t PNG_2X2[] = {
    0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU, 0x00U, 0x00U,
    0x00U, 0x0DU, 0x49U, 0x48U, 0x44U, 0x52U, 0x00U, 0x00U, 0x00U, 0x02U,
    0x00U, 0x00U, 0x00U, 0x02U, 0x08U, 0x06U, 0x00U, 0x00U, 0x00U, 0x72U,
    0xB6U, 0x0DU, 0x24U, 0x00U, 0x00U, 0x00U, 0x15U, 0x49U, 0x44U, 0x41U,
    0x54U, 0x78U, 0xDAU, 0x63U, 0xF8U, 0xCFU, 0xC0U, 0xF0U, 0x1FU, 0x08U,
    0x1BU, 0x18U, 0x80U, 0x34U, 0x08U, 0x30U, 0x00U, 0x00U, 0x43U, 0xD3U,
    0x08U, 0x79U, 0x78U, 0xCEU, 0x21U, 0xCCU, 0x00U, 0x00U, 0x00U, 0x00U,
    0x49U, 0x45U, 0x4EU, 0x44U, 0xAEU, 0x42U, 0x60U, 0x82U,
};

static mano_image_t *solid(int width, int height, uint8_t level,
                           uint8_t alpha) {
    mano_image_t *image = NULL;

    if (mano_image_create(width, height, &image) != MANO_OK) {
        return NULL;
    }

    uint8_t *pixels = mano_image_pixels(image);

    for (size_t index = 0U; index < mano_image_size(image); index += 4U) {
        pixels[index] = level;
        pixels[index + 1U] = level;
        pixels[index + 2U] = level;
        pixels[index + 3U] = alpha;
    }

    return image;
}

static void check_premultiply_and_resample(void) {
    // (200 * 128 + 127) / 255 = 100.
    mano_image_t *image = solid(2, 1, 200U, 128U);
    MANO_REQUIRE(image != NULL);
    mano_image_premultiply_alpha(image);
    const uint8_t *pixels = mano_image_const_pixels(image);
    MANO_CHECK_EQ_UINT(100U, pixels[0]);
    MANO_CHECK_EQ_UINT(128U, pixels[3]);
    mano_image_destroy(image);

    const uint8_t flat[16] = {
        120U, 60U, 30U, 200U, 120U, 60U, 30U, 200U,
        120U, 60U, 30U, 200U, 120U, 60U, 30U, 200U,
    };

    uint8_t grown[64] = {0};
    const mano_image_extent_t two = {2, 2};
    const mano_image_extent_t four = {4, 4};

    MANO_CHECK_EQ_INT(MANO_OK,
                      mano_image_resizer_resample(flat, sizeof(flat), two,
                                                  grown, sizeof(grown), four));

    for (size_t index = 0U; index < sizeof(grown); index += 4U) {
        MANO_CHECK_EQ_UINT(120U, grown[index]);
        MANO_CHECK_EQ_UINT(200U, grown[index + 3U]);
    }

    MANO_CHECK_EQ_INT(MANO_ERR_RANGE,
                      mano_image_resizer_resample(flat, sizeof(flat), two,
                                                  grown, sizeof(grown), two));

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_image_resizer_resample(flat, sizeof(flat),
                                                  (mano_image_extent_t){0, 2},
                                                  grown, sizeof(grown), four));
}

static void check_scaling(void) {
    mano_image_t *wide = solid(400, 100, 200U, 255U);
    MANO_REQUIRE(wide != NULL);
    MANO_CHECK_EQ_INT(MANO_OK, mano_image_scale_to_fit(wide, 50));
    MANO_CHECK_EQ_INT(50, mano_image_width(wide));
    MANO_CHECK_EQ_INT(13, mano_image_height(wide));
    MANO_CHECK_EQ_UINT(50U * 13U * 4U, mano_image_size(wide));
    mano_image_destroy(wide);

    mano_image_t *square = solid(40, 10, 60U, 255U);
    MANO_REQUIRE(square != NULL);
    MANO_CHECK_EQ_INT(MANO_OK, mano_image_scale_to_square(square, 8));
    MANO_CHECK_EQ_INT(8, mano_image_width(square));
    MANO_CHECK_EQ_INT(8, mano_image_height(square));
    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_image_scale_to_square(square, 0));
    mano_image_destroy(square);
}

static void check_decode_and_file(void) {
    mano_image_t *image = NULL;

    MANO_REQUIRE(MANO_OK ==
                 mano_image_decode(PNG_2X2, sizeof(PNG_2X2), &image));

    MANO_REQUIRE(image != NULL);
    MANO_CHECK_EQ_INT(2, mano_image_width(image));
    MANO_CHECK_EQ_INT(2, mano_image_height(image));

    const uint8_t expected[16] = {
        255U, 0U, 0U,   255U, 0U,   255U, 0U,   128U,
        0U,   0U, 255U, 255U, 255U, 255U, 255U, 0U,
    };

    MANO_CHECK(memcmp(mano_image_const_pixels(image), expected, 16U) == 0);
    mano_image_destroy(image);

    const uint8_t garbage[8] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    image = NULL;

    MANO_CHECK_EQ_INT(MANO_ERR_PARSE,
                      mano_image_decode(garbage, sizeof(garbage), &image));

    MANO_CHECK(image == NULL);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_image_decode(PNG_2X2, sizeof(PNG_2X2), NULL));

    const char *root = mano_tests_temp_dir();
    MANO_REQUIRE(MANO_OK == mano_file_io_make_dir(root, strlen(root)));

    const mano_text_result_t path =
        mano_file_join(root, strlen(root), "manotete-media-image.webp", 25U);

    MANO_REQUIRE(path.status == MANO_OK);

    mano_image_t *created = solid(4, 4, 200U, 255U);
    MANO_REQUIRE(created != NULL);

    MANO_CHECK_EQ_INT(MANO_OK, mano_image_save_webp(created, path.text,
                                                    strlen(path.text), 90.0F));

    mano_image_destroy(created);

    mano_image_t *loaded = NULL;

    MANO_REQUIRE(MANO_OK ==
                 mano_image_load(path.text, strlen(path.text), &loaded));

    MANO_REQUIRE(loaded != NULL);
    MANO_CHECK_EQ_INT(4, mano_image_width(loaded));
    MANO_CHECK_EQ_INT(4, mano_image_height(loaded));
    MANO_CHECK(mano_image_const_pixels(loaded)[0] > 180U);
    MANO_CHECK_EQ_UINT(255U, mano_image_const_pixels(loaded)[3]);
    mano_image_destroy(loaded);

    (void)mano_file_io_remove_quiet(path.text, strlen(path.text));
    free(path.text);
}

void mano_tests_media_image(void) {
    check_premultiply_and_resample();
    check_scaling();
    check_decode_and_file();
}
