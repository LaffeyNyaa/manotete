#include "mano/game/net/lobby.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/online/dashscope.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/editor/editor.h"
#include "mano/game/play/rules.h"

#include "mano/game/net/server.h"
#include "mano/game/net/session.h"

namespace mano::game::net {
namespace {

constexpr std::uint32_t default_join_port = 13131u;

void show_message(core::lobby_state &lobby, std::string_view key) {
    editor::set_message(lobby.message.data(), engine::i18n::tr(key).data());
}

void prepare_characters(core::state &game) {
    if (game.lobby.character_index >= game.data->characters().size()) {
        game.lobby.character_index = 0;
    }
}

bool parse_port(std::string_view text, std::uint32_t *out) {
    if (text.empty() || text.size() > 5) {
        return false;
    }

    std::uint32_t value = 0;

    for (const char ch : text) {
        if (ch < '0' || ch > '9') {
            return false;
        }

        value = value * 10u + static_cast<std::uint32_t>(ch - '0');
    }

    if (value < 1 || value > 65535) {
        return false;
    }

    *out = value;
    return true;
}

bool parse_address(std::string_view text, std::string *host,
                   std::uint16_t *port) {
    if (text.empty() || host == nullptr || port == nullptr) {
        return false;
    }

    std::string_view address = text;
    std::string_view port_text;
    const std::size_t colon = text.find_last_of(':');

    if (colon != std::string_view::npos) {
        address = text.substr(0, colon);
        port_text = text.substr(colon + 1);
    }

    std::uint32_t parsed_port = default_join_port;

    if (!port_text.empty() && !parse_port(port_text, &parsed_port)) {
        return false;
    }

    if (address.empty() || address.size() >= name_capacity) {
        return false;
    }

    host->assign(address);
    *port = static_cast<std::uint16_t>(parsed_port);
    return true;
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
        const data::character &character_data = characters[index];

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

    if (lobby.room_name[0] == '\0') {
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

    const bool tts_online =
        game.settings.voice_synthesis &&
        (game.settings.online_tts || !game.inference_available);

    if (tts_online && !online_tts_ready) {
        engine::core::log_warning(
            engine::i18n::key::logOnlineVoiceConfigMissing);
    }

    const bool voice_synthesis =
        game.settings.voice_synthesis &&
        (tts_online ? online_tts_ready : game.inference_available);

    const bool mt_online =
        voice_synthesis && game.settings.voice_translation &&
        (game.settings.online_mt || !game.translation_available);

    if (mt_online && !online_mt_ready) {
        engine::core::log_warning(engine::i18n::key::logOnlineMtConfigMissing);
    }

    const bool voice_translation =
        voice_synthesis && game.settings.voice_translation &&
        (mt_online ? online_mt_ready : game.translation_available);

    config.voice_synthesis = voice_synthesis;
    config.voice_translation = voice_translation;
    config.voice_backend.tts_online = voice_synthesis && tts_online;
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

    lobby.message[0] = '\0';
    play::reset(game);
    core::set_screen(game, core::screen::Loading);
    return true;
}

bool start_join(core::state &game) {
    core::lobby_state &lobby = game.lobby;

    std::string host;
    std::uint16_t port = 0;

    const std::string_view address =
        wire_text(lobby.join_address.data(), lobby.join_address.size());

    if (!parse_address(address, &host, &port)) {
        show_message(lobby, engine::i18n::key::netConnectServerFailed);
        return false;
    }

    session_config config;
    config.host = false;
    config.join_host = std::move(host);
    config.join_port = port;

    try {
        game.session = std::make_unique<session>(game, config);
    } catch (const std::exception &) {
        show_message(lobby, engine::i18n::key::netConnectServerFailed);
        return false;
    }

    lobby.message[0] = '\0';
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
    game.lobby.message[0] = '\0';
    prepare_characters(game);
    core::set_screen(game, core::screen::NewGame);
}

void lobby_enter_join(core::state &game) {
    leave_session_if_any(game);
    game.lobby.message[0] = '\0';
    prepare_characters(game);
    core::set_screen(game, core::screen::JoinGame);
}

void lobby_leave(core::state &game) {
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

} // namespace mano::game::net
