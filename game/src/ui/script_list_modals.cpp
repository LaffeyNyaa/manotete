#include "manotete/game/ui/script_list_modals.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_list_modals_internal_types.h"
#include "manotete/game/ui/script_name_dialog.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_list {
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

    const std::vector<data::map> &maps = game.data()->maps();

    const std::string error =
        maps.empty() ? detail::script_name_dialog::localized_message(
                           engine::i18n::key::hintCreateMapFirst)
                     : state.create_error;

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;

    const float height = detail::script_name_dialog::height(
        {.has_error = !error.empty(), .has_map_row = true});

    const dialog_window shell{
        frame,
        {.width = script_list::script_dialog_width, .height = height},
        engine::i18n::tr(engine::i18n::key::scriptCreateTitle),
        alpha,
        ready};

    const rect content = shell.content();
    engine::ui::text_input_result name_result;
    float error_top = 0.0F;

    detail::script_name_dialog::draw_rows(game, frame, state, content, alpha,
                                          ready, name_result, error_top);

    detail::script_name_dialog::draw_name_error(frame, error, content.x,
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

    detail::script_name_dialog::apply_create_result(
        frame, game, state, action, ready, name_result.submitted,
        !maps.empty());
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void script_editor_host::draw_delete(frame &frame, script_state &state,
                                     bool interactive) const {
    core::game &game = owner();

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

namespace manotete::game::ui {
void script_editor_host::request_rename(script_state &state) const {
    core::game &game = owner();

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

namespace manotete::game::ui {
void script_editor_host::draw_rename(frame &frame, script_state &state,
                                     float opacity, bool interactive) const {
    core::game &game = owner();

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;

    const float height = detail::script_name_dialog::height(
        {.has_error = !state.rename_error.empty(), .has_map_row = false});

    const dialog_window shell{
        frame,
        {.width = script_list::script_dialog_width, .height = height},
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

    detail::script_name_dialog::draw_name_error(
        frame, state.rename_error, content.x,
        name_row.control.bottom() + script_list::script_dialog_field_gap,
        content.w, alpha);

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
        detail::script_name_dialog::confirm_rename(game, state);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_list {
} // namespace manotete::game::ui::script_list
