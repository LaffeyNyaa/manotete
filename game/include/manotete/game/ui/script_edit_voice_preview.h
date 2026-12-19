#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::data {
struct script_line;
}

namespace manotete::game::ui {
struct script_state;

namespace script_edit {
/// The scene a previewed voice is heard in, so the audition carries the same
/// reverberation the played stage would apply to it.
struct voice_scene {
    std::optional<int> index;
    bool indoor_echo = false;
};

/// Resolves the preview scene of one script scene, or a dry context when the
/// scene is not bound to a map scene.
voice_scene scene_of(core::state &game, std::size_t scene_index);

/// Starts decoding a script voice file on a worker and returns its token; the
/// caller may update the line, audition or drop the result by token.
std::uint64_t request_voice_preview(core::state &game, script_state &state,
                                    const std::string &relative,
                                    const voice_scene &scene = {});

/// Applies a finished decode and advances the remaining playback time.
void update_voice_preview(core::state &game, script_state &state, float delta);

/// Stops the preview channel and forgets the pending decode.
void stop_voice_preview(core::state &game, script_state &state);

/// Draws the audition button and the voice status line under the voice buttons,
/// reporting a press through the preview channel.
void draw_voice_actions(core::state &game, engine::ui::frame_state &frame,
                        script_state &state, float alpha,
                        const engine::ui::rect &content, float top,
                        data::script_line *line);

/// The band `draw_voice_actions` occupies, gaps included. The panel needs its
/// scroll height before it draws, so the file laying these rows out reports it
/// instead of the panel guessing at the geometry.
float voice_actions_height();
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H
