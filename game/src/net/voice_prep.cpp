#include "manotete/game/net/voice_prep.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/game/assets/voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct voice_prep::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

voice_prep::voice_prep(session &owner) : impl_(std::make_unique<impl>(owner)) {}

voice_prep::~voice_prep() = default;

[[nodiscard]] assets::voice *voice_prep::worker() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.host || !ctx.room->voice_synthesis || !ctx.voice) {
        return nullptr;
    }

    if (ctx.voice->state() != assets::voice_state::Ready) {
        return nullptr;
    }

    return ctx.voice.get();
}

void voice_prep::submit(assets::voice &model, std::string_view path) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (path.empty() || model.prepared(std::string(path))) {
        return;
    }

    if (std::ranges::find(ctx.voice_prep_paths, path) !=
        ctx.voice_prep_paths.end()) {
        return;
    }

    ctx.voice_prep_paths.emplace_back(path);
    model.prepare(ctx.voice_prep_paths.back());
}

/// The local file of a character's voice sample, empty while the sample has
/// not reached this machine.
/// @param player Player whose identity and permissions are checked.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
[[nodiscard]] std::string_view
voice_prep::sample_path(const session_player &player) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!player.character.voice.empty()) {
        return player.character.voice;
    }

    if (player.character.voice_rel.empty()) {
        return {};
    }

    return session_.resource_path(player.info.resource_owner,
                                  player.character.voice_rel);
}

voice_gate_block voice_gate_block_of(const voice_gate_inputs &inputs) {
    if (!inputs.synthesis_enabled || !inputs.model_ready) {
        return voice_gate_block::None;
    }

    if (!inputs.role_known) {
        return voice_gate_block::RoleUnknown;
    }

    return voice_gate_block::None;
}

void voice_prep::voice_prep_queue() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    assets::voice *model = session_.worker();

    if (model == nullptr) {
        return;
    }

    for (const session_player &player : ctx.room->players) {
        session_.submit(*model, session_.sample_path(player));
    }

    // The computer players speak through this same worker on the host, so
    // their samples warm the clone cache too; without this a bot's first
    // utterance waited on a clone that only started lazily mid-synthesis.
    if (ctx.server_state != nullptr) {
        for (const server_bot &bot : ctx.server_state->bots()) {
            if (bot_in_room(bot.status)) {
                session_.submit(*model, bot.character.voice);
            }
        }
    }
}

void voice_prep::voice_prep_queue_roles() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    assets::voice *model = session_.worker();

    if (model == nullptr) {
        return;
    }

    core::game &game = *ctx.game;

    for (const core::host_role &prepared :
         game.lobby().state().prepared_roles) {
        for (const data::character &character_data :
             game.data()->characters()) {
            if (character_data.id != prepared.character_id) {
                continue;
            }

            if (!character_data.voice.empty()) {
                session_.submit(*model,
                                game.absolute_path(character_data.voice));
            }

            break;
        }
    }
}

[[nodiscard]] bool voice_prep::voice_prep_waiting() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    assets::voice *model = session_.worker();

    if (model == nullptr) {
        return false;
    }

    session_.voice_prep_queue();
    return model->prepare_pending() > 0;
}

[[nodiscard]] bool voice_prep::voice_prep_gate(const session_player &player,
                                               voice_gate_block *block) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    assets::voice *model = session_.worker();

    const std::string character_id{wire_text(player.info.character_id)};

    const bool known =
        player.character.loaded && player.character.id == character_id;

    const voice_gate_inputs inputs{
        .synthesis_enabled = ctx.room->voice_synthesis,
        .model_ready = model != nullptr,
        .role_known = known,
    };

    const voice_gate_block decision = voice_gate_block_of(inputs);

    if (block != nullptr) {
        *block = decision;
    }

    if (decision != voice_gate_block::None) {
        return false;
    }

    if (model != nullptr) {
        session_.submit(*model, session_.sample_path(player));
    }

    return true;
}

[[nodiscard]] voice_prep_state voice_prep::voice_prep_progress() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    voice_prep_state state;
    state.total = ctx.voice_prep_paths.size();

    assets::voice *model = ctx.voice ? ctx.voice.get() : nullptr;

    if (model == nullptr) {
        state.done = state.total;
        return state;
    }

    const std::size_t pending = model->prepare_pending();
    state.done = pending < state.total ? state.total - pending : 0;
    return state;
}
} // namespace manotete::game::net
