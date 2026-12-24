#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/sdf_field.h"
#include "manotete/engine/ui/types.h"

namespace {
using manotete::engine::ui::build_distance_field;
using manotete::engine::ui::pixel_extent;

/// Three rows of an empty plane with one fully covered column down the middle.
/// Every other texel is empty, so the field is a clean distance ramp.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<std::uint8_t> striped(const int width, const int height) {
    std::vector<std::uint8_t> coverage(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);

    for (int row = 0; row < height; ++row) {
        coverage.at(
            (static_cast<std::size_t>(row) * static_cast<std::size_t>(width)) +
            4U) = 255U;
    }

    return coverage;
}
} // namespace

TEST_CASE("a signed distance field grows outward from the coverage outline",
          "[ui][sdf]") {
    const pixel_extent nine_by_three{.width = 9, .height = 3};
    const std::vector<std::uint8_t> striped_coverage = striped(9, 3);
    const auto plane = std::span<const std::uint8_t>(striped_coverage);

    SECTION("the field keeps the shape of its input") {
        const auto field = build_distance_field(plane, nine_by_three, 3);

        REQUIRE(field.width == 9);
        REQUIRE(field.height == 3);
        REQUIRE(field.texels.size() == 27);
    }

    SECTION("the spread decides how fast the field falls off") {
        const auto wide = build_distance_field(plane, nine_by_three, 3);
        const auto tight = build_distance_field(plane, nine_by_three, 6);

        // One texel either side of the outline, and four away, where the field
        // has already run out of range and sits on its floor or ceiling.
        REQUIRE(wide.texels.at((1 * 9) + 4) == 170);
        REQUIRE(wide.texels.at((0 * 9) + 5) == 86);
        REQUIRE(wide.texels.at((2 * 9) + 8) == 0);
        REQUIRE(tight.texels.at((0 * 9) + 5) == 107);
    }

    SECTION("partial coverage places the outline inside its own texel") {
        const std::vector<std::uint8_t> half{128};
        const std::vector<std::uint8_t> mostly{200};
        const std::vector<std::uint8_t> barely{55};
        const pixel_extent single{.width = 1, .height = 1};

        // The transform has nowhere to measure here, so only the coverage byte
        // can say where the edge falls.
        REQUIRE(build_distance_field(half, single, 1).texels.at(0) == 128);
        REQUIRE(build_distance_field(mostly, single, 1).texels.at(0) == 164);
        REQUIRE(build_distance_field(barely, single, 1).texels.at(0) == 92);
    }

    SECTION("an unusable plane comes back empty rather than uninitialised") {
        const pixel_extent bare{.width = 0, .height = 4};
        const std::vector<std::uint8_t> none;

        REQUIRE(build_distance_field(none, bare, 4).texels.empty());

        // A negative extent would multiply into an impossible allocation, so
        // the degenerate axis reads as no texels at all.
        const pixel_extent hostile{.width = -9, .height = 3};
        const auto refused = build_distance_field(plane, hostile, 4);

        REQUIRE(refused.texels.empty());
        REQUIRE(refused.width == 0);
        REQUIRE(refused.height == 3);

        const auto no_spread = build_distance_field(plane, nine_by_three, 0);

        REQUIRE(no_spread.texels.size() == 27);
        REQUIRE(no_spread.texels.front() == 0);
        REQUIRE(no_spread.texels.back() == 0);

        const std::vector<std::uint8_t> short_coverage(26, 255U);

        const auto truncated =
            build_distance_field(short_coverage, nine_by_three, 4);

        REQUIRE(truncated.texels.size() == 27);
        REQUIRE(truncated.texels.front() == 0);
        REQUIRE(truncated.texels.back() == 0);
    }
}
