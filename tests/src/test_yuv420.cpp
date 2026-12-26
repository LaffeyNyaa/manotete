#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/video/yuv420.h"

namespace {
namespace yuv = manotete::engine::video::video_detail;

constexpr std::array<std::uint8_t, 3> black{0, 0, 0};
constexpr std::array<std::uint8_t, 3> white{255, 255, 255};
constexpr std::array<std::uint8_t, 3> red{255, 0, 0};
constexpr std::array<std::uint8_t, 3> green{0, 255, 0};

constexpr std::byte untouched{0xAB};

/// A two-by-two picture packed tightly, the smallest frame with a full chroma
/// block.
constexpr yuv::yuv420_layout tiny_tight{
    .width = 2,
    .height = 2,
    .stride = 2,
    .slice_height = 2,
};

/// A two-by-two picture whose rows and slice are padded to a 32 texel pitch.
constexpr yuv::yuv420_layout padded{
    .width = 2,
    .height = 2,
    .stride = 32,
    .slice_height = 32,
};

/// RGBA8 rows, top left first, with an opaque alpha on every pixel.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<std::uint8_t>
rgba_rows(std::initializer_list<std::array<std::uint8_t, 3>> colors) {
    std::vector<std::uint8_t> bytes;

    for (const auto &color : colors) {
        bytes.insert(bytes.end(), color.begin(), color.end());
        bytes.push_back(255);
    }

    return bytes;
}

std::vector<std::byte> buffer_of(const std::vector<std::uint8_t> &bytes) {
    std::vector<std::byte> result;
    result.reserve(bytes.size());

    for (const auto byte : bytes) {
        result.push_back(static_cast<std::byte>(byte));
    }

    return result;
}

/// Converts one RGBA picture into a buffer filled with `untouched`, so a test
/// can see which bytes the conversion wrote.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<std::byte>
converted(std::initializer_list<std::array<std::uint8_t, 3>> colors,
          yuv::yuv420_layout layout, bool semi_planar) {
    const auto source = buffer_of(rgba_rows(colors));

    auto target = std::vector<std::byte>(
        yuv::yuv420_layout_bytes(layout, semi_planar), untouched);

    yuv::convert_rgba_to_yuv420(target, source, layout, semi_planar);
    return target;
}

int value_of(const std::vector<std::byte> &bytes, std::size_t index) {
    return std::to_integer<int>(bytes.at(index));
}
} // namespace

TEST_CASE("raw YUV 4:2:0 layouts and BT.601 limited-range conversion",
          "[video][yuv420]") {
    SECTION("frame size and alignment follow the packed 4:2:0 ratio") {
        REQUIRE(yuv::yuv420_frame_bytes(0, 0) == 0);
        REQUIRE(yuv::yuv420_frame_bytes(2, 2) == 6);
        REQUIRE(yuv::yuv420_frame_bytes(4, 4) == 24);
        REQUIRE(yuv::yuv420_frame_bytes(3, 3) == 13);
        REQUIRE(yuv::yuv420_aligned_dimension(0) == 0);
        REQUIRE(yuv::yuv420_aligned_dimension(1) == 32);
        REQUIRE(yuv::yuv420_aligned_dimension(32) == 32);
        REQUIRE(yuv::yuv420_aligned_dimension(33) == 64);
    }

    SECTION("a tight layout needs exactly one packed frame") {
        const yuv::yuv420_layout tight{
            .width = 4,
            .height = 4,
            .stride = 4,
            .slice_height = 4,
        };

        REQUIRE(yuv::yuv420_layout_bytes(tight, true) == 24);
        REQUIRE(yuv::yuv420_layout_bytes(tight, false) == 24);
    }

    SECTION("stride and slice padding both grow the buffer") {
        REQUIRE(yuv::yuv420_layout_bytes(padded, true) == 1026);
        REQUIRE(yuv::yuv420_layout_bytes(padded, false) == 1281);
    }

    SECTION("a degenerate layout still reports a size a caller can allocate") {
        const yuv::yuv420_layout no_rows{
            .width = 4,
            .height = 0,
            .stride = 4,
            .slice_height = 4,
        };

        REQUIRE(yuv::yuv420_layout_bytes(no_rows, true) == 16);
        REQUIRE(yuv::yuv420_layout_bytes(no_rows, false) == 16);

        // One texel tall: the chroma plane is rounded up to its single partial
        // row instead of subtracting one from an unsigned zero.
        const yuv::yuv420_layout one_row{
            .width = 4,
            .height = 1,
            .stride = 4,
            .slice_height = 1,
        };

        REQUIRE(yuv::yuv420_layout_bytes(one_row, true) == 8);
        REQUIRE(yuv::yuv420_layout_bytes(one_row, false) == 8);

        const yuv::yuv420_layout hostile{
            .width = -8,
            .height = -8,
            .stride = 32,
            .slice_height = 32,
        };

        REQUIRE(yuv::yuv420_frame_bytes(-8, 4) == 0);
        REQUIRE(yuv::yuv420_layout_bytes(hostile, true) == 1024);

        const yuv::yuv420_layout no_stride{
            .width = 4,
            .height = 4,
            .stride = -32,
            .slice_height = -32,
        };

        REQUIRE(yuv::yuv420_layout_bytes(no_stride, true) == 4);
    }

    SECTION("a one-texel-tall picture converts its single luma row") {
        const yuv::yuv420_layout layout{
            .width = 2,
            .height = 1,
            .stride = 2,
            .slice_height = 1,
        };

        const auto target = converted({white, black}, layout, true);

        REQUIRE(value_of(target, 0) == 235);
        REQUIRE(value_of(target, 1) == 16);
    }

    SECTION("flat colors land on the limited-range anchors") {
        const auto dark =
            converted({black, black, black, black}, tiny_tight, true);

        const auto light =
            converted({white, white, white, white}, tiny_tight, true);

        const auto warm = converted({red, red, red, red}, tiny_tight, true);

        REQUIRE(value_of(dark, 0) == 16);
        REQUIRE(value_of(dark, 4) == 128);
        REQUIRE(value_of(dark, 5) == 128);
        REQUIRE(value_of(light, 3) == 235);
        REQUIRE(value_of(light, 4) == 128);
        REQUIRE(value_of(light, 5) == 128);
        REQUIRE(value_of(warm, 0) == 82);
        REQUIRE(value_of(warm, 4) == 90);
        REQUIRE(value_of(warm, 5) == 239);
    }

    SECTION("chroma averages the four pixels it covers") {
        const auto target =
            converted({red, black, black, black}, tiny_tight, true);

        // The averaged texel is (64, 0, 0): the + 2 bias rounds the sum down,
        // and the chroma bias itself sits on the limited-range anchor without
        // the half step a hand-written rounding would add on top.
        REQUIRE(value_of(target, 4) == 118);
        REQUIRE(value_of(target, 5) == 156);
        REQUIRE(value_of(target, 0) == 82);
        REQUIRE(value_of(target, 1) == 16);
    }

    SECTION("semi-planar interleaves while planar splits the planes") {
        const auto interleaved =
            converted({red, red, green, green}, padded, true);

        const auto separated =
            converted({red, red, green, green}, padded, false);

        REQUIRE(value_of(interleaved, 32) == 144);
        REQUIRE(value_of(interleaved, 1024) == 72);
        REQUIRE(value_of(interleaved, 1025) == 137);
        REQUIRE(value_of(separated, 1024) == 72);
        REQUIRE(value_of(separated, 1280) == 137);
        REQUIRE(interleaved.at(34) == untouched);
        REQUIRE(interleaved.at(1023) == untouched);
        REQUIRE(separated.at(1025) == untouched);
    }
}
