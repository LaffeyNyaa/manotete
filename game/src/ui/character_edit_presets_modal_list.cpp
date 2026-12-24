#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct character_edit_presets_modal_list_local {

    static rect draw_preset_list_buttons(core::game &game, frame &frame,
                                         data::character &entry,
                                         character_state &view,
                                         const rect &content, float body_bottom,
                                         bool ready, float alpha);

    static bool draw_preset_row(frame &frame, const rect &row,
                                std::size_t index, std::string_view name,
                                bool selected, float alpha, bool ready);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float list_row_gap = 4.0F;
constexpr float list_inset = 8.0F;
constexpr float row_pitch = engine::ui::row_height + list_row_gap;
constexpr float list_gap = 10.0F;
constexpr float list_padding = 6.0F;

/// The add and delete buttons that flank the name list; returns the box the
/// delete button took, since the list frame ends one gap above it.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param entry Single element of the caller's collection, read only.
/// @param view View state read and updated for this frame.
/// @param content Inner content rectangle, excluding panel padding.
/// @param body_bottom Lower bound of the text area in logical pixels.
/// @param ready True when the action is enabled and acknowledged.
/// @param alpha Clamped alpha in 0 to 1.
rect character_edit_presets_modal_list_local::draw_preset_list_buttons(
    core::game &game, frame &frame, data::character &entry,
    character_state &view, const rect &content, float body_bottom, bool ready,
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

/// @param frame Current UI frame whose surface draws the widgets.
/// @param row Row rectangle in logical pixels.
/// @param index Zero-based index into the surrounding list.
/// @param name Borrowed display or entity name; caller keeps ownership.
/// @param selected True when the row or option currently has selection.
/// @param alpha Clamped alpha in 0 to 1.
/// @param ready True when the action is enabled and acknowledged.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool character_edit_presets_modal_list_local::draw_preset_row(
    frame &frame, const rect &row, std::size_t index, std::string_view name,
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
} // namespace

/// Lays out the left preset-name column inside its framed panel and reports the
/// pressed row, or null.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param entry Single element of the caller's collection, read only.
/// @param view View state read and updated for this frame.
/// @param content Inner content rectangle, excluding panel padding.
/// @param body_bottom Lower bound of the text area in logical pixels.
/// @param ready True when the action is enabled and acknowledged.
/// @param alpha Clamped alpha in 0 to 1.
/// @return The requested value, or nullopt when none is available.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
std::optional<std::size_t> ui::editor_host::draw_preset_names(
    frame &frame, data::character &entry, character_state &view,
    const rect &content, float body_bottom, bool ready, float alpha) const {
    core::game &game = owner();
    const std::size_t count = entry.presets.size();

    const rect delete_box =
        character_edit_presets_modal_list_local::draw_preset_list_buttons(
            game, frame, entry, view, content, body_bottom, ready, alpha);

    const float frame_top = content.y + engine::ui::row_height + list_gap;

    const rect frame_box{
        .x = content.x,
        .y = frame_top,
        .w = content.w,
        .h = std::max(0.0F, delete_box.y - list_gap - frame_top),
    };

    frame.surfaces().panel_surface(frame_box,
                                   {
                                       .face = engine::ui::theme::panel,
                                       .line = engine::ui::theme::border,
                                       .radius = engine::ui::theme::card_radius,
                                   },
                                   alpha);

    const rect list_box{
        .x = frame_box.x + list_padding,
        .y = frame_box.y + list_padding,
        .w = std::max(0.0F, frame_box.w - list_padding * 2.0F),
        .h = std::max(0.0F, frame_box.h - list_padding * 2.0F),
    };

    if (count == 0) {
        const float empty_line =
            frame.surfaces().text().line_height(engine::ui::make_text_style(
                engine::ui::theme::small_size, engine::ui::theme::secondary));

        screen_helpers::label(
            frame,
            {
                .x = list_box.x + list_inset,
                .y = list_box.y,
                .w = std::max(0.0F, list_box.w - list_inset * 2.0F),
                .h = empty_line,
            },
            engine::i18n::tr(engine::i18n::key::presetsEmpty),
            engine::ui::theme::small_size,
            engine::ui::theme::secondary.scaled_alpha(alpha));

        return std::nullopt;
    }

    const float rows_height = static_cast<float>(count) * row_pitch;

    const float offset = frame.scrolling().scroll_area(
        widget_key("presets-scroll"), list_box, rows_height);

    std::optional<std::size_t> pressed;

    const float row_width =
        engine::ui::widget_detail::scroll_content_width(list_box, rows_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = list_box.x,
            .y = list_box.y + (static_cast<float>(index) * row_pitch) - offset,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        if (character_edit_presets_modal_list_local::draw_preset_row(
                frame, row, index, entry.presets.at(index).name,
                index == view.preset_index, alpha, ready)) {
            pressed = index;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("presets-scroll"), list_box,
        {.content_height = rows_height, .offset = offset}, alpha);

    return pressed;
}
} // namespace manotete::game::ui
