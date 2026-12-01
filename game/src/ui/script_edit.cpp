#include "mano/game/ui/screens.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/data/script.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/online_api_dialog.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/script_flow.h"
#include "mano/game/ui/script_voice.h"
#include "mano/game/ui/state.h"

#include "script_edit_document.h"
#include "script_edit_panels.h"
#include "script_edit_preview.h"
#include "script_edit_stage.h"
#include "script_export.h"

namespace mano::game::ui {

namespace {

using namespace script_edit;

void handle_stage_click(core::state &game, frame_state &frame) {
    script_state &state = *game.script_view;

    if (!state.preview_active || state.black.blocking() ||
        state.stage_fade.phase != stage_fade_phase::None) {
        return;
    }

    if (editor_stage(frame).contains(frame.mouse) && frame.mouse_released &&
        frame.pressed_id == 0) {
        if (!state.preview_typer.complete()) {
            state.preview_typer.finish();
        } else {
            advance_script_preview(game);
        }
    }
}

void draw_modals(core::state &game, frame_state &frame) {
    script_state &state = *game.script_view;

    if (!state.message.empty() && message_modal_closed(state.message_modal)) {
        state.message_modal.target = 1.0f;
    }

    advance_fade(frame, state.message_modal);
    advance_fade(frame, state.delete_modal);

    if (message_modal_closed(state.message_modal)) {
        state.message.clear();
    }

    if (state.delete_modal.current > 0.0f) {
        const std::string_view title =
            state.delete_target == 0
                ? std::string_view(
                      engine::i18n::tr(engine::i18n::key::scriptDeleteTitle))
                : std::string_view(
                      engine::i18n::tr(engine::i18n::key::commonDelete));

        const card_dialog_action action = draw_package_modal(
            frame, state.delete_modal.current, state.delete_modal.target > 0.0f,
            title, engine::i18n::tr(engine::i18n::key::scriptDeleteConfirm),
            engine::i18n::tr(engine::i18n::key::commonDelete), true);

        if (action == card_dialog_action::Confirm) {
            data::script_document *script = script_edit::current_script(game);
            data::script_scene_entry *scene = script_edit::selected_scene(game);

            if (script != nullptr) {
                if (state.delete_target == 0 &&
                    state.scene_index < script->scenes.size()) {
                    script->scene_remove(state.scene_index);

                    state.scene_index = std::min(
                        state.scene_index,
                        script->scenes.empty() ? 0 : script->scenes.size() - 1);
                } else if (scene != nullptr &&
                           state.line_index < scene->lines.size()) {
                    script->line_remove(state.scene_index, state.line_index);

                    state.line_index = std::min(
                        state.line_index,
                        scene->lines.empty() ? 0 : scene->lines.size() - 1);
                }

                state.text_scene = SIZE_MAX;
                state.text_line = SIZE_MAX;
                script_edit::save_script(game);
            }

            state.delete_modal.target = 0.0f;
        } else if (action == card_dialog_action::Cancel) {
            state.delete_modal.target = 0.0f;
        }
    }

    if (state.message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, state.message_modal.current,
            state.message_modal.target > 0.0f,
            engine::i18n::tr(engine::i18n::key::scriptEditorTitle),
            state.message);

        if (action != card_dialog_action::None) {
            state.message_modal.target = 0.0f;
        }
    }
}

void close_modal(core::state &game) {
    script_state &state = *game.script_view;

    if (state.video_export.resolution_open ||
        state.video_export.frame_rate_open) {
        state.video_export.resolution_open = false;
        state.video_export.frame_rate_open = false;
        return;
    }

    if (script_export::settings_open(game)) {
        script_export::close_settings(game);

        return;
    }

    if (online_api_dialog::is_open(state.online_api)) {
        online_api_dialog::close(state.online_api);

        return;
    }

    if (state.delete_modal.target > 0.0f) {
        state.delete_modal.target = 0.0f;
        return;
    }

    if (state.message_modal.target > 0.0f) {
        state.message_modal.target = 0.0f;
    }
}

} // namespace

void draw_script_edit(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.script_view == nullptr ||
        script_edit::current_script(game) == nullptr) {
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        core::set_screen(game, core::screen::ScriptList);

        return;
    }

    script_state &state = *game.script_view;

    state.synced_script = game.script_editor.script_index;

    script_voice::update(game);

    const bool export_busy =
        state.video_export.job != nullptr || state.video_export.cancelling;

    const bool modal_open =
        state.message_modal.target > 0.0f || state.delete_modal.target > 0.0f ||
        script_export::settings_open(game) ||
        online_api_dialog::is_open(state.online_api) || export_busy;

    const bool masked = state.black.blocking();

    if (frame.interactive && !masked && consume_escape(frame)) {
        if (modal_open) {
            close_modal(game);
        } else if (frame.focus_id != 0) {
            frame.focus_id = 0;
            frame.text_focus_id = 0;
        } else if (!script_edit::close_dropdowns(state, nullptr)) {
            script_flow::escape(game);
        }
    }

    const bool interactive = frame.interactive;

    if (modal_open || masked) {
        frame.interactive = false;
    }

    draw_script_edit_stage(game);
    handle_stage_click(game, frame);

    draw_script_edit_panels(game);

    frame.interactive = interactive;

    draw_modals(game, frame);
    script_export::draw_settings(game);

    online_api_dialog::draw(game, state.online_api,
                            online_api_dialog::script_editor_voices_screen);

    draw_script_preview_black(game);
}

} // namespace mano::game::ui
