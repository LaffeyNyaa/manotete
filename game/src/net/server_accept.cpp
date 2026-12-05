#include "mano/game/net/server.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#include "mano/game/net/accept_wait.h"
#include "mano/game/net/voice_prep.h"

namespace mano::game::net {
namespace {

/** The reason one peer's own loading progress holds it back. */
accept_wait progress_reason(const server_peer &peer) {
    return accept_wait_progress_of(
        {peer.ready, peer.missing, peer.uploads_complete});
}

/** The first other peer whose progress still holds the room, or nullptr when
    every other peer may enter. */
const server_peer *loading_peer(const server_state &state,
                                std::uint32_t self_id) {
    for (const server_peer &peer : state.peers) {
        if (peer.id == self_id || !peer.hello || !peer.entered || peer.ingame) {
            continue;
        }

        if (progress_reason(peer) != accept_wait::None) {
            return &peer;
        }
    }

    return nullptr;
}

/** What one client still waits for and which player blocks it. */
struct accept_view {
    accept_wait reason = accept_wait::None;
    std::uint32_t player = 0;
    std::uint32_t missing = 0;
};

/** The wait status of one client, measured against its own progress, then the
    rest of the room, then its pending voice work. */
accept_view view_of(server_state &state, server_peer &peer, std::uint64_t now) {
    accept_view view;
    view.player = peer.id;
    view.missing = peer.missing;

    const accept_wait own = progress_reason(peer);

    if (own != accept_wait::None) {
        view.reason = own;
        return view;
    }

    if (const server_peer *blocker = loading_peer(state, peer.id);
        blocker != nullptr) {
        view.reason = progress_reason(*blocker);
        view.player = blocker->id;
        view.missing = blocker->missing;
        return view;
    }

    const session_player *player = state.owner->player_by_id(peer.id);

    voice_gate_block gate = voice_gate_block::None;

    if (player == nullptr) {
        gate = voice_gate_block::RoleUnknown;
    } else if (!peer.observer) {
        voice_prep_gate(*state.owner, *player, &gate);
    }

    if (gate == voice_gate_block::PrintPending && peer.voice_gate_ticks == 0) {
        peer.voice_gate_ticks = now;
    }

    view.reason = accept_wait_of_voice(gate);

    return view;
}

void send_wait_status(server_state &state, server_peer &peer,
                      const accept_view &view) {
    if (peer.wait_sent && peer.wait_reason == view.reason &&
        peer.wait_player == view.player && peer.wait_missing == view.missing) {
        return;
    }

    peer.wait_sent = true;
    peer.wait_reason = view.reason;
    peer.wait_player = view.player;
    peer.wait_missing = view.missing;

    message_wait_status message{};
    message.reason = static_cast<std::uint32_t>(view.reason);
    message.player = view.player;
    message.missing = view.missing;
    state.send(peer.id, msg::WaitStatus, &message, sizeof(message));
}

void log_wait(server_state &state, const accept_view &view, std::uint64_t now) {
    const unsigned long long id = static_cast<unsigned long long>(view.player);

    switch (view.reason) {
    case accept_wait::Resources:
        engine::core::log_warning(
            engine::i18n::key::logWaitMissing, id,
            static_cast<unsigned long long>(view.missing));

        break;

    case accept_wait::Uploads:
        engine::core::log_warning(engine::i18n::key::logWaitUploads, id);
        break;

    case accept_wait::VoiceRole:
        engine::core::log_warning(engine::i18n::key::logVoiceGateRoleMissing,
                                  id);

        break;

    case accept_wait::VoicePrint: {
        const server_peer *blocker = peer_find(state, view.player);

        const std::uint64_t started =
            blocker != nullptr ? blocker->voice_gate_ticks : 0;

        const unsigned long long waited =
            started == 0 ? 0 : (now - started + 999) / 1000;

        engine::core::log_warning(engine::i18n::key::logVoiceGatePrintPending,
                                  id, waited);

        break;
    }

    default:
        break;
    }
}

/** The name a presence is listed under: the character it plays, or its own
    nickname before it picked one. */
std::string presence_name(const message_player &info) {
    const std::string_view character =
        wire_text(info.character_name, name_capacity);

    if (!character.empty()) {
        return std::string{character};
    }

    return std::string{wire_text(info.nickname, name_capacity)};
}

} // namespace

void send_cooldown(server_state &state, std::uint32_t peer_id,
                   std::int32_t scene) {
    message_cooldown cooldown{};
    cooldown.scene = scene;

    if (scene >= 0 && scene < static_cast<std::int32_t>(max_scenes)) {
        const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

        const std::uint64_t until =
            state.cooldown_until[static_cast<std::size_t>(scene)];

        const std::uint64_t remaining = until > now ? until - now : 0;

        cooldown.remaining_ms = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(remaining, server_chat_cooldown_ms));
    }

    state.send(peer_id, msg::Cooldown, &cooldown, sizeof(cooldown));
}

bool accept_pending(const server_state &state) {
    for (const server_peer &peer : state.peers) {
        if (peer.hello && peer.entered && !peer.ingame) {
            return true;
        }
    }

    return false;
}

void try_accept(server_state &state) {
    const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

    bool gate_reachable = false;

    for (const server_peer &peer : state.peers) {
        if (!peer.hello || !peer.entered || peer.ingame ||
            progress_reason(peer) != accept_wait::None) {
            continue;
        }

        if (loading_peer(state, peer.id) == nullptr) {
            gate_reachable = true;
            break;
        }
    }

    std::int32_t spawn = 0;

    if (gate_reachable) {
        refresh_runtime(*state.owner);
        spawn = spawn_scene(state);
    }

    bool accepted = false;

    for (server_peer &peer : state.peers) {
        if (!peer.hello || !peer.entered || peer.ingame) {
            continue;
        }

        const accept_view view = view_of(state, peer, now);

        send_wait_status(state, peer, view);

        if (view.reason != accept_wait::None) {
            if (now - state.accept_log_ticks >= server_accept_log_interval_ms) {
                state.accept_log_ticks = now;
                log_wait(state, view, now);
            }

            continue;
        }

        peer.voice_gate_ticks = 0;

        const server_role *role = role_of_peer(state, peer.id);

        const std::int32_t start =
            role != nullptr && role->unique ? role->info.scene : spawn;

        message_enter_accepted message{};
        message.scene = start;
        message.player_id = peer.id;
        state.send(peer.id, msg::EnterAccepted, &message, sizeof(message));

        peer.ingame = true;
        peer.info.in_game = 1;
        peer.info.synced = 1;
        peer.info.scene = start;

        peer.info.expression =
            role != nullptr && role->unique ? role->info.expression : 0;

        peer.info.stand = 0;
        accepted = true;

        /** An observer never speaks and never stands in a scene, so the bots
            cannot perceive it and its entry is not announced to them. */
        if (!peer.observer) {
            bot_observe_join(state, presence_name(peer.info));
        }
    }

    if (!accepted) {
        return;
    }

    for (server_peer &peer : state.peers) {
        if (peer.hello && peer.ingame) {
            send_cooldown(state, peer.id, peer.info.scene);
        }
    }

    broadcast_room(state);
}

} // namespace mano::game::net
