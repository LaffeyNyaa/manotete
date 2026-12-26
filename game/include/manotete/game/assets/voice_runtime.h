#ifndef MANOTETE_GAME_ASSETS_VOICE_RUNTIME_H
#define MANOTETE_GAME_ASSETS_VOICE_RUNTIME_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/assets/voice_pipeline_types.h"

namespace manotete::game::assets::voice_detail {
/// Everything the loader thread, the worker thread and the public API share;
/// the voice class owns exactly one.
struct voice_runtime {
    std::mutex mutex;
    std::condition_variable condition;
    std::thread loader;
    std::thread worker;
    std::unique_ptr<engine::inference::bridge> inference;
    std::unique_ptr<engine::online::dashscope_client> online_client;
    voice_state state = voice_state::Failed;
    voice_phase phase = voice_phase::Speech;
    std::atomic<bool> cancelled{false};
    bool load_translation = false;
    bool mt_online = false;
    bool local_loading = false;
    voice_online_config online_config;
    std::map<std::string, std::string> voice_ids;
    bool stopping = false;
    bool running = false;
    std::deque<voice_request> requests;
    std::deque<std::string> prepares;
    std::deque<voice_chunk> results;
    std::deque<voice_status_event> statuses;
    std::vector<std::string> settled;

    /// Why the last sample failed to prepare: an exhausted quota otherwise
    /// looks like a slow machine.
    std::string failure_reason;

    /// Samples that already failed, so a character whose voice never becomes
    /// usable is reported once, not on every utterance.
    std::vector<std::string> failures;

    std::uint32_t next_utterance = 1;
    bool preparing = false;

    bool is_cancelled() const { return cancelled.load(); }

    bool local_needed() const { return load_translation && !mt_online; }
};
} // namespace manotete::game::assets::voice_detail

#endif // MANOTETE_GAME_ASSETS_VOICE_RUNTIME_H
