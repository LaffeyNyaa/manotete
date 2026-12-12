#include "manotete/game/ui/script_list_modals.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_list {
namespace {
using engine::ui::text_align;
namespace theme = engine::ui::theme;

constexpr float dialog_width = 460.0f;
constexpr float dialog_error_height = 22.0f;
constexpr float dialog_field_gap = 10.0f;
constexpr float dialog_footer_gap = 16.0f;

/** The localized message for a key; its `%s` takes `name` when present. */
std::string localized_message(std::string_view key,
                              const std::string &name = {}) {
    std::string text(engine::i18n::tr(key));

    if (name.empty()) {
        return text;
    }

    const std::size_t placeholder = text.find("%s");

    if (placeholder != std::string::npos) {
        text.replace(placeholder, 2, name);
    }

    return text;
}

void confirm_create(core::state &game, script_state &state) {
    const std::vector<data::map> &maps = game.data->maps();

    if (maps.empty() || state.create_map_index < 0 ||
        static_cast<std::size_t>(state.create_map_index) >= maps.size()) {
        return;
    }

    const std::string name = data::name_trim(
        buffer_text(state.create_name.data(), state.create_name.size()));

    if (name.empty()) {
        state.create_error = localized_message(engine::i18n::key::errNameEmpty);
        return;
    }

    if (!data::name_usable(name)) {
        state.create_error =
            localized_message(engine::i18n::key::errNameInvalid, name);

        return;
    }

    if (!data::script_name_available(*game.data, name)) {
        state.create_error =
            localized_message(engine::i18n::key::scriptErrorNameTaken);

        return;
    }

    data::script_document &created = game.data->script_create(name);

    const data::map &bound =
        maps[static_cast<std::size_t>(state.create_map_index)];

    created.map_id = bound.id;

    const int scene = created.scene_add(data::script_scene_name(created),
                                        bound.scenes.empty() ? -1 : 0);

    if (scene >= 0) {
        created.line_add(static_cast<std::size_t>(scene), std::string{});
    }

    game.data->script_save(created);
    game.script_editor.script_index = game.data->scripts().size() - 1;
    state.create_modal.target = 0.0f;
    state.create_map_open = false;
}

void confirm_rename(core::state &game, script_state &state) {
    if (state.rename_index >= game.data->scripts().size()) {
        state.rename_modal.target = 0.0f;
        return;
    }

    const std::string name = data::name_trim(
        buffer_text(state.rename_name.data(), state.rename_name.size()));

    const std::string_view failure =
        data::script_rename(*game.data, state.rename_index, name);

    if (!failure.empty()) {
        state.rename_error = localized_message(failure, name);
        return;
    }

    game.script_editor.script_index = state.rename_index;
    state.rename_modal.target = 0.0f;
}

float name_dialog_height(bool has_error, bool has_map_row) {
    const float error_block =
        has_error ? dialog_error_height + dialog_field_gap : 0.0f;

    const float rows = engine::ui::row_height * (has_map_row ? 2.0f : 1.0f);

    const float row_spacing = row_gap * (has_map_row ? 2.0f : 1.0f);

    return dialog_content_top + row_spacing + rows + error_block +
           dialog_footer_gap + theme::modal_footer_height + dialog_padding +
           theme::stroke;
}

void draw_name_error(frame_state &frame, std::string_view error, float left,
                     float top, float width, float opacity) {
    if (error.empty()) {
        return;
    }

    frame.text->draw(
        *frame.draw, error,
        {.x = left, .y = top, .w = width, .h = dialog_error_height},
        engine::ui::make_text_style(theme::small_size,
                                    theme::error.scaled_alpha(opacity),
                                    text_align::Left, dialog_error_height));
}
} // namespace

void request_create(script_state &state) {
    state.create_name.fill('\0');
    state.create_map_index = 0;
    state.create_map_open = false;
    state.create_error.clear();
    state.create_focus = true;
    state.create_modal.target = 1.0f;
}

void draw_create(core::state &game, frame_state &frame, script_state &state,
                 float opacity, bool interactive) {
    const std::vector<data::map> &maps = game.data->maps();

    const std::string error =
        maps.empty() ? localized_message(engine::i18n::key::hintCreateMapFirst)
                     : state.create_error;

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0f;

    const float height = name_dialog_height(!error.empty(), true);

    const rect box{.x = (static_cast<float>(frame.dp_width) - dialog_width) *
                        0.5f,
                   .y = (static_cast<float>(frame.dp_height) - height) * 0.5f,
                   .w = dialog_width,
                   .h = height};

    const engine::ui::modal_scope guard{frame, alpha, !ready};

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::scriptCreateTitle),
        alpha);

    const float name_top = content.y + row_gap;
    const row_boxes name_row = split_row(content, name_top);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::scriptNameLabel), alpha);

    const widget_id name_id = widget_key("script-create-input");

    if (state.create_focus && ready) {
        frame.focus_id = name_id;
        state.create_focus = false;
    }

    const engine::ui::text_input_result result =
        text_field(frame, name_id, name_row.control, game.field_texts,
                   state.create_name, state.create_name.size() - 1, alpha);

    if (result.changed) {
        state.create_error.clear();
    }

    const float map_top = name_row.control.bottom() + row_gap;
    const row_boxes map_row = split_row(content, map_top);

    field_label(frame, map_row.label,
                engine::i18n::tr(engine::i18n::key::scriptMapLabel), alpha);

    std::vector<std::string> options;

    if (maps.empty()) {
        options.emplace_back(engine::i18n::tr(engine::i18n::key::scriptNoMap));
    } else {
        std::ranges::transform(
            maps, std::back_inserter(options),
            [](const data::map &map_data) { return map_data.name; });
    }

    dropdown_state map_dropdown{.open = state.create_map_open,
                                .selected = state.create_map_index};

    panel_block covered(frame);

    covered.cover(map_dropdown.open, map_row.control, options.size());

    dropdown_field(
        frame, widget_key("script-create-map"), map_row.control, options,
        map_dropdown, [&state](int picked) { state.create_map_index = picked; },
        !maps.empty(), alpha);

    state.create_map_open = map_dropdown.open;
    state.create_map_index = map_dropdown.selected;

    draw_name_error(frame, error, content.x,
                    map_row.control.bottom() + dialog_field_gap, content.w,
                    alpha);

    const rect footer{.x = content.x,
                      .y = content.bottom() - theme::modal_footer_height,
                      .w = content.w,
                      .h = theme::modal_footer_height};

    dialog_action action = dialog_footer(
        frame, footer,
        {.confirm = engine::i18n::tr(engine::i18n::key::commonOk),
         .cancel = engine::i18n::tr(engine::i18n::key::commonCancel)},
        {.confirm_primary = true,
         .confirm_enabled = !maps.empty(),
         .opacity = alpha},
        widget_key("map-dialog-confirm"), widget_key("map-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (!maps.empty() && result.submitted) {
        action = dialog_action::Confirm;
    }

    if (consume_escape(frame)) {
        if (state.create_map_open) {
            state.create_map_open = false;
            return;
        }

        action = dialog_action::Cancel;
    }

    if (action == dialog_action::Cancel) {
        state.create_modal.target = 0.0f;
        state.create_map_open = false;
    } else if (action == dialog_action::Confirm) {
        confirm_create(game, state);
    }
}

void draw_delete(core::state &game, frame_state &frame, script_state &state,
                 bool interactive) {
    advance_fade(frame, state.delete_modal);

    if (state.delete_modal.current <= 0.0f) {
        return;
    }

    const card_dialog_action action = draw_package_modal(
        frame, state.delete_modal.current, interactive,
        engine::i18n::tr(engine::i18n::key::scriptDeleteTitle),
        engine::i18n::tr(engine::i18n::key::scriptDeleteConfirm),
        engine::i18n::tr(engine::i18n::key::commonDelete), true);

    if (action == card_dialog_action::None) {
        return;
    }

    state.delete_modal.target = 0.0f;

    if (action != card_dialog_action::Confirm) {
        return;
    }

    auto &scripts = game.data->scripts();

    if (game.script_editor.script_index < scripts.size()) {
        game.data->script_delete(game.script_editor.script_index);

        const std::size_t count = scripts.size();

        game.script_editor.script_index =
            count == 0 ? 0
                       : std::min(game.script_editor.script_index, count - 1);
    }
}

void request_rename(core::state &game, script_state &state) {
    const std::size_t index = game.script_editor.script_index;
    auto &scripts = game.data->scripts();

    if (index >= scripts.size()) {
        return;
    }

    state.rename_index = index;
    state.rename_error.clear();
    state.rename_focus = true;

    store_text(state.rename_name.data(), state.rename_name.size(),
               scripts[index].name);

    state.rename_modal.target = 1.0f;
}

void draw_rename(core::state &game, frame_state &frame, script_state &state,
                 float opacity, bool interactive) {
    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0f;

    const float height = name_dialog_height(!state.rename_error.empty(), false);

    const rect box{.x = (static_cast<float>(frame.dp_width) - dialog_width) *
                        0.5f,
                   .y = (static_cast<float>(frame.dp_height) - height) * 0.5f,
                   .w = dialog_width,
                   .h = height};

    const engine::ui::modal_scope guard{frame, alpha, !ready};

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::scriptRenameTitle),
        alpha);

    const row_boxes name_row = split_row(content, content.y + row_gap);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::scriptNameLabel), alpha);

    const widget_id name_id = widget_key("script-rename-input");

    if (state.rename_focus && ready) {
        frame.focus_id = name_id;
        state.rename_focus = false;
    }

    const engine::ui::text_input_result result =
        text_field(frame, name_id, name_row.control, game.field_texts,
                   state.rename_name, state.rename_name.size() - 1, alpha);

    if (result.changed) {
        state.rename_error.clear();
    }

    draw_name_error(frame, state.rename_error, content.x,
                    name_row.control.bottom() + dialog_field_gap, content.w,
                    alpha);

    const rect footer{.x = content.x,
                      .y = content.bottom() - theme::modal_footer_height,
                      .w = content.w,
                      .h = theme::modal_footer_height};

    dialog_action action = dialog_footer(
        frame, footer,
        {.confirm = engine::i18n::tr(engine::i18n::key::commonOk),
         .cancel = engine::i18n::tr(engine::i18n::key::commonCancel)},
        {.confirm_primary = true, .confirm_enabled = true, .opacity = alpha},
        widget_key("script-dialog-confirm"),
        widget_key("script-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (result.submitted) {
        action = dialog_action::Confirm;
    }

    if (consume_escape(frame)) {
        action = dialog_action::Cancel;
    }

    if (action == dialog_action::Cancel) {
        state.rename_modal.target = 0.0f;
    } else if (action == dialog_action::Confirm) {
        confirm_rename(game, state);
    }
}
} // namespace manotete::game::ui::script_list
