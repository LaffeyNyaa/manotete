#include "mano/game/core/state.h"

#include <string>
#include <string_view>

namespace mano::game::core {

namespace {

bool matches(const std::string &value, std::string_view expected) {
    return std::string_view(value) == expected;
}

} // namespace

bool remap_lobby_character(state &game, std::string_view old_id,
                           std::string_view new_id) {
    if (old_id == new_id) {
        return false;
    }

    bool changed = false;

    if (matches(game.settings.lobby_character_id, old_id)) {
        game.settings.lobby_character_id = std::string(new_id);
        changed = true;
    }

    for (engine::core::lobby_role &role : game.settings.lobby_roles) {
        if (matches(role.character_id, old_id)) {
            role.character_id = std::string(new_id);
            changed = true;
        }
    }

    for (host_role &role : game.lobby.prepared_roles) {
        if (matches(role.character_id, old_id)) {
            role.character_id = std::string(new_id);
        }
    }

    return changed;
}

} // namespace mano::game::core
