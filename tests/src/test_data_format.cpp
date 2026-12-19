#include <cstddef>
#include <format>
#include <random>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"

namespace {
using manotete::game::data::fixed_text;
using manotete::game::data::floor_label;

/// Doubles written out exactly are the same values std::format receives, so a
/// tie here proves the rounding rule rather than a formatter coincidence.
void require_matches(double value, std::size_t digits) {
    const std::string expected = std::vformat(
        "{:." + std::to_string(digits) + "f}", std::make_format_args(value));

    REQUIRE(fixed_text({.value = value, .digits = digits}) == expected);
}
} // namespace

TEST_CASE("fixed_text reproduces std::format's fixed presentation", "[data]") {
    SECTION("ties at .5 boundaries round to even") {
        REQUIRE(fixed_text({.value = 0.25, .digits = 1}) == "0.2");
        REQUIRE(fixed_text({.value = 0.75, .digits = 1}) == "0.8");
        REQUIRE(fixed_text({.value = 1.25, .digits = 1}) == "1.2");
        REQUIRE(fixed_text({.value = 1.75, .digits = 1}) == "1.8");
        REQUIRE(fixed_text({.value = 0.125, .digits = 2}) == "0.12");
        REQUIRE(fixed_text({.value = 0.375, .digits = 2}) == "0.38");
        REQUIRE(fixed_text({.value = -0.125, .digits = 2}) == "-0.12");
        REQUIRE(fixed_text({.value = -0.375, .digits = 2}) == "-0.38");
    }

    SECTION("rounding carries into the integer part") {
        REQUIRE(fixed_text({.value = 9.96, .digits = 1}) == "10.0");
        REQUIRE(fixed_text({.value = 9.999, .digits = 2}) == "10.00");
        REQUIRE(fixed_text({.value = 99.999, .digits = 2}) == "100.00");
        REQUIRE(fixed_text({.value = -9.96, .digits = 1}) == "-10.0");
        REQUIRE(fixed_text({.value = 0.0999, .digits = 2}) == "0.10");
    }

    SECTION("zero and negative zero keep the formatter's sign") {
        REQUIRE(fixed_text({.value = 0.0, .digits = 2}) == "0.00");
        REQUIRE(fixed_text({.value = -0.0, .digits = 2}) == "-0.00");
        REQUIRE(fixed_text({.value = -0.0, .digits = 1}) == "-0.0");
        REQUIRE(fixed_text({.value = -0.001, .digits = 2}) == "-0.00");
    }

    SECTION("a sweep over widened floats matches byte for byte") {
        // The sweep exists to compare two renderings of the same values, so it
        // must replay identically on every machine.
        // NOLINTNEXTLINE(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp)
        std::mt19937 engine(20261218U);
        std::uniform_real_distribution<float> wide(-5000.0F, 5000.0F);

        for (int round = 0; round < 2000; ++round) {
            const float value = wide(engine);
            const auto exact = static_cast<double>(value);
            const std::string first = std::format("{:.1f}", value);
            const std::string second = std::format("{:.2f}", value);
            CHECK(fixed_text({.value = exact, .digits = 1}) == first);
            CHECK(fixed_text({.value = exact, .digits = 2}) == second);
        }
    }

    SECTION("exact quarter and eighth steps match for both precisions") {
        for (int whole = 0; whole < 24; ++whole) {
            for (const float step : {
                     0.125F,
                     0.25F,
                     0.375F,
                     0.5F,
                     0.625F,
                     0.75F,
                     0.875F,
                 }) {
                const auto exact =
                    static_cast<double>(static_cast<float>(whole) + step);

                require_matches(exact, 1);
                require_matches(exact, 2);
                require_matches(-exact, 1);
                require_matches(-exact, 2);
            }
        }
    }
}

TEST_CASE("floor_label keeps its exact previous storey bytes", "[data]") {
    SECTION("whole storeys and near-whole storeys stay plain") {
        REQUIRE(floor_label(0.0F) == "1F");
        REQUIRE(floor_label(3.0F) == "2F");
        REQUIRE(floor_label(-3.0F) == "B1F");
        REQUIRE(floor_label(-6.0F) == "B2F");
    }

    SECTION("fractional storeys print one digit like the old format") {
        REQUIRE(floor_label(3.75F) == "2.2F");
        REQUIRE(floor_label(5.25F) == "2.8F");
        REQUIRE(floor_label(1.5F) == "1.5F");
        REQUIRE(floor_label(-1.0F) == "B0.3F");
    }
}
