#include "manotete/game/ui/script_name_dialog.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

namespace {
using engine::ui::text_align;
} // namespace

namespace theme = engine::ui::theme;

std::string script_name_dialog::localized_message(std::string_view key,
                                                  std::string_view name) {
    if (name.empty()) {
        return std::string(engine::i18n::tr(key));
    }

    return engine::i18n::format(key, name);
}

float script_name_dialog::height(
    const script_list::name_dialog_options &options) {
    const float error_block = options.has_error
                                  ? script_list::script_dialog_error_height +
                                        script_list::script_dialog_field_gap
                                  : 0.0F;

    const float rows =
        engine::ui::row_height * (options.has_map_row ? 2.0F : 1.0F);

    const float row_spacing = row_gap * (options.has_map_row ? 2.0F : 1.0F);

    return dialog_content_top + row_spacing + rows + error_block +
           script_list::script_dialog_footer_gap + theme::modal_footer_height +
           dialog_padding + theme::stroke;
}

void script_name_dialog::confirm_create(core::game &game, script_state &state) {
    const std::vector<data::map> &maps = game.data()->maps();

    if (maps.empty() || state.create_map_index < 0 ||
        static_cast<std::size_t>(state.create_map_index) >= maps.size()) {
        return;
    }

    const std::string name = data::name_trim(buffer_text(state.create_name));

    if (name.empty()) {
        state.create_error = localized_message(engine::i18n::key::errNameEmpty);
        return;
    }

    if (!data::name_usable(name)) {
        state.create_error =
            localized_message(engine::i18n::key::errNameInvalid, name);

        return;
    }

    if (!data::script_name_available(*game.data(), name)) {
        state.create_error =
            localized_message(engine::i18n::key::scriptErrorNameTaken);

        return;
    }

    data::script_document &created = game.data()->script_create(name);

    const data::map &bound =
        maps.at(static_cast<std::size_t>(state.create_map_index));

    created.map_id = bound.id;

    const int scene = created.scene_add(
        data::script_scene_name(created),
        bound.scenes.empty() ? std::optional<int>{} : std::optional<int>{0});

    if (scene >= 0) {
        created.line_add(static_cast<std::size_t>(scene), std::string{});
    }

    std::ignore = game.data()->script_save(created);
    game.script_editor().script_index = game.data()->scripts().size() - 1;
    state.create_modal.sync(false);
    state.create_map_open = false;
}

void script_name_dialog::confirm_rename(core::game &game, script_state &state) {
    if (state.rename_index >= game.data()->scripts().size()) {
        state.rename_modal.sync(false);
        return;
    }

    const std::string name = data::name_trim(buffer_text(state.rename_name));

    const std::string_view failure =
        data::store::script_rename(*game.data(), state.rename_index, name);

    if (!failure.empty()) {
        state.rename_error = rename_error_text(failure, name);
        return;
    }

    game.script_editor().script_index = state.rename_index;
    state.rename_modal.sync(false);
}

void script_name_dialog::draw_rows(core::game &game, frame &frame,
                                   script_state &state, const rect &content,
                                   float alpha, bool ready,
                                   engine::ui::text_input_result &name_result,
                                   float &error_top) {
    const std::vector<data::map> &maps = game.data()->maps();
    const float name_top = content.y + row_gap;
    const row_boxes name_row = split_row(content, name_top);

    screen_helpers::field_label(
        frame, name_row.label,
        engine::i18n::tr(engine::i18n::key::scriptNameLabel), alpha);

    const widget_id name_id = widget_key("script-create-input");

    if (state.create_focus && ready) {
        frame.focus().set_focus_id(name_id);
        state.create_focus = false;
    }

    name_result = screen_helpers::text_field(
        frame, name_id, name_row.control, game.field_texts(), state.create_name,
        state.create_name.size() - 1, alpha);

    if (name_result.changed) {
        state.create_error.clear();
    }

    const float map_top = name_row.control.bottom() + row_gap;
    const row_boxes map_row = split_row(content, map_top);

    screen_helpers::field_label(
        frame, map_row.label,
        engine::i18n::tr(engine::i18n::key::scriptMapLabel), alpha);

    std::vector<std::string> options;

    if (maps.empty()) {
        options.emplace_back(engine::i18n::tr(engine::i18n::key::scriptNoMap));
    } else {
        std::ranges::transform(
            maps, std::back_inserter(options),
            [](const data::map &map_data) { return map_data.name; });
    }

    dropdown_state map_dropdown{
        .open = state.create_map_open,
        .selected = static_cast<std::size_t>(state.create_map_index),
    };

    panel_block covered(frame);
    covered.cover(map_dropdown.open, map_row.control, options.size());

    form_helpers::dropdown_field(
        frame, widget_key("script-create-map"), map_row.control, options,
        map_dropdown, [&state](int picked) { state.create_map_index = picked; },
        !maps.empty(), alpha);

    state.create_map_open = map_dropdown.open;

    state.create_map_index =
        static_cast<int>(map_dropdown.selected.value_or(0));

    error_top = map_row.control.bottom() + script_list::script_dialog_field_gap;
}

void script_name_dialog::apply_create_result(frame &frame, core::game &game,
                                             script_state &state,
                                             dialog_action action, bool ready,
                                             bool submitted, bool has_maps) {
    if (!ready) {
        return;
    }

    if (has_maps && submitted) {
        action = dialog_action::Confirm;
    }

    if (screen_helpers::consume_escape(frame)) {
        if (state.create_map_open) {
            state.create_map_open = false;
            return;
        }

        action = dialog_action::Cancel;
    }

    if (action == dialog_action::Cancel) {
        state.create_modal.sync(false);
        state.create_map_open = false;
    } else if (action == dialog_action::Confirm) {
        confirm_create(game, state);
    }
}

void script_name_dialog::draw_name_error(frame &frame, std::string_view error,
                                         float left, float top, float width,
                                         float opacity) {
    if (error.empty()) {
        return;
    }

    frame.surfaces().text().draw(
        frame.surfaces().draw(), error,
        {
            .x = left,
            .y = top,
            .w = width,
            .h = script_list::script_dialog_error_height,
        },
        engine::ui::make_text_style(
            theme::small_size, theme::error.scaled_alpha(opacity),
            text_align::Left, script_list::script_dialog_error_height));
}
} // namespace manotete::game::ui::detail
