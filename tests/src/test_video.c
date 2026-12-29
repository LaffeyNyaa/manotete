#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/video/video_bitrate.h"
#include "manotete/engine/video/yuv420.h"
#include "manotete/tests/test_harness.h"

static mano_yuv420_layout_t tight_layout(int width, int height) {
    const mano_yuv420_layout_t layout = {width, height, width, height};
    return layout;
}

static void check_sizes(void) {
    MANO_CHECK_EQ_UINT(0U, mano_yuv420_frame_bytes(0, 8));
    MANO_CHECK_EQ_UINT(6U, mano_yuv420_frame_bytes(2, 2));

    MANO_CHECK_EQ_UINT(32U, mano_yuv420_aligned_dimension(2));

    MANO_CHECK_EQ_UINT(0U, mano_yuv420_aligned_dimension(0));

    MANO_CHECK_EQ_UINT(64U, mano_yuv420_aligned_dimension(33));

    // A tightly packed I420 frame is width * height * 3 / 2 bytes.
    const mano_yuv420_layout_t layout = tight_layout(4, 4);

    MANO_CHECK_EQ_UINT(24U, mano_yuv420_layout_bytes(layout, false));

    MANO_CHECK_EQ_UINT(24U, mano_yuv420_layout_bytes(layout, true));

    // A strided layout starts chroma at stride * slice_height.
    const mano_yuv420_layout_t strided = {4, 4, 32, 32};

    MANO_CHECK_EQ_UINT(32U * 32U + 16U + 2U + 16U * 16U,
                       mano_yuv420_layout_bytes(strided, false));
}

static void check_black_frame(void) {
    uint8_t rgba[4 * 4 * 4];

    for (size_t index = 0U; index < sizeof(rgba); ++index) {
        rgba[index] = 0U;
    }

    const mano_yuv420_layout_t layout = tight_layout(4, 4);
    uint8_t i420[24];

    for (size_t index = 0U; index < sizeof(i420); ++index) {
        i420[index] = 0xAAU;
    }

    mano_yuv420_convert(i420, sizeof(i420), rgba, sizeof(rgba), layout, false);

    for (size_t index = 0U; index < 16U; ++index) {
        MANO_CHECK_EQ_UINT(16U, i420[index]);
    }

    for (size_t index = 16U; index < sizeof(i420); ++index) {
        MANO_CHECK_EQ_UINT(128U, i420[index]);
    }
}

static void check_white_frame(void) {
    uint8_t rgba[2 * 2 * 4];

    for (size_t index = 0U; index < sizeof(rgba); ++index) {
        rgba[index] = 255U;
    }

    const mano_yuv420_layout_t layout = tight_layout(2, 2);
    uint8_t nv12[6] = {0};

    mano_yuv420_convert(nv12, sizeof(nv12), rgba, sizeof(rgba), layout, true);

    MANO_CHECK_EQ_UINT(235U, nv12[0]);
    MANO_CHECK_EQ_UINT(235U, nv12[1]);
    MANO_CHECK_EQ_UINT(235U, nv12[2]);
    MANO_CHECK_EQ_UINT(235U, nv12[3]);
    MANO_CHECK_EQ_UINT(128U, nv12[4]);
    MANO_CHECK_EQ_UINT(128U, nv12[5]);
}

static void check_padding_untouched(void) {
    uint8_t rgba[2 * 2 * 4];

    for (size_t index = 0U; index < sizeof(rgba); ++index) {
        rgba[index] = 255U;
    }

    const mano_yuv420_layout_t layout = {2, 2, 32, 32};
    uint8_t buffer[32U * 32U + 16U * 16U * 2U];

    for (size_t index = 0U; index < sizeof(buffer); ++index) {
        buffer[index] = 0x5AU;
    }

    mano_yuv420_convert(buffer, sizeof(buffer), rgba, sizeof(rgba), layout,
                        false);

    MANO_CHECK_EQ_UINT(235U, buffer[0]);
    MANO_CHECK_EQ_UINT(235U, buffer[32]);
    MANO_CHECK_EQ_UINT(0x5AU, buffer[2]);
    MANO_CHECK_EQ_UINT(0x5AU, buffer[32U * 32U + 1U]);
    MANO_CHECK_EQ_UINT(128U, buffer[32U * 32U]);
}

static void check_bitrate(void) {
    const mano_profile_t small = {640, 360, 30};

    MANO_CHECK_EQ_UINT(MANO_MIN_BITRATE, mano_bitrate(small));

    const mano_profile_t large = {3840, 2160, 60};

    MANO_CHECK_EQ_UINT(MANO_MAX_BITRATE, mano_bitrate(large));

    const mano_profile_t middle = {1280, 720, 30};

    MANO_CHECK_EQ_UINT(1280U * 720U * 30U / 10U, mano_bitrate(middle));
}

void mano_tests_video(void) {
    check_sizes();
    check_black_frame();
    check_white_frame();
    check_padding_untouched();
    check_bitrate();
}
