#include "manotete/game/ui/recording_list_column.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/recording_wall_clock.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::point;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
} // namespace

bool recording_list_column::draw_list_row(
    frame &frame, const widget_id &id, const rect &box,
    const recording::recording_info &entry, bool selected) {
    const row_paint paint =
        list_row_helpers::list_row(frame, id, box, {.selected = selected});

    const bool pressed = paint.pressed;
    const float blend = paint.blend;

    const float line_top =
        box.y + ((list_row_height - row_first_line - row_second_line) * 0.5F);

    const float text_width = box.w - (row_text_padding * 2.0F);
    const float map_width = text_width * 0.42F;
    const float room_width = text_width - map_width - action_gap;

    const std::string_view room = entry.meta.room_name.empty()
                                      ? std::string_view(entry.name)
                                      : std::string_view(entry.meta.room_name);

    engine::ui::text_style room_style = engine::ui::make_text_style(
        theme::body_size,
        engine::ui::mix(theme::body_text, theme::body_text_hover, blend),
        text_align::Left, row_first_line);

    room_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(), room,
                                 {
                                     .x = box.x + row_text_padding,
                                     .y = line_top,
                                     .w = room_width,
                                     .h = row_first_line,
                                 },
                                 room_style);

    engine::ui::text_style map_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary, text_align::Right, row_first_line);

    map_style.ellipsis = true;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), entry.meta.map_name,
        {
            .x = box.x + row_text_padding + room_width + action_gap,
            .y = line_top,
            .w = map_width,
            .h = row_first_line,
        },
        map_style);

    frame.surfaces().text().draw(
        frame.surfaces().draw(),
        recording_wall_clock::instance().text(entry.meta.start_ms),
        {
            .x = box.x + row_text_padding,
            .y = line_top + row_first_line,
            .w = text_width,
            .h = row_second_line,
        },
        engine::ui::make_text_style(theme::small_size, theme::secondary,
                                    text_align::Left, row_second_line));

    return pressed;
}

std::array<std::string_view, 4> recording_list_column::action_labels() {
    return {
        engine::i18n::tr(key::recordingActionRename),
        engine::i18n::tr(key::commonDelete),
        engine::i18n::tr(key::commonImport),
        engine::i18n::tr(key::commonExport),
    };
}

void recording_list_column::draw_actions(core::game &game, frame &frame,
                                         recording_manager_state &state,
                                         const action_group &group,
                                         const point &origin, float opacity) {
    const std::array<std::string_view, 4> labels = action_labels();

    const std::array<widget_id, 4> ids{
        widget_key("recording-rename"),
        widget_key("recording-delete"),
        widget_key("recording-import"),
        widget_key("recording-export"),
    };

    const std::size_t count = game.recordings().library()->entries().size();

    const bool busy = game.recordings().library()->scanning() ||
                      game.recordings().library()->busy();

    const bool selected = count > 0 && state.selected < count;

    const std::array<bool, 4> enabled{
        selected && !busy,
        selected && !busy,
        !busy,
        selected && !busy,
    };

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.disabled = !enabled.at(index);
        style.alpha = opacity;

        const rect box = action_group_cell(group, origin, index);

        const bool pressed =
            frame.buttons().button(ids.at(index), box, labels.at(index), style);

        if (!pressed || !enabled.at(index)) {
            continue;
        }

        switch (index) {
        case 0:
            store_text(
                state.name,
                game.recordings().library()->entries().at(state.selected).name);

            state.name_focus = true;
            state.rename_open = true;
            state.rename_modal.sync(true);

            break;
        case 1:
            state.delete_open = true;
            state.delete_modal.sync(true);
            break;
        case 2:
            state.pending_action = recording_manager_state::action::Import;

            game.open_dialog(core::dialog_kind::RecordingImport,
                             key::recordingFilter, "manoteterecord");

            break;

        case 3: {
            state.pending_action = recording_manager_state::action::Export;
            game.recordings().set_recording_export_index(state.selected);

            std::string suggested =
                game.recordings().library()->entries().at(state.selected).name;

            suggested += recording::package_extension;

            game.open_save_dialog(core::dialog_kind::RecordingExport,
                                  key::recordingFilter, "manoteterecord",
                                  suggested);

            break;
        }
        default:
            break;
        }
    }
}
} // namespace manotete::game::ui
