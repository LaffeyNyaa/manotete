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

/// RGBA8 rows, top left first, with an opaque alpha on every pixel.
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

std::vector<std::byte> padded_buffer(std::size_t count) {
    return std::vector<std::byte>(count, untouched);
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
        const yuv::yuv420_layout padded{
            .width = 2,
            .height = 2,
            .stride = 32,
            .slice_height = 32,
        };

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

    SECTION("a one-texel-tall picture converts its luma row only") {
        const yuv::yuv420_layout layout{
            .width = 2,
            .height = 1,
            .stride = 2,
            .slice_height = 1,
        };

        const auto source = buffer_of(rgba_rows({white, black}));
        auto target = padded_buffer(yuv::yuv420_layout_bytes(layout, true));

        yuv::convert_rgba_to_yuv420(target, source, layout, true);

        REQUIRE(value_of(target, 0) == 235);
        REQUIRE(value_of(target, 1) == 16);
    }

    SECTION("flat colors land on the limited-range anchors") {
        const yuv::yuv420_layout tight{
            .width = 2,
            .height = 2,
            .stride = 2,
            .slice_height = 2,
        };

        const auto convert = [&](const std::array<std::uint8_t, 3> &color) {
            const auto source =
                buffer_of(rgba_rows({color, color, color, color}));

            auto target = padded_buffer(6);
            yuv::convert_rgba_to_yuv420(target, source, tight, true);
            return target;
        };

        const auto dark = convert(black);
        const auto light = convert(white);
        const auto warm = convert(red);

        REQUIRE(value_of(dark, 0) == 16);
        REQUIRE(value_of(dark, 4) == 128);
        REQUIRE(value_of(dark, 5) == 128);
        REQUIRE(value_of(light, 3) == 235);
        REQUIRE(value_of(light, 4) == 128);
        REQUIRE(value_of(light, 5) == 128);
        REQUIRE(value_of(warm, 0) == 82);
        REQUIRE(value_of(warm, 4) == 90);
        REQUIRE(value_of(warm, 5) == 240);
    }

    SECTION("chroma averages the four pixels it covers") {
        const yuv::yuv420_layout tight{
            .width = 2,
            .height = 2,
            .stride = 2,
            .slice_height = 2,
        };

        const auto source = buffer_of(rgba_rows({red, black, black, black}));
        auto target = padded_buffer(6);
        yuv::convert_rgba_to_yuv420(target, source, tight, true);

        // The averaged texel is (64, 0, 0): the + 2 bias rounds the sum down.
        REQUIRE(value_of(target, 4) == 119);
        REQUIRE(value_of(target, 5) == 156);
        REQUIRE(value_of(target, 0) == 82);
        REQUIRE(value_of(target, 1) == 16);
    }

    SECTION("semi-planar interleaves while planar splits the planes") {
        const yuv::yuv420_layout padded{
            .width = 2,
            .height = 2,
            .stride = 32,
            .slice_height = 32,
        };

        const auto source = buffer_of(rgba_rows({red, red, green, green}));

        auto interleaved =
            padded_buffer(yuv::yuv420_layout_bytes(padded, true));

        yuv::convert_rgba_to_yuv420(interleaved, source, padded, true);

        auto separated = padded_buffer(yuv::yuv420_layout_bytes(padded, false));
        yuv::convert_rgba_to_yuv420(separated, source, padded, false);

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
