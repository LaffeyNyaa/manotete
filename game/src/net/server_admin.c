#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

static bool mano_password_matches(const char *supplied, size_t supplied_size,
                                  const char *configured,
                                  size_t configured_size) {
    if (supplied == NULL || configured == NULL || configured_size == 0U) {
        return false;
    }

    const mano_sha256_digest_t left = mano_sha256_hash(supplied, supplied_size);

    const mano_sha256_digest_t right =
        mano_sha256_hash(configured, configured_size);

    return memcmp(left.bytes, right.bytes, sizeof(left.bytes)) == 0;
}

static uint64_t mano_admin_backoff_ms(uint32_t failures) {
    if (failures <= MANO_SERVER_ADMIN_ATTEMPT_FREE) {
        return 0ULL;
    }

    uint32_t steps = failures - MANO_SERVER_ADMIN_ATTEMPT_FREE;
    uint64_t wait = MANO_SERVER_ADMIN_BACKOFF_BASE_MS;

    for (uint32_t step = 1U; step < steps; ++step) {
        if (wait >= MANO_SERVER_ADMIN_BACKOFF_MAX_MS) {
            break;
        }

        wait *= 2ULL;
    }

    return wait < MANO_SERVER_ADMIN_BACKOFF_MAX_MS
               ? wait
               : MANO_SERVER_ADMIN_BACKOFF_MAX_MS;
}

void mano_server_handle_admin_login(mano_server_state_t *state,
                                    uint32_t peer_id, const char *password,
                                    size_t password_size) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    /* A peer inside its backoff gets no answer at all: replying "wrong" would
       confirm that its guess was seen, which the wait exists to deny. */
    if (now < peer->admin_next_try_ticks) {
        return;
    }

    const char *configured = data->admin_password;
    const size_t configured_size = strlen(configured);

    const bool accepted = mano_password_matches(password, password_size,
                                                configured, configured_size);

    mano_message_admin_result_t result;
    memset(&result, 0, sizeof(result));
    result.ok = accepted ? 1U : 0U;

    peer->admin = accepted;

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_ADMIN_RESULT,
                                     &result, sizeof(result), true);

    if (accepted) {
        peer->admin_attempts = 0U;
        peer->admin_next_try_ticks = 0ULL;
        mano_server_script_list_send(state, peer_id);
        return;
    }

    ++peer->admin_attempts;

    const uint64_t wait = mano_admin_backoff_ms(peer->admin_attempts);
    peer->admin_next_try_ticks = wait == 0ULL ? 0ULL : now + wait;

    mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logAdminLoginFailed",
                          (unsigned long long)peer_id,
                          (unsigned long long)peer->admin_attempts);
}

void mano_server_handle_kick(mano_server_state_t *state, uint32_t peer_id,
                             uint32_t target) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->admin || target == 0U || target == peer_id) {
        return;
    }

    /* A bot has no transport peer to disconnect; dropping it from the bot
       list announces the removal to every admin window. */
    if (target >= MANO_BOT_PLAYER_ID_BASE) {
        return;
    }

    mano_server_peer_t *victim = mano_server_peer_by_id(data, target);

    if (victim == NULL) {
        return;
    }

    mano_message_kicked_t kicked;
    memset(&kicked, 0, sizeof(kicked));

    (void)mano_server_packet_enqueue(victim->net_peer, MANO_MSG_KICKED, &kicked,
                                     sizeof(kicked), true);

    victim->disconnect_at = mano_net_ticks() + MANO_SERVER_KICK_DELAY_MS;
}
