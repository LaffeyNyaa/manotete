#include <array>
#include <cstdint>
#include <limits>
#include <span>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/bytes.h"

namespace {
using manotete::engine::core::get_u16_le;
using manotete::engine::core::get_u32_le;
using manotete::engine::core::get_u64_le;
using manotete::engine::core::put_u16_le;
using manotete::engine::core::put_u32_le;
using manotete::engine::core::put_u64_le;
} // namespace

TEST_CASE("the byte codecs round trip little-endian fields", "[core]") {
    SECTION("fields store little-endian and every width round trips") {
        std::array<std::uint8_t, 16> buffer{};

        constexpr std::uint64_t maximum =
            std::numeric_limits<std::uint64_t>::max();

        std::span<std::uint8_t> cells{buffer};

        put_u16_le(cells.data(), 0x1234U);
        put_u32_le(cells.subspan(2).data(), 0x12345678U);
        put_u64_le(cells.subspan(6).data(), 0x0123456789ABCDEFULL);

        REQUIRE(buffer.at(0) == 0x34U);
        REQUIRE(get_u16_le(cells.data()) == 0x1234U);
        REQUIRE(get_u32_le(cells.subspan(2).data()) == 0x12345678U);
        REQUIRE(get_u64_le(cells.subspan(6).data()) == 0x0123456789ABCDEFULL);

        put_u64_le(buffer.data(), maximum);

        REQUIRE(get_u64_le(buffer.data()) == maximum);
        REQUIRE(buffer.at(7) == 0xFFU);
    }
}
