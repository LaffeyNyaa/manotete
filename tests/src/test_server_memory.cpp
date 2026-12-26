#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/server.h"
#include "manotete/game/net/server_ops.h"

namespace {
using manotete::game::net::hash_size;
using manotete::game::net::server_need_grace_ms;
using manotete::game::net::server_offer_burst_limit;
using manotete::game::net::server_peer;
using manotete::game::net::server_room_broadcast_interval_ms;
using manotete::game::net::server_send_window_bytes;
using manotete::game::net::server_sent_transfer;
using manotete::game::net::server_snapshot_backlog_bytes;
using manotete::game::net::server_state_change_interval_ms;
using manotete::game::net::server_upload_budget_bytes;

using manotete::game::net::transfer_recent_match;
using manotete::game::net::upload_budget_fits;

std::array<std::uint8_t, hash_size> seeded_hash(std::uint8_t seed) {
    std::array<std::uint8_t, hash_size> hash{};

    for (std::size_t index = 0; index < hash_size; ++index) {
        hash.at(index) = static_cast<std::uint8_t>(seed + index);
    }

    return hash;
}
} // namespace

TEST_CASE("the resident server bounds uploads, needs and state changes",
          "[server_memory]") {
    SECTION("the upload budget accepts exactly the bytes it has left") {
        REQUIRE(upload_budget_fits(0, server_upload_budget_bytes));
        REQUIRE_FALSE(upload_budget_fits(0, server_upload_budget_bytes + 1));
        REQUIRE(upload_budget_fits(server_upload_budget_bytes - 4, 4));
        REQUIRE_FALSE(upload_budget_fits(1, server_upload_budget_bytes));
    }

    SECTION("a repeated need matches only inside the grace window") {
        server_sent_transfer sent;
        sent.hash = seeded_hash(7);
        sent.ticks = 1000;

        const auto seven = seeded_hash(7);
        const auto nine = seeded_hash(9);

        REQUIRE(
            transfer_recent_match(sent, std::as_bytes(std::span(seven)), 1000));

        REQUIRE(transfer_recent_match(sent, std::as_bytes(std::span(seven)),
                                      1000 + server_need_grace_ms - 1));

        REQUIRE_FALSE(transfer_recent_match(sent,
                                            std::as_bytes(std::span(seven)),
                                            1000 + server_need_grace_ms));

        REQUIRE_FALSE(
            transfer_recent_match(sent, std::as_bytes(std::span(nine)), 1000));
    }

    SECTION("one peer publishes at most one room-state change per interval") {
        server_peer peer;
        REQUIRE(peer.state_change_due(1000));
        REQUIRE_FALSE(peer.state_change_due(1000));

        REQUIRE_FALSE(
            peer.state_change_due(1000 + server_state_change_interval_ms - 1));

        REQUIRE(peer.state_change_due(1000 + server_state_change_interval_ms));
    }

    SECTION("an offer burst fits inside one interval, then waits") {
        server_peer peer;

        for (std::size_t index = 0; index < server_offer_burst_limit; ++index) {
            REQUIRE(peer.offer_due(1000));
        }

        REQUIRE_FALSE(peer.offer_due(1000));

        REQUIRE(peer.offer_due(1000 + server_state_change_interval_ms));
    }

    SECTION("the snapshot ceiling sits above the download window") {
        REQUIRE(server_snapshot_backlog_bytes > server_send_window_bytes);

        // A snapshot never reaches the merge cadence's own throughput: ten
        // kilobyte-scale snapshots a second stay far below the ceiling, so only
        // a link that stopped draining can ever reach it.
        REQUIRE(server_snapshot_backlog_bytes >
                sizeof(manotete::game::net::message_room_state) *
                    (1000 / server_room_broadcast_interval_ms));
    }
}
