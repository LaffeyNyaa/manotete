#ifndef MANOTETE_GAME_NET_PROTOCOL_RESOURCE_H
#define MANOTETE_GAME_NET_PROTOCOL_RESOURCE_H

#include <array>
#include <cstdint>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/** One resource the room knows. `available` reports whether the room's server
    already holds the bytes, so a client only asks for what can be served and
    never polls a resource that is still being uploaded. */
struct message_catalog_entry {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
    std::uint32_t owner = 0;
    std::uint8_t kind = 0;
    std::uint8_t available = 0;
    std::array<std::uint8_t, 2> padding{};
    std::array<char, rel_capacity> rel{};
};

static_assert(sizeof(message_catalog_entry) == 556);

/** The catalog end marker only terminates the entry stream, so `count` stays on
    the wire as reserved and the message layout needs no protocol bump. */
struct message_catalog_end {
    std::uint32_t count = 0;
};

static_assert(sizeof(message_catalog_end) == 4);

struct message_catalog_remove {
    std::uint32_t owner = 0;
};

static_assert(sizeof(message_catalog_remove) == 4);

struct message_upload_offer {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
    std::uint32_t owner = 0;
    std::uint8_t kind = 0;
    std::array<std::uint8_t, 3> padding{};
    std::array<char, rel_capacity> rel{};
};

static_assert(sizeof(message_upload_offer) == 556);

/** The upload end marker only signals that every offer was sent, so `count`
    stays on the wire as reserved and the message layout needs no protocol
    bump. */
struct message_upload_end {
    std::uint32_t count = 0;
};

static_assert(sizeof(message_upload_end) == 4);

struct message_upload_request {
    std::array<std::uint8_t, hash_size> hash{};
};

static_assert(sizeof(message_upload_request) == 32);

/** The upload done marker carries no data; its field stays on the wire as
    reserved so the message keeps its fixed layout. */
struct message_upload_done {
    std::uint32_t unused = 0;
};

static_assert(sizeof(message_upload_done) == 4);

struct message_resource_need {
    std::array<std::uint8_t, hash_size> hash{};
};

static_assert(sizeof(message_resource_need) == 32);

struct message_resource_part {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t chunk_index = 0;
    std::uint32_t chunk_count = 0;
    std::uint32_t total_size = 0;
    std::uint16_t bytes = 0;
    std::uint16_t padding = 0;
};

static_assert(sizeof(message_resource_part) == 48);

struct message_catalog_state {
    std::uint32_t missing = 0;
};

static_assert(sizeof(message_catalog_state) == 4);

/** Announced when the room's server finished receiving one catalogued resource,
    so its owner does not have to poll every resource it knows about. */
struct message_resource_ready {
    std::array<std::uint8_t, hash_size> hash{};
};

static_assert(sizeof(message_resource_ready) == 32);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_RESOURCE_H
