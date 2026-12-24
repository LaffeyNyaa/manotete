#include "manotete/game/ui/script_edit_preview.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
struct script_edit_preview_local {
    static void begin_preview_closing(core::game &game, script_state &state);
    static void finish_preview_content(core::game &game, script_state &state);
};
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui::script_edit {
namespace {
/// Seconds each direction of the preview's black mask takes.
constexpr float preview_black_fade = 0.5F;

/// Minimum time the mask stays fully black, so both ends of a preview read as a
/// deliberate transition rather than a flash.
constexpr float preview_black_hold = 1.0F;

std::size_t total_lines(const data::script_document &script) {
    return std::accumulate(
        script.scenes.begin(), script.scenes.end(), std::size_t{0},
        [](std::size_t total, const data::script_scene_entry &scene) {
            return total + scene.lines.size();
        });
}

float preview_black_alpha(const preview_black &black) {
    return std::clamp(black.alpha, 0.0F, 1.0F);
}

void script_edit_preview_local::begin_preview_closing(core::game &game,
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

void script_edit_preview_local::finish_preview_content(core::game &game,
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
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
bool ui::script_editor_host::preview_available(bool scene_only) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return false;
    }

    if (!scene_only) {
        return total_lines(*script) > 0;
    }

    const std::size_t scene =
        game.script_view() != nullptr ? game.script_view()->scene_index : 0;

    return scene < script->scenes.size() &&
           !script->scenes.at(scene).lines.empty();
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::begin_script_preview(bool scene_only) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    if (game.script_view() == nullptr) {
        return;
    }

    script_state &state = *game.script_view();
    data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return;
    }

    std::size_t start = 0;
    std::size_t end = total_lines(*script);

    if (scene_only && state.scene_index < script->scenes.size()) {
        start = std::accumulate(
            script->scenes.begin(),
            script->scenes.begin() +
                static_cast<std::ptrdiff_t>(state.scene_index),
            std::size_t{0},
            [](std::size_t total, const data::script_scene_entry &scene) {
                return total + scene.lines.size();
            });

        end = start + script->scenes.at(state.scene_index).lines.size();
    } else if (scene_only) {
        end = 0;
    }

    game.script_ui().stop_voice_preview(state);

    if (start >= end) {
        return;
    }

    state.preview_line = start;
    state.preview_end = end;
    state.preview_timer = 0.0F;
    state.black = preview_black{};
    state.preview_shown_scene = std::nullopt;
    state.preview_shown_line = std::nullopt;
    state.stage_fade = stage_fade{};
    state.stage_background.clear();
    state.stage_initialized = false;
    state.voice_mode = voice_preview_mode::None;
    state.voice_pending = false;
    state.voice_finished = false;
    state.voice_remaining = 0.0F;
    state.played_token = std::nullopt;
    state.preview_active = true;
    state.preview_scene_only = scene_only;
    state.chrome_visible = false;
    state.preview_music_path.clear();

    if (!state.export_mode) {
        state.black.phase = preview_black_phase::Cover;
    }

    state.preview_typer = typewriter{};
    state.preview_typer_line = std::nullopt;

    if (scene_only) {
        state.preview_assets = game.script_ui().scene_paths(state.scene_index);
    } else {
        state.preview_assets = game.script_ui().script_paths();
    }

    game.script_ui().prefetch(state.preview_assets);

    if (game.audio() != nullptr && !state.export_mode) {
        game.audio()->stop_music();
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::end_script_preview() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    if (game.script_view() == nullptr) {
        return;
    }

    script_state &state = *game.script_view();

    if (!state.preview_active) {
        return;
    }

    if (state.export_mode) {
        script_edit_preview_local::finish_preview_content(game, state);
        state.black = preview_black{};
        return;
    }

    script_edit_preview_local::begin_preview_closing(game, state);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::advance_script_preview() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    if (game.script_view() == nullptr || !game.script_view()->preview_active) {
        return;
    }

    script_state &state = *game.script_view();

    if (state.preview_line + 1 >= state.preview_end) {
        game.script_ui().end_script_preview();
        return;
    }

    game.script_ui().stop_voice_preview(state);

    ++state.preview_line;
    state.preview_timer = 0.0F;
    state.played_token = std::nullopt;
    state.voice_mode = voice_preview_mode::None;
    state.voice_pending = false;
    state.voice_finished = false;
    state.voice_remaining = 0.0F;
    state.preview_typer_frames = 0;
    state.preview_voice_frames = 0;
    state.preview_delay_frames = 0;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::draw_script_preview_black() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    if (game.script_view() == nullptr) {
        return;
    }

    script_state &state = *game.script_view();
    const float alpha = preview_black_alpha(state.black);

    if (alpha <= 0.0F) {
        return;
    }

    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(
        frame.metrics().viewport(),
        engine::ui::color{
            .r = 0,
            .g = 0,
            .b = 0,
            .a = static_cast<std::uint8_t>(std::clamp(alpha, 0.0F, 1.0F) *
                                           255.0F),
        });
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::update_preview_black(script_state &state,
                                                  float delta) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    preview_black &black = state.black;

    switch (black.phase) {
    case preview_black_phase::Cover:
        black.alpha += delta / preview_black_fade;

        if (black.alpha < 1.0F) {
            break;
        }

        black.alpha = 1.0F;
        black.phase = preview_black_phase::Hold;
        black.held = 0.0F;

        if (black.closing) {
            script_edit_preview_local::finish_preview_content(game, state);
        }

        break;
    case preview_black_phase::Hold:
        black.held += delta;

        if (black.held < preview_black_hold) {
            break;
        }

        if (!black.closing && !game.script_ui().ready(state.preview_assets)) {
            break;
        }

        black.phase = preview_black_phase::Reveal;
        break;
    case preview_black_phase::Reveal:
        black.alpha -= delta / preview_black_fade;

        if (black.alpha > 0.0F) {
            break;
        }

        black.alpha = 0.0F;
        black.phase = preview_black_phase::None;
        black.closing = false;

        break;
    default:
        break;
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
void script_edit_preview_helpers::start_stage_fade(
    script_state &state, const stage_fade_from &from,
    std::string_view background) {
    state.stage_fade.phase = stage_fade_phase::In;
    state.stage_fade.frames = 0;
    state.stage_fade.alpha = 0.0F;
    state.stage_fade.scene = from.scene;
    state.stage_fade.line = from.line;
    state.stage_fade.background.assign(background);
}
} // namespace manotete::game::ui::script_edit
