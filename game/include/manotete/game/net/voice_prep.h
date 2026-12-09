#pragma once

#include <cstddef>
#include <string_view>

namespace manotete::game::play {
struct player;
} // namespace manotete::game::play

namespace manotete::game::net {

struct session;

struct voice_prep_state {
    std::size_t done = 0;
    std::size_t total = 0;
};

/** What the host weighs before letting a peer into the room. */
struct voice_gate_inputs {
    bool synthesis_enabled = false;
    bool model_ready = false;
    bool role_known = false;
    bool has_sample = false;
    bool voice_print_ready = false;
};

/** A room without usable speech synthesis never holds anybody back, and so does
    a character without a voice sample. */
bool voice_gate_allows(const voice_gate_inputs &inputs);

enum class voice_gate_block { None = 0, RoleUnknown, PrintPending };

voice_gate_block voice_gate_block_of(const voice_gate_inputs &inputs);

/** A character may name a sample whose file never reached this machine; waiting
    for it would hold the gate forever, so it counts as no sample. */
bool voice_gate_has_sample(bool role_known, std::string_view sample_path);

void voice_prep_queue(session &session_data);

/** Queues the voice of every character the room's host supplies. A room that
    serves its own role list, such as a recording, has nothing to queue. */
void voice_prep_queue_roles(session &session_data);

/** Also queues any role that appeared since the last call. */
bool voice_prep_waiting(session &session_data);

/** `block` receives the reason when it returns false. */
bool voice_prep_gate(session &session_data, const play::player &player,
                     voice_gate_block *block = nullptr);

voice_prep_state voice_prep_progress(const session &session_data);

} // namespace manotete::game::net
