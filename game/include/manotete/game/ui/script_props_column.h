#ifndef MANOTETE_GAME_UI_SCRIPT_PROPS_COLUMN_H
#define MANOTETE_GAME_UI_SCRIPT_PROPS_COLUMN_H

#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct script_line;
}

namespace manotete::game::ui {
struct script_state;

using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_style;

/// The props block of the script editor's left column: the cached dropdown
/// labels and the rows that draw and edit the selected line.
struct script_props_column {
    /// The label and dropdown boxes of one props row.
    struct props_row {
        engine::ui::rect label;
        engine::ui::rect box;
    };

    /// Top margin of the props block, shared with the column that places it.
    static constexpr float props_margin_top = 6.0F;

    static float left_content_height(core::game &game);
    static int music_selected(core::game &game, const data::script_line *line);
    static int scene_selected(core::game &game);

    static int speaker_selected(core::game &game,
                                const data::script_line *line);

    static void draw_music_row(core::game &game, frame &frame, const rect &view,
                               script_state &state,
                               const data::script_line *line,
                               const rect &content, float y,
                               const text_style &label_style, float alpha);

    static void draw_scene_row(core::game &game, frame &frame, const rect &view,
                               script_state &state, const rect &content,
                               float y, const text_style &label_style,
                               float alpha);

    static void draw_speaker_row(core::game &game, frame &frame,
                                 const rect &view, script_state &state,
                                 const data::script_line *line,
                                 const rect &content, float y,
                                 const text_style &label_style, float alpha);

    static void draw_dialogue_text_row(core::game &game, frame &frame,
                                       script_state &state,
                                       data::script_line *line, float alpha,
                                       const rect &content, float &y);

    static void draw_props(core::game &game, frame &frame, const rect &view,
                           script_state &state, float alpha,
                           const rect &content, float &y);

    static std::shared_ptr<const std::vector<std::string>>
    cached_music_options(script_state &view, core::game &game);

    static std::shared_ptr<const std::vector<std::string>>
    cached_scene_options(script_state &view, core::game &game);

    static std::shared_ptr<const std::vector<std::string>>
    cached_speaker_options(script_state &view, core::game &game);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_PROPS_COLUMN_H
