#include "manotete/game/ui/script_edit_preview_flow.h"

#include <optional>

#include "manotete/engine/media/audio.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
void script_edit_preview_flow::begin_preview_closing(core::game &game,
                                                     script_state &state) {
    if (state.black.closing) {
        return;
    }

    state.black.closing = true;
    state.black.phase = preview_black_phase::Cover;
    state.black.held = 0.0F;

    game.script_ui().stop_voice_preview(state);
    state.preview_music_path.clear();

    if (game.audio() != nullptr && !state.export_mode) {
        game.audio()->stop_music();
    }
}

void script_edit_preview_flow::finish_preview_content(core::game &game,
                                                      script_state &state) {
    game.script_ui().stop_voice_preview(state);

    state.preview_active = false;
    state.preview_scene_only = false;
    state.preview_timer = 0.0F;
    state.preview_end = 0;
    state.preview_shown_scene = std::nullopt;
    state.preview_shown_line = std::nullopt;
    state.stage_fade = stage_fade{};
    state.stage_background.clear();
    state.stage_initialized = false;
    state.chrome_visible = true;
    state.played_token = std::nullopt;
    state.preview_music_path.clear();

    state.preview_typer = typewriter{};
    state.preview_typer_line = std::nullopt;
    state.preview_assets.clear();

    if (game.audio() != nullptr && !state.export_mode) {
        game.audio()->stop_music();
    }
}
} // namespace manotete::game::ui::detail
