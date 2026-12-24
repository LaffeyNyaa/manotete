#include "manotete/game/ui/script_edit_voice_preview.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr std::uint32_t preview_speaker = 0xFFFF0001U;

constexpr char preview_voice_owner = 0;

/// The decoders of `state`, created on first use and destroyed with it, so
/// closing the editor joins whatever still decodes instead of leaving the
/// thread detached.
struct script_edit_voice_preview_local {
    static engine::core::background_task_set &
    voice_decoders(script_state &state);
};

engine::core::background_task_set &
script_edit_voice_preview_local::voice_decoders(script_state &state) {
    if (state.voice_decoders == nullptr) {
        state.voice_decoders =
            std::make_shared<engine::core::background_task_set>();
    }

    return *state.voice_decoders;
}
} // namespace

/// One in-flight decode shared with its worker; `done` publishes the result.
/// The path travels inside the job so the worker closure captures only the
/// shared pointer, which the task pool can copy without a throwing move.
struct preview_voice_job {
    std::string path;
    engine::media::clip clip;
    bool ok = false;
    std::atomic<bool> done{false};
};
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
script_edit::voice_scene
ui::script_editor_host::scene_of(std::size_t scene_index) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    voice_scene context;

    const data::script_document *script = game.script_ui().current_script();
    const data::map *map = game.script_ui().bound_map();

    if (script == nullptr || map == nullptr ||
        scene_index >= script->scenes.size()) {
        return context;
    }

    const std::optional<int> map_scene =
        script->scenes.at(scene_index).map_scene;

    if (!map_scene.has_value() ||
        static_cast<std::size_t>(*map_scene) >= map->scenes.size()) {
        return context;
    }

    context.index = static_cast<int>(scene_index);

    context.indoor_echo =
        map->scenes.at(static_cast<std::size_t>(*map_scene)).indoor_echo;

    return context;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
std::uint64_t ui::script_editor_host::request_voice_preview(
    script_state &state, const std::string &relative,
    const script_edit::voice_scene &scene) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    script_edit_voice_preview_local::voice_decoders(state).reap();

    if (relative.empty() || game.audio() == nullptr || game.data() == nullptr) {
        return 0;
    }

    auto job = std::make_shared<preview_voice_job>();
    job->path = game.data()->path(relative);

    const bool started =
        script_edit_voice_preview_local::voice_decoders(state).start([job] {
            try {
                job->clip = engine::media::decode(job->path);

                job->ok =
                    job->clip.sample_rate > 0 && !job->clip.samples.empty();
            } catch (const std::exception &) {
                job->ok = false;
            } catch (...) {
                job->ok = false;
            }

            job->done.store(true, std::memory_order_release);
        });

    if (!started) {
        job->ok = false;
        job->done.store(true, std::memory_order_release);
    }

    game.audio()->stop_voices(&preview_voice_owner);

    const std::uint64_t context = play::pack_voice_context(
        {.scene = scene.index, .indoor_echo = scene.indoor_echo});

    const engine::media::voice_listener listener = {.context = context};

    game.audio()->set_listener(listener);

    state.voice_source_scene = scene.index;

    state.voice_job = std::move(job);
    ++state.voice_token;
    state.voice_pending = true;
    state.voice_finished = false;
    state.voice_remaining = 0.0F;

    return state.voice_token;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::update_voice_preview(script_state &state,
                                                  float delta) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    script_edit_voice_preview_local::voice_decoders(state).reap();

    if (state.export_mode) {
        if (state.voice_mode != voice_preview_mode::Line ||
            state.voice_finished) {
            return;
        }

        if (state.preview_voice_frames > 0) {
            --state.preview_voice_frames;
        }

        state.voice_remaining = static_cast<float>(state.preview_voice_frames) /
                                static_cast<float>(state.export_frame_rate);

        if (state.preview_voice_frames <= 0) {
            state.voice_remaining = 0.0F;
            state.voice_finished = true;
        }

        return;
    }

    if (state.voice_job != nullptr && state.voice_pending &&
        state.voice_job->done.load(std::memory_order_acquire)) {
        const std::shared_ptr<preview_voice_job> job =
            std::move(state.voice_job);

        state.voice_job.reset();
        state.voice_pending = false;

        if (job->ok && game.audio() != nullptr) {
            const std::uint64_t source_context = play::pack_voice_context(
                {.scene = state.voice_source_scene, .indoor_echo = false});

            const engine::media::voice_pose source = {
                .context = source_context,
            };

            game.audio()->append_voice(
                preview_speaker, static_cast<std::uint32_t>(state.voice_token),
                job->clip, source, true, &preview_voice_owner);

            state.voice_remaining =
                static_cast<float>(job->clip.frame_count()) /
                static_cast<float>(job->clip.sample_rate);

            state.voice_finished = state.voice_remaining <= 0.0F;
        } else {
            state.voice_mode = voice_preview_mode::None;
            state.voice_finished = false;
        }
    }

    if (state.voice_mode == voice_preview_mode::None || state.voice_pending ||
        state.voice_finished) {
        return;
    }

    state.voice_remaining -= delta;

    if (state.voice_remaining > 0.0F) {
        return;
    }

    state.voice_remaining = 0.0F;
    state.voice_finished = true;

    if (state.voice_mode == voice_preview_mode::Audition) {
        state.voice_mode = voice_preview_mode::None;
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::stop_voice_preview(script_state &state) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    script_edit_voice_preview_local::voice_decoders(state).reap();

    state.voice_job.reset();
    state.voice_pending = false;
    state.voice_mode = voice_preview_mode::None;
    state.voice_finished = false;
    state.voice_remaining = 0.0F;
    state.voice_source_scene = std::nullopt;

    if (game.audio() != nullptr && !state.export_mode) {
        game.audio()->stop_voices(&preview_voice_owner);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
