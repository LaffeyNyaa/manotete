#include "manotete/game/net/protocol.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace manotete::game::net {
namespace {
constexpr std::size_t min_size_slots = 69;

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
} // namespace manotete::game::net
