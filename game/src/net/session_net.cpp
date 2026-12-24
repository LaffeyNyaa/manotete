#include "manotete/game/net/session_net.h"

#include <string>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_net::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_net::session_net(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_net::~session_net() = default;

[[nodiscard]] bool session_net::request_role(const playable_role &role) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.claim_requested || role.id.empty()) {
        return false;
    }

    if (ctx.claim_sent) {
        ctx.character_offered = false;
        ctx.manifest_started = false;
        ctx.manifest_sent = false;
        ctx.offers_sent = 0;
    }

    ctx.claim = role;
    ctx.claim_requested = true;
    session_.try_send_claim();

    return true;
}

[[nodiscard]] bool session_net::request_observer() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.claim_requested || ctx.observer_requested || ctx.claim_sent) {
        return false;
    }

    ctx.observer_requested = true;
    ctx.room->observer = true;
    session_.try_send_claim();

    return true;
}

void session_net::try_send_claim() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.claim_sent || ctx.room->self_id == 0) {
        return;
    }

    if (!ctx.claim_requested && !ctx.observer_requested) {
        return;
    }

    if (ctx.claim.resource_owner == 0) {
        ctx.claim.resource_owner = ctx.room->self_id;
    }

    ctx.claim_sent = true;
    ctx.current_stage = stage::Loading;
    ctx.loading_step = loading_phase::Sync;

    message_claim claim{};

    if (!ctx.observer_requested) {
        claim = claim_of(ctx.claim);
    }

    session_.client_send(msg::Enter, &claim, sizeof(claim));

    engine::core::log_info(engine::i18n::key::logRoleClaimed,
                           static_cast<unsigned long long>(ctx.room->self_id),
                           ctx.observer_requested ? "observer"
                                                  : ctx.claim.id.c_str());

    session_.queue_manifest();
}
} // namespace manotete::game::net
