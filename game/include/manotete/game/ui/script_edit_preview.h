#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_H

#include <cstddef>
#include <optional>
#include <string_view>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::data {
struct map;
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;

namespace script_edit {
/// Whether a preview would have at least one line to play, so the editor
/// disables its buttons instead of a silent no-op.
bool preview_available(core::state &game, bool scene_only);

/// Starts the stage preview; the mask holds black until its images are in
/// VRAM, then reveals the stage and the typing line.
void begin_script_preview(core::state &game, bool scene_only);

/// Begins the closing mask; the preview resets itself once the mask revealed
/// the editor again.
void end_script_preview(core::state &game);

/// Moves the preview to its next line, ending it after the last one.
void advance_script_preview(core::state &game);

void draw_script_preview_black(core::state &game);

/// Advances the mask through its cover, hold and reveal phases.
void update_preview_black(core::state &game, script_state &state, float delta);

/// Plays a line's track, reusing the running playback when the track is the
/// same; also used when the editor's music selection changes.
void play_line_music(core::state &game, script_state &state,
                     const data::map *map, const data::script_line *line);

/// Starts the music and voice of one previewed line.
void start_preview_line(core::state &game, script_state &state,
                        const data::map *map, std::size_t scene,
                        const data::script_line *line);

/// Which script position a stage cross-fade starts from. A struct so the scene
/// and line indices cannot trade places at the call site.
struct stage_fade_from {
    std::optional<std::size_t> scene;
    std::optional<std::size_t> line;
};

/// Cross-fades the stage to the next scene while keeping the old frame.
void start_stage_fade(script_state &state, const stage_fade_from &from,
                      std::string_view background);
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_PREVIEW_H
