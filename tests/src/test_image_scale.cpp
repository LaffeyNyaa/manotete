#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/image.h"

namespace {
/// The extent and colour one flat test surface is built from, bundled so the
/// two sizes and the two channel values cannot be handed over in the wrong
/// slots.
struct solid_surface {
    int width = 0;
    int height = 0;
    std::uint8_t red = 0;
    std::uint8_t alpha = 0;
};

using manotete::engine::media::image;

/// A flat RGBA8 surface, so a resampled texel can be compared against the
/// colour it was filled with.
image solid(const solid_surface &surface) {
    image out;
    out.width = surface.width;
    out.height = surface.height;

    out.pixels.resize(static_cast<std::size_t>(surface.width) *
                      static_cast<std::size_t>(surface.height) * 4U);

    for (std::size_t i = 0; i + 3 < out.pixels.size(); i += 4) {
        out.pixels.at(i) = surface.red;
        out.pixels.at(i + 1) = surface.red;
        out.pixels.at(i + 2) = surface.red;
        out.pixels.at(i + 3) = surface.alpha;
    }

    return out;
}

/// Red channel of one texel, which is enough to tell a blend from a copy.
std::uint8_t red_at(const image &surface, std::size_t index) {
    return surface.pixels.at((index * 4U) + 0U);
}
} // namespace

TEST_CASE("image scaling keeps the requested shape and colour", "[media]") {
    SECTION("fitting bounds the long edge and rounds the short one") {
        image wide =
            solid({.width = 400, .height = 100, .red = 200, .alpha = 255});

        REQUIRE(wide.scale_to_fit(50));
        REQUIRE(wide.width == 50);
        REQUIRE(wide.height == 13);
        REQUIRE(wide.pixels.size() == std::size_t{50} * 13U * 4U);
    }

    SECTION("fitting keeps the ratio at a non-integer factor") {
        image tall =
            solid({.width = 30, .height = 90, .red = 10, .alpha = 255});

        REQUIRE(tall.scale_to_fit(30));
        REQUIRE(tall.width == 10);
        REQUIRE(tall.height == 30);
    }

    SECTION("a surface already within the bound is left alone") {
        image small =
            solid({.width = 10, .height = 6, .red = 90, .alpha = 255});

        const std::vector<std::uint8_t> kept = small.pixels;

        REQUIRE(small.scale_to_fit(10));
        REQUIRE(small.width == 10);
        REQUIRE(small.height == 6);
        REQUIRE(small.pixels == kept);
    }

    SECTION("squaring sets both sides") {
        image wide =
            solid({.width = 40, .height = 10, .red = 60, .alpha = 255});

        REQUIRE(wide.scale_to_square(8));
        REQUIRE(wide.width == 8);
        REQUIRE(wide.height == 8);
        REQUIRE(wide.pixels.size() == std::size_t{8} * 8U * 4U);
    }

    SECTION("a flat surface keeps its colour, alpha included") {
        image flat = solid({.width = 8, .height = 8, .red = 120, .alpha = 200});

        REQUIRE(flat.scale_to_square(3));

        for (std::size_t i = 0; i + 3 < flat.pixels.size(); i += 4) {
            REQUIRE(flat.pixels.at(i) == 120U);
            REQUIRE(flat.pixels.at(i + 1) == 120U);
            REQUIRE(flat.pixels.at(i + 2) == 120U);
            REQUIRE(flat.pixels.at(i + 3) == 200U);
        }
    }

    SECTION("downscaling blends neighbours instead of point sampling") {
        image edges = solid({.width = 4, .height = 1, .red = 0, .alpha = 255});

        edges.pixels.at(8) = 255;
        edges.pixels.at(9) = 255;
        edges.pixels.at(10) = 255;
        edges.pixels.at(12) = 255;
        edges.pixels.at(13) = 255;
        edges.pixels.at(14) = 255;

        REQUIRE(edges.scale_to_square(2));

        REQUIRE(red_at(edges, 0) > 0U);
        REQUIRE(red_at(edges, 0) < 255U);
        REQUIRE(red_at(edges, 3) > 0U);
        REQUIRE(red_at(edges, 3) < 255U);
        REQUIRE(red_at(edges, 0) < red_at(edges, 3));
    }

    SECTION("an empty or non-positive request is refused") {
        image none;

        REQUIRE_FALSE(none.scale_to_square(4));
        REQUIRE_FALSE(none.scale_to_fit(4));

        image filled = solid({.width = 4, .height = 4, .red = 0, .alpha = 255});

        REQUIRE_FALSE(filled.scale_to_square(0));
        REQUIRE_FALSE(filled.scale_to_fit(0));

        REQUIRE(filled.width == 4);
        REQUIRE(filled.height == 4);
    }
}
