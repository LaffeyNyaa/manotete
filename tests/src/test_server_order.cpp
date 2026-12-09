#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/server_browser.h"

namespace {

using namespace manotete::game::net;

server_rank row(std::size_t index, server_reach reach,
                std::uint32_t latency_ms) {
    return {index, reach, latency_ms};
}

} // namespace

TEST_CASE("online rows order by latency first", "[server_order]") {
    const std::vector<server_rank> rows{
        row(0, server_reach::Offline, 0),      row(1, server_reach::Online, 40),
        row(2, server_reach::Unknown, 0),      row(3, server_reach::Online, 12),
        row(4, server_reach::Incompatible, 0), row(5, server_reach::Online, 7)};

    const std::vector<std::size_t> order{5, 3, 1, 4, 0, 2};

    REQUIRE(rank_server_rows(rows) == order);
}

TEST_CASE("rows of equal latency keep their insertion order",
          "[server_order]") {
    const std::vector<server_rank> rows{row(0, server_reach::Online, 20),
                                        row(1, server_reach::Online, 20),
                                        row(2, server_reach::Online, 5)};

    const std::vector<std::size_t> order{2, 0, 1};

    REQUIRE(rank_server_rows(rows) == order);
}

TEST_CASE("pending and unreachable rows stay in insertion order",
          "[server_order]") {
    const std::vector<server_rank> rows{
        row(0, server_reach::Unknown, 0), row(1, server_reach::Offline, 0),
        row(2, server_reach::Incompatible, 0), row(3, server_reach::Unknown, 0),
        row(4, server_reach::Online, 3)};

    const std::vector<std::size_t> order{4, 2, 0, 1, 3};

    REQUIRE(rank_server_rows(rows) == order);
}

TEST_CASE("an empty server list ranks nothing", "[server_order]") {
    REQUIRE(rank_server_rows({}).empty());
}
