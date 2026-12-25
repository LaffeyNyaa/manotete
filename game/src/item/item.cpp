#include "manotete/game/item/item.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/sha256.h"

namespace manotete::game::item {
location location::at_scene(std::int32_t index) {
    location value;
    value.kind = location_kind::Scene;
    value.scene = index;
    return value;
}

location location::at_role(const role_key &role) {
    location value;
    value.kind = location_kind::UniqueRole;
    value.character_id = std::string(role.character_id);
    value.character_name = std::string(role.name);
    return value;
}

location location::at_player(const player_key &who) {
    location value;
    value.kind = location_kind::Player;
    value.player_uuid = std::string(who.uuid);
    value.nickname = std::string(who.nickname);
    value.character_name = std::string(who.character_name);
    return value;
}

bool same_player_identity(const location &where, std::string_view uuid,
                          std::string_view nick, std::string_view character) {
    return where.kind == location_kind::Player && where.player_uuid == uuid &&
           where.nickname == nick && where.character_name == character;
}

bool same_role_identity(const location &where, std::string_view role_id,
                        std::string_view role_name) {
    return where.kind == location_kind::UniqueRole &&
           where.character_id == role_id && where.character_name == role_name;
}

bool same_location(const location &left, const location &right) {
    if (left.kind != right.kind) {
        return false;
    }

    switch (left.kind) {
    case location_kind::Scene:
        return left.scene == right.scene;

    case location_kind::UniqueRole:
        return left.character_id == right.character_id &&
               left.character_name == right.character_name;

    case location_kind::Player:
        return left.player_uuid == right.player_uuid &&
               left.nickname == right.nickname &&
               left.character_name == right.character_name;
    }

    return false;
}

bool held_by(const location &where, const holder_identity &holder) {
    switch (where.kind) {
    case location_kind::UniqueRole:
        return where.character_id == holder.character_id &&
               where.character_name == holder.character_name;

    case location_kind::Player:
        if (!holder.uuid.empty()) {
            return where.player_uuid == holder.uuid;
        }

        return !holder.nickname.empty() && where.nickname == holder.nickname &&
               where.character_name == holder.character_name;

    case location_kind::Scene:
        return false;
    }

    return false;
}

std::vector<std::size_t> held_indices(std::span<const definition> items,
                                      const holder_identity &holder) {
    std::vector<std::size_t> indices;
    std::size_t index = 0;

    for (const definition &entry : items) {
        if (held_by(entry.where, holder)) {
            indices.push_back(index);
        }

        ++index;
    }

    return indices;
}

std::string image_rel(const std::array<std::uint8_t, hash_size> &hash) {
    std::string rel{"item/item-"};
    rel.append(engine::core::sha256_hex(hash));
    rel.append(".webp");
    return rel;
}
} // namespace manotete::game::item
