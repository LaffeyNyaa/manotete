#pragma once

#include <cstddef>
#include <string_view>

namespace mano::game::play {
struct player;
} // namespace mano::game::play

namespace mano::game::net {

struct session;

/** How many of the room's voice prints are computed and how many are queued. */
struct voice_prep_state {
    std::size_t done = 0;
    std::size_t total = 0;
};

/** What the host weighs before letting a peer into the room. */
struct voice_gate_inputs {
    /** The room asked for speech synthesis. */
    bool synthesis_enabled = false;

    /** The host's speech synthesis models are usable. */
    bool model_ready = false;

    /** The host can read the character files the peer plays. */
    bool role_known = false;

    /** That character carries a voice sample. */
    bool has_sample = false;

    /** The voice print of that sample is available to the host. */
    bool voice_print_ready = false;
};

/** Whether the host may let the peer in right now. A room without usable
    speech synthesis never holds anybody back, and so does a character without
    a voice sample. */
bool voice_gate_allows(const voice_gate_inputs &inputs);

/** Why the gate holds `inputs` back, or None when it may pass. */
enum class voice_gate_block { None = 0, RoleUnknown, PrintPending };

/** The blocking reason behind `voice_gate_allows`. */
voice_gate_block voice_gate_block_of(const voice_gate_inputs &inputs);

/** Whether the host holds a sample file it can compute a voice print from. A
    character may name a sample whose file never reached this machine; waiting
    for such a sample would hold the gate forever, so it counts as no sample. */
bool voice_gate_has_sample(bool role_known, std::string_view sample_path);

/** Queues every voiced character of the room with the host's voice worker, so
    their voice prints are computed before anybody speaks from them. */
void voice_prep_queue(session &session_data);

/** Queues the voice of every character the room's host supplies, so the room
    has them ready before a player picks a role. A room that serves its own
    role list, such as a recording, has nothing to queue. */
void voice_prep_queue_roles(session &session_data);

/** Reports whether the loading screen still has to wait for a voice print.
    Queues any role that appeared since the last call. */
bool voice_prep_waiting(session &session_data);

/** Reports whether the host may send EnterAccepted to the peer playing
    `player`, queueing that character's voice print when it is not available
    yet. `block` receives the reason when it returns false. */
bool voice_prep_gate(session &session_data, const play::player &player,
                     voice_gate_block *block = nullptr);

/** The counts shown while the loading screen waits for voice prints. */
voice_prep_state voice_prep_progress(const session &session_data);

} // namespace mano::game::net
