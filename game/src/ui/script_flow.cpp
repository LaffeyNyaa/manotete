#include "mano/game/ui/script_flow.h"

#include <memory>

#include "mano/game/core/state.h"
#include "mano/game/ui/script_voice.h"
#include "mano/game/ui/state.h"

#include "script_assets.h"
#include "script_edit_preview.h"

namespace mano::game::ui::script_flow {

namespace {

bool close_modal(script_state &state) {
    if (state.message_modal.target > 0.0f) {
        state.message_modal.target = 0.0f;

        return true;
    }

    if (state.delete_modal.target > 0.0f) {
        state.delete_modal.target = 0.0f;

        return true;
    }

    if (state.create_modal.target > 0.0f) {
        state.create_modal.target = 0.0f;
        state.create_map_open = false;

        return true;
    }

    if (state.rename_modal.target > 0.0f) {
        state.rename_modal.target = 0.0f;

        return true;
    }

    return false;
}

void save_current(core::state &game) {
    const std::size_t index = game.script_editor.script_index;
    auto &scripts = game.data->scripts();

    if (index < scripts.size()) {
        game.data->script_save(scripts[index]);
    }
}

} // namespace

void enter_list(core::state &game) {
    if (game.script_view == nullptr) {
        game.script_view = std::make_unique<script_state>();
    }

    core::set_screen(game, core::screen::ScriptList);
}

void enter_edit(core::state &game, std::size_t index) {
    game.script_editor.script_index = index;

    if (game.script_view == nullptr) {
        game.script_view = std::make_unique<script_state>();
    } else {
        *game.script_view = script_state{};
    }

    core::set_screen(game, core::screen::ScriptEdit);

    // The editor stays black until its first scene is in VRAM; the cache
    // decodes the images on its own threads while the screen fades out.
    game.transition_assets = script_assets::scene_paths(game, 0);

    script_assets::prefetch(game, game.transition_assets);
}

bool escape(core::state &game) {
    if (game.current_screen == core::screen::ScriptEdit) {
        if (game.script_view == nullptr) {
            core::set_screen(game, core::screen::ScriptList);

            return true;
        }

        script_state &state = *game.script_view;

        if (state.preview_active) {
            script_edit::end_script_preview(game);

            return true;
        }

        if (close_modal(state)) {
            return true;
        }

        save_current(game);
        script_voice::cancel(game);
        core::set_screen(game, core::screen::ScriptList);

        return true;
    }

    if (game.current_screen == core::screen::ScriptList) {
        if (game.script_view != nullptr && close_modal(*game.script_view)) {
            return true;
        }

        core::set_screen(game, core::screen::Menu);

        return true;
    }

    return false;
}

} // namespace mano::game::ui::script_flow
