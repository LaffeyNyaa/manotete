#ifndef MANOTETE_GAME_NET_VOICE_PREP_H
#define MANOTETE_GAME_NET_VOICE_PREP_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

struct voice_prep_state {
    std::size_t done = 0;
    std::size_t total = 0;
};

/// What the host weighs before letting a peer into the room.
struct voice_gate_inputs {
    bool synthesis_enabled = false;
    bool model_ready = false;
    bool role_known = false;
};

enum class voice_gate_block : std::uint8_t { None = 0, RoleUnknown };

voice_gate_block voice_gate_block_of(const voice_gate_inputs &inputs);

/// Internal component of a live session, implemented in one translation unit.
class voice_prep {
  public:
    explicit voice_prep(session &owner);
    ~voice_prep();
    voice_prep(const voice_prep &) = delete;
    voice_prep &operator=(const voice_prep &) = delete;
    voice_prep(voice_prep &&) = delete;
    voice_prep &operator=(voice_prep &&) = delete;

    [[nodiscard]] assets::voice *worker();

    /// @throws std::bad_alloc when queueing allocates.
    void submit(assets::voice &model, std::string_view path);

    [[nodiscard]] std::string_view
    sample_path(const session_player &player) const;

    void voice_prep_queue();
    void voice_prep_queue_roles();
    [[nodiscard]] bool voice_prep_waiting();

    [[nodiscard]] bool voice_prep_gate(const session_player &player,
                                       voice_gate_block *block);

    [[nodiscard]] voice_prep_state voice_prep_progress() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_VOICE_PREP_H
