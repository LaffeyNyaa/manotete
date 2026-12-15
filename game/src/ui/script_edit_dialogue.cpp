#include "manotete/game/ui/script_edit_dialogue.h"

#include <string_view>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/script_edit_document.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr float dialogue_left = 0.06F;
constexpr float dialogue_bottom = 0.08F;
constexpr float dialogue_width = 0.88F;
constexpr float dialogue_height = 210.0F;

/** The bright text tint keeps the speaker name readable when its character was
    deleted after the script saved. */
engine::ui::color character_tint(const data::character *speaker) {
    if (speaker == nullptr) {
        return engine::ui::theme::body_text_hover;
    }

    return {
        .r = speaker->color.at(0),
        .g = speaker->color.at(1),
        .b = speaker->color.at(2),
        .a = 255,
    };
}
} // namespace

void draw_script_dialogue(core::state &game, engine::ui::frame_state &frame,
                          const data::script_line *line,
                          const typewriter *typer) {
    if (line == nullptr) {
        return;
    }

    const auto width = static_cast<float>(frame.dp_width);
    const auto height = static_cast<float>(frame.dp_height);

    const data::character *speaker =
        line->speaker.empty() ? nullptr : character_by_id(game, line->speaker);

    const std::string_view name = speaker != nullptr
                                      ? std::string_view{speaker->name}
                                      : std::string_view{};

    dialogue_style style;
    style.radius = engine::ui::theme::panel_radius;
    style.padding_x = 20.0F;
    style.padding_top = 16.0F;
    style.padding_bottom = 16.0F;
    style.name_gap = 8.0F;
    style.name_size = 20;
    style.name_line_height = 26.0F;
    style.name_height = 34.0F;
    style.text_size = engine::ui::theme::section_size;
    style.text_line_height = 30.0F;
    style.scroll_gutter = engine::ui::widget_detail::scroll_gutter;
    style.fill = engine::ui::theme::dialog.with_alpha(0xEE);
    style.border = engine::ui::theme::border_strong;
    style.speaker_tint = character_tint(speaker);

    const engine::ui::rect box{
        .x = width * dialogue_left,
        .y = (height * (1.0F - dialogue_bottom)) - dialogue_height,
        .w = width * dialogue_width,
        .h = dialogue_height,
    };

    const engine::ui::rect content = dialogue_panel(frame, box, style);

    dialogue_body(frame, content, content.bottom(), name, line->text, typer,
                  style, engine::ui::widget_key(dialogue_scroll_name));
}
} // namespace manotete::game::ui::script_edit
