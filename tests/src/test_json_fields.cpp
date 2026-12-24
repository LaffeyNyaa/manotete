#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/recording/json_fields.h"

namespace {
using fields = manotete::game::recording::json_fields;

using json = fields::json;

constexpr std::uint64_t max_unsigned =
    std::numeric_limits<std::uint64_t>::max();

constexpr std::uint64_t sign_bit = std::uint64_t{1} << 63U;

/// One-key object, so each case names only the value it reads.
/// @throws std::bad_alloc when allocating state or buffers.
json keyed(std::string_view key, const json &value) {
    json object;
    // The key is absent by construction, which is exactly what inserts it; no
    // bounds-safe lookup can name a key the object does not hold yet.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
    object[std::string(key)] = value;
    return object;
}
} // namespace

TEST_CASE("recording JSON field readers fold hostile values",
          "[recording][json_fields]") {
    const json empty = json::object();
    std::int64_t wide = 0;

    SECTION("clamped readers fold anything that is not an integer to zero") {
        for (const json &value :
             {json("7"), json(1.5), json(true), json(), json::array()}) {
            REQUIRE(fields::clamped_int(value) == 0);
            REQUIRE(fields::clamped_byte(value) == 0);
        }

        REQUIRE(fields::clamped_int(json(200)) == 200);
        REQUIRE(fields::clamped_byte(json(7)) == 7);
    }

    SECTION("clamped readers saturate the range they name") {
        REQUIRE(fields::clamped_int(json(-3000000000LL)) ==
                std::numeric_limits<int>::min());

        REQUIRE(fields::clamped_int(json(3000000000LL)) ==
                std::numeric_limits<int>::max());

        REQUIRE(fields::clamped_byte(json(-5)) == 0);
        REQUIRE(fields::clamped_byte(json(1000)) == 255);
    }

    SECTION("an unsigned value past int64 saturates like every other reader") {
        REQUIRE(fields::clamped_int(json(max_unsigned)) ==
                std::numeric_limits<int>::max());

        REQUIRE(fields::clamped_int(json(sign_bit)) ==
                std::numeric_limits<int>::max());

        REQUIRE(fields::clamped_byte(json(max_unsigned)) == 255);
        REQUIRE(fields::clamped_byte(json(sign_bit)) == 255);

        REQUIRE(fields::read_integer(keyed("v", json(max_unsigned)), "v",
                                     wide) == true);

        REQUIRE(wide == std::numeric_limits<std::int64_t>::max());

        REQUIRE(fields::integer_or(keyed("v", json(max_unsigned)), "v") ==
                std::numeric_limits<std::int64_t>::max());
    }

    SECTION("optional readers pass a missing key and reject a wrong type") {
        std::string kept = "keep";
        std::int64_t number = 11;
        int small = 12;
        float real = 1.25F;
        bool flag = true;

        REQUIRE(fields::read_string(empty, "s", kept));
        REQUIRE(fields::read_integer(empty, "v", number));
        REQUIRE(fields::read_int(empty, "v", small));
        REQUIRE(fields::read_number(empty, "v", real));
        REQUIRE(fields::read_boolean(empty, "v", flag));
        REQUIRE(kept == "keep");
        REQUIRE(flag);

        REQUIRE_FALSE(fields::read_string(keyed("v", json(4)), "v", kept));

        const json text = keyed("v", json("nope"));

        REQUIRE_FALSE(fields::read_integer(text, "v", number));
        REQUIRE_FALSE(fields::read_int(text, "v", small));
        REQUIRE_FALSE(fields::read_number(text, "v", real));
        REQUIRE_FALSE(fields::read_boolean(text, "v", flag));

        REQUIRE(fields::read_string(keyed("s", json("hi")), "s", kept));
        REQUIRE(kept == "hi");
        REQUIRE(fields::read_number(keyed("v", json(3)), "v", real));
        REQUIRE(real == 3.0F);
        REQUIRE(fields::read_int(keyed("v", json(3000000000LL)), "v", small));
        REQUIRE(small == std::numeric_limits<int>::max());
    }

    SECTION("a number is not a boolean to the strict readers") {
        const json numeric = keyed("b", json(1));
        bool flag = false;

        REQUIRE_FALSE(fields::read_boolean(numeric, "b", flag));
        REQUIRE_FALSE(fields::required_boolean(numeric, "b", flag));
        REQUIRE_FALSE(flag);

        const json spelled = keyed("b", json(true));

        REQUIRE(fields::read_boolean(spelled, "b", flag));
        REQUIRE(flag);
    }

    SECTION("required readers reject a missing key") {
        std::string kept;
        std::int64_t number = 0;
        bool flag = false;

        REQUIRE_FALSE(fields::required_string(empty, "s", kept));
        REQUIRE_FALSE(fields::required_integer(empty, "v", number));
        REQUIRE_FALSE(fields::required_boolean(empty, "b", flag));
        REQUIRE(fields::required_string(keyed("s", json("x")), "s", kept));
        REQUIRE(fields::required_integer(keyed("v", json(-4)), "v", number));
        REQUIRE(number == -4);
    }

    SECTION("type probes match the strict readers except for booleans") {
        const json object = {{"s", "text"}, {"n", 2}, {"f", 1.5}, {"b", true}};

        REQUIRE(fields::has_string(object, "s"));
        REQUIRE_FALSE(fields::has_string(object, "n"));
        REQUIRE(fields::has_integer(object, "n"));
        REQUIRE_FALSE(fields::has_integer(object, "f"));
        REQUIRE_FALSE(fields::has_integer(object, "missing"));
        REQUIRE(fields::has_boolean(object, "b"));

        // A journal format wrote booleans as 0 and 1, so the probe accepts an
        // integer while read_boolean still refuses one.
        REQUIRE(fields::has_boolean(object, "n"));
        REQUIRE_FALSE(fields::has_boolean(object, "s"));
    }

    SECTION("fallback readers keep the fallback only for a missing key") {
        const json text = keyed("v", json("nope"));

        REQUIRE(fields::unsigned_or(text, "v", 9) == 0);
        REQUIRE(fields::uint32_or(text, "v", 9) == 0);
        REQUIRE(fields::uint16_or(text, "v", 9) == 0);
        REQUIRE(fields::byte_or(text, "v", 9) == 9);
        REQUIRE(fields::integer_or(text, "v", 9) == 9);
        REQUIRE(fields::int32_or(text, "v", 9) == 9);
        REQUIRE(fields::unsigned_or(empty, "v", 9) == 9);
    }

    SECTION("fallback readers clamp to the width they name") {
        const json big = keyed("v", json(70000));
        const json low = keyed("v", json(-3000000000LL));

        REQUIRE(fields::unsigned_or(big, "v") == 70000);
        REQUIRE(fields::uint32_or(big, "v") == 70000);
        REQUIRE(fields::uint16_or(big, "v") == 65535);
        REQUIRE(fields::byte_or(big, "v") == 255);
        REQUIRE(fields::integer_or(low, "v") == -3000000000LL);

        REQUIRE(fields::int32_or(low, "v") ==
                std::numeric_limits<std::int32_t>::min());

        REQUIRE(fields::unsigned_or(low, "v", 5) == 0);
        REQUIRE(fields::byte_value(json(-1), 8) == 0);
    }

    SECTION("any number that is not zero is truthy to the boolean reader") {
        const json negative = keyed("b", json(-1));

        REQUIRE(fields::integer_or(negative, "b") == -1);
        REQUIRE(fields::unsigned_or(negative, "b") == 0);
        REQUIRE(fields::boolean_or(negative, "b", false));
        REQUIRE_FALSE(fields::boolean_or(keyed("b", json(0)), "b", true));
        REQUIRE(fields::boolean_or(keyed("b", json(2)), "b", false));
        REQUIRE(fields::boolean_or(keyed("b", json("true")), "b", true));
        REQUIRE(fields::boolean_or(empty, "b", true));
    }

    SECTION("text reader yields empty for anything that is not a string") {
        REQUIRE(fields::text_or(empty, "s").empty());
        REQUIRE(fields::text_or(keyed("s", json(4)), "s").empty());
        REQUIRE(fields::text_or(keyed("s", json("")), "s").empty());
        REQUIRE(fields::text_or(keyed("s", json("hi")), "s") == "hi");
    }
}
