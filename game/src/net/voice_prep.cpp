#include "mano/game/net/voice_prep.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "mano/game/assets/voice.h"
#include "mano/game/core/state.h"
#include "mano/game/data/model.h"

#include "mano/game/net/session.h"

namespace mano::game::net {
namespace {

/** The host's voice worker, or null when voice synthesis is not in use. */
assets::voice *worker(session &session_data) {
    if (!session_data.host || !session_data.voice_synthesis ||
        !session_data.voice) {
        return nullptr;
    }

    if (session_data.voice->state() != assets::voice_state::Ready) {
        return nullptr;
    }

    return session_data.voice.get();
}

void submit(session &session_data, assets::voice &model, std::string_view path,
            const std::string &reference_id = {}) {
    if (path.empty() || model.prepared(std::string(path), reference_id)) {
        return;
    }

    const auto queued = std::find(session_data.voice_prep_paths.begin(),
                                  session_data.voice_prep_paths.end(), path);

    if (queued != session_data.voice_prep_paths.end()) {
        return;
    }

    session_data.voice_prep_paths.emplace_back(path);
    model.prepare(session_data.voice_prep_paths.back(), reference_id);
}

/** The local file of a character's voice sample, empty while the sample has
    not reached this machine. */
std::string_view sample_path(const session &session_data,
                             const session_player &player) {
    if (!player.character.voice.empty()) {
        return player.character.voice;
    }

    if (player.character.voice_rel.empty()) {
        return {};
    }

    return resource_path(session_data, player.info.resource_owner,
                         player.character.voice_rel);
}

} // namespace

voice_gate_block voice_gate_block_of(const voice_gate_inputs &inputs) {
    if (!inputs.synthesis_enabled || !inputs.model_ready) {
        return voice_gate_block::None;
    }

    if (!inputs.role_known) {
        return voice_gate_block::RoleUnknown;
    }

    if (inputs.has_sample && !inputs.voice_print_ready) {
        return voice_gate_block::PrintPending;
    }

    return voice_gate_block::None;
}

bool voice_gate_has_sample(bool role_known, std::string_view sample_path) {
    return role_known && !sample_path.empty();
}

bool voice_gate_allows(const voice_gate_inputs &inputs) {
    return voice_gate_block_of(inputs) == voice_gate_block::None;
}

void voice_prep_queue(session &session_data) {
    assets::voice *model = worker(session_data);

    if (model == nullptr) {
        return;
    }

    for (const session_player &player : session_data.players) {
        submit(session_data, *model, sample_path(session_data, player),
               player.character.fish_audio_voice);
    }
}

void voice_prep_queue_roles(session &session_data) {
    assets::voice *model = worker(session_data);

    if (model == nullptr) {
        return;
    }

    core::state &game = *session_data.game;

    for (const core::host_role &prepared : game.lobby.prepared_roles) {
        for (const data::character &character_data : game.data->characters()) {
            if (character_data.id != prepared.character_id) {
                continue;
            }

            if (!character_data.voice.empty()) {
                submit(session_data, *model,
                       core::absolute_path(game, character_data.voice),
                       character_data.fish_audio_voice);
            }

            break;
        }
    }
}

bool voice_prep_waiting(session &session_data) {
    assets::voice *model = worker(session_data);

    if (model == nullptr) {
        return false;
    }

    voice_prep_queue(session_data);
    return model->prepare_pending() > 0;
}

bool voice_prep_gate(session &session_data, const session_player &player,
                     voice_gate_block *block) {
    assets::voice *model = worker(session_data);

    const std::string character_id{
        wire_text(player.info.character_id, id_capacity)};

    const bool known =
        player.character.loaded && player.character.id == character_id;

    const std::string_view sample =
        known ? sample_path(session_data, player) : std::string_view{};

    const bool has_sample = voice_gate_has_sample(known, sample);

    const voice_gate_inputs inputs{
        .synthesis_enabled = session_data.voice_synthesis,
        .model_ready = model != nullptr,
        .role_known = known,
        .has_sample = has_sample,
        .voice_print_ready = model != nullptr &&
                             model->prepared(std::string(sample),
                                             player.character.fish_audio_voice),
    };

    const voice_gate_block decision = voice_gate_block_of(inputs);

    if (block != nullptr) {
        *block = decision;
    }

    if (decision == voice_gate_block::None) {
        return true;
    }

    if (model != nullptr) {
        submit(session_data, *model, sample, player.character.fish_audio_voice);
    }

    return false;
}

voice_prep_state voice_prep_progress(const session &session_data) {
    voice_prep_state state;
    state.total = session_data.voice_prep_paths.size();

    assets::voice *model =
        session_data.voice ? session_data.voice.get() : nullptr;

    if (model == nullptr) {
        state.done = state.total;
        return state;
    }

    const std::size_t pending = model->prepare_pending();
    state.done = pending < state.total ? state.total - pending : 0;
    return state;
}

} // namespace mano::game::net
