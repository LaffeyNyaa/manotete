#include "manotete/game/ui/script_modal.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
bool script_modal_helpers::close_script_dialogs(script_state &state) {
    if (state.message_modal.target > 0.0F) {
        state.message_modal.sync(false);
        return true;
    }

    if (state.delete_modal.target > 0.0F) {
        state.delete_modal.sync(false);
        return true;
    }

    if (state.create_modal.target > 0.0F) {
        state.create_modal.sync(false);
        state.create_map_open = false;
        return true;
    }

    if (state.rename_modal.target > 0.0F) {
        state.rename_modal.sync(false);
        return true;
    }

    return false;
}

void ui::script_editor_host::draw_script_delete(engine::ui::frame &frame,
                                                bool interactive) const {
    core::game &game = owner();
    script_state &state = *game.script_view();

    screen_helpers::advance_fade(frame, state.delete_modal);

    if (!state.delete_modal.visible()) {
        return;
    }

    const bool scene_delete = state.delete_target == 0;

    const std::string_view title = std::string_view(engine::i18n::tr(
        scene_delete ? engine::i18n::key::scriptDeleteSceneTitle
                     : engine::i18n::key::scriptDeleteLineTitle));

    const std::string_view body = std::string_view(engine::i18n::tr(
        scene_delete ? engine::i18n::key::scriptDeleteSceneConfirm
                     : engine::i18n::key::scriptDeleteLineConfirm));

    const card_dialog_action action = cards_helpers::draw_package_modal(
        frame, state.delete_modal.current, interactive, title, body,
        engine::i18n::tr(engine::i18n::key::commonDelete), true);

    if (action == card_dialog_action::None) {
        return;
    }

    state.delete_modal.sync(false);

    if (action == card_dialog_action::Cancel) {
        return;
    }

    data::script_document *script = game.script_ui().current_script();

    if (script != nullptr) {
        if (state.delete_target == 0 &&
            state.scene_index < script->scenes.size()) {
            script->scene_remove(state.scene_index);

            state.scene_index = std::min(
                state.scene_index,
                script->scenes.empty() ? 0 : script->scenes.size() - 1);

            // The removed scene took the old dialogue selection with it.
            state.line_index = 0;
            state.text_scene = std::nullopt;
            state.text_line = std::nullopt;
            game.script_ui().reset_column_scroll();
            game.script_ui().save_script();
        } else if (state.delete_target == 1) {
            data::script_scene_entry *scene = game.script_ui().selected_scene();

            if (scene != nullptr && state.line_index < scene->lines.size()) {
                script->line_remove(
                    {.scene = state.scene_index, .line = state.line_index});

                state.line_index = std::min(
                    state.line_index,
                    scene->lines.empty() ? 0 : scene->lines.size() - 1);

                state.text_scene = std::nullopt;
                state.text_line = std::nullopt;
                game.script_ui().reset_column_scroll();
                game.script_ui().save_script();
            }
        }
    }
}

void ui::script_editor_host::draw_script_message(engine::ui::frame &frame,
                                                 bool interactive) const {
    core::game &game = owner();
    script_state &state = *game.script_view();

    if (!state.message.empty() && message_modal_closed(state.message_modal)) {
        state.message_modal.sync(true);
    }

    screen_helpers::advance_fade(frame, state.message_modal);

    if (message_modal_closed(state.message_modal)) {
        state.message.clear();
        return;
    }

    if (!state.message_modal.visible()) {
        return;
    }

    const card_dialog_action action = cards_helpers::draw_message_modal(
        frame, state.message_modal.current, interactive,
        engine::i18n::tr(engine::i18n::key::scriptEditorTitle), state.message);

    if (action != card_dialog_action::None) {
        state.message_modal.sync(false);
    }
}
} // namespace manotete::game::ui
