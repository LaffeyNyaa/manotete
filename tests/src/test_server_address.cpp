#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/server_address.h"

namespace {

using namespace manotete::game::net;

struct parsed_address {
    std::string host;
    std::uint16_t port = 0;
    bool valid = false;
};

parsed_address parse(std::string_view text) {
    char host[server_address_capacity] = {};
    std::uint16_t port = 0;

    parsed_address result;

    result.valid = parse_server_address(text, host, sizeof(host), port);
    result.host = host;
    result.port = port;
    return result;
}

} // namespace

TEST_CASE("a join address parses a host with an optional port",
          "[server_address]") {
    const parsed_address bare = parse("example.com");

    REQUIRE(bare.valid);
    REQUIRE(bare.host == "example.com");
    REQUIRE(bare.port == default_join_port);

    const parsed_address explicit_port = parse("127.0.0.1:13132");

    REQUIRE(explicit_port.valid);
    REQUIRE(explicit_port.host == "127.0.0.1");
    REQUIRE(explicit_port.port == 13132);
}

TEST_CASE("a join address ignores spaces around the whole text",
          "[server_address]") {
    const parsed_address spaced = parse("  localhost  ");

    REQUIRE(spaced.valid);
    REQUIRE(spaced.host == "localhost");
    REQUIRE(spaced.port == default_join_port);

    const parsed_address spaced_port = parse("  localhost:1234  ");

    REQUIRE(spaced_port.valid);
    REQUIRE(spaced_port.host == "localhost");
    REQUIRE(spaced_port.port == 1234);
}

TEST_CASE("a join address rejects input without a usable host or port",
          "[server_address]") {
    REQUIRE_FALSE(parse("").valid);
    REQUIRE_FALSE(parse("   ").valid);
    REQUIRE_FALSE(parse(":13131").valid);
    REQUIRE_FALSE(parse(": 13131").valid);
    REQUIRE_FALSE(parse("host:").valid);
    REQUIRE_FALSE(parse("host: ").valid);
    REQUIRE_FALSE(parse("host:abc").valid);
    REQUIRE_FALSE(parse("host:12a4").valid);
    REQUIRE_FALSE(parse("host:+12").valid);
    REQUIRE_FALSE(parse("host:-12").valid);
    REQUIRE_FALSE(parse("host:0").valid);
    REQUIRE_FALSE(parse("host:65536").valid);
    REQUIRE_FALSE(parse("host:99999999999999999999").valid);
}

TEST_CASE("a join address splits at its last colon", "[server_address]") {
    const parsed_address address = parse("a:b:1234");

    REQUIRE_FALSE(address.valid);

    const parsed_address single = parse("a:1234");

    REQUIRE(single.valid);
    REQUIRE(single.host == "a");
    REQUIRE(single.port == 1234);
}

TEST_CASE("a join address fits the settings field", "[server_address]") {
    const std::string fits(57, 'a');
    const parsed_address accepted = parse(fits);

    REQUIRE(accepted.valid);
    REQUIRE(accepted.host == fits);
    REQUIRE(accepted.port == default_join_port);

    const std::string too_long(58, 'a');

    REQUIRE_FALSE(parse(too_long).valid);

    char small[4] = {};
    std::uint16_t small_port = 0;

    REQUIRE_FALSE(
        parse_server_address("example.com", small, sizeof(small), small_port));
}

TEST_CASE("canonical addresses always carry an explicit port",
          "[server_address]") {
    REQUIRE(canonical_server_address("example.com") == "example.com:13131");

    REQUIRE(canonical_server_address("  example.com:13131  ") ==
            "example.com:13131");

    REQUIRE(canonical_server_address("example.com:00080") == "example.com:80");

    REQUIRE(canonical_server_address("example.com:") == "");

    REQUIRE(canonical_server_address("") == "");

    REQUIRE(make_server_address("  example.com  ", 9) == "example.com:9");
}
