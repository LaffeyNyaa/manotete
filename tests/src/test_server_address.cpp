#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/server_address.h"

namespace {
/// One parsed join address: the host, its port and whether the text held one.
struct parsed_address {
    std::string host;
    std::uint16_t port = 0;
    bool valid = false;
};

using namespace manotete::game::net;

parsed_address parse(std::string_view text) {
    std::array<char, server_address_capacity> host{};
    std::uint16_t port = 0;
    parsed_address result;
    result.valid = parse_server_address(text, host.data(), host.size(), port);
    result.host = host.data();
    result.port = port;
    return result;
}
} // namespace

TEST_CASE("server addresses parse a host with an optional trimmed port",
          "[server_address]") {
    SECTION("a join address parses a host with an optional trimmed port") {
        const auto bare = parse("example.com");
        REQUIRE(bare.valid);
        REQUIRE(bare.host == "example.com");
        REQUIRE(bare.port == default_join_port);
        const auto explicit_port = parse("127.0.0.1:13132");
        REQUIRE(explicit_port.valid);
        REQUIRE(explicit_port.host == "127.0.0.1");
        REQUIRE(explicit_port.port == 13132);
        const auto spaced = parse("  localhost:1234  ");
        REQUIRE(spaced.valid);
        REQUIRE(spaced.host == "localhost");
        REQUIRE(spaced.port == 1234);
        const auto bare_spaced = parse("  localhost  ");
        REQUIRE(bare_spaced.valid);
        REQUIRE(bare_spaced.host == "localhost");
        REQUIRE(bare_spaced.port == default_join_port);
        const auto single = parse("a:1234");
        REQUIRE(single.valid);
        REQUIRE(single.host == "a");
        REQUIRE(single.port == 1234);

        for (const std::string text : {
                 "",
                 "   ",
                 ":13131",
                 ": 13131",
                 "host:",
                 "host: ",
                 "host:abc",
                 "host:12a4",
                 "host:+12",
                 "host:-12",
                 "host:0",
                 "host:65536",
                 "host:99999999999999999999",
                 "a:b:1234",
             }) {
            REQUIRE_FALSE(parse(text).valid);
        }

        const std::string fits(57, 'a');
        const auto accepted = parse(fits);
        REQUIRE(accepted.valid);
        REQUIRE(accepted.host == fits);
        REQUIRE_FALSE(parse(std::string(58, 'a')).valid);
        std::array<char, 4> small{};
        std::uint16_t small_port = 0;

        REQUIRE_FALSE(parse_server_address("example.com", small.data(),
                                           small.size(), small_port));
    }

    SECTION("canonical addresses always carry an explicit port") {
        REQUIRE(canonical_server_address("example.com") == "example.com:13131");

        REQUIRE(canonical_server_address("  example.com:13131  ") ==
                "example.com:13131");

        REQUIRE(canonical_server_address("example.com:00080") ==
                "example.com:80");

        REQUIRE(canonical_server_address("example.com:").empty());
        REQUIRE(canonical_server_address("").empty());
        REQUIRE(make_server_address("  example.com  ", 9) == "example.com:9");
    }
}
