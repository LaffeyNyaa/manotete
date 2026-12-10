#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

#include "manotete/game/core/state.h"

namespace manotete::game::core {

namespace {

bool matches(const std::string &value, std::string_view expected) {
    return std::string_view(value) == expected;
}

/** Copies the lobby form into the saved options; an empty room name means the
    form was never filled, so the rest of its fields stay as saved. */
void store_lobby_settings(state &game) {
    game.settings.lobby_host_roles = game.lobby.host_roles;
    game.settings.bots = game.lobby.bots;
    game.settings.lobby_roles.clear();

    std::ranges::transform(game.lobby.prepared_roles,
                           std::back_inserter(game.settings.lobby_roles),
                           [](const host_role &entry) {
                               engine::core::lobby_role stored;
                               stored.character_id = entry.character_id;
                               stored.unique = entry.unique;
                               return stored;
                           });

    if (game.lobby.room_name[0] == '\0') {
        return;
    }

    game.settings.lobby_room_name = game.lobby.room_name.data();
    game.settings.lobby_capacity = game.lobby.capacity;
    game.settings.lobby_admin_password = game.lobby.admin_password.data();
    game.settings.lobby_port = game.lobby.port;

    if (game.lobby.character_index < game.data->characters().size()) {
        game.settings.lobby_character_id =
            game.data->characters()[game.lobby.character_index].id;
    }

    game.settings.nickname = game.nickname_buffer.data();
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

void save_settings(state &game) {
    store_lobby_settings(game);
    engine::core::save(game.settings, game.settings_path);
}

} // namespace manotete::game::core
