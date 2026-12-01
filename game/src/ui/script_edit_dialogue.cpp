#include "script_edit_dialogue.h"

#include <string>
#include <string_view>

#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/dialogue.h"

namespace mano::game::ui::script_edit {

namespace {

constexpr float dialogue_left = 0.06f;
constexpr float dialogue_bottom = 0.08f;
constexpr float dialogue_width = 0.88f;
constexpr float dialogue_height = 210.0f;

const data::character *find_character(const core::state &game,
                                      const std::string &id) {
    for (const data::character &entry : game.data->characters()) {
        if (entry.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

/** The tint of a script speaker name: the character's configured theme color,
    or the accent when the line names a character this project no longer has. */
engine::ui::color character_tint(const data::character *speaker) {
    if (speaker == nullptr) {
        return engine::ui::theme::accent;
    }

    return {speaker->color[0], speaker->color[1], speaker->color[2], 255};
}

} // namespace

void draw_script_dialogue(core::state &game, engine::ui::frame_state &frame,
                          const data::script_line *line,
                          const typewriter *typer) {
    if (line == nullptr) {
        return;
    }

    const float width = static_cast<float>(frame.dp_width);
    const float height = static_cast<float>(frame.dp_height);

    const data::character *speaker =
        line->speaker.empty() ? nullptr : find_character(game, line->speaker);

    const std::string_view name = speaker != nullptr
                                      ? std::string_view{speaker->name}

                                      : std::string_view{};

    dialogue_style style;
    style.radius = engine::ui::theme::panel_radius;
    style.padding_x = 20.0f;
    style.padding_top = 16.0f;
    style.padding_bottom = 16.0f;
    style.name_gap = 8.0f;
    style.name_size = 20;
    style.name_line_height = 26.0f;
    style.name_height = 34.0f;
    style.text_size = 22;
    style.text_line_height = 30.0f;
    style.scroll_gutter = 10.0f;
    style.fill = engine::ui::theme::dialog.with_alpha(0xEE);
    style.border = engine::ui::theme::border_strong;
    style.speaker_tint = character_tint(speaker);

    const engine::ui::rect box{width * dialogue_left,
                               height * (1.0f - dialogue_bottom) -
                                   dialogue_height,
                               width * dialogue_width, dialogue_height};

    const engine::ui::rect content = dialogue_panel(frame, box, style);

    dialogue_body(frame, content, content.bottom(), name, line->text, typer,
                  style, engine::ui::widget_key("script-dialogue-scroll"));
}

} // namespace mano::game::ui::script_edit
