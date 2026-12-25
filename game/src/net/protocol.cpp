#include "manotete/game/net/protocol.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/text/utf8.h"

namespace manotete::game::net {
namespace {
constexpr std::size_t min_size_slots = 69;

/// Payload floor per `msg` value, in enum order. Zero holds no message, and a
/// slot stays zero where the receiver reads no field, so an unread message
/// stays as permissive as the switch this table replaced.
constexpr std::array<std::uint32_t, min_size_slots> message_min_sizes = {
    0U,
    static_cast<std::uint32_t>(sizeof(message_hello)),
    static_cast<std::uint32_t>(sizeof(message_welcome)),
    static_cast<std::uint32_t>(sizeof(message_reject)),
    // The room snapshot, the catalog batch and the cooldown batch ride as
    // tag-length-value packets, so their floor is one minimal field rather
    // than a struct.
    3U,
    3U,
    static_cast<std::uint32_t>(sizeof(message_catalog_end)),
    static_cast<std::uint32_t>(sizeof(message_catalog_remove)),
    static_cast<std::uint32_t>(sizeof(message_upload_offer)),
    static_cast<std::uint32_t>(sizeof(message_upload_end)),
    static_cast<std::uint32_t>(sizeof(message_upload_request)),
    0U,
    static_cast<std::uint32_t>(sizeof(message_resource_need)),
    static_cast<std::uint32_t>(sizeof(message_resource_part)),
    static_cast<std::uint32_t>(sizeof(message_resource_ready)),
    static_cast<std::uint32_t>(sizeof(message_catalog_state)),
    static_cast<std::uint32_t>(sizeof(message_claim)),
    0U,
    static_cast<std::uint32_t>(sizeof(message_enter_accepted)),
    static_cast<std::uint32_t>(sizeof(message_chat)),
    static_cast<std::uint32_t>(sizeof(message_voice)),
    // The merged cooldown batch shares the variable packets' floor.
    3U,
    static_cast<std::uint32_t>(sizeof(message_move)),
    static_cast<std::uint32_t>(sizeof(message_teleport)),
    static_cast<std::uint32_t>(sizeof(message_stand)),
    static_cast<std::uint32_t>(sizeof(message_expression)),
    static_cast<std::uint32_t>(sizeof(message_admin_login)),
    static_cast<std::uint32_t>(sizeof(message_admin_result)),
    static_cast<std::uint32_t>(sizeof(message_kick)),
    0U,
    static_cast<std::uint32_t>(sizeof(message_ping)),
    static_cast<std::uint32_t>(sizeof(message_ping)),
    static_cast<std::uint32_t>(sizeof(message_roles)),
    static_cast<std::uint32_t>(sizeof(message_role_denied)),
    static_cast<std::uint32_t>(sizeof(message_history)),
    static_cast<std::uint32_t>(sizeof(message_voice_status)),
    static_cast<std::uint32_t>(sizeof(message_chat_rejected)),
    static_cast<std::uint32_t>(sizeof(message_wait_status)),
    static_cast<std::uint32_t>(sizeof(message_global_music)),
    0U,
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
    static_cast<std::uint32_t>(sizeof(message_script_add)),
    static_cast<std::uint32_t>(sizeof(message_script_remove)),
    static_cast<std::uint32_t>(sizeof(message_script_play)),
    static_cast<std::uint32_t>(sizeof(message_script_stop)),
    static_cast<std::uint32_t>(sizeof(message_script_list)),
    static_cast<std::uint32_t>(sizeof(message_script_result)),
    0U,
    static_cast<std::uint32_t>(sizeof(message_item_record)),
    static_cast<std::uint32_t>(sizeof(message_item_record)),
    static_cast<std::uint32_t>(sizeof(message_item_delete)),
    static_cast<std::uint32_t>(sizeof(message_item_action_request)),
    static_cast<std::uint32_t>(sizeof(message_item_sync_confirm)),
    static_cast<std::uint32_t>(sizeof(message_item_list)),
    static_cast<std::uint32_t>(sizeof(message_item_list)),
    static_cast<std::uint32_t>(sizeof(message_item_result)),
    static_cast<std::uint32_t>(sizeof(message_item_event)),
};

static_assert(message_min_sizes.size() == msg_count);
} // namespace

std::uint32_t chunk_count_of(std::uint64_t total_size) {
    return static_cast<std::uint32_t>((total_size + chunk_size - 1) /
                                      chunk_size);
}

resource_part_span frame_resource_part(std::uint8_t *buffer,
                                       engine::core::const_byte_span hash,
                                       const resource_chunk_header &part) {
    const std::uint32_t offset =
        part.chunk_index * static_cast<std::uint32_t>(chunk_size);

    const std::uint32_t bytes = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(chunk_size), part.total_size - offset);

    auto *header = std::bit_cast<message_resource_part *>(
        std::bit_cast<std::uintptr_t>(buffer));

    std::memset(header, 0, sizeof(*header));
    std::memcpy(header->hash.data(), hash.data(), hash_size);
    header->chunk_index = part.chunk_index;
    header->chunk_count = part.chunk_count;
    header->total_size = part.total_size;
    header->bytes = static_cast<std::uint16_t>(bytes);

    return resource_part_span{.offset = offset, .bytes = bytes};
}

std::size_t message_min_size(msg type) {
    const auto index = static_cast<std::size_t>(type);

    if (index >= message_min_sizes.size()) {
        return 0;
    }

    return message_min_sizes.at(index);
}

msg msg_from_wire(std::uint32_t type) {
    if (type < static_cast<std::uint32_t>(msg::Hello) ||
        type > static_cast<std::uint32_t>(msg::ItemEvent)) {
        return msg::Unknown;
    }

    return static_cast<msg>(type);
}

std::string_view wire_text(std::span<const char> field) {
    return wire_text(field.data(), field.size());
}

std::string_view wire_text(const char *field, std::size_t capacity) {
    if (field == nullptr || capacity == 0) {
        return {};
    }

    const char *end =
        static_cast<const char *>(std::memchr(field, 0, capacity));

    return {field,
            end != nullptr ? static_cast<std::size_t>(end - field) : capacity};
}

bool game_version_matches(const message_hello &hello,
                          std::string_view expected) {
    return wire_text(hello.game_version) == expected;
}

void wire_copy(std::span<char> field, std::string_view text) {
    wire_copy(field.data(), field.size(), text);
}

void wire_copy(char *field, std::size_t capacity, std::string_view text) {
    if (field == nullptr || capacity == 0) {
        return;
    }

    // Cutting a multi-byte sequence in half leaves a dangling lead byte in a
    // field every receiver later counts code points in, bakes glyphs from and
    // formats locale templates into, so a truncation keeps only the code
    // points that fit whole.
    const std::size_t length = text::utf8_prefix_length(text, capacity - 1);

    const std::span<char> out{field, capacity};

    if (length > 0) {
        std::memcpy(out.data(), text.data(), length);
    }

    out.subspan(length, 1).front() = '\0';
}

void hash_store(engine::core::const_byte_span hash,
                std::array<std::uint8_t, hash_size> &out) {
    std::memcpy(out.data(), hash.data(), std::min(hash.size(), out.size()));
}
} // namespace manotete::game::net
