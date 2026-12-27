#ifndef MANOTETE_GAME_UI_SCRIPT_STAGE_ACTOR_SYNC_H
#define MANOTETE_GAME_UI_SCRIPT_STAGE_ACTOR_SYNC_H

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct script_line;
}

namespace manotete::game::ui {
struct script_state;
struct script_stage_actor;

/// Keeps the stage's animated actors in step with the line being shown, so an
/// added, hidden or changed character eases in and out instead of snapping.
class script_stage_actor_sync {
  public:
    /// One sprite the current line asks the stage to show, resolved to the
    /// picture the actor layer draws this frame.
    struct stage_draw_target {
        std::string character_id;
        std::size_t slot = 0;
        engine::gpu::texture_id texture = engine::gpu::texture_none;
        int width = 0;
        int height = 0;
        float center = 0.5F;
        bool humanoid = true;
        bool resolved = false;
    };

    /// The sprites the given line asks for, with each texture resolved and its
    /// pixel size measured on first use.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    /// @param line Zero-based line index.
    /// @return The resulting collection, empty when there is nothing to report.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static std::vector<stage_draw_target>
    collect_stage_targets(core::game &game, script_state &state,
                          const data::script_line *line);

    /// Applies the targets to the actors, keeping an outgoing picture for its
    /// cross-fade.
    /// @param actors Number of speaker cards on the line.
    /// @param targets Read-only targets borrowed for the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void
    reconcile_stage_actors(std::vector<script_stage_actor> &actors,
                           const std::vector<stage_draw_target> &targets);

    /// Advances every actor's fade, slide and expression cross-fade one frame.
    /// @param actors Number of speaker cards on the line.
    /// @param dt Elapsed frame time in seconds.
    static void advance_stage_actors(std::vector<script_stage_actor> &actors,
                                     float dt);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_STAGE_ACTOR_SYNC_H
