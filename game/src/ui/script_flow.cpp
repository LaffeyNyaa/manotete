#include "manotete/game/ui/script_flow.h"

#include <cstddef>
#include <memory>

#include "manotete/game/core/state.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_flow {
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

        if (close_script_dialogs(state)) {
            return true;
        }

        script_edit::save_script(game);
        script_voice::cancel(game);
        core::set_screen(game, core::screen::ScriptList);

        return true;
    }

    if (game.current_screen == core::screen::ScriptList) {
        if (game.script_view != nullptr &&
            close_script_dialogs(*game.script_view)) {
            return true;
        }

        core::set_screen(game, core::screen::Menu);

        return true;
    }

    return false;
}
} // namespace manotete::game::ui::script_flow
