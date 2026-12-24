#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_JOB_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_JOB_H

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/data/model.h"

namespace manotete::game::ui::script_voice {
/// How far one voice job got before it stopped, so the batch can report a
/// missing asset separately from a backend failure.
enum class failure : std::uint8_t { None = 0, Asset, Backend };

/// Everything a worker needs, captured on the main thread before submission.
struct voice_job {
    std::size_t scene_index = 0;
    std::size_t line_index = 0;
    std::string script_id;
    std::string text;
    std::string voice_sample;
    std::string reference_id;
    std::string language;
    std::string target_language;
    std::vector<engine::inference::term> terms;
    std::string voice_rel;
    std::string voice_abs;
    std::string voice_dir_abs;
    bool mt_online = false;
    data::tts_tone tone = data::tts_tone::Default;
    assets::voice_online_config online_config;
    std::shared_ptr<std::atomic<bool>> cancelled;

    failure error = failure::None;
    std::string spoken_text;
};

/// The editor's background voice work: the jobs still running, the jobs waiting
/// to be collected, and the backend session they reuse. The game owns exactly
/// one, so a worker always finishes before the bridge it used is released.
struct job_manager {
    std::mutex mutex;
    std::condition_variable finished;
    std::shared_ptr<std::atomic<bool>> cancelled;
    std::vector<std::shared_ptr<voice_job>> running;
    std::deque<std::shared_ptr<voice_job>> done;

    std::mutex backend_mutex;

    /// The local translation session, reused across the batch because reloading
    /// the model for every line would stall it. Speech always comes from the
    /// online API, so this session never hosts the speech models.
    std::shared_ptr<engine::inference::bridge> local_bridge;

    std::shared_ptr<engine::online::dashscope_client> online_client;
    std::map<std::string, std::string> online_voices;
    std::atomic<int> phase{0};
    std::size_t failed = 0;
    std::size_t asset_failed = 0;

    /// Last stage line handed to the editor, so a redraw only reformats the
    /// status when the worker moved to another step or the count changed.
    std::optional<int> status_phase;

    std::size_t status_line = 0;
    std::size_t status_total = 0;
};

/// The worker stage shown to the editor while a voice job runs.
enum class phase : std::uint8_t {
    Idle = 0,
    LoadTranslation,
    Translate,
    Prepare,
    Synthesize,
    Encode,
};

std::string_view phase_key(phase value);

struct script_voice_job_helpers {
    static void set_phase(job_manager &state, phase value);

    /// Runs one synthesis entirely on a worker; never touches shared game data.
    static void run_job(job_manager &state, voice_job &job);
};
} // namespace manotete::game::ui::script_voice

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_JOB_H
