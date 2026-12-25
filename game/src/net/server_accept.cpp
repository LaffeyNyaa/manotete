#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/voice_prep.h"

namespace manotete::game::net {
namespace {
/// The reason one peer's own loading progress holds it back.
/// @param peer Read-only server_peer borrowed for the call.
accept_wait progress_reason(const server_peer &peer) {
    return accept_wait_progress_of({
        .ready = peer.ready,
        .missing = peer.missing,
        .uploads_complete = peer.uploads_complete,
    });
}

/// What one client still waits for and which player blocks it.
/// @param view Read-only view state consulted for this frame.
/// @throws std::bad_alloc when logging allocates.

void log_wait(const accept_view &view) {
    const auto id = static_cast<unsigned long long>(view.player);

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

    default:
        break;
    }
}
} // namespace

const server_peer *server_state::loading_peer(std::uint32_t self_id) {
    for (const server_peer &peer : peers()) {
        if (peer.id == self_id || !peer.hello || !peer.entered || peer.ingame) {
            continue;
        }

        if (progress_reason(peer) != accept_wait::None) {
            return &peer;
        }
    }

    return nullptr;
}

accept_view server_state::view_of(server_peer &peer) {
    accept_view view;
    view.player = peer.id;
    view.missing = peer.missing;

    const accept_wait own = progress_reason(peer);

    if (own != accept_wait::None) {
        view.reason = own;
        return view;
    }

    if (const server_peer *blocker = loading_peer(peer.id);
        blocker != nullptr) {
        view.reason = progress_reason(*blocker);
        view.player = blocker->id;
        view.missing = blocker->missing;
        return view;
    }

    const session_player *player = owner()->room().player_by_id(peer.id);

    voice_gate_block gate = voice_gate_block::None;

    if (player == nullptr) {
        gate = voice_gate_block::RoleUnknown;
    } else if (!peer.observer) {
        [[maybe_unused]] const bool ready =
            owner()->voice_prep_gate(*player, &gate);
    }

    view.reason = accept_wait_of_voice(gate);

    return view;
}

void server_state::send_wait_status(server_peer &peer,
                                    const accept_view &view) const {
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
    send(peer.id, msg::WaitStatus, &message, sizeof(message));
} // namespace

void server_state::send_cooldown(const server_peer &peer) {
    const std::int32_t scene = peer.info.scene;

    message_cooldown cooldown{};
    cooldown.scene = scene;

    if (scene >= 0 && std::cmp_less(scene, max_scenes)) {
        const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

        const std::uint64_t until =
            cooldown_until().at(static_cast<std::size_t>(scene));

        const std::uint64_t remaining = until > now ? until - now : 0;

        cooldown.remaining_ms = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(remaining, server_chat_cooldown_ms));
    }

    std::vector<std::uint8_t> packet;
    protocol_wire::encode_cooldown_batch({&cooldown, 1}, packet);
    send(peer.id, msg::Cooldown, packet.data(), packet.size());
}

bool server_state::accept_pending() const {
    return std::ranges::any_of(peers(), [](const server_peer &peer) {
        return peer.hello && peer.entered && !peer.ingame;
    });
}

namespace {}

bool server_state::is_gate_reachable() {
    return std::ranges::any_of(peers(), [this](const server_peer &peer) {
        return peer.hello && peer.entered && !peer.ingame &&
               progress_reason(peer) == accept_wait::None &&
               loading_peer(peer.id) == nullptr;
    });
}

bool server_state::accept_ready_peer(std::int32_t spawn, server_peer &peer,
                                     std::uint64_t now) {
    const accept_view view = view_of(peer);

    send_wait_status(peer, view);

    if (view.reason != accept_wait::None) {
        if (now - accept_log_ticks() >= server_accept_log_interval_ms) {
            accept_log_ticks() = now;
            log_wait(view);
        }

        return false;
    }

    const server_role *role = role_of_peer(peer.id);

    const bool unique = role != nullptr && role->unique;

    const std::int32_t start =
        unique ? role->info.scene : item_reconnect_scene(peer, spawn);

    message_enter_accepted message{};
    message.scene = start;
    message.player_id = peer.id;
    send(peer.id, msg::EnterAccepted, &message, sizeof(message));

    peer.ingame = true;
    peer.info.in_game = 1;
    peer.info.synced = 1;
    peer.info.scene = start;
    peer.info.expression = unique ? role->info.expression : 0;
    peer.info.stand = 0;

    // A player entering the middle of a playback joins it at once, so its
    // screen starts with the script instead of the room.
    script_send_state(peer.id);
    script_send_list(peer.id);

    // An observer never speaks and never stands in a scene, so the bots
    // cannot perceive it and its entry is not announced to them.
    if (!peer.observer) {
        item_remember_scene(peer);
        bot_observe_join(server_detail::presence_name(peer.info));
    }

    return true;
} // namespace

void server_state::try_accept() {
    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    std::int32_t spawn = 0;

    if (is_gate_reachable()) {
        owner()->refresh_runtime();
        spawn = spawn_scene();
    }

    bool accepted = false;

    for (server_peer &peer : peers()) {
        if (!peer.hello || !peer.entered || peer.ingame) {
            continue;
        }

        if (accept_ready_peer(spawn, peer, now)) {
            accepted = true;
        }
    }

    if (!accepted) {
        return;
    }

    for (server_peer &peer : peers()) {
        if (peer.hello && peer.ingame) {
            send_cooldown(peer);
        }
    }

    broadcast_room();
}
} // namespace manotete::game::net
