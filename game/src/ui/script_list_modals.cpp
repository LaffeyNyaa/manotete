#include "manotete/game/ui/script_list_modals.h"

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
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_list {
namespace {
struct script_list_modals_local {
    static void confirm_create(core::game &game, script_state &state);
    static void confirm_rename(core::game &game, script_state &state);

    static void draw_name_error(frame &frame, std::string_view error,
                                float left, float top, float width,
                                float opacity);

    static void draw_rows(core::game &game, frame &frame, script_state &state,
                          const rect &content, float alpha, bool ready,
                          engine::ui::text_input_result &name_result,
                          float &error_top);

    static void apply_create_result(frame &frame, core::game &game,
                                    script_state &state, dialog_action action,
                                    bool ready, bool submitted, bool has_maps);
};
} // namespace
} // namespace manotete::game::ui::script_list

namespace manotete::game::ui::script_list {
namespace {
using engine::ui::text_align;
namespace theme = engine::ui::theme;

constexpr float dialog_width = 460.0F;
constexpr float dialog_error_height = 22.0F;
constexpr float dialog_field_gap = 10.0F;
constexpr float dialog_footer_gap = 16.0F;

/// The localized message for a key; its `{}` takes `name` when present.
std::string localized_message(std::string_view key,
                              std::string_view name = {}) {
    if (name.empty()) {
        return std::string(engine::i18n::tr(key));
    }

    return engine::i18n::format(key, name);
}

void script_list_modals_local::confirm_create(core::game &game,
                                              script_state &state) {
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

void script_list_modals_local::confirm_rename(core::game &game,
                                              script_state &state) {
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

/// What the name dialog's height depends on; bundled because both are plain
/// bools a call could swap.
struct name_dialog_options {
    bool has_error = false;
    bool has_map_row = false;
};

float name_dialog_height(const name_dialog_options &options) {
    const float error_block =
        options.has_error ? dialog_error_height + dialog_field_gap : 0.0F;

    const float rows =
        engine::ui::row_height * (options.has_map_row ? 2.0F : 1.0F);

    const float row_spacing = row_gap * (options.has_map_row ? 2.0F : 1.0F);

    return dialog_content_top + row_spacing + rows + error_block +
           dialog_footer_gap + theme::modal_footer_height + dialog_padding +
           theme::stroke;
}

void script_list_modals_local::draw_rows(
    core::game &game, frame &frame, script_state &state, const rect &content,
    float alpha, bool ready, engine::ui::text_input_result &name_result,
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

    error_top = map_row.control.bottom() + dialog_field_gap;
}

void script_list_modals_local::apply_create_result(
    frame &frame, core::game &game, script_state &state, dialog_action action,
    bool ready, bool submitted, bool has_maps) {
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

void script_list_modals_local::draw_name_error(frame &frame,
                                               std::string_view error,
                                               float left, float top,
                                               float width, float opacity) {
    if (error.empty()) {
        return;
    }

    frame.surfaces().text().draw(
        frame.surfaces().draw(), error,
        {.x = left, .y = top, .w = width, .h = dialog_error_height},
        engine::ui::make_text_style(theme::small_size,
                                    theme::error.scaled_alpha(opacity),
                                    text_align::Left, dialog_error_height));
}
} // namespace

void script_list_modals_helpers::request_create(script_state &state) {
    state.create_name.fill('\0');
    state.create_map_index = 0;
    state.create_map_open = false;
    state.create_error.clear();
    state.create_focus = true;
    state.create_modal.sync(true);
}
} // namespace manotete::game::ui::script_list

namespace manotete::game::ui {
void script_editor_host::draw_create(frame &frame, script_state &state,
                                     float opacity, bool interactive) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_list;
    const std::vector<data::map> &maps = game.data()->maps();

    const std::string error =
        maps.empty() ? localized_message(engine::i18n::key::hintCreateMapFirst)
                     : state.create_error;

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;

    const float height =
        name_dialog_height({.has_error = !error.empty(), .has_map_row = true});

    const dialog_window shell{
        frame,
        {.width = dialog_width, .height = height},
        engine::i18n::tr(engine::i18n::key::scriptCreateTitle),
        alpha,
        ready};

    const rect content = shell.content();
    engine::ui::text_input_result name_result;
    float error_top = 0.0F;

    script_list_modals_local::draw_rows(game, frame, state, content, alpha,
                                        ready, name_result, error_top);

    script_list_modals_local::draw_name_error(frame, error, content.x,
                                              error_top, content.w, alpha);

    const dialog_action action = form_helpers::dialog_footer(
        frame, shell.footer_box(),
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {
            .confirm_primary = true,
            .confirm_enabled = !maps.empty(),
            .opacity = alpha,
        },
        widget_key("map-dialog-confirm"), widget_key("map-dialog-cancel"));

    script_list_modals_local::apply_create_result(frame, game, state, action,
                                                  ready, name_result.submitted,
                                                  !maps.empty());
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_list {

} // namespace manotete::game::ui::script_list

namespace manotete::game::ui {
void script_editor_host::draw_delete(frame &frame, script_state &state,
                                     bool interactive) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_list;
    screen_helpers::advance_fade(frame, state.delete_modal);

    if (!state.delete_modal.visible()) {
        return;
    }

    const card_dialog_action action = cards_helpers::draw_package_modal(
        frame, state.delete_modal.current, interactive,
        engine::i18n::tr(engine::i18n::key::scriptDeleteTitle),
        engine::i18n::tr(engine::i18n::key::scriptDeleteConfirm),
        engine::i18n::tr(engine::i18n::key::commonDelete), true);

    if (action == card_dialog_action::None) {
        return;
    }

    state.delete_modal.sync(false);

    if (action != card_dialog_action::Confirm) {
        return;
    }

    auto &scripts = game.data()->scripts();

    if (game.script_editor().script_index < scripts.size()) {
        game.data()->script_delete(game.script_editor().script_index);

        const std::size_t count = scripts.size();

        game.script_editor().script_index =
            count == 0 ? 0
                       : std::min(game.script_editor().script_index, count - 1);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_list {

} // namespace manotete::game::ui::script_list

namespace manotete::game::ui {
void script_editor_host::request_rename(script_state &state) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_list;
    const std::size_t index = game.script_editor().script_index;
    auto &scripts = game.data()->scripts();

    if (index >= scripts.size()) {
        return;
    }

    state.rename_index = index;
    state.rename_error.clear();
    state.rename_focus = true;

    store_text(state.rename_name, scripts.at(index).name);

    state.rename_modal.sync(true);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_list {

} // namespace manotete::game::ui::script_list

namespace manotete::game::ui {
void script_editor_host::draw_rename(frame &frame, script_state &state,
                                     float opacity, bool interactive) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_list;
    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;

    const float height = name_dialog_height(
        {.has_error = !state.rename_error.empty(), .has_map_row = false});

    const dialog_window shell{
        frame,
        {.width = dialog_width, .height = height},
        engine::i18n::tr(engine::i18n::key::scriptRenameTitle),
        alpha,
        ready};

    const rect content = shell.content();

    const row_boxes name_row = split_row(content, content.y + row_gap);

    screen_helpers::field_label(
        frame, name_row.label,
        engine::i18n::tr(engine::i18n::key::scriptNameLabel), alpha);

    const widget_id name_id = widget_key("script-rename-input");

    if (state.rename_focus && ready) {
        frame.focus().set_focus_id(name_id);
        state.rename_focus = false;
    }

    const engine::ui::text_input_result result = screen_helpers::text_field(
        frame, name_id, name_row.control, game.field_texts(), state.rename_name,
        state.rename_name.size() - 1, alpha);

    if (result.changed) {
        state.rename_error.clear();
    }

    script_list_modals_local::draw_name_error(
        frame, state.rename_error, content.x,
        name_row.control.bottom() + dialog_field_gap, content.w, alpha);

    const rect footer = shell.footer_box();

    dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = true, .confirm_enabled = true, .opacity = alpha},
        widget_key("script-dialog-confirm"),
        widget_key("script-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (result.submitted) {
        action = dialog_action::Confirm;
    }

    if (screen_helpers::consume_escape(frame)) {
        action = dialog_action::Cancel;
    }

    if (action == dialog_action::Cancel) {
        state.rename_modal.sync(false);
    } else if (action == dialog_action::Confirm) {
        script_list_modals_local::confirm_rename(game, state);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_list {
} // namespace manotete::game::ui::script_list
