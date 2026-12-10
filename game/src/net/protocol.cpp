#include "manotete/game/net/protocol.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace manotete::game::net {

namespace {

constexpr std::size_t min_size_slots = 53;

/** Payload floor per `msg` value, in enum order. Zero holds no message, and a
    slot stays zero where the receiver reads no field, so an unread message
    stays as permissive as the switch this table replaced.
  */
constexpr std::array<std::uint32_t, min_size_slots> message_min_sizes = {
    0u,
    static_cast<std::uint32_t>(sizeof(message_hello)),
    static_cast<std::uint32_t>(sizeof(message_welcome)),
    static_cast<std::uint32_t>(sizeof(message_reject)),
    static_cast<std::uint32_t>(sizeof(message_room_state)),
    static_cast<std::uint32_t>(sizeof(message_catalog_entry)),
    static_cast<std::uint32_t>(sizeof(message_catalog_end)),
    static_cast<std::uint32_t>(sizeof(message_catalog_remove)),
    static_cast<std::uint32_t>(sizeof(message_upload_offer)),
    static_cast<std::uint32_t>(sizeof(message_upload_end)),
    static_cast<std::uint32_t>(sizeof(message_upload_request)),
    0u,
    static_cast<std::uint32_t>(sizeof(message_resource_need)),
    static_cast<std::uint32_t>(sizeof(message_resource_part)),
    static_cast<std::uint32_t>(sizeof(message_resource_ready)),
    static_cast<std::uint32_t>(sizeof(message_catalog_state)),
    static_cast<std::uint32_t>(sizeof(message_claim)),
    0u,
    static_cast<std::uint32_t>(sizeof(message_enter_accepted)),
    static_cast<std::uint32_t>(sizeof(message_chat)),
    static_cast<std::uint32_t>(sizeof(message_voice)),
    static_cast<std::uint32_t>(sizeof(message_cooldown)),
    static_cast<std::uint32_t>(sizeof(message_move)),
    static_cast<std::uint32_t>(sizeof(message_teleport)),
    static_cast<std::uint32_t>(sizeof(message_stand)),
    static_cast<std::uint32_t>(sizeof(message_expression)),
    static_cast<std::uint32_t>(sizeof(message_admin_login)),
    static_cast<std::uint32_t>(sizeof(message_admin_result)),
    static_cast<std::uint32_t>(sizeof(message_kick)),
    0u,
    static_cast<std::uint32_t>(sizeof(message_ping)),
    static_cast<std::uint32_t>(sizeof(message_ping)),
    static_cast<std::uint32_t>(sizeof(message_roles)),
    static_cast<std::uint32_t>(sizeof(message_role_denied)),
    static_cast<std::uint32_t>(sizeof(message_history)),
    static_cast<std::uint32_t>(sizeof(message_voice_status)),
    static_cast<std::uint32_t>(sizeof(message_chat_rejected)),
    static_cast<std::uint32_t>(sizeof(message_wait_status)),
    static_cast<std::uint32_t>(sizeof(message_global_music)),
    0u,
    static_cast<std::uint32_t>(sizeof(message_room_closed)),
    static_cast<std::uint32_t>(sizeof(message_claim)),
    static_cast<std::uint32_t>(sizeof(message_bot_request)),
    static_cast<std::uint32_t>(sizeof(message_bot_request)),
    static_cast<std::uint32_t>(sizeof(message_bot_list)),
    static_cast<std::uint32_t>(sizeof(message_bot_state)),
    static_cast<std::uint32_t>(sizeof(message_bot_entry)),
    static_cast<std::uint32_t>(sizeof(message_bot_result)),
    static_cast<std::uint32_t>(sizeof(message_broadcast)),
    static_cast<std::uint32_t>(sizeof(message_script_state)),
    static_cast<std::uint32_t>(sizeof(message_script_line)),
    static_cast<std::uint32_t>(sizeof(message_query)),
    static_cast<std::uint32_t>(sizeof(message_query_reply)),
};

static_assert(message_min_sizes.size() == msg_count);

} // namespace

std::uint32_t chunk_count_of(std::uint64_t total_size) {
    return static_cast<std::uint32_t>((total_size + chunk_size - 1) /
                                      chunk_size);
}

resource_part_span frame_resource_part(std::uint8_t *buffer,
                                       const std::uint8_t hash[hash_size],
                                       std::uint32_t chunk_index,
                                       std::uint32_t chunk_count,
                                       std::uint32_t total_size) {
    const std::uint32_t offset =
        chunk_index * static_cast<std::uint32_t>(chunk_size);

    const std::uint32_t bytes = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(chunk_size), total_size - offset);

    auto *part = reinterpret_cast<message_resource_part *>(buffer);

    std::memset(part, 0, sizeof(*part));
    std::memcpy(part->hash, hash, hash_size);
    part->chunk_index = chunk_index;
    part->chunk_count = chunk_count;
    part->total_size = total_size;
    part->bytes = static_cast<std::uint16_t>(bytes);

    return resource_part_span{offset, bytes};
}

std::size_t message_min_size(msg type) {
    const auto index = static_cast<std::size_t>(type);

    if (index >= message_min_sizes.size()) {
        return 0;
    }

    return message_min_sizes[index];
}

std::string_view wire_text(const char *field, std::size_t capacity) {
    if (field == nullptr || capacity == 0) {
        return {};
    }

    const char *end =
        static_cast<const char *>(std::memchr(field, 0, capacity));

    return std::string_view(field, end != nullptr
                                       ? static_cast<std::size_t>(end - field)
                                       : capacity);
}

bool game_version_matches(const message_hello &hello,
                          std::string_view expected) {
    return wire_text(hello.game_version, game_version_capacity) == expected;
}

void wire_copy(char *field, std::size_t capacity, std::string_view text) {
    if (field == nullptr || capacity == 0) {
        return;
    }

    const std::size_t length =
        text.size() < capacity - 1 ? text.size() : capacity - 1;

    if (length > 0) {
        std::memcpy(field, text.data(), length);
    }

    field[length] = '\0';
}

} // namespace manotete::game::net
