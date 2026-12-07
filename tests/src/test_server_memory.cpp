#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/net/server.h"

namespace {

using mano::game::net::hash_size;
using mano::game::net::server_need_grace_ms;
using mano::game::net::server_sent_transfer;
using mano::game::net::server_state_change_interval_ms;
using mano::game::net::server_upload_budget_bytes;
using mano::game::net::state_change_due;
using mano::game::net::transfer_recent_match;
using mano::game::net::upload_budget_fits;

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
    SECTION("a fresh budget takes a file of the whole budget") {
        REQUIRE(upload_budget_fits(0, server_upload_budget_bytes));
    }

    SECTION("one byte past the budget is refused") {
        REQUIRE_FALSE(upload_budget_fits(0, server_upload_budget_bytes + 1));

        REQUIRE_FALSE(upload_budget_fits(server_upload_budget_bytes, 1));

        REQUIRE_FALSE(upload_budget_fits(server_upload_budget_bytes - 1, 2));
    }

    SECTION("used bytes plus the new file may reach the budget exactly") {
        REQUIRE(upload_budget_fits(server_upload_budget_bytes - 4, 4));
    }

    SECTION("a used count near the type maximum cannot overflow into fit") {
        REQUIRE_FALSE(
            upload_budget_fits(std::numeric_limits<std::size_t>::max() - 1, 4));

        REQUIRE_FALSE(
            upload_budget_fits(std::numeric_limits<std::size_t>::max(), 0));

        REQUIRE_FALSE(
            upload_budget_fits(std::numeric_limits<std::size_t>::max() - 4, 8));
    }
}

TEST_CASE("a repeated need matches only inside the grace window",
          "[server_memory]") {
    const std::array<std::uint8_t, hash_size> hash = seeded_hash(7);

    server_sent_transfer sent;
    sent.hash = hash;
    sent.ticks = 1000;

    SECTION("a need in the same frame is recent") {
        REQUIRE(transfer_recent_match(sent, hash.data(), 1000));
    }

    SECTION("the last tick before the window closes is recent") {
        REQUIRE(transfer_recent_match(sent, hash.data(),
                                      1000 + server_need_grace_ms - 1));
    }

    SECTION("the window edge itself is not recent") {
        REQUIRE_FALSE(transfer_recent_match(sent, hash.data(),
                                            1000 + server_need_grace_ms));
    }

    SECTION("another digest never matches") {
        const std::array<std::uint8_t, hash_size> other = seeded_hash(9);

        REQUIRE_FALSE(transfer_recent_match(sent, other.data(), 1000));
    }

    SECTION("a now earlier than the recorded tick is not recent") {
        REQUIRE_FALSE(transfer_recent_match(sent, hash.data(), 500));
    }
}

TEST_CASE("one peer publishes at most one room-state change per interval",
          "[server_memory]") {
    std::uint64_t last = 0;

    SECTION("the first change always passes") {
        REQUIRE(state_change_due(last, 1000));
    }

    SECTION("a repeat inside the interval is dropped") {
        REQUIRE(state_change_due(last, 1000));
        REQUIRE_FALSE(state_change_due(last, 1000));

        REQUIRE_FALSE(
            state_change_due(last, 1000 + server_state_change_interval_ms - 1));
    }

    SECTION("the interval boundary admits the next change") {
        REQUIRE(state_change_due(last, 1000));

        REQUIRE(state_change_due(last, 1000 + server_state_change_interval_ms));

        REQUIRE(
            state_change_due(last, 1000 + server_state_change_interval_ms * 2));
    }

    SECTION("a flood inside one window yields exactly one accepted change") {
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
}
