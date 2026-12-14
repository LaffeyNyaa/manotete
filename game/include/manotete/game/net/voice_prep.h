#ifndef MANOTETE_GAME_NET_VOICE_PREP_H
#define MANOTETE_GAME_NET_VOICE_PREP_H

#include <cstddef>
#include <cstdint>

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
};

enum class voice_gate_block : std::uint8_t { None = 0, RoleUnknown };

voice_gate_block voice_gate_block_of(const voice_gate_inputs &inputs);

void voice_prep_queue(session &session_data);

/** Queues the voice of every character the room's host supplies. A room that
    serves its own role list, such as a recording, has nothing to queue. */
void voice_prep_queue_roles(session &session_data);

/** Also queues any role that appeared since the last call. */
bool voice_prep_waiting(session &session_data);

/** Whether the peer may enter now; `block` receives the reason when it may
    not, and an admitted peer's sample is queued for cloning on the spot. */
bool voice_prep_gate(session &session_data, const play::player &player,
                     voice_gate_block *block = nullptr);

voice_prep_state voice_prep_progress(const session &session_data);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_VOICE_PREP_H
