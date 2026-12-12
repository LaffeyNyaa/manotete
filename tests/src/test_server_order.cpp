#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/server_browser.h"

namespace {
using namespace manotete::game::net;

server_rank row(std::size_t index, server_reach reach,
                std::uint32_t latency_ms) {
    return {.index = index, .reach = reach, .latency_ms = latency_ms};
}
} // namespace

TEST_CASE("server rows order by reach then latency", "[server_order]") {
    const std::vector<server_rank> mixed{
        row(0, server_reach::Offline, 0),      row(1, server_reach::Online, 40),
        row(2, server_reach::Unknown, 0),      row(3, server_reach::Online, 12),
        row(4, server_reach::Incompatible, 0), row(5, server_reach::Online, 7)};

    REQUIRE(rank_server_rows(mixed) ==
            std::vector<std::size_t>{5, 3, 1, 4, 0, 2});

    const std::vector<server_rank> ties{row(0, server_reach::Online, 20),
                                        row(1, server_reach::Online, 20),
                                        row(2, server_reach::Online, 5)};

    REQUIRE(rank_server_rows(ties) == std::vector<std::size_t>{2, 0, 1});

    const std::vector<server_rank> pending{
        row(0, server_reach::Unknown, 0), row(1, server_reach::Offline, 0),
        row(2, server_reach::Incompatible, 0), row(3, server_reach::Unknown, 0),
        row(4, server_reach::Online, 3)};

    REQUIRE(rank_server_rows(pending) ==
            std::vector<std::size_t>{4, 2, 0, 1, 3});

    REQUIRE(rank_server_rows({}).empty());
}
