#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
/// False for two passwords only when their digests differ, comparing the fixed
/// digest length either way: the incoming password is hashed first, so a length
/// difference never shortens the comparison and the timing cannot leak it.
/// @param supplied The password the client sent.
/// @param configured The room's own password.
/// @return True when the two agree.
bool password_matches(std::string_view supplied, std::string_view configured) {
    const engine::core::sha256_digest left =
        engine::core::sha256(supplied.data(), supplied.size());

    const engine::core::sha256_digest right =
        engine::core::sha256(configured.data(), configured.size());

    return SDL_memcmp(left.data(), right.data(), left.size()) == 0;
}

/// The wait a peer owes after its failures reach the free budget: each extra
/// failure doubles the gap up to the ceiling, so a guesser's rate collapses
/// while a single typo costs no more than the base.
/// @param failures The peer's failure count so far.
/// @return Milliseconds to wait before the next attempt.
std::uint64_t admin_backoff_ms(std::uint32_t failures) {
    if (failures <= server_admin_attempt_free) {
        return 0;
    }

    const std::uint32_t steps = failures - server_admin_attempt_free;

    std::uint64_t wait = server_admin_backoff_base_ms;

    for (std::uint32_t step = 1; step < steps; ++step) {
        if (wait >= server_admin_backoff_max_ms) {
            break;
        }

        wait *= 2;
    }

    return std::min<std::uint64_t>(wait, server_admin_backoff_max_ms);
}
} // namespace

void server_state::handle_admin_login(server_peer &peer,
                                      const message_admin_login &login) {
    const std::uint64_t now = SDL_GetTicks();

    // A peer inside its backoff gets no answer at all: replying "wrong" would
    // tell a guesser its attempt was seen, which is exactly the signal the
    // wait exists to deny.
    if (now < peer.admin_next_try_ticks) {
        return;
    }

    const std::string_view configured = owner()->context().admin_password;

    // An empty configured password keeps the room shut instead of letting an
    // empty wire field pass as a match.
    const bool accepted =
        !configured.empty() &&
        password_matches(wire_text(login.password), configured);

    message_admin_result result{};
    result.ok = accepted ? 1 : 0;

    peer.admin = accepted;
    send(peer.id, msg::AdminResult, &result, sizeof(result));

    if (accepted) {
        peer.admin_attempts = 0;
        peer.admin_next_try_ticks = 0;
        script_send_list(peer.id);
        return;
    }

    ++peer.admin_attempts;

    const std::uint64_t wait = admin_backoff_ms(peer.admin_attempts);

    peer.admin_next_try_ticks = wait == 0 ? 0 : now + wait;

    engine::core::log_warning(
        engine::i18n::key::logAdminLoginFailed,
        static_cast<unsigned long long>(peer.id),
        static_cast<unsigned long long>(peer.admin_attempts));
}

void server_state::handle_kick(server_peer &peer, const message_kick &kick) {
    if (!peer.admin || kick.target == 0 || kick.target == peer.id) {
        return;
    }

    // A bot has no peer to message or disconnect, so it leaves the room at
    // once and the bot removal path announces it to the admin windows.
    if (bot_find(kick.target) != nullptr) {
        bot_remove(kick.target);
        return;
    }

    server_peer *target = peer_find(kick.target);

    if (target == nullptr) {
        return;
    }

    message_kicked kicked{};
    send(target->id, msg::Kicked, &kicked, sizeof(kicked));
    target->disconnect_at = SDL_GetTicks() + server_kick_delay_ms;

    engine::core::log_info(engine::i18n::key::logPlayerKicked,
                           static_cast<unsigned long long>(target->id));
}
} // namespace manotete::game::net
