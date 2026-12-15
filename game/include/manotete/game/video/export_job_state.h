#ifndef MANOTETE_GAME_VIDEO_EXPORT_JOB_STATE_H
#define MANOTETE_GAME_VIDEO_EXPORT_JOB_STATE_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export.h"
#include "manotete/game/video/export_encoder_worker.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video::export_detail {
/** Everything one running export owns; the free functions that drive it are
    split across the module's sources. */
struct export_job_state {
    std::unique_ptr<ui::script_state> preview;
    std::unique_ptr<encoder_worker> encoder;
    engine::gpu::renderer *gpu = nullptr;
    std::size_t pushed = 0;
    std::thread audio_thread;
    std::vector<std::uint8_t> captured;
    std::string failure_path;
    std::string failure_detail;
    export_job::settings chosen;
    export_plan plan;
    audio_result audio;
    export_phase phase = export_phase::Idle;
    export_error failure = export_error::None;
    float progress = 0.0F;
    int capture_width = 0;
    int capture_height = 0;
    int output_width = 0;
    int output_height = 0;
    int frame_rate = 30;
    int frame_count = 0;
    bool assets_ready = false;
    std::atomic<bool> audio_finished{false};
    std::atomic<bool> cancel_requested{false};
    bool capture_active = false;
    bool preview_ended = false;
    bool pcm_removed = false;
};
} // namespace manotete::game::video::export_detail

#endif // MANOTETE_GAME_VIDEO_EXPORT_JOB_STATE_H
