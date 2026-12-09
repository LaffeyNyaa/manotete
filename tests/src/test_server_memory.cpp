#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/server.h"

namespace {

using manotete::game::net::hash_size;
using manotete::game::net::server_need_grace_ms;
using manotete::game::net::server_sent_transfer;
using manotete::game::net::server_state_change_interval_ms;
using manotete::game::net::server_upload_budget_bytes;
using manotete::game::net::state_change_due;
using manotete::game::net::transfer_recent_match;
using manotete::game::net::upload_budget_fits;

std::array<std::uint8_t, hash_size> seeded_hash(std::uint8_t seed) {
    std::array<std::uint8_t, hash_size> hash{};

    for (std::size_t index = 0; index < hash_size; ++index) {
        hash[index] = static_cast<std::uint8_t>(seed + index);
    }

    return hash;
}

} // namespace

TEST_CASE("the upload budget accepts exactly the bytes it has left",
          "[server_memory]") {
    struct budget_case {
        std::size_t used;
        std::size_t size;
        bool fits;
    };

    const budget_case cases[]{
        {0, server_upload_budget_bytes, true},
        {0, server_upload_budget_bytes + 1, false},
        {server_upload_budget_bytes, 1, false},
        {server_upload_budget_bytes - 1, 2, false},
        {server_upload_budget_bytes - 4, 4, true},
        {std::numeric_limits<std::size_t>::max() - 1, 4, false},
        {std::numeric_limits<std::size_t>::max(), 0, false},
        {std::numeric_limits<std::size_t>::max() - 4, 8, false}};

    for (const budget_case &data : cases) {
        REQUIRE(upload_budget_fits(data.used, data.size) == data.fits);
    }
}

TEST_CASE("a repeated need matches only inside the grace window",
          "[server_memory]") {
    const std::array<std::uint8_t, hash_size> recorded = seeded_hash(7);

    server_sent_transfer sent;
    sent.hash = recorded;
    sent.ticks = 1000;

    struct recent_case {
        std::uint8_t seed;
        std::uint64_t now;
        bool recent;
    };

    const recent_case cases[]{{7, 1000, true},
                              {7, 1000 + server_need_grace_ms - 1, true},
                              {7, 1000 + server_need_grace_ms, false},
                              {9, 1000, false},
                              {7, 500, false}};

    for (const recent_case &data : cases) {
        const std::array<std::uint8_t, hash_size> hash = seeded_hash(data.seed);

        REQUIRE(transfer_recent_match(sent, hash.data(), data.now) ==
                data.recent);
    }
}

TEST_CASE("one peer publishes at most one room-state change per interval",
          "[server_memory]") {
    std::uint64_t last = 0;

    REQUIRE(state_change_due(last, 1000));
    REQUIRE_FALSE(state_change_due(last, 1000));

    REQUIRE_FALSE(
        state_change_due(last, 1000 + server_state_change_interval_ms - 1));

    REQUIRE(state_change_due(last, 1000 + server_state_change_interval_ms));

    REQUIRE(state_change_due(last, 1000 + server_state_change_interval_ms * 2));

    last = 0;
    REQUIRE(state_change_due(last, 5000));

    std::uint64_t accepted = 1;

    for (std::uint64_t offset = 1; offset < server_state_change_interval_ms;
         ++offset) {
        if (state_change_due(last, 5000 + offset)) {
            ++accepted;
        }
    }

    REQUIRE(accepted == 1);
    REQUIRE(state_change_due(last, 5000 + server_state_change_interval_ms));
}
