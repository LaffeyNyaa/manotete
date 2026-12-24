#include "manotete/game/ui/script_flow.h"

#include <cstddef>
#include <memory>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_flow {
} // namespace manotete::game::ui::script_flow

namespace manotete::game::ui {
void ui::script_editor_host::enter_list() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_flow;

    if (game.script_view() == nullptr) {
        game.script_view_slot() = std::make_unique<script_state>();
    }

    game.screens().set_screen(core::screen::ScriptList);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_flow {

} // namespace manotete::game::ui::script_flow

namespace manotete::game::ui {
void ui::script_editor_host::enter_edit(std::size_t index) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_flow;
    game.script_editor().script_index = index;

    if (game.script_view() == nullptr) {
        game.script_view_slot() = std::make_unique<script_state>();
    } else {
        *game.script_view() = script_state{};
    }

    game.screens().set_screen(core::screen::ScriptEdit);

    // The editor stays black until its first scene is in VRAM; the cache
    // decodes the images on its own threads while the screen fades out.
    game.screens().transition_assets() = game.script_ui().scene_paths(0);

    game.script_ui().prefetch(game.screens().transition_assets());
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_flow {

} // namespace manotete::game::ui::script_flow

namespace manotete::game::ui {
bool ui::script_editor_host::escape() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_flow;

    if (game.screens().current_screen() == core::screen::ScriptEdit) {
        if (game.script_view() == nullptr) {
            game.screens().set_screen(core::screen::ScriptList);
            return true;
        }

        script_state &state = *game.script_view();

        if (state.preview_active) {
            game.script_ui().end_script_preview();
            return true;
        }

        if (script_modal_helpers::close_script_dialogs(state)) {
            return true;
        }

        game.script_ui().save_script();
        game.script_work_ui().cancel();
        game.screens().set_screen(core::screen::ScriptList);

        return true;
    }

    if (game.screens().current_screen() == core::screen::ScriptList) {
        if (game.script_view() != nullptr &&
            script_modal_helpers::close_script_dialogs(*game.script_view())) {
            return true;
        }

        game.screens().set_screen(core::screen::Menu);

        return true;
    }

    return false;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_flow {
} // namespace manotete::game::ui::script_flow
