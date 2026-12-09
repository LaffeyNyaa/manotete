#pragma once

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
    export_job::settings chosen;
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
};

} // namespace manotete::game::video::export_detail
