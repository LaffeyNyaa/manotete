#include "manotete/game/net/lobby.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_address.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"

namespace manotete::game::net {
namespace {
void show_message(core::lobby_state &lobby, std::string_view key) {
    const std::string message(engine::i18n::tr(key));
    editor::set_message(lobby.message.data(), message.c_str());
}

void prepare_characters(core::state &game) {
    if (game.lobby.character_index >= game.data->characters().size()) {
        game.lobby.character_index = 0;
    }
}
} // namespace

std::vector<playable_role> playable_roles(core::state &game) {
    if (game.session != nullptr && game.session->host_characters) {
        return game.session->role_catalog;
    }

    const std::vector<data::character> &characters = game.data->characters();

    std::vector<playable_role> roles;
    roles.reserve(characters.size());

    const std::uint32_t owner = game.session ? game.session->self_id : 0;

    for (std::size_t index = 0; index < characters.size(); ++index) {
        const data::character &character_data = characters.at(index);

        playable_role role;
        role.id = character_data.id;
        role.name = character_data.name;
        role.color = character_data.color;
        role.local_index = index;
        role.has_local = true;
        role.resource_owner = owner;

        if (!character_data.expressions.empty()) {
            role.preview = core::absolute_path(
                game, character_data.expressions.front().sprite);
        }

        roles.push_back(std::move(role));
    }

    return roles;
}

void enter_room(core::state &game) {
    if (game.session == nullptr || game.session->serve_only) {
        return;
    }

    server_state *state = game.session->server_state.get();

    if (game.session->host && state != nullptr) {
        open_room(*state);
    }

    if (!game.session->joined) {
        game.session->joined = true;
        game.session->join_sent = false;
    }
}

bool claim_role(core::state &game, const playable_role &role) {
    if (game.session == nullptr) {
        return false;
    }

    return game.session->request_role(role);
}

bool observe_room(core::state &game) {
    if (game.session == nullptr) {
        return false;
    }

    return game.session->request_observer();
}

bool start_host(core::state &game) {
    core::lobby_state &lobby = game.lobby;

    if (!lobby.map_selected || lobby.map_index >= game.data->maps().size()) {
        show_message(lobby, engine::i18n::key::hintSelectMap);
        return false;
    }

    if (wire_text(lobby.room_name.data(), lobby.room_name.size()).empty()) {
        show_message(lobby, engine::i18n::key::errRoomNameEmpty);
        return false;
    }

    if (lobby.port < 1 || lobby.port > 65535) {
        show_message(lobby, engine::i18n::key::errPortInvalid);
        return false;
    }

    core::save_settings(game);

    session_config config;
    config.host = true;

    config.room_name =
        wire_text(lobby.room_name.data(), lobby.room_name.size());

    config.capacity =
        SDL_clamp(lobby.capacity, 1, static_cast<int>(max_players));

    config.admin_password =
        wire_text(lobby.admin_password.data(), lobby.admin_password.size());

    config.port = static_cast<std::uint16_t>(lobby.port);

    const std::string online_tts_key = engine::online::resolve_api_key(
        game.settings.online_tts_provider, game.settings.online_tts_key);

    const std::string online_mt_key = engine::online::resolve_api_key(
        game.settings.online_mt_provider, game.settings.online_mt_key);

    const bool online_tts_ready =
        !online_tts_key.empty() && !game.settings.online_tts_model.empty();

    const bool online_mt_ready =
        !online_mt_key.empty() && !game.settings.online_mt_model.empty();

    if (game.settings.voice_synthesis && !online_tts_ready) {
        engine::core::log_warning(
            engine::i18n::key::logOnlineVoiceConfigMissing);
    }

    const bool voice_synthesis =
        game.settings.voice_synthesis && online_tts_ready;

    const bool mt_online =
        game.settings.voice_translation && game.settings.online_mt;

    if (mt_online && !online_mt_ready) {
        engine::core::log_warning(engine::i18n::key::logOnlineMtConfigMissing);
    }

    if (voice_synthesis && game.settings.voice_translation && !mt_online &&
        !game.translation_available) {
        engine::core::log_warning(engine::i18n::key::logLocalMtModelMissing);
    }

    const bool voice_translation =
        voice_synthesis && game.settings.voice_translation &&
        (mt_online ? online_mt_ready : game.translation_available);

    config.voice_synthesis = voice_synthesis;
    config.voice_translation = voice_translation;
    config.voice_backend.tts_online = voice_synthesis;
    config.voice_backend.mt_online = voice_translation && mt_online;

    config.voice_backend.online.tts_provider =
        game.settings.online_tts_provider;

    config.voice_backend.online.tts_key = online_tts_key;
    config.voice_backend.online.tts_model = game.settings.online_tts_model;
    config.voice_backend.online.mt_provider = game.settings.online_mt_provider;
    config.voice_backend.online.mt_key = online_mt_key;
    config.voice_backend.online.mt_model = game.settings.online_mt_model;

    config.map_index = lobby.map_index;
    config.host_roles = lobby.host_roles;
    config.bots = lobby.bots;
    config.bots_provider = game.settings.bots_provider;
    config.bots_model = game.settings.bots_model;

    config.bots_key = engine::online::resolve_api_key(
        game.settings.bots_provider, game.settings.bots_key);

    try {
        game.session = std::make_unique<session>(game, config);
    } catch (const std::exception &) {
        show_message(lobby, engine::i18n::key::netConnectServerFailed);
        game.session.reset();
        return false;
    }

    wire_copy(lobby.message.data(), lobby.message.size(), {});
    play::reset(game);
    core::set_screen(game, core::screen::Loading);
    return true;
}

bool start_join(core::state &game) {
    core::lobby_state &lobby = game.lobby;

    std::array<char, server_address_capacity> host{};
    std::uint16_t port = 0;

    const std::string_view address =
        wire_text(lobby.join_address.data(), lobby.join_address.size());

    if (!parse_server_address(address, host.data(), host.size(), port)) {
        show_message(lobby, engine::i18n::key::netConnectServerFailed);
        return false;
    }

    session_config config;
    config.host = false;
    config.join_host = host.data();
    config.join_port = port;

    stop_server_browser(game);

    try {
        game.session = std::make_unique<session>(game, config);
    } catch (const std::exception &) {
        show_message(lobby, engine::i18n::key::netConnectServerFailed);
        return false;
    }

    wire_copy(lobby.message.data(), lobby.message.size(), {});
    return true;
}

/** Leaves the running session, if any. Without one the texture cache survives:
    the menu backdrop keeps playing behind the new-game and join screens, so
    dropping its images would make them reload when the menu returns. */
void leave_session_if_any(core::state &game) {
    if (game.session != nullptr) {
        lobby_leave(game);
    }
}

void lobby_enter_new(core::state &game) {
    leave_session_if_any(game);
    game.lobby.map_selected = false;
    game.lobby.map_index = 0;
    wire_copy(game.lobby.message.data(), game.lobby.message.size(), {});
    prepare_characters(game);
    core::set_screen(game, core::screen::NewGame);
}

void lobby_enter_join(core::state &game) {
    leave_session_if_any(game);
    stop_server_browser(game);
    wire_copy(game.lobby.message.data(), game.lobby.message.size(), {});
    prepare_characters(game);
    core::set_screen(game, core::screen::JoinGame);
}

void lobby_leave(core::state &game) {
    stop_server_browser(game);

    if (game.session != nullptr && game.session->host &&
        game.session->server_state != nullptr) {
        close_room(*game.session->server_state,
                   engine::i18n::key::netRoomClosed);
    }

    if (game.session != nullptr) {
        if (game.audio != nullptr) {
            game.audio->stop_voices(game.session.get());
        }

        if (game.assets != nullptr && !game.session->thumbnail_path.empty()) {
            game.assets->drop(game.session->thumbnail_path);
        }
    }

    game.session.reset();
    game.active_room = nullptr;
    game.active_driver = nullptr;
    game.play_view.reset();
}
} // namespace manotete::game::net
