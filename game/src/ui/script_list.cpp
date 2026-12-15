#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_list_modals.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::widget_detail::scroll_content_width;
namespace theme = engine::ui::theme;

constexpr float panel_gap = 16.0F;
constexpr float actions_gap = 12.0F;
constexpr float actions_height = 34.0F;
constexpr float action_gap = 8.0F;
constexpr float row_height = 34.0F;
constexpr float list_row_gap = 6.0F;
constexpr float panel_padding = 16.0F;
constexpr float empty_line = 30.0F;

bool list_row(frame_state &frame, const widget_id &id, const rect &box,
              std::string_view text, bool selected) {
    engine::ui::widget_state &state = frame.state(id);
    const bool pressed = engine::ui::pressable(frame, id, box, state, true);

    engine::ui::color face = theme::control;

    if (selected) {
        face = theme::control_hover;
    } else {
        face =
            engine::ui::mix(theme::control, theme::control_hover, state.hover);
    }

    face = engine::ui::mix(face, theme::control_press, state.press);

    const engine::ui::color line =
        selected
            ? theme::accent
            : engine::ui::mix(theme::border, theme::border_hover, state.hover);

    frame.draw->fill_rounded(
        box, face, engine::ui::uniform_corners(theme::control_radius));

    frame.draw->stroke(box, line,
                       engine::ui::uniform_corners(theme::control_radius),
                       theme::stroke);

    frame.text->draw(
        *frame.draw, text,
        {.x = box.x + 13.0F, .y = box.y, .w = box.w - 26.0F, .h = box.h},
        engine::ui::make_text_style(theme::body_size, theme::body_text,
                                    text_align::Left, box.h));

    return pressed;
}

void clamp_selection(core::state &game) {
    const std::size_t count = game.data->scripts().size();

    if (count == 0) {
        game.script_editor.script_index = 0;
        return;
    }

    if (game.script_editor.script_index >= count) {
        game.script_editor.script_index = count - 1;
    }
}

void duplicate_script(core::state &game) {
    auto &scripts = game.data->scripts();
    const std::size_t index = game.script_editor.script_index;

    if (index >= scripts.size()) {
        return;
    }

    const data::script_document source = scripts.at(index);
    const std::string trimmed = data::name_trim(source.name);

    const std::string base =
        trimmed.empty()
            ? std::string(engine::i18n::tr(engine::i18n::key::scriptNew))
            : trimmed;

    std::string name = data::name_fit(base, 0);

    for (std::size_t suffix = 2; !data::script_name_available(*game.data, name);
         ++suffix) {
        const std::string tail = " " + std::to_string(suffix);
        name = data::name_fit(base, tail.size()) + tail;
    }

    data::script_document &copy = game.data->script_create(name);

    copy.map_id = source.map_id;
    copy.scenes = source.scenes;

    std::ignore = game.data->script_save(copy);
    game.script_editor.script_index = game.data->scripts().size() - 1;
}

void open_script(core::state &game) {
    const std::size_t index = game.script_editor.script_index;

    if (index < game.data->scripts().size()) {
        script_flow::enter_edit(game, index);
    }
}

void draw_actions(core::state &game, frame_state &frame, script_state &state) {
    const rect area = page_area(frame);
    const float total = actions_height;

    const std::array<std::string_view, 7> labels{
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::scriptActionRename),
        engine::i18n::tr(engine::i18n::key::scriptActionDuplicate),
        engine::i18n::tr(engine::i18n::key::scriptActionImport),
        engine::i18n::tr(engine::i18n::key::scriptActionExport),
        engine::i18n::tr(engine::i18n::key::scriptActionOpen),
    };

    const bool available = !game.data->scripts().empty();

    const float width =
        (area.w - (action_gap * 6.0F)) / static_cast<float>(labels.size());

    const float top = area.bottom() - total;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.font_size = 18;
        style.primary = index == labels.size() - 1;
        style.disabled = !available && index != 0 && index != 4;

        const rect box{
            .x = area.x + (static_cast<float>(index) * (width + action_gap)),
            .y = top,
            .w = width,
            .h = total,
        };

        if (!engine::ui::button(frame, widget_key("script-action", index), box,
                                labels.at(index), style)) {
            continue;
        }

        switch (index) {
        case 0:
            script_list::request_create(state);
            break;
        case 1:
            if (available) {
                state.delete_modal.target = 1.0F;
            }

            break;
        case 2:
            script_list::request_rename(game, state);
            break;
        case 3:
            duplicate_script(game);
            break;
        case 4:
            core::open_dialog(game, core::dialog_kind::ScriptImport,
                              engine::i18n::key::scriptPackageFilter,
                              "manotetescript");

            break;

        case 5: {
            std::string suggested;

            if (game.script_editor.script_index < game.data->scripts().size()) {
                const data::script_document &entry =
                    game.data->scripts().at(game.script_editor.script_index);

                suggested = core::package_export_filename(
                    entry.name, entry.id, script::script_package_extension);
            }

            core::open_save_dialog(game, core::dialog_kind::ScriptExport,
                                   engine::i18n::key::scriptPackageFilter,
                                   "manotetescript", suggested);

            break;
        }
        case 6:
            open_script(game);
            break;
        default:
            break;
        }
    }
}
} // namespace

void draw_script_list(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.script_view == nullptr) {
        game.script_view = std::make_unique<script_state>();
    }

    script_state &state = *game.script_view;

    const bool modal_open =
        state.delete_modal.target > 0.0F || state.delete_modal.current > 0.0F ||
        state.message_modal.target > 0.0F ||
        state.message_modal.current > 0.0F ||
        state.create_modal.target > 0.0F || state.create_modal.current > 0.0F ||
        state.rename_modal.target > 0.0F || state.rename_modal.current > 0.0F;

    if (!modal_open && frame.interactive && consume_escape(frame)) {
        script_flow::escape(game);
    }

    frame.draw->fill(frame.viewport, theme::backdrop);

    std::optional<input_block> guard;

    if (modal_open) {
        guard.emplace(frame);
    }

    if (page_header(frame, engine::i18n::tr(engine::i18n::key::scriptListTitle),
                    true)) {
        script_flow::escape(game);
    }

    rect panel = page_body(frame, panel_gap);
    panel.h -= actions_height + actions_gap;

    frame.draw->fill_rounded(panel, theme::panel,
                             engine::ui::uniform_corners(theme::panel_radius));

    frame.draw->stroke(panel, theme::border,
                       engine::ui::uniform_corners(theme::panel_radius),
                       theme::stroke);

    const rect content = panel.inset(panel_padding);
    auto &scripts = game.data->scripts();

    if (scripts.empty()) {
        frame.text->draw(
            *frame.draw, engine::i18n::tr(engine::i18n::key::scriptListEmpty),
            {.x = content.x, .y = content.y, .w = content.w, .h = empty_line},
            engine::ui::make_text_style(theme::body_size, theme::secondary,
                                        text_align::Left, empty_line));
    } else {
        const float step = row_height + list_row_gap;

        const float content_height =
            (static_cast<float>(scripts.size()) * step) - list_row_gap;

        // The bar draws inside the region it scrolls, so a row card keeps its
        // right edge clear of it and its own name truncates to the same width.
        const float rows_width = scroll_content_width(content, content_height);

        const float offset = engine::ui::scroll_area(
            frame, widget_key("script-rows"), content, content_height);

        for (std::size_t index = 0; index < scripts.size(); ++index) {
            const rect row{
                .x = content.x,
                .y = content.y + 1.0F - offset +
                     (static_cast<float>(index) * step),
                .w = rows_width,
                .h = row_height,
            };

            if (row.bottom() < content.y || row.y > content.bottom()) {
                continue;
            }

            const bool selected = index == game.script_editor.script_index;

            if (list_row(frame, widget_key("script-row", index), row,
                         scripts.at(index).name, selected)) {
                game.script_editor.script_index = index;
            }
        }

        engine::ui::scroll_area_end(
            frame, widget_key("script-rows"), content,
            {.content_height = content_height, .offset = offset});
    }

    clamp_selection(game);

    draw_actions(game, frame, state);

    guard.reset();

    script_list::draw_delete(
        game, frame, state, !frame.blocked && state.delete_modal.target > 0.0F);

    draw_script_message(game, frame,
                        !frame.blocked && state.message_modal.target > 0.0F);

    if (state.create_modal.target > 0.0F || state.create_modal.current > 0.0F) {
        script_list::draw_create(game, frame, state, state.create_modal.current,
                                 !frame.blocked &&
                                     state.create_modal.target > 0.0F &&
                                     state.create_modal.current >= 1.0F);
    }

    if (state.rename_modal.target > 0.0F || state.rename_modal.current > 0.0F) {
        script_list::draw_rename(game, frame, state, state.rename_modal.current,
                                 !frame.blocked &&
                                     state.rename_modal.target > 0.0F &&
                                     state.rename_modal.current >= 1.0F);
    }

    advance_fade(frame, state.create_modal);
    advance_fade(frame, state.rename_modal);
}
} // namespace manotete::game::ui
