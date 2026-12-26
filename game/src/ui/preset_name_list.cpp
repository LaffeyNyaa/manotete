#include "manotete/game/ui/preset_name_list.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::button_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float list_inset = 8.0F;
} // namespace

rect preset_name_list::draw_buttons(core::game &game, frame &frame,
                                    data::character &entry,
                                    character_state &view, const rect &content,
                                    float body_bottom, bool ready,
                                    float alpha) {
    core::character_editor_state &editor = game.character_editor();
    const std::size_t count = entry.presets.size();
    const bool at_capacity = count >= data::max_presets;

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::presetsAdd)) +
        presets_side_button_extra;

    button_style add_style;
    add_style.alpha = alpha;
    add_style.disabled = at_capacity || !ready;

    if (frame.buttons().button(widget_key("presets-add"),
                               {
                                   .x = content.x,
                                   .y = content.y,
                                   .w = add_width,
                                   .h = engine::ui::row_height,
                               },
                               engine::i18n::tr(engine::i18n::key::presetsAdd),
                               add_style) &&
        entry.preset_add() != nullptr) {
        view.preset_index = entry.presets.size() - 1;
        editor.presets_message.at(0) = '\0';

        character_edit_presets_modal_internal_helpers::reset_preset_editors(
            frame);
    }

    const float delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        presets_side_button_extra;

    const rect delete_box{
        .x = content.x,
        .y = body_bottom - engine::ui::row_height,
        .w = delete_width,
        .h = engine::ui::row_height,
    };

    button_style delete_style;
    delete_style.alpha = alpha;
    delete_style.disabled = count == 0 || !ready;

    if (frame.buttons().button(
            widget_key("presets-delete"), delete_box,
            engine::i18n::tr(engine::i18n::key::commonDelete), delete_style) &&
        view.preset_index < count) {
        entry.preset_remove(view.preset_index);
        editor.presets_message.at(0) = '\0';

        character_edit_presets_modal_internal_helpers::reset_preset_editors(
            frame);
    }

    return delete_box;
}

bool preset_name_list::draw_row(frame &frame, const rect &row,
                                std::size_t index, std::string_view name,
                                bool selected, float alpha, bool ready) {
    const widget_id row_id = widget_key("preset-row", index);

    const row_paint paint = list_row_helpers::list_row(
        frame, row_id, row, {.selected = selected, .enabled = ready}, alpha);

    frame.surfaces().draw().push_clip(row);

    screen_helpers::label(frame,
                          {
                              .x = row.x + list_inset,
                              .y = row.y,
                              .w = std::max(0.0F, row.w - list_inset * 2.0F),
                              .h = row.h,
                          },
                          name, engine::ui::theme::body_size,
                          engine::ui::mix(engine::ui::theme::body_text,
                                          engine::ui::theme::body_text_hover,
                                          paint.blend)
                              .scaled_alpha(alpha));

    frame.surfaces().draw().pop_clip();

    return paint.pressed;
}
} // namespace manotete::game::ui::detail
