#include "manotete/game/net/protocol_item.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include "manotete/game/net/wire_writer.h"

namespace manotete::game::net {
bool item_record_valid(const message_item_record &record) {
    if (record.location_kind >
        static_cast<std::uint8_t>(item::location_kind::Player)) {
        return false;
    }

    if (record.has_image > 1U) {
        return false;
    }

    if (record.has_image != 0U) {
        return record.image_size > 0U &&
               record.image_size <= item::item_image_limit;
    }

    return true;
}

bool item_action_request_valid(const message_item_action_request &request) {
    return request.action <=
           static_cast<std::uint8_t>(item::action_kind::Search);
}

bool item_result_valid(const message_item_result &result) {
    if (result.ok > 1U) {
        return false;
    }

    if (result.action > static_cast<std::uint8_t>(item_admin_action::Action)) {
        return false;
    }

    return result.reason <= static_cast<std::uint8_t>(item_error::Pending);
}

bool item_event_valid(const message_item_event &message) {
    if (message.kind > static_cast<std::uint8_t>(item::action_kind::Search)) {
        return false;
    }

    if (message.view > static_cast<std::uint8_t>(item::action_view::Target)) {
        return false;
    }

    if (message.found > 1U || message.has_image > 1U) {
        return false;
    }

    if (message.has_image != 0U) {
        return message.image_size > 0U &&
               message.image_size <= item::item_image_limit;
    }

    return true;
}

message_item_record item_record_message(const item::definition &source) {
    message_item_record record{};
    record.id = source.id;
    record.location_kind = static_cast<std::uint8_t>(source.where.kind);
    wire_writer{record.name}.copy(source.name);
    wire_writer{record.description}.copy(source.description);

    switch (source.where.kind) {
    case item::location_kind::Scene:
        record.scene = source.where.scene;
        break;

    case item::location_kind::UniqueRole:
        wire_writer{record.character_id}.copy(source.where.character_id);
        wire_writer{record.character_name}.copy(source.where.character_name);
        break;

    case item::location_kind::Player:
        wire_writer{record.player_uuid}.copy(source.where.player_uuid);
        wire_writer{record.nickname}.copy(source.where.nickname);
        wire_writer{record.character_name}.copy(source.where.character_name);
        break;
    }

    if (source.has_image) {
        record.has_image = 1U;
        record.image_size = source.image_size;

        std::memcpy(record.image_hash.data(), source.image_hash.data(),
                    record.image_hash.size());
    }

    return record;
}

item::definition item_definition_from(const message_item_record &record) {
    item::definition result;
    result.id = record.id;
    result.name = std::string(wire_text(record.name));
    result.description = std::string(wire_text(record.description));

    if (record.has_image != 0U) {
        result.has_image = true;
        result.image_size = record.image_size;

        std::memcpy(result.image_hash.data(), record.image_hash.data(),
                    result.image_hash.size());
    }

    switch (static_cast<item::location_kind>(record.location_kind)) {
    case item::location_kind::Scene:
        result.where = item::location::at_scene(record.scene);
        break;

    case item::location_kind::UniqueRole:
        result.where = item::location::at_role({
            .character_id = wire_text(record.character_id),
            .name = wire_text(record.character_name),
        });

        break;

    case item::location_kind::Player:
        result.where = item::location::at_player({
            .uuid = wire_text(record.player_uuid),
            .nickname = wire_text(record.nickname),
            .character_name = wire_text(record.character_name),
        });

        break;
    }

    return result;
}

message_item_event item_event_message(const item::action_event &event) {
    message_item_event message{};
    message.actor = event.actor;
    message.item = event.item;
    message.target = event.target;
    message.scene = event.scene;
    message.image_size = event.image_size;
    message.kind = static_cast<std::uint8_t>(event.kind);
    message.found = event.found ? 1U : 0U;
    message.has_image = event.has_image ? 1U : 0U;
    message.view = static_cast<std::uint8_t>(event.view);
    wire_writer{message.item_name}.copy(event.item_name);
    wire_writer{message.item_description}.copy(event.item_description);
    wire_writer{message.actor_name}.copy(event.actor_name);
    wire_writer{message.target_name}.copy(event.target_name);
    wire_writer{message.actor_nickname}.copy(event.actor_nickname);

    if (event.has_image) {
        std::memcpy(message.image_hash.data(), event.image_hash.data(),
                    message.image_hash.size());
    }

    return message;
}

item::action_event item_event_from(const message_item_event &message) {
    item::action_event event;
    event.kind = static_cast<item::action_kind>(message.kind);
    event.view = static_cast<item::action_view>(message.view);
    event.actor = message.actor;
    event.item = message.item;
    event.target = message.target;
    event.scene = message.scene;
    event.image_size = message.image_size;
    event.found = message.found != 0U;
    event.has_image = message.has_image != 0U;
    event.item_name = std::string(wire_text(message.item_name));
    event.item_description = std::string(wire_text(message.item_description));
    event.actor_name = std::string(wire_text(message.actor_name));
    event.target_name = std::string(wire_text(message.target_name));

    event.actor_nickname = std::string(wire_text(message.actor_nickname));

    if (event.has_image) {
        std::memcpy(event.image_hash.data(), message.image_hash.data(),
                    event.image_hash.size());
    }

    return event;
}
} // namespace manotete::game::net
