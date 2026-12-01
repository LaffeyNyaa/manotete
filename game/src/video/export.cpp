#include "mano/game/video/export.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "mano/engine/core/log.h"
#include "mano/engine/gpu/renderer.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/platform/paths.h"
#include "mano/engine/ui/context.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/state.h"
#include "mano/game/video/timeline.h"

#include "../ui/script_assets.h"
#include "../ui/script_edit_document.h"
#include "../ui/script_edit_preview.h"
#include "../ui/script_edit_stage.h"

#include "export_internal.h"

namespace mano::game::video {

namespace {

constexpr auto update_budget = std::chrono::milliseconds(8);
constexpr int min_capture_height = 720;
constexpr int capture_width_at_min = 1280;
constexpr int capture_height_at_min = 720;

std::atomic<unsigned long long> pcm_serial{0};

/** Points `game.script_view` at one script state for the duration of a block,
    restoring the editor's state even when drawing throws. */
class view_swap {
  public:
    view_swap(core::state &game, ui::script_state *view)
        : game_(game), saved_(game.script_view.release()) {
        game_.script_view.reset(view);
    }

    ~view_swap() {
        game_.script_view.release();
        game_.script_view.reset(saved_);
    }

    view_swap(const view_swap &) = delete;
    view_swap &operator=(const view_swap &) = delete;

  private:
    core::state &game_;
    ui::script_state *saved_;
};

std::string make_pcm_path() {
    const unsigned long long serial = ++pcm_serial;

    return engine::platform::file::join(engine::platform::pref_directory(),
                                        "video_export_audio_" +
                                            std::to_string(serial) + ".pcm");
}

std::vector<std::uint8_t> downscale(const std::vector<std::uint8_t> &source,
                                    int source_width, int source_height,
                                    int width, int height) {
    std::vector<std::uint8_t> target(static_cast<std::size_t>(width) *
                                     static_cast<std::size_t>(height) * 4u);

    const float x_ratio =
        static_cast<float>(source_width) / static_cast<float>(width);

    const float y_ratio =
        static_cast<float>(source_height) / static_cast<float>(height);

    for (int y = 0; y < height; ++y) {
        const float source_y = (static_cast<float>(y) + 0.5f) * y_ratio - 0.5f;

        const float clamped_y =
            std::clamp(source_y, 0.0f, static_cast<float>(source_height - 1));

        const int top = static_cast<int>(clamped_y);
        const int bottom = std::min(top + 1, source_height - 1);
        const float blend_y = clamped_y - static_cast<float>(top);

        for (int x = 0; x < width; ++x) {
            const float source_x =
                (static_cast<float>(x) + 0.5f) * x_ratio - 0.5f;

            const float clamped_x = std::clamp(
                source_x, 0.0f, static_cast<float>(source_width - 1));

            const int left = static_cast<int>(clamped_x);
            const int right = std::min(left + 1, source_width - 1);
            const float blend_x = clamped_x - static_cast<float>(left);

            const std::size_t top_left =
                (static_cast<std::size_t>(top) *
                     static_cast<std::size_t>(source_width) +
                 static_cast<std::size_t>(left)) *
                4u;

            const std::size_t top_right =
                (static_cast<std::size_t>(top) *
                     static_cast<std::size_t>(source_width) +
                 static_cast<std::size_t>(right)) *
                4u;

            const std::size_t bottom_left =
                (static_cast<std::size_t>(bottom) *
                     static_cast<std::size_t>(source_width) +
                 static_cast<std::size_t>(left)) *
                4u;

            const std::size_t bottom_right =
                (static_cast<std::size_t>(bottom) *
                     static_cast<std::size_t>(source_width) +
                 static_cast<std::size_t>(right)) *
                4u;

            std::uint8_t *pixel =
                target.data() +
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) *
                    4u;

            for (std::size_t channel = 0; channel < 4u; ++channel) {
                const float top_value =
                    static_cast<float>(source[top_left + channel]) *
                        (1.0f - blend_x) +
                    static_cast<float>(source[top_right + channel]) * blend_x;

                const float bottom_value =
                    static_cast<float>(source[bottom_left + channel]) *
                        (1.0f - blend_x) +
                    static_cast<float>(source[bottom_right + channel]) *
                        blend_x;

                pixel[channel] = static_cast<std::uint8_t>(
                    top_value * (1.0f - blend_y) + bottom_value * blend_y);
            }
        }
    }

    return target;
}

} // namespace

struct export_job::impl {
    settings chosen;
    export_phase phase = export_phase::Idle;
    export_error failure = export_error::None;
    std::string failure_path;
    std::string failure_detail;
    bool assets_ready = false;
    float progress = 0.0f;

    std::unique_ptr<ui::script_state> preview;
    export_plan plan;
    audio_result audio;
    std::atomic<bool> audio_finished{false};
    std::thread audio_thread;
    std::atomic<bool> cancel_requested{false};

    std::unique_ptr<encoder_worker> encoder;
    engine::gpu::renderer *gpu = nullptr;
    bool capture_active = false;
    int capture_width = 0;
    int capture_height = 0;
    int output_width = 0;
    int output_height = 0;
    int frame_rate = 30;
    int frame_count = 0;
    std::size_t pushed = 0;
    bool preview_ended = false;
    std::vector<std::uint8_t> captured;

    bool pcm_removed = false;

    ~impl();

    void snapshot_plan(core::state &game);
    void start_audio();
    void end_preview(core::state &game);
    void release(core::state &game);
    void release_capture();
    void fail(core::state &game, export_error cause, std::string detail = {});
    void cancel_all(core::state &game);
    bool render_frame(core::state &game);
    void start_finishing();
    export_phase advance(core::state &game);
};

export_job::impl::~impl() {
    cancel_requested.store(true);
    release_capture();

    if (audio_thread.joinable()) {
        audio_thread.join();
    }

    if (encoder != nullptr) {
        encoder->cancel();
    }

    if (!pcm_removed && !plan.pcm_path.empty()) {
        engine::platform::file::remove(plan.pcm_path);
    }
}

void export_job::impl::release_capture() {
    if (capture_active && gpu != nullptr) {
        gpu->capture_end();
    }

    capture_active = false;
}

void export_job::impl::snapshot_plan(core::state &game) {
    const data::script_document *script = ui::script_edit::current_script(game);
    const data::map *map = ui::script_edit::bound_map(game);

    if (script == nullptr) {
        throw std::runtime_error("missing script");
    }

    plan = export_plan{};
    plan.frame_rate = chosen.frame_rate;
    plan.voice_volume = game.settings.voice_volume;
    plan.music_volume = game.settings.music_volume;
    plan.pcm_path = make_pcm_path();

    for (std::size_t scene_index = 0; scene_index < script->scenes.size();
         ++scene_index) {
        const data::script_scene_entry &scene = script->scenes[scene_index];

        const bool map_scene_valid =
            map != nullptr && scene.map_scene >= 0 &&
            static_cast<std::size_t>(scene.map_scene) < map->scenes.size();

        const bool indoor_echo =
            map_scene_valid && map->scenes[scene.map_scene].indoor_echo;

        for (const data::script_line &line : scene.lines) {
            export_line out;
            out.text = line.text;
            out.script_scene = static_cast<int>(scene_index);
            out.scene = scene.map_scene;
            out.indoor_echo = indoor_echo;

            if (line.voice_ready && !line.voice.empty()) {
                out.voice_path = game.data->path(line.voice);
            }

            if (map_scene_valid) {
                const std::size_t music = map->music_index(line.music_id);

                if (music != SIZE_MAX) {
                    out.music_path = game.data->path(map->musics[music].rel);
                    out.music_gain = map->musics[music].gain;
                }
            }

            plan.lines.push_back(std::move(out));
        }
    }
}

void export_job::impl::start_audio() {
    audio_thread = std::thread([this] {
        try {
            render_export_audio(plan, audio, cancel_requested);
        } catch (const std::exception &) {
            audio.ok = false;
            audio.cancelled = false;
            audio.error = "audio worker exception";
        } catch (...) {
            audio.ok = false;
            audio.cancelled = false;
            audio.error = "audio worker exception";
        }

        audio_finished.store(true);
    });
}

void export_job::impl::end_preview(core::state &game) {
    if (preview == nullptr || !preview->preview_active) {
        return;
    }

    view_swap swap(game, preview.get());
    ui::script_edit::end_script_preview(game);
}

void export_job::impl::release(core::state &game) {
    release_capture();
    end_preview(game);

    if (audio_thread.joinable()) {
        audio_thread.join();
    }

    if (!pcm_removed && !plan.pcm_path.empty()) {
        engine::platform::file::remove(plan.pcm_path);
        pcm_removed = true;
    }
}

void export_job::impl::fail(core::state &game, export_error cause,
                            std::string detail) {
    cancel_requested.store(true);
    release_capture();
    end_preview(game);

    if (audio_thread.joinable()) {
        audio_thread.join();
    }

    if (encoder != nullptr) {
        encoder->cancel();
        encoder.reset();
    }

    if (!pcm_removed && !plan.pcm_path.empty()) {
        engine::platform::file::remove(plan.pcm_path);
        pcm_removed = true;
    }

    failure = cause;
    failure_path = chosen.path;
    failure_detail = std::move(detail);

    if ((cause == export_error::AudioFailed ||
         cause == export_error::EncodeFailed) &&
        !audio.error.empty()) {
        failure_detail = audio.error;
    }

    phase = export_phase::Failed;
}

void export_job::impl::cancel_all(core::state &game) {
    cancel_requested.store(true);
    release_capture();
    end_preview(game);

    if (audio_thread.joinable()) {
        audio_thread.join();
    }

    if (encoder != nullptr) {
        encoder->cancel();
        encoder.reset();
    }

    if (!pcm_removed && !plan.pcm_path.empty()) {
        engine::platform::file::remove(plan.pcm_path);
        pcm_removed = true;
    }

    phase = export_phase::Cancelled;
}

bool export_job::impl::render_frame(core::state &game) {
    if (!game.gpu->capture_frame_begin()) {
        return false;
    }

    bool ok = false;

    try {
        {
            view_swap swap(game, preview.get());

            engine::ui::context &ui = *game.ui;
            const float delta = 1.0f / static_cast<float>(frame_rate);

            ui.begin_frame(capture_width, capture_height, capture_width,
                           capture_height, delta);

            engine::ui::frame_state &frame = ui.frame();
            frame.interactive = false;
            frame.blocked = true;
            frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

            ui::script_edit::draw_script_edit_stage(game);
            ui::script_edit::draw_script_preview_black(game);

            ui.end_frame();
            ui.render();
        }

        int width = 0;
        int height = 0;

        ok = game.gpu->capture_read(captured, width, height) &&
             width == capture_width && height == capture_height &&
             static_cast<int>(captured.size()) ==
                 capture_width * capture_height * 4;

        if (ok && (capture_width != output_width ||
                   capture_height != output_height)) {
            captured = downscale(captured, capture_width, capture_height,
                                 output_width, output_height);
        }
    } catch (const std::exception &) {
        ok = false;
    } catch (...) {
        ok = false;
    }

    // A bound capture frame left open would draw the next on-screen frame into
    // the offscreen target, so the bracket closes on every exit path.
    game.gpu->capture_frame_end();
    return ok;
}

void export_job::impl::start_finishing() {
    if (pushed >= static_cast<std::size_t>(frame_count)) {
        progress = 0.99f;
    } else {
        progress =
            std::min(0.99f, static_cast<float>(pushed) /
                                static_cast<float>(std::max(1, frame_count)));
    }

    phase = export_phase::Finishing;
    encoder->finish();
}

export_phase export_job::impl::advance(core::state &game) {
    if (cancel_requested.load() && phase != export_phase::Idle &&
        phase != export_phase::Cancelled && phase != export_phase::Failed &&
        phase != export_phase::Done) {
        cancel_all(game);
        return phase;
    }

    // Measured from the top of the update, so a phase transition that already
    // spent the frame's budget defers the first capture to the next frame.
    const auto started = std::chrono::steady_clock::now();

    switch (phase) {
    case export_phase::Preparing: {
        if (!audio_finished.load()) {
            return phase;
        }

        if (audio_thread.joinable()) {
            audio_thread.join();
        }

        if (!audio.ok) {
            const export_error cause =
                audio.cancelled
                    ? export_error::None
                    : (audio.write_failed ? export_error::EncodeFailed
                                          : export_error::AudioFailed);

            fail(game, cause);

            phase = audio.cancelled ? export_phase::Cancelled
                                    : export_phase::Failed;

            return phase;
        }

        if (!assets_ready) {
            assets_ready =
                ui::script_assets::ready(game, preview->preview_assets);

            if (!assets_ready) {
                return phase;
            }
        }

        if (audio.timeline.frame_count <= 0) {
            fail(game, export_error::Empty);
            return phase;
        }

        preview->export_voice_durations = &audio.timeline.voice_seconds;
        preview->export_frame_rate = chosen.frame_rate;
        preview->preview_typer_frames = 0;
        preview->preview_voice_frames = 0;
        preview->preview_delay_frames = 0;
        preview->preview_timer = 0.0f;
        preview->played_token = SIZE_MAX;

        frame_count = audio.timeline.frame_count;
        frame_rate = chosen.frame_rate;
        output_width = chosen.width;
        output_height = chosen.height;

        if (output_height < min_capture_height) {
            capture_width = capture_width_at_min;
            capture_height = capture_height_at_min;
        } else {
            capture_width = output_width;
            capture_height = output_height;
        }

        encoder = std::make_unique<encoder_worker>();

        encode_settings settings{chosen.path, plan.pcm_path, output_width,
                                 output_height, frame_rate};

        gpu = game.gpu;

        if (!gpu->capture_begin(capture_width, capture_height)) {
            fail(game, export_error::EncodeFailed);
            return phase;
        }

        capture_active = true;

        if (!encoder->start(settings)) {
            fail(game, export_error::EncodeFailed);
            return phase;
        }

        progress = 0.0f;
        phase = export_phase::Rendering;
        return phase;
    }

    case export_phase::Rendering: {
        if (encoder->failed()) {
            fail(game, encoder->unsupported() ? export_error::EncoderUnavailable
                                              : export_error::EncodeFailed);

            return phase;
        }

        if (pushed < static_cast<std::size_t>(frame_count) && !preview_ended &&
            encoder->can_push() &&
            std::chrono::steady_clock::now() - started < update_budget) {
            // Capturing two frames per update overflowed the budget and hitched
            // the editor for the whole job, so at most one is captured here.
            if (!render_frame(game)) {
                fail(game, export_error::EncodeFailed);
                return phase;
            }

            preview_ended = !preview->preview_active;

            if (!encoder->push(std::move(captured))) {
                captured.clear();

                if (encoder->failed()) {
                    fail(game, encoder->unsupported()
                                   ? export_error::EncoderUnavailable
                                   : export_error::EncodeFailed);
                }

                return phase;
            }

            captured.clear();
            ++pushed;

            progress = std::min(
                0.99f, static_cast<float>(pushed) /
                           static_cast<float>(std::max(1, frame_count)));
        }

        if (preview_ended || pushed >= static_cast<std::size_t>(frame_count)) {
            start_finishing();
        }

        return phase;
    }

    case export_phase::Finishing: {
        if (!encoder->finished()) {
            const float drained = static_cast<float>(encoder->encoded()) /
                                  static_cast<float>(std::max(1, frame_count));

            progress = 0.99f + 0.01f * std::clamp(drained, 0.0f, 1.0f);
            return phase;
        }

        if (encoder->failed()) {
            fail(game, encoder->unsupported() ? export_error::EncoderUnavailable
                                              : export_error::EncodeFailed);

            return phase;
        }

        release(game);
        encoder.reset();
        progress = 1.0f;
        phase = export_phase::Done;
        return phase;
    }
    default:
        return phase;
    }
}

export_job::export_job() : impl_(std::make_unique<impl>()) {}

export_job::~export_job() = default;

bool export_job::supported() { return engine::video::encoder_available(); }

void export_job::start(core::state &game, const settings &chosen) {
    impl &job = *impl_;

    if (job.phase != export_phase::Idle) {
        return;
    }

    job.chosen = chosen;
    job.failure_path = chosen.path;

    if (game.script_view == nullptr) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    if (chosen.path.empty() || chosen.frame_rate <= 0 || chosen.width <= 0 ||
        chosen.height <= 0) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    try {
        job.snapshot_plan(game);
    } catch (const std::exception &error) {
        job.failure = export_error::Empty;
        job.failure_detail = error.what();
        job.phase = export_phase::Failed;
        return;
    }

    if (job.plan.lines.empty()) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    job.preview = std::make_unique<ui::script_state>();
    job.preview->export_mode = true;
    job.phase = export_phase::Preparing;
    job.progress = 0.0f;

    {
        view_swap swap(game, job.preview.get());
        ui::script_edit::begin_script_preview(game, false);
    }

    if (!job.preview->preview_active) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    try {
        job.start_audio();
    } catch (const std::exception &error) {
        job.fail(game, export_error::AudioFailed, error.what());
    }
}

export_phase export_job::update(core::state &game) {
    if (impl_->phase == export_phase::Idle ||
        impl_->phase == export_phase::Done ||
        impl_->phase == export_phase::Failed ||
        impl_->phase == export_phase::Cancelled) {
        return impl_->phase;
    }

    return impl_->advance(game);
}

void export_job::cancel() { impl_->cancel_requested.store(true); }

export_phase export_job::phase() const { return impl_->phase; }

float export_job::audio_progress() const {
    if (impl_->phase != export_phase::Preparing) {
        return 1.0f;
    }

    const float mixed = impl_->audio.progress.load(std::memory_order_relaxed);

    // Uploading the preview's textures sits between the mix and the first
    // captured frame, so holding the last tenth of the preparation share back
    // keeps the bar moving instead of parking it while nothing is mixed.
    return impl_->assets_ready ? mixed : std::min(mixed, 0.9f);
}

float export_job::progress() const { return impl_->progress; }

const export_job::settings &export_job::chosen() const { return impl_->chosen; }

export_error export_job::error() const { return impl_->failure; }

const std::string &export_job::error_path() const {
    return impl_->failure_path;
}

const std::string &export_job::error_detail() const {
    return impl_->failure_detail;
}

} // namespace mano::game::video
