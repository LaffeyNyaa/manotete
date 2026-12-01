#include "script_edit_voice_preview.h"

#include <atomic>
#include <exception>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include <SDL3/SDL.h>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/state.h"

#include "script_edit_chrome.h"
#include "script_edit_document.h"

namespace mano::game::ui::script_edit {

namespace {

constexpr std::uint32_t preview_speaker = 0xFFFF0001u;

} // namespace

/** One in-flight decode shared with its worker; `done` publishes the result. */
struct preview_voice_job {
    engine::media::clip clip;
    bool ok = false;
    std::atomic<bool> done{false};
};

voice_scene scene_of(core::state &game, std::size_t scene_index) {
    voice_scene context;

    const data::script_document *script = current_script(game);
    const data::map *map = bound_map(game);

    if (script == nullptr || map == nullptr ||
        scene_index >= script->scenes.size()) {
        return context;
    }

    const int map_scene = script->scenes[scene_index].map_scene;

    if (map_scene < 0 ||
        static_cast<std::size_t>(map_scene) >= map->scenes.size()) {
        return context;
    }

    context.index = static_cast<int>(scene_index);

    context.indoor_echo =
        map->scenes[static_cast<std::size_t>(map_scene)].indoor_echo;

    return context;
}

std::uint64_t request_voice_preview(core::state &game, script_state &state,
                                    const std::string &relative,
                                    const voice_scene &scene) {
    if (relative.empty() || game.audio == nullptr || game.data == nullptr) {
        return 0;
    }

    auto job = std::make_shared<preview_voice_job>();
    const std::string path = game.data->path(relative);

    std::thread([job, path] {
        try {
            job->clip = engine::media::decode(path);
            job->ok = job->clip.sample_rate > 0 && !job->clip.samples.empty();
        } catch (const std::exception &) {
            job->ok = false;
        } catch (...) {
            job->ok = false;
        }

        job->done.store(true, std::memory_order_release);
    }).detach();

    game.audio->stop_voices();

    const float position[3] = {0.0f, 0.0f, 0.0f};

    game.audio->set_listener(position, 0.0f, scene.index, scene.indoor_echo);

    state.voice_source_scene = scene.index;

    state.voice_job = std::move(job);
    ++state.voice_token;
    state.voice_pending = true;
    state.voice_finished = false;
    state.voice_remaining = 0.0f;

    return state.voice_token;
}

void update_voice_preview(core::state &game, script_state &state, float delta) {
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
            state.voice_remaining = 0.0f;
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

        if (job->ok && game.audio != nullptr) {
            const float position[3] = {0.0f, 0.0f, 0.0f};

            game.audio->append_voice(
                preview_speaker, static_cast<std::uint32_t>(state.voice_token),
                job->clip, position, true, state.voice_source_scene);

            state.voice_remaining =
                static_cast<float>(job->clip.frame_count()) /
                static_cast<float>(job->clip.sample_rate);

            state.voice_finished = state.voice_remaining <= 0.0f;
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

    if (state.voice_remaining > 0.0f) {
        return;
    }

    state.voice_remaining = 0.0f;
    state.voice_finished = true;

    if (state.voice_mode == voice_preview_mode::Audition) {
        state.voice_mode = voice_preview_mode::None;
    }
}

void stop_voice_preview(core::state &game, script_state &state) {
    state.voice_job.reset();
    state.voice_pending = false;
    state.voice_mode = voice_preview_mode::None;
    state.voice_finished = false;
    state.voice_remaining = 0.0f;
    state.voice_source_scene = -1;

    if (game.audio != nullptr && !state.export_mode) {
        game.audio->stop_voices();
    }
}

void draw_voice_actions(core::state &game, engine::ui::frame_state &frame,
                        script_state &state, float alpha,
                        const engine::ui::rect &content, float top,
                        data::script_line *line) {
    namespace key = engine::i18n::key;

    using engine::i18n::tr;

    const float row_height = engine::ui::row_height;
    const bool busy = state.voice_busy;
    const bool has_line = line != nullptr;
    const bool auditioning = state.voice_mode == voice_preview_mode::Audition;

    const bool can_audition =
        has_line && !busy && line->voice_ready && !line->voice.empty();

    if (chrome_button(frame, engine::ui::widget_key("voice-audition"),
                      {content.x, top, content.w, row_height},

                      tr(auditioning ? key::scriptVoiceAuditionStop
                                     : key::scriptVoiceAudition),
                      alpha, false, false, can_audition || auditioning)) {
        if (line != nullptr) {
            if (auditioning) {
                stop_voice_preview(game, state);
            } else if (request_voice_preview(
                           game, state, line->voice,
                           scene_of(game, state.scene_index)) != 0) {
                state.voice_mode = voice_preview_mode::Audition;
            }
        }
    }

    std::string status = state.voice_status;

    if (status.empty()) {
        if (state.voice_busy) {
            status = std::string(tr(key::scriptVoiceBusy));

            if (state.voice_total > 0) {
                char text[96];

                const std::string format(tr(key::scriptVoiceProgress));

                SDL_snprintf(
                    text, sizeof(text), format.c_str(),
                    static_cast<unsigned long long>(state.voice_done),
                    static_cast<unsigned long long>(state.voice_total));

                status += " ";
                status += text;
            }
        } else if (line != nullptr) {
            status = tr(line->voice_ready ? key::scriptVoiceGenerated
                                          : key::scriptVoiceMissing);
        } else {
            status = tr(key::scriptNoDialogue);
        }
    }

    engine::ui::text_style muted_style;

    muted_style.size = 18;
    muted_style.tint = faded(engine::ui::theme::secondary, alpha);
    muted_style.align = engine::ui::text_align::Left;
    muted_style.line_height = 22.0f;

    const float y = top + row_height + 13.0f;

    frame.text->draw(*frame.draw, status, {content.x, y, content.w, 22.0f},
                     muted_style);
}

} // namespace mano::game::ui::script_edit
