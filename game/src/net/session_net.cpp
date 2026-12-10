#include <string>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {

bool session::request_role(const playable_role &role) {
    if (claim_requested || role.id.empty()) {
        return false;
    }

    if (claim_sent) {
        character_offered = false;
        manifest_started = false;
        manifest_sent = false;
        offers_sent = 0;
    }

    claim = role;
    claim_requested = true;
    try_send_claim(*this);

    return true;
}

bool session::request_observer() {
    if (claim_requested || observer_requested || claim_sent) {
        return false;
    }

    observer_requested = true;
    observer = true;
    try_send_claim(*this);

    return true;
}

void try_send_claim(session &session_data) {
    if (session_data.claim_sent || session_data.self_id == 0) {
        return;
    }

    if (!session_data.claim_requested && !session_data.observer_requested) {
        return;
    }

    if (session_data.claim.resource_owner == 0) {
        session_data.claim.resource_owner = session_data.self_id;
    }

    session_data.claim_sent = true;
    session_data.current_stage = stage::Loading;
    session_data.loading_step = loading_phase::Sync;

    message_claim claim{};

    if (!session_data.observer_requested) {
        claim = claim_of(session_data.claim);
    }

    client_send(session_data, msg::Enter, &claim, sizeof(claim));

    engine::core::log_info(
        engine::i18n::key::logRoleClaimed,
        static_cast<unsigned long long>(session_data.self_id),
        session_data.observer_requested ? "observer"
                                        : session_data.claim.id.c_str());

    queue_manifest(session_data);
}

} // namespace manotete::game::net
