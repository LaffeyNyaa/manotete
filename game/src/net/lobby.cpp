#include "manotete/game/net/lobby.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_address.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"

namespace manotete::game::core {
std::vector<net::playable_role> game::playable_roles() const {
    const net::session *active = session();

    if (active != nullptr && active->uses_host_roles()) {
        return active->context().role_catalog;
    }

    const std::vector<data::character> &characters = data()->characters();

    std::vector<net::playable_role> roles;
    roles.reserve(characters.size());

    const std::uint32_t owner = active != nullptr ? active->room().self_id : 0;

    for (std::size_t index = 0; index < characters.size(); ++index) {
        const data::character &character_data = characters.at(index);

        net::playable_role role;
        role.id = character_data.id;
        role.name = character_data.name;
        role.color = character_data.color;
        role.local_index = index;
        role.has_local = true;
        role.resource_owner = owner;

        if (!character_data.expressions.empty()) {
            role.preview =
                absolute_path(character_data.expressions.front().sprite);
        }

        roles.push_back(std::move(role));
    }

    return roles;
}

/// The local player reached the role cards: a host opens its room here, and a
/// client tells the server it counts as a member from now on. Safe to repeat
/// every frame.
/// @throws std::bad_alloc or std::runtime_error when opening the room allocates
///         or the host socket fails.
void game::enter_room() const {
    net::session *active = session();

    if (active == nullptr || active->context().serve_only) {
        return;
    }

    net::server_state *state = active->context().server_state.get();

    if (active->context().host && state != nullptr) {
        state->open_room();
    }

    if (!active->context().joined) {
        active->context().joined = true;
        active->context().join_sent = false;
    }
}

/// Switching screens is up to the caller.
/// @param role Role the local player picked.
/// @return Whether the session accepted the role request.
/// @throws std::bad_alloc when queueing the request allocates.
bool game::claim_role(const net::playable_role &role) const {
    if (session() == nullptr) {
        return false;
    }

    return session()->request_role(role);
}

/// @return Whether the session accepted the observer request.
/// @throws std::bad_alloc when queueing the request allocates.
bool game::observe_room() const {
    if (session() == nullptr) {
        return false;
    }

    return session()->request_observer();
}

/// Validates the lobby form, saves settings and opens the host session.
/// @return Whether the host session started.
/// @throws std::bad_alloc or std::runtime_error when saving settings or
///         binding the host socket fails.
bool game::start_host() {
    lobby_state &form = lobby().state();

    if (!form.map_selected || form.map_index >= data()->maps().size()) {
        editor::set_message(form.message.data(),
                            engine::i18n::tr(engine::i18n::key::hintSelectMap));

        return false;
    }

    if (net::wire_text(form.room_name).empty()) {
        editor::set_message(
            form.message.data(),
            engine::i18n::tr(engine::i18n::key::errRoomNameEmpty));

        return false;
    }

    if (form.port < 1 || form.port > 65535) {
        editor::set_message(
            form.message.data(),
            engine::i18n::tr(engine::i18n::key::errPortInvalid));

        return false;
    }

    save_settings();

    net::session_config launch_config;
    launch_config.host = true;

    launch_config.room_name = net::wire_text(form.room_name);

    launch_config.capacity =
        SDL_clamp(form.capacity, 1, static_cast<int>(net::max_players));

    launch_config.admin_password = net::wire_text(form.admin_password);

    launch_config.port = static_cast<std::uint16_t>(form.port);

    const std::string online_tts_key = engine::online::resolve_api_key({
        .provider = settings().online_tts_provider,
        .key = settings().online_tts_key,
    });

    const std::string online_mt_key = engine::online::resolve_api_key({
        .provider = settings().online_mt_provider,
        .key = settings().online_mt_key,
    });

    const bool online_tts_ready =
        !online_tts_key.empty() && !settings().online_tts_model.empty();

    const bool online_mt_ready =
        !online_mt_key.empty() && !settings().online_mt_model.empty();

    if (settings().voice_synthesis && !online_tts_ready) {
        engine::core::log_warning(
            engine::i18n::key::logOnlineVoiceConfigMissing);
    }

    const bool voice_synthesis = settings().voice_synthesis && online_tts_ready;

    const bool mt_online = settings().voice_translation && settings().online_mt;

    if (mt_online && !online_mt_ready) {
        engine::core::log_warning(engine::i18n::key::logOnlineMtConfigMissing);
    }

    if (voice_synthesis && settings().voice_translation && !mt_online &&
        !translation_available()) {
        engine::core::log_warning(engine::i18n::key::logLocalMtModelMissing);
    }

    const bool voice_translation =
        voice_synthesis && settings().voice_translation &&
        (mt_online ? online_mt_ready : translation_available());

    launch_config.voice_synthesis = voice_synthesis;
    launch_config.voice_translation = voice_translation;
    launch_config.voice_backend.tts_online = voice_synthesis;
    launch_config.voice_backend.mt_online = voice_translation && mt_online;

    launch_config.voice_backend.online.tts_provider =
        settings().online_tts_provider;

    launch_config.voice_backend.online.tts_key = online_tts_key;
    launch_config.voice_backend.online.tts_model = settings().online_tts_model;

    launch_config.voice_backend.online.mt_provider =
        settings().online_mt_provider;

    launch_config.voice_backend.online.mt_key = online_mt_key;
    launch_config.voice_backend.online.mt_model = settings().online_mt_model;

    launch_config.map_index = form.map_index;
    launch_config.host_roles = form.host_roles;
    launch_config.bots = form.bots;
    launch_config.bots_provider = settings().bots_provider;
    launch_config.bots_model = settings().bots_model;

    launch_config.bots_key = engine::online::resolve_api_key({
        .provider = settings().bots_provider,
        .key = settings().bots_key,
    });

    try {
        set_session(std::make_unique<net::session>(*this, launch_config));
    } catch (const std::exception &) {
        editor::set_message(
            form.message.data(),
            engine::i18n::tr(engine::i18n::key::netConnectServerFailed));

        set_session(nullptr);
        return false;
    }

    net::wire_copy(form.message, {});

    if (active_play_driver() != nullptr) {
        active_play_driver()->stop_history_voice();
    }

    set_play_view(nullptr);
    set_screen(screen::Loading);
    return true;
}

/// Parses the join address, stops the saved-server browser and opens the client
/// session.
/// @return Whether the client session started.
/// @throws std::bad_alloc or std::runtime_error when creating the session or
///         its sockets fails.
bool game::start_join() {
    lobby_state &form = lobby().state();

    std::array<char, net::server_address_capacity> host{};
    std::uint16_t port = 0;

    const std::string_view address = net::wire_text(form.join_address);

    if (!net::parse_server_address(address, host.data(), host.size(), port)) {
        editor::set_message(
            form.message.data(),
            engine::i18n::tr(engine::i18n::key::netConnectServerFailed));

        return false;
    }

    net::session_config launch_config;
    launch_config.host = false;
    launch_config.join_host = host.data();
    launch_config.join_port = port;

    stop_server_browser();

    try {
        set_session(std::make_unique<net::session>(*this, launch_config));
    } catch (const std::exception &) {
        editor::set_message(
            form.message.data(),
            engine::i18n::tr(engine::i18n::key::netConnectServerFailed));

        return false;
    }

    net::wire_copy(form.message, {});
    return true;
}

/// Leaves the running session, if any. Without one the texture cache survives:
/// the menu backdrop keeps playing behind the new-game and join screens, so
/// dropping its images would make them reload when the menu returns.
/// @throws std::bad_alloc or std::runtime_error when closing the room or
///         releasing session resources fails.
void game::lobby_leave() {
    stop_server_browser();

    net::session *active = session();

    if (active != nullptr && active->context().host &&
        active->context().server_state != nullptr) {
        active->context().server_state->close_room(
            engine::i18n::key::netRoomClosed);
    }

    if (active != nullptr) {
        if (audio() != nullptr) {
            audio()->stop_voices(active);
        }

        if (assets() != nullptr && !active->context().thumbnail_path.empty()) {
            assets()->drop(active->context().thumbnail_path);
        }
    }

    set_session(nullptr);
    set_active_play(nullptr, nullptr);
    set_play_view(nullptr);
}

/// @throws std::bad_alloc or std::runtime_error when leaving the session or
///         switching screens fails.
void game::lobby_enter_new() {
    if (session() != nullptr) {
        lobby_leave();
    }

    lobby_state &form = lobby().state();
    form.map_selected = false;
    form.map_index = 0;
    net::wire_copy(form.message, {});

    if (form.character_index >= data()->characters().size()) {
        form.character_index = 0;
    }

    set_screen(screen::NewGame);
}

/// @throws std::bad_alloc or std::runtime_error when leaving the session or
///         switching screens fails.
void game::lobby_enter_join() {
    if (session() != nullptr) {
        lobby_leave();
    }

    stop_server_browser();
    net::wire_copy(lobby().state().message, {});

    lobby_state &form = lobby().state();

    if (form.character_index >= data()->characters().size()) {
        form.character_index = 0;
    }

    set_screen(screen::JoinGame);
}
} // namespace manotete::game::core
