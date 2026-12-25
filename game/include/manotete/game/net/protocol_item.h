#ifndef MANOTETE_GAME_NET_PROTOCOL_ITEM_H
#define MANOTETE_GAME_NET_PROTOCOL_ITEM_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/// One item as it travels in a full list, a pending list or an admin edit. The
/// location fields are meaningful only for their own kind; the other strings
/// stay empty. Text is bounded by its fixed capacities and always terminated.
struct message_item_record {
    std::uint32_t id = 0;
    std::int32_t scene = 0;
    std::uint8_t location_kind = 0;
    std::uint8_t has_image = 0;
    std::array<std::uint8_t, 2> padding{};
    std::uint32_t image_size = 0;
    std::array<std::uint8_t, hash_size> image_hash{};
    std::array<char, id_capacity> character_id{};
    std::array<char, id_capacity> player_uuid{};
    std::array<char, name_capacity> nickname{};
    std::array<char, name_capacity> character_name{};
    std::array<char, item::item_name_capacity> name{};
    std::array<char, item::item_description_capacity> description{};
};

static_assert(sizeof(message_item_record) == 1392);

/// Header of one item list packet; the full records follow back to back, so
/// `count` records must fit in the packet. `pending` marks a two-phase draft.
struct message_item_list {
    std::uint32_t generation = 0;
    std::uint32_t count = 0;
    std::uint32_t pending = 0;
    std::uint32_t padding = 0;
};

static_assert(sizeof(message_item_list) == 16);

/// The largest item list packet: every item at its fixed capacity. It stays
/// well inside the transport's four-megabyte payload ceiling.
inline constexpr std::size_t max_item_list_bytes =
    sizeof(message_item_list) + (item::max_items * sizeof(message_item_record));

static_assert(max_item_list_bytes < std::size_t{4} * 1024 * 1024);

struct message_item_delete {
    std::uint32_t id = 0;
};

static_assert(sizeof(message_item_delete) == 4);

struct message_item_action_request {
    std::uint32_t item = 0;
    std::uint32_t target = 0;
    std::uint8_t action = 0;
    std::array<std::uint8_t, 3> padding{};
};

static_assert(sizeof(message_item_action_request) == 12);

struct message_item_sync_confirm {
    std::uint32_t generation = 0;
    std::uint32_t padding = 0;
};

static_assert(sizeof(message_item_sync_confirm) == 8);

/// Why an admin item change was refused; mapped to localized text by the UI.
enum class item_error : std::uint8_t {
    None = 0,
    NotAdmin,
    InvalidName,
    Capacity,
    NotFound,
    InvalidLocation,
    InvalidImage,
    Pending,
};

enum class item_admin_action : std::uint8_t {
    Create = 0,
    Update,
    Delete,
    Action,
};

struct message_item_result {
    std::uint8_t ok = 0;
    std::uint8_t action = 0;
    std::uint8_t reason = 0;
    std::uint8_t padding = 0;
    std::uint32_t item_id = 0;
};

static_assert(sizeof(message_item_result) == 8);

/// One authoritative action outcome shown as a room system line. The strings
/// are already display names; the receiver localizes the line itself using the
/// carried item description and recipient view.
struct message_item_event {
    std::uint32_t actor = 0;
    std::uint32_t item = 0;
    std::uint32_t target = 0;
    std::int32_t scene = 0;
    std::uint32_t image_size = 0;
    std::uint8_t kind = 0;
    std::uint8_t found = 0;
    std::uint8_t has_image = 0;
    std::uint8_t view = 0;
    std::array<std::uint8_t, hash_size> image_hash{};
    std::array<char, item::item_name_capacity> item_name{};
    std::array<char, item::item_description_capacity> item_description{};
    std::array<char, name_capacity> actor_name{};
    std::array<char, name_capacity> target_name{};
    std::array<char, name_capacity> actor_nickname{};
};

static_assert(sizeof(message_item_event) == 1336);

/// @return True when the record's location kind and image metadata are within
/// their protocol bounds.
[[nodiscard]] bool item_record_valid(const message_item_record &record);

/// @return True when the action request names a known item action.
[[nodiscard]] bool
item_action_request_valid(const message_item_action_request &request);

/// @return True when the result flag, action and reason are within their
/// protocol bounds.
[[nodiscard]] bool item_result_valid(const message_item_result &result);

/// @return True when the event's action kind, view and image metadata are
/// within their protocol bounds.
[[nodiscard]] bool item_event_valid(const message_item_event &message);

/// Packs one shared item definition into its fixed record layout.
/// @throws std::bad_alloc when copying a string fails.
[[nodiscard]] message_item_record
item_record_message(const item::definition &source);

/// Unpacks one fixed item record into the shared definition.
/// @throws std::bad_alloc when allocating strings fails.
[[nodiscard]] item::definition
item_definition_from(const message_item_record &record);

/// Packs one action event into its fixed wire layout.
/// @throws std::bad_alloc when copying a string fails.
[[nodiscard]] message_item_event
item_event_message(const item::action_event &event);

/// Unpacks one wire event into the shared action event.
/// @throws std::bad_alloc when allocating strings fails.
[[nodiscard]] item::action_event
item_event_from(const message_item_event &message);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_ITEM_H
